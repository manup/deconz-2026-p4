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
#include "u_bstream.h"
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

#define ZCL_SERVER_CLUSTER_BASIC 0x0000
#define ZCL_SERVER_VENDOR_LEGRAND 0x1021    /* reads Basic's 0xF000 to pair */
#define ZCL_SERVER_TYPE_UINT8 0x20
#define ZCL_SERVER_TYPE_UINT32 0x23
#define ZCL_SERVER_TYPE_ENUM8 0x30
#define ZCL_SERVER_TYPE_STRING 0x42
#define ZCL_SERVER_ATTRIBUTES_MAX 16        /* a Read Attributes answered, at most; more are not asked in one frame */

#define ZCL_SERVER_CLUSTER_TIME 0x000a
#define ZCL_SERVER_TYPE_BITMAP8 0x18
#define ZCL_SERVER_TYPE_INT32 0x2b
#define ZCL_SERVER_TYPE_UTC 0xe2
#define ZCL_SERVER_J2000 946684800          /* 2000-01-01T00:00:00Z in seconds since 1970 */
#define ZCL_SERVER_TIME_NONE 0xffffffffu
#define ZCL_SERVER_DAY 86400
#define ZCL_SERVER_VALID_S (3600u * 24u * 30u * 12u) /* legacy's ValidUntilTime: 360 days on */

#define ZCL_SERVER_CLUSTER_IAS_ACE 0x0501   /* ZCL 8.3 */
#define ZCL_SERVER_ACE_ARM 0x00
#define ZCL_SERVER_ACE_EMERGENCY 0x02
#define ZCL_SERVER_ACE_PANIC 0x04
#define ZCL_SERVER_ACE_GET_PANEL_STATUS 0x07
#define ZCL_SERVER_ACE_ARM_RESPONSE 0x00
#define ZCL_SERVER_ACE_PANEL_STATUS_RESPONSE 0x05
#define ZCL_SERVER_ACE_INVALID_CODE 0x04
#define ZCL_SERVER_ACE_NOT_READY 0x05
#define ZCL_SERVER_ACE_PANEL_NOT_READY 0x06  /* the panel's status: not ready to arm */
#define ZCL_SERVER_ACE_AUDIBLE_DEFAULT 0x01

#define ZCL_SERVER_CLUSTER_POLL_CONTROL 0x0020 /* ZCL 3.16 */
#define ZCL_SERVER_POLL_CHECK_IN 0x00       /* server to client */
#define ZCL_SERVER_POLL_CHECK_IN_RESPONSE 0x00 /* client to server */

#define ZCL_SERVER_CLUSTER_IAS_ZONE 0x0500  /* ZCL 8.2 */
#define ZCL_SERVER_ZONE_STATUS_CHANGE 0x00  /* server to client */
#define ZCL_SERVER_ZONE_ENROLL_REQUEST 0x01
#define ZCL_SERVER_ZONE_ENROLL_RESPONSE 0x00 /* client to server */
#define ZCL_SERVER_ZONE_ID 100              /* legacy's IAS_DEFAULT_ZONE, the same for every zone */
#define ZCL_SERVER_ATTR_ZONE_STATE 0x0000   /* 1: enrolled */
#define ZCL_SERVER_ATTR_ZONE_TYPE 0x0001
#define ZCL_SERVER_ATTR_CIE_ADDRESS 0x0010
#define ZCL_SERVER_TYPE_IEEE 0xf0
#define ZCL_SERVER_ZONE_WAIT_MS 8000        /* a read or write unanswered: start again */
#define ZCL_SERVER_ZONE_DELAY_MS 5000       /* before the Enroll Response unasked */
#define ZCL_SERVER_ZONE_AGAIN_MS 2000       /* after it, before reading again */

/* legacy's endpoint, as its firmware had it (p3's aps_adapter.cpp, defaultEndpoints) */
static const uint16_t s_servers[] = { 0x0000, 0x0006, 0x000a, 0x0019, 0x0501 };
static const uint16_t s_clients[] = { 0x0001, 0x0020, 0x0500, 0x0502 };

void ZclServer_Init(ZclServer *server, Model *model, const ZclServerSink *sink)
{
    Dc_memset(server, 0, sizeof(*server));
    server->model = model;
    server->sink = *sink;
}

static void zclServerCopy(char *out, DcStr text)
{
    uint32_t length = text.length;

    if (length > ZCL_SERVER_NAME_MAX)
        length = ZCL_SERVER_NAME_MAX;

    Dc_memcpy(out, text.text, length);
    out[length] = '\0';
}

