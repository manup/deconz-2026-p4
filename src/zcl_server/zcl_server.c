/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "zcl_server.h"

#define ZCL_SERVER_PROFILE_ZDP 0x0000
#define ZCL_SERVER_PROFILE_GP 0xa1e0        /* Green Power's, whose frames get no Default Response here */
#define ZCL_SERVER_ENDPOINT_BROADCAST 0xff
#define ZCL_SERVER_BROADCAST_MIN 0xfff8     /* network addresses from here on are reserved or broadcasts */
#define ZCL_SERVER_TX_ACK 0x04              /* APS acknowledged (Table 2-2's TxOptions) */

#define ZCL_SERVER_CLUSTER_OTA 0x0019
#define ZCL_SERVER_OTA_QUERY_NEXT_IMAGE 0x01 /* the request, client to server (ZCL 11.13.4) */
#define ZCL_SERVER_OTA_QUERY_NEXT_IMAGE_RESPONSE 0x02
#define ZCL_SERVER_OTA_NO_IMAGE_AVAILABLE 0x98
#define ZCL_SERVER_OTA_ABORT 0x95
#define ZCL_SERVER_VENDOR_BUSCH_JAEGER 0x112e /* answered ABORT, as legacy's OTA plugin answers it */

/* legacy's endpoint, as its firmware had it (p3's aps_adapter.cpp, defaultEndpoints) */
static const uint16_t s_servers[] = { 0x0000, 0x0006, 0x000a, 0x0019, 0x0501 };
static const uint16_t s_clients[] = { 0x0001, 0x0020, 0x0500, 0x0502 };

void ZclServer_Init(ZclServer *server, Model *model, const ZclServerSink *sink)
{
    Dc_memset(server, 0, sizeof(*server));
    server->model = model;
    server->sink = *sink;
}

void ZclServer_Endpoint(NetEndpoint *out)
{
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    out->endpoint = ZCL_SERVER_ENDPOINT;
    out->profileId = ZCL_SERVER_PROFILE_HA;
    out->deviceId = 0x0005;                 /* a configuration tool */
    out->deviceVersion = 1;

    for (i = 0; i < sizeof(s_servers) / sizeof(s_servers[0]); i++)
        out->inputClusters[out->inputClusterCount++] = s_servers[i];

    for (i = 0; i < sizeof(s_clients) / sizeof(s_clients[0]); i++)
        out->outputClusters[out->outputClusterCount++] = s_clients[i];
}

int ZclServer_IsServer(uint16_t cluster)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_servers) / sizeof(s_servers[0]); i++)
    {
        if (s_servers[i] == cluster)
            return 1;
    }

    return 0;
}

/* A frame to the device that sent indication: to its endpoint, from the coordinator's,
   of its profile and cluster, APS acknowledged. */
static void zclServerAnswerTo(const ModelDevice *device, const NetDataIndication *indication, NetDataRequest *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->dstAddrMode = NET_ADDR_MODE_NWK;
    out->dstAddress = device->networkAddress;
    out->dstEndpoint = indication->srcEndpoint;
    out->srcEndpoint = ZCL_SERVER_ENDPOINT;
    out->profileId = indication->profileId;
    out->clusterId = indication->clusterId;
    out->txOptions = ZCL_SERVER_TX_ACK;
}

static int zclServerSend(ZclServer *server, const ModelDevice *device, NetDataRequest *request)
{
    if (request->asduLength == 0 || !server->sink.send || server->sink.send(server->sink.context, device, request) != DC_OK)
    {
        server->model->stats.requestsRefused++;
        return 0;
    }

    return 1;
}

/* The answer to a Query Next Image Request, as legacy's OTA plugin gives it when it has no
   image, as p4 never has: no image, or abort to Busch-Jaeger's; with its sequence number.
   The request's field control, manufacturer, image type and file version, and a hardware
   version when the field says so: 9 or 11 octets, else it is malformed. */