void ZclServer_Forget(ZclServer *server, uint32_t index)
{
    if (index >= MODEL_DEVICE_MAX)
        return;

    server->defaultsTold[index] = 0;
    Dc_memset(&server->zones[index], 0, sizeof(server->zones[index]));
}

void ZclServer_SetIdentity(ZclServer *server, DcStr modelId, DcStr swBuild)
{
    zclServerCopy(server->modelId, modelId);
    zclServerCopy(server->swBuild, swBuild);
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

/* A Read Attributes Response's record: the attribute, SUCCESS, its type and value; or
   UNSUPPORTED_ATTRIBUTE alone when type is 0. */
static void zclServerRecord(U_BStream *bs, uint16_t attribute, uint8_t type, const uint8_t *value, uint32_t length)
{
    uint32_t i;

    U_bstream_put_u16_le(bs, attribute);

    if (type == 0)
    {
        U_bstream_put_u8(bs, ZCL_CODEC_UNSUPPORTED_ATTRIBUTE);
        return;
    }

    U_bstream_put_u8(bs, ZCL_CODEC_SUCCESS);
    U_bstream_put_u8(bs, type);

    for (i = 0; i < length; i++)
        U_bstream_put_u8(bs, value[i]);
}

static void zclServerString(U_BStream *bs, uint16_t attribute, const char *text)
{
    uint8_t value[ZCL_SERVER_NAME_MAX + 1];
    uint32_t length = Dc_strnlen(text, ZCL_SERVER_NAME_MAX);

    value[0] = (uint8_t)length;
    Dc_memcpy(value + 1, text, length);
    zclServerRecord(bs, attribute, ZCL_SERVER_TYPE_STRING, value, length + 1);
}

/* A TRADFRI remote control reads Basic's application version when its middle button is
   pressed (firmware 2.3.014 and later); its left and right buttons send no hold or long
   press unless it is 17, as its older firmware reported. legacy's basic.cpp. */
static uint8_t zclServerApplicationVersion(const ZclServer *server, const ModelDevice *device)
{
    DcStr model = DcAtoms_Text(server->model->atoms, device->model);

    if (DcStr_Equal(model, DC_STR("TRADFRI remote control")))
        return 17;

    return 0;
}

/* The zone's offset at utcS, 0 when it tells none. */
static int32_t zclServerOffset(ZclServerUtcOffset offset, void *context, int64_t utcS)
{
    int32_t out = 0;

    if (!offset || offset(context, utcS, &out) != DC_OK)
        return 0;

    return out;
}

/* The zone's first change of offset after fromS and up to a year on: day by day, then
   halved to the second; 0 for none. */
static int64_t zclServerTransition(ZclServerUtcOffset offset, void *context, int64_t fromS)
{
    int32_t before = zclServerOffset(offset, context, fromS);
    int64_t low = fromS;
    int64_t high = 0;
    int64_t mid;
    int day;

    for (day = 1; day <= 367 && high == 0; day++)
    {
        if (zclServerOffset(offset, context, fromS + (int64_t)day * ZCL_SERVER_DAY) != before)
            high = fromS + (int64_t)day * ZCL_SERVER_DAY;
        else
            low = fromS + (int64_t)day * ZCL_SERVER_DAY;
    }

    if (high == 0)
        return 0;

    /* the offset is low's until high's: the change is the first second of high's */
    while (high - low > 1)
    {
        mid = low + (high - low) / 2;

        if (zclServerOffset(offset, context, mid) == before)
            low = mid;
        else
            high = mid;
    }

    return high;
}

/* The year's start, January 1 00:00 UTC of utcS's year: by the days since 1970, a year
   of 365 days and a leap day every fourth year, which holds from 1901 to 2099. */
static int64_t zclServerYearStart(int64_t utcS)
{
    int64_t days = utcS / ZCL_SERVER_DAY;
    int64_t year = 1970;
    int64_t start = 0;
    int64_t length;

    for (;;)
    {
        length = 365 + ((year % 4) == 0);

        if (start + length > days)
            return start * ZCL_SERVER_DAY;

        start += length;
        year++;
    }
}

void ZclServer_TimeOf(int64_t utcS, ZclServerUtcOffset offset, void *context, ZclServerTime *out)
{
    int64_t yearStart;
    int64_t first;
    int64_t second;
    int64_t start = 0;
    int64_t end = 0;
    int32_t shift = 0;
    int isDst = 0;

    out->time = ZCL_SERVER_TIME_NONE;
    out->status = 0;
    out->timeZone = (int32_t)ZCL_SERVER_TIME_NONE;
    out->dstStart = ZCL_SERVER_TIME_NONE;
    out->dstEnd = ZCL_SERVER_TIME_NONE;
    out->dstShift = (int32_t)ZCL_SERVER_TIME_NONE;
    out->standardTime = ZCL_SERVER_TIME_NONE;
    out->localTime = ZCL_SERVER_TIME_NONE;
    out->validUntil = ZCL_SERVER_TIME_NONE;

    if (utcS < ZCL_SERVER_J2000 || utcS - ZCL_SERVER_J2000 >= ZCL_SERVER_TIME_NONE - ZCL_SERVER_VALID_S)
        return;

    yearStart = zclServerYearStart(utcS);
    out->time = (uint32_t)(utcS - ZCL_SERVER_J2000);
    out->status = 0x0d;
    out->timeZone = zclServerOffset(offset, context, yearStart);
    out->standardTime = out->time + (uint32_t)out->timeZone;
    out->localTime = out->standardTime;
    out->validUntil = out->time + ZCL_SERVER_VALID_S;
    first = zclServerTransition(offset, context, yearStart);
    second = 0;

    if (first != 0)
        second = zclServerTransition(offset, context, first);

    if (first == 0 || second == 0)
        return;

    /* the change that puts the clock forward is DST's start, in either hemisphere; in the
       south the year starts in DST, and its standard offset is the one after the first */
    if (zclServerOffset(offset, context, first) > out->timeZone)
    {
        start = first;
        end = second;
        isDst = utcS >= start && utcS < end;
    }
    else
    {
        start = second;
        end = first;
        isDst = utcS < end || utcS >= start;
        out->timeZone = zclServerOffset(offset, context, first);
    }

    shift = zclServerOffset(offset, context, start) - out->timeZone;
    out->dstStart = (uint32_t)(start - ZCL_SERVER_J2000);
    out->dstEnd = (uint32_t)(end - ZCL_SERVER_J2000);
    out->dstShift = shift;
    out->standardTime = out->time + (uint32_t)out->timeZone;
    out->localTime = out->standardTime;

    if (isDst)
        out->localTime = out->standardTime + (uint32_t)shift;
}

static void zclServerU32(U_BStream *bs, uint16_t attribute, uint8_t type, uint32_t n)
{
    uint8_t value[4];

    value[0] = (uint8_t)n;
    value[1] = (uint8_t)(n >> 8);
    value[2] = (uint8_t)(n >> 16);
    value[3] = (uint8_t)(n >> 24);
    zclServerRecord(bs, attribute, type, value, 4);
}

/* The attributes a Read Attributes asks, each answered by answer into its records; the
   response sent, as Basic's and Time's are: server to client, default response disabled,
   its sequence number and manufacturer code. MALFORMED for a payload of an odd length or
   of more than ZCL_SERVER_ATTRIBUTES_MAX attributes. */
typedef void (*ZclServerAttribute)(ZclServer *server, const ModelDevice *device, const void *data, uint16_t mf,
                                   uint16_t attribute, U_BStream *bs);

static ZclCodecTaken zclServerRead(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                                   const ZclCodecHeader *header, ZclServerAttribute answer, const void *data)
{
    const uint8_t *payload = indication->asdu + header->payloadOffset;
    uint32_t length = indication->asduLength - header->payloadOffset;
    uint8_t frameControl = ZCL_CODEC_FC_SERVER_TO_CLIENT | ZCL_CODEC_FC_NO_DEFAULT_RESPONSE;
    uint16_t mf = 0;
    uint8_t records[NET_ASDU_MAX - 5];      /* room for the header, a manufacturer's code in it */
    NetDataRequest request;
    U_BStream bs;
    uint32_t i;

    if ((header->frameControl & (ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_SERVER_TO_CLIENT)) != 0 ||
        header->command != ZCL_CODEC_READ_ATTRIBUTES)
        return ZCL_CODEC_NOT_TAKEN;

    if (length == 0 || (length % 2) != 0 || length / 2 > ZCL_SERVER_ATTRIBUTES_MAX)
        return ZCL_CODEC_MALFORMED;

    if (header->frameControl & ZCL_CODEC_FC_MANUFACTURER)
    {
        frameControl |= ZCL_CODEC_FC_MANUFACTURER;
        mf = header->manufacturerCode;
    }

    U_bstream_init(&bs, records, sizeof(records));

    for (i = 0; i + 1 < length; i += 2)
        answer(server, device, data, mf, (uint16_t)(payload[i] | (payload[i + 1] << 8)), &bs);

    if (bs.status != U_BSTREAM_OK)
        return ZCL_CODEC_MALFORMED;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(frameControl, mf, header->sequence,
                                                    ZCL_CODEC_READ_ATTRIBUTES_RESPONSE, records,
                                                    (uint32_t)U_bstream_pos(&bs), request.asdu, NET_ASDU_MAX);
    (void)zclServerSend(server, device, &request);
    return ZCL_CODEC_ANSWERED;
}

/* Time's attribute, as legacy's time.cpp gives each; any other UNSUPPORTED_ATTRIBUTE. */
static void zclServerTimeAttribute(ZclServer *server, const ModelDevice *device, const void *data, uint16_t mf,
                                   uint16_t attribute, U_BStream *bs)
{
    const ZclServerTime *time = (const ZclServerTime *)data;

    (void)server;
    (void)device;
    (void)mf;

    if (attribute == 0x0000)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UTC, time->time);
    else if (attribute == 0x0001)
        zclServerRecord(bs, attribute, ZCL_SERVER_TYPE_BITMAP8, &time->status, 1);
    else if (attribute == 0x0002)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_INT32, (uint32_t)time->timeZone);
    else if (attribute == 0x0003)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UINT32, time->dstStart);
    else if (attribute == 0x0004)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UINT32, time->dstEnd);
    else if (attribute == 0x0005)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_INT32, (uint32_t)time->dstShift);
    else if (attribute == 0x0006)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UINT32, time->standardTime);
    else if (attribute == 0x0007)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UINT32, time->localTime);
    else if (attribute == 0x0008)           /* LastSetTime: now, as legacy's */
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UTC, time->time);
    else if (attribute == 0x0009)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UTC, time->validUntil);
    else
        zclServerRecord(bs, attribute, 0, 0, 0);
}

/* A server's attribute it does not give: every one of a server without attributes of its own here. */
static void zclServerNoAttribute(ZclServer *server, const ModelDevice *device, const void *data, uint16_t mf,
                                 uint16_t attribute, U_BStream *bs)
{
    (void)server;
    (void)device;
    (void)data;
    (void)mf;
    zclServerRecord(bs, attribute, 0, 0, 0);
}

/* Basic's attribute, as legacy's basic.cpp gives each; any other UNSUPPORTED_ATTRIBUTE. */
static void zclServerBasicAttribute(ZclServer *server, const ModelDevice *device, const void *data, uint16_t mf,
                                    uint16_t attribute, U_BStream *bs)
{
    uint8_t value[4];

    (void)data;

    if (attribute == 0x0000)                /* ZCL version, legacy's */
    {
        value[0] = 0x02;
        zclServerRecord(bs, attribute, ZCL_SERVER_TYPE_UINT8, value, 1);
    }
    else if (attribute == 0x0001)           /* application version */
    {
        value[0] = zclServerApplicationVersion(server, device);
        zclServerRecord(bs, attribute, ZCL_SERVER_TYPE_UINT8, value, 1);
    }
    else if (attribute == 0x0002 || attribute == 0x0003) /* stack, hardware version */
    {
        value[0] = 0x00;
        zclServerRecord(bs, attribute, ZCL_SERVER_TYPE_UINT8, value, 1);
    }
    else if (attribute == 0x0004)
        zclServerString(bs, attribute, "dresden elektronik");
    else if (attribute == 0x0005)
        zclServerString(bs, attribute, server->modelId);
    else if (attribute == 0x0007)           /* power source: DC */
    {
        value[0] = 0x04;
        zclServerRecord(bs, attribute, ZCL_SERVER_TYPE_ENUM8, value, 1);
    }
    else if (attribute == 0x4000)
        zclServerString(bs, attribute, server->swBuild);
    else if (attribute == 0xf000 && mf == ZCL_SERVER_VENDOR_LEGRAND)
        zclServerU32(bs, attribute, ZCL_SERVER_TYPE_UINT32, 0x000000d5);
    else
        zclServerRecord(bs, attribute, 0, 0, 0);
}