static ZclCodecTaken zclServerOta(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                                  const ZclCodecHeader *header)
{
    const uint8_t *payload = indication->asdu + header->payloadOffset;
    uint32_t length = indication->asduLength - header->payloadOffset;
    uint8_t status = ZCL_SERVER_OTA_NO_IMAGE_AVAILABLE;
    NetDataRequest request;

    if ((header->frameControl & (ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_SERVER_TO_CLIENT)) != ZCL_CODEC_FC_CLUSTER ||
        header->command != ZCL_SERVER_OTA_QUERY_NEXT_IMAGE)
        return ZCL_CODEC_NOT_TAKEN;

    if (length != 9 && length != 11)
        return ZCL_CODEC_MALFORMED;

    if ((uint16_t)(payload[1] | (payload[2] << 8)) == ZCL_SERVER_VENDOR_BUSCH_JAEGER)
        status = ZCL_SERVER_OTA_ABORT;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_SERVER_TO_CLIENT |
                                                        ZCL_CODEC_FC_NO_DEFAULT_RESPONSE,
                                                    0, header->sequence, ZCL_SERVER_OTA_QUERY_NEXT_IMAGE_RESPONSE,
                                                    &status, 1, request.asdu, NET_ASDU_MAX);
    server->model->stats.otaQueries++;
    (void)zclServerSend(server, device, &request);
    return ZCL_CODEC_ANSWERED;
}

/* The Default Response, its count, and the device's first of the status told. */
static void zclServerDefault(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                             const ZclCodecHeader *header, uint8_t status)
{
    Model *model = server->model;
    uint32_t index = Model_IndexOf(model, device);
    NetDataRequest request;
    ZclServerEvent event;
    uint8_t bit = 0x08;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_DefaultResponse(header, status, request.asdu, NET_ASDU_MAX);

    if (!zclServerSend(server, device, &request))
        return;

    if (status == ZCL_CODEC_SUCCESS)
    {
        model->stats.defaultSuccess++;
        bit = 0x01;
    }
    else if (status == ZCL_CODEC_UNSUP_COMMAND)
    {
        model->stats.defaultUnsupported++;
        bit = 0x02;
    }
    else if (status == ZCL_CODEC_UNSUPPORTED_CLUSTER)
    {
        model->stats.defaultNoCluster++;
        bit = 0x04;
    }
    else
    {
        model->stats.defaultMalformed++;
    }

    if (index >= MODEL_DEVICE_MAX || (server->defaultsTold[index] & bit) != 0)
        return;

    server->defaultsTold[index] |= bit;
    Dc_memset(&event, 0, sizeof(event));
    event.type = ZCL_SERVER_EVENT_DEFAULT_RESPONSE;
    event.device = device;
    event.status = status;
    event.cluster = indication->clusterId;
    event.command = header->command;
    event.isClusterCommand = (header->frameControl & ZCL_CODEC_FC_CLUSTER) != 0;

    if (server->sink.event)
        server->sink.event(server->sink.context, &event);
}

/* A unicast ZCL frame, of any profile but ZDP and Green Power, to the coordinator's
   endpoint or the broadcast endpoint: a request to a server the coordinator plays
   answered, then the Default Response it is due (ZclCodec_DefaultStatus), sent to a
   device the model knows; one due to another is counted. */
void ZclServer_OnIndication(ZclServer *server, const NetDataIndication *indication, ZclCodecTaken taken,
                            uint32_t nowMs)
{
    Model *model = server->model;
    const ModelDevice *device = Model_ByAddress(model, indication->srcAddress);
    ZclCodecHeader header;
    uint8_t status = 0;
    int isUnicast = indication->dstAddrMode == NET_ADDR_MODE_IEEE ||
                    (indication->dstAddrMode == NET_ADDR_MODE_NWK && indication->dstAddress < ZCL_SERVER_BROADCAST_MIN);

    (void)nowMs;

    if (!isUnicast || indication->profileId == ZCL_SERVER_PROFILE_ZDP || indication->profileId == ZCL_SERVER_PROFILE_GP ||
        (indication->dstEndpoint != ZCL_SERVER_ENDPOINT && indication->dstEndpoint != ZCL_SERVER_ENDPOINT_BROADCAST) ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK)
        return;

    if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_SERVER_CLUSTER_OTA)
        taken = zclServerOta(server, device, indication, &header);

    if (!ZclCodec_DefaultStatus(&header, taken, ZclServer_IsServer(indication->clusterId),
                                indication->dstEndpoint == ZCL_SERVER_ENDPOINT_BROADCAST, &status))
        return;

    if (!device)
    {
        model->stats.defaultNotSent++;
        return;
    }

    zclServerDefault(server, device, indication, &header, status);
}