/* Time's attributes now: the zone's transitions searched once a UTC day, as they are the
   year's; within the day only the time moves, and whether DST holds. */
static ZclCodecTaken zclServerTime(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                                   const ZclCodecHeader *header)
{
    const ZclServerTime *zone = &server->timeZone;
    ZclServerTime time;
    uint64_t wallMs = 0;
    int64_t utcS;
    int64_t t;
    int isDst;

    if (server->sink.wallMs)
        wallMs = server->sink.wallMs(server->sink.context);

    utcS = (int64_t)(wallMs / 1000);

    if (server->timeDay == 0 || utcS / ZCL_SERVER_DAY != server->timeDay)
    {
        ZclServer_TimeOf(utcS, server->sink.utcOffset, server->sink.context, &time);
        server->timeDay = 0;

        if (time.status != 0)
        {
            server->timeDay = utcS / ZCL_SERVER_DAY;
            server->timeZone = time;
        }

        return zclServerRead(server, device, indication, header, zclServerTimeAttribute, &time);
    }

    time = *zone;
    t = utcS - ZCL_SERVER_J2000;
    time.time = (uint32_t)t;
    time.standardTime = time.time + (uint32_t)time.timeZone;
    time.localTime = time.standardTime;
    time.validUntil = time.time + ZCL_SERVER_VALID_S;
    isDst = 0;

    /* DST from its start to its end in the north; in the south it spans the year's end */
    if (zone->dstStart != ZCL_SERVER_TIME_NONE && zone->dstStart < zone->dstEnd)
        isDst = t >= zone->dstStart && t < zone->dstEnd;
    else if (zone->dstStart != ZCL_SERVER_TIME_NONE)
        isDst = t < zone->dstEnd || t >= zone->dstStart;

    if (isDst)
        time.localTime = time.standardTime + (uint32_t)time.dstShift;

    return zclServerRead(server, device, indication, header, zclServerTimeAttribute, &time);
}

/* A keypad: the device's sub-device of the endpoint the frame came from is legacy's
   ZHAAncillaryControl, whose frames alone legacy's ias_ace.cpp answers. */
static int zclServerIsKeypad(const ZclServer *server, const ModelDevice *device, uint8_t endpoint)
{
    const Model *model = server->model;
    const ModelResource *resource;
    uint32_t i;

    for (i = 0; i < device->resourceCount && device->firstResource + i < MODEL_RESOURCE_MAX; i++)
    {
        resource = &model->resources[device->firstResource + i];

        if (resource->endpoint == endpoint &&
            DcStr_Equal(DcAtoms_Text(model->atoms, resource->type), DC_STR("ZHAAncillaryControl")))
            return 1;
    }

    return 0;
}

/* IAS ACE, client to server, as legacy's ias_ace.cpp answers a keypad without an alarm
   system, as p4 has none yet (zcl-server-plan.md §4): an Arm "not ready", or "invalid
   code" for a code longer than the frame; Get Panel Status "not ready", no seconds left,
   the default sound, no alarm. Each response server to client, default response disabled,
   with the request's sequence number. Emergency, Fire and Panic are taken, as legacy takes
   them unanswered; the rest are not supported. */
static ZclCodecTaken zclServerAce(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                                  const ZclCodecHeader *header)
{
    const uint8_t *payload = indication->asdu + header->payloadOffset;
    uint32_t length = indication->asduLength - header->payloadOffset;
    uint8_t answer[4];
    uint32_t answerLength = 0;
    uint8_t command = 0;
    NetDataRequest request;

    if ((header->frameControl & (ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_SERVER_TO_CLIENT)) != ZCL_CODEC_FC_CLUSTER ||
        !zclServerIsKeypad(server, device, indication->srcEndpoint))
        return ZCL_CODEC_NOT_TAKEN;

    if (header->command >= ZCL_SERVER_ACE_EMERGENCY && header->command <= ZCL_SERVER_ACE_PANIC)
        return ZCL_CODEC_TAKEN;

    if (header->command == ZCL_SERVER_ACE_ARM)
    {
        /* its arm mode, the code's length, the code, the zone's id */
        if (length < 2 || payload[0] > 3)
            return ZCL_CODEC_MALFORMED;

        command = ZCL_SERVER_ACE_ARM_RESPONSE;
        answer[0] = ZCL_SERVER_ACE_NOT_READY;

        if (payload[1] > length - 2)
            answer[0] = ZCL_SERVER_ACE_INVALID_CODE;

        answerLength = 1;
    }
    else if (header->command == ZCL_SERVER_ACE_GET_PANEL_STATUS)
    {
        command = ZCL_SERVER_ACE_PANEL_STATUS_RESPONSE;
        answer[0] = ZCL_SERVER_ACE_PANEL_NOT_READY;
        answer[1] = 0;                      /* seconds left */
        answer[2] = ZCL_SERVER_ACE_AUDIBLE_DEFAULT;
        answer[3] = 0;                      /* no alarm */
        answerLength = 4;
    }
    else
    {
        return ZCL_CODEC_NOT_TAKEN;
    }

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_SERVER_TO_CLIENT |
                                                        ZCL_CODEC_FC_NO_DEFAULT_RESPONSE,
                                                    0, header->sequence, command, answer, answerLength, request.asdu,
                                                    NET_ASDU_MAX);
    (void)zclServerSend(server, device, &request);
    return ZCL_CODEC_ANSWERED;
}

/* The endpoint of the device's that serves IAS Zone; 0 for none. */
static uint8_t zclServerZoneEndpoint(const ModelDevice *device)
{
    uint32_t i;
    uint32_t c;

    for (i = 0; i < device->simpleCount; i++)
    {
        for (c = 0; c < device->simple[i].inputCount; c++)
        {
            if (device->simple[i].inputClusters[c] == ZCL_SERVER_CLUSTER_IAS_ZONE)
                return device->simple[i].endpoint;
        }
    }

    return 0;
}

/* A frame of zcl_server's own to the zone: IAS Zone, from the coordinator's endpoint to
   the zone's, its own sequence number; 1 when the network took it. */
static int zclServerZoneSend(ZclServer *server, const ModelDevice *device, uint8_t frameControl, uint8_t command,
                             const uint8_t *payload, uint32_t length)
{
    NetDataRequest request;
    uint8_t sequence = 0;

    if (server->sink.nextSequence)
        sequence = server->sink.nextSequence(server->sink.context);

    Dc_memset(&request, 0, sizeof(request));
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.dstEndpoint = zclServerZoneEndpoint(device);
    request.srcEndpoint = ZCL_SERVER_ENDPOINT;
    request.profileId = ZCL_SERVER_PROFILE_HA;
    request.clusterId = ZCL_SERVER_CLUSTER_IAS_ZONE;
    request.txOptions = ZCL_SERVER_TX_ACK;
    request.asduLength = (uint16_t)ZclCodec_Command(frameControl, 0, sequence, command, payload, length, request.asdu,
                                                    NET_ASDU_MAX);
    return zclServerSend(server, device, &request);
}

static void zclServerZoneEnter(ZclServerZone *zone, ZclServerZoneState state, uint32_t nowMs)
{
    zone->state = (uint8_t)state;
    zone->sinceMs = nowMs;
}

static int zclServerZoneWaited(const ZclServerZone *zone, uint32_t nowMs, uint32_t ms)
{
    return nowMs - zone->sinceMs > ms;
}

void ZclServer_Enrol(ZclServer *server, const ModelDevice *device, uint32_t nowMs)
{
    static const uint8_t read[] = { 0x00, 0x00, 0x01, 0x00, 0x10, 0x00 };
    static const uint8_t enroll[] = { 0x00, ZCL_SERVER_ZONE_ID };
    uint64_t coordinator = server->model->coordinator;
    uint32_t index = MODEL_DEVICE_MAX;
    ZclServerZone *zone;
    uint8_t write[11];
    uint32_t i;

    if (device)
        index = Model_IndexOf(server->model, device);

    if (!device || index >= MODEL_DEVICE_MAX || zclServerZoneEndpoint(device) == 0)
        return;

    zone = &server->zones[index];

    if (zone->state == ZCL_SERVER_ZONE_INIT)
    {
        zone->pending = ZCL_SERVER_ZONE_PENDING_CIE | ZCL_SERVER_ZONE_PENDING_ENROLL;
        zclServerZoneEnter(zone, ZCL_SERVER_ZONE_READ, nowMs);
    }

    if (zone->state != ZCL_SERVER_ZONE_ENROLLED && zone->pending == 0)
        zclServerZoneEnter(zone, ZCL_SERVER_ZONE_ENROLLED, nowMs);

    switch (zone->state)
    {
    case ZCL_SERVER_ZONE_READ:
        if (zclServerZoneSend(server, device, ZCL_CODEC_FC_NO_DEFAULT_RESPONSE, ZCL_CODEC_READ_ATTRIBUTES, read,
                              sizeof(read)))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_WAIT_READ, nowMs);
        break;

    case ZCL_SERVER_ZONE_WAIT_READ:
    case ZCL_SERVER_ZONE_WAIT_WRITE:
        if (zclServerZoneWaited(zone, nowMs, ZCL_SERVER_ZONE_WAIT_MS))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_INIT, nowMs);
        break;

    case ZCL_SERVER_ZONE_WRITE_CIE:
        /* the CIE address: the coordinator's IEEE address, little-endian */
        if (coordinator == 0)
            break;

        write[0] = (uint8_t)ZCL_SERVER_ATTR_CIE_ADDRESS;
        write[1] = (uint8_t)(ZCL_SERVER_ATTR_CIE_ADDRESS >> 8);
        write[2] = ZCL_SERVER_TYPE_IEEE;

        for (i = 0; i < 8; i++)
            write[3 + i] = (uint8_t)(coordinator >> (8 * i));

        if (zclServerZoneSend(server, device, ZCL_CODEC_FC_NO_DEFAULT_RESPONSE, ZCL_CODEC_WRITE_ATTRIBUTES, write,
                              sizeof(write)))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_WAIT_WRITE, nowMs);
        break;

    case ZCL_SERVER_ZONE_DELAY_ENROLL:
        if (zclServerZoneWaited(zone, nowMs, ZCL_SERVER_ZONE_DELAY_MS))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_ENROLL, nowMs);

        if (zone->state != ZCL_SERVER_ZONE_ENROLL)
            break;

        /* fall through: the Enroll Response is due now */
    case ZCL_SERVER_ZONE_ENROLL:
        if (zclServerZoneSend(server, device, ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_NO_DEFAULT_RESPONSE,
                              ZCL_SERVER_ZONE_ENROLL_RESPONSE, enroll, sizeof(enroll)))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_WAIT_ENROLL, nowMs);
        break;

    case ZCL_SERVER_ZONE_WAIT_ENROLL:
        if (zclServerZoneWaited(zone, nowMs, ZCL_SERVER_ZONE_AGAIN_MS))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_READ, nowMs);
        break;

    default:
        break;
    }
}

/* What a zone's read or report tells its enrolment, as legacy's handleIasZoneClusterIndication
   takes it: ZoneState 1 enrolled, else an Enroll Response due; a CIE address of neither 0
   nor all FF set, another coordinator's left as it is. Then, waiting for the read, the
   next step: the address to be written, the Enroll Response, or enrolled. */
static void zclServerZoneRead(ZclServer *server, ZclServerZone *zone, const NetDataIndication *indication,
                              const ZclCodecHeader *header, uint32_t nowMs)
{
    const uint8_t *payload = indication->asdu + header->payloadOffset;
    uint32_t length = indication->asduLength - header->payloadOffset;
    int isRead = header->command == ZCL_CODEC_READ_ATTRIBUTES_RESPONSE;
    ZclCodecAttribute attribute;
    uint32_t offset = 0;
    int isAllOnes;
    int isZero;
    uint32_t i;

    (void)server;

    while (ZclCodec_NextAttribute(payload, length, isRead, &offset, &attribute) == DC_OK)
    {
        if (attribute.status != ZCL_CODEC_SUCCESS)
            continue;

        if (attribute.attributeId == ZCL_SERVER_ATTR_ZONE_STATE && attribute.length == 1)
        {
            if (attribute.value[0] == 1)
                zone->pending &= (uint8_t)~ZCL_SERVER_ZONE_PENDING_ENROLL;
            else
                zone->pending |= ZCL_SERVER_ZONE_PENDING_ENROLL;
        }
        else if (attribute.attributeId == ZCL_SERVER_ATTR_CIE_ADDRESS && attribute.length == 8)
        {
            isZero = 1;
            isAllOnes = 1;

            for (i = 0; i < 8; i++)
            {
                isZero = isZero && attribute.value[i] == 0x00;
                isAllOnes = isAllOnes && attribute.value[i] == 0xff;
            }

            if (!isZero && !isAllOnes)
                zone->pending &= (uint8_t)~ZCL_SERVER_ZONE_PENDING_CIE;
        }
    }

    if (zone->state != ZCL_SERVER_ZONE_WAIT_READ)
        return;

    if (zone->pending & ZCL_SERVER_ZONE_PENDING_CIE)
        zclServerZoneEnter(zone, ZCL_SERVER_ZONE_WRITE_CIE, nowMs);
    else if (zone->pending & ZCL_SERVER_ZONE_PENDING_ENROLL)
        zclServerZoneEnter(zone, ZCL_SERVER_ZONE_DELAY_ENROLL, nowMs);
    else
        zclServerZoneEnter(zone, ZCL_SERVER_ZONE_ENROLLED, nowMs);
}

/* IAS Zone, the coordinator its CIE, the client (legacy's ias_zone.cpp): frames server to
   client alone. An Enroll Request answered at once with an Enroll Response, its sequence
   number, success and zone id 100; a Status Change Notification taken, its items the
   device layer's (ias:zonestatus); a read or report of the zone's attributes and a Write
   Attributes Response tell the enrolment; then the enrolment moved on. */
static ZclCodecTaken zclServerZone(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                                   const ZclCodecHeader *header, ZclCodecTaken taken, uint32_t nowMs)
{
    static const uint8_t enroll[] = { 0x00, ZCL_SERVER_ZONE_ID };
    uint32_t index = Model_IndexOf(server->model, device);
    int isCluster = (header->frameControl & ZCL_CODEC_FC_CLUSTER) != 0;
    ZclServerZone *zone = 0;
    NetDataRequest request;

    if ((header->frameControl & ZCL_CODEC_FC_SERVER_TO_CLIENT) == 0)
        return taken;

    if (index < MODEL_DEVICE_MAX && zclServerZoneEndpoint(device) != 0)
        zone = &server->zones[index];

    if (isCluster && header->command == ZCL_SERVER_ZONE_ENROLL_REQUEST)
    {
        zclServerAnswerTo(device, indication, &request);
        request.asduLength = (uint16_t)ZclCodec_Command(ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_NO_DEFAULT_RESPONSE, 0,
                                                        header->sequence, ZCL_SERVER_ZONE_ENROLL_RESPONSE, enroll,
                                                        sizeof(enroll), request.asdu, NET_ASDU_MAX);

        /* answered, the enrolment's own Enroll Response is no longer due */
        if (zclServerSend(server, device, &request) && zone &&
            (zone->state == ZCL_SERVER_ZONE_DELAY_ENROLL || zone->state == ZCL_SERVER_ZONE_ENROLL))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_WAIT_ENROLL, nowMs);

        taken = ZCL_CODEC_ANSWERED;
    }
    else if (isCluster && header->command == ZCL_SERVER_ZONE_STATUS_CHANGE && taken == ZCL_CODEC_NOT_TAKEN)
    {
        taken = ZCL_CODEC_TAKEN;
    }
    else if (!isCluster && zone &&
             (header->command == ZCL_CODEC_READ_ATTRIBUTES_RESPONSE || header->command == ZCL_CODEC_REPORT_ATTRIBUTES))
    {
        zclServerZoneRead(server, zone, indication, header, nowMs);
    }
    else if (!isCluster && zone && header->command == ZCL_CODEC_WRITE_ATTRIBUTES_RESPONSE &&
             zone->state == ZCL_SERVER_ZONE_WAIT_WRITE)
    {
        zclServerZoneEnter(zone, ZCL_SERVER_ZONE_READ, nowMs);
    }

    ZclServer_Enrol(server, device, nowMs);
    return taken;
}

/* Poll Control, the coordinator its client: a Check-in answered with a Check-in Response
   that starts no fast poll, as legacy asks for none; legacy sends no response and the
   Default Response stands for it. */
static ZclCodecTaken zclServerPollControl(ZclServer *server, const ModelDevice *device,
                                          const NetDataIndication *indication, const ZclCodecHeader *header)
{
    static const uint8_t noFastPoll[] = { 0x00, 0x00, 0x00 }; /* start fast polling: no; its timeout */
    NetDataRequest request;

    if ((header->frameControl & (ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_SERVER_TO_CLIENT)) !=
            (ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_SERVER_TO_CLIENT) ||
        header->command != ZCL_SERVER_POLL_CHECK_IN)
        return ZCL_CODEC_NOT_TAKEN;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_NO_DEFAULT_RESPONSE, 0,
                                                    header->sequence, ZCL_SERVER_POLL_CHECK_IN_RESPONSE, noFastPoll,
                                                    sizeof(noFastPoll), request.asdu, NET_ASDU_MAX);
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

    if (!isUnicast || indication->profileId == ZCL_SERVER_PROFILE_ZDP || indication->profileId == ZCL_SERVER_PROFILE_GP ||
        (indication->dstEndpoint != ZCL_SERVER_ENDPOINT && indication->dstEndpoint != ZCL_SERVER_ENDPOINT_BROADCAST) ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK)
        return;

    if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_SERVER_CLUSTER_OTA)
        taken = zclServerOta(server, device, indication, &header);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_SERVER_CLUSTER_BASIC)
        taken = zclServerRead(server, device, indication, &header, zclServerBasicAttribute, 0);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_SERVER_CLUSTER_TIME)
        taken = zclServerTime(server, device, indication, &header);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_SERVER_CLUSTER_IAS_ACE)
        taken = zclServerAce(server, device, indication, &header);
    else if (device && indication->clusterId == ZCL_SERVER_CLUSTER_IAS_ZONE)
        taken = zclServerZone(server, device, indication, &header, taken, nowMs);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_SERVER_CLUSTER_POLL_CONTROL)
        taken = zclServerPollControl(server, device, indication, &header);

    /* every cluster has Read Attributes: one of a server the coordinator declares, On/Off's,
       OTA's or IAS ACE's, answered though it gives none of them */
    if (device && taken == ZCL_CODEC_NOT_TAKEN && ZclServer_IsServer(indication->clusterId))
        taken = zclServerRead(server, device, indication, &header, zclServerNoAttribute, 0);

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
