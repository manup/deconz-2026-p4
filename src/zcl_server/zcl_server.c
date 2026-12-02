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
#include "dc_str.h"
#include "dc_time.h"
#include "js_run.h"
#include "u_bstream.h"
#include "zcl_server.h"

#define ZCL_SERVER_PROFILE_GP 0xa1e0        /* Green Power's, whose frames get no Default Response here */
#define ZCL_SERVER_ENDPOINT_BROADCAST 0xff
#define ZCL_SERVER_BROADCAST_MIN 0xfff8     /* network addresses from here on are reserved or broadcasts */

#define ZCL_SERVER_ZCL_VERSION 0x02         /* legacy's, though p4 follows R8 */
#define ZCL_SERVER_DEVICE_CONFIGURATION_TOOL 0x0005 /* the endpoint's device id (HA) */
#define ZCL_SERVER_ATTRIBUTES_MAX 16        /* a Read Attributes answered, at most; more are not asked in one frame */

#define ZCL_SERVER_J2000 946684800          /* 2000-01-01T00:00:00Z in seconds since 1970 */
#define ZCL_SERVER_TIME_NONE 0xffffffffu
#define ZCL_SERVER_DAY 86400
#define ZCL_SERVER_VALID_S (3600u * 24u * 30u * 12u) /* legacy's ValidUntilTime */

#define ZCL_SERVER_TOLD_SUCCESS 0x01       /* defaultsTold's bits, a status each */
#define ZCL_SERVER_TOLD_UNSUP_COMMAND 0x02
#define ZCL_SERVER_TOLD_UNSUPPORTED_CLUSTER 0x04
#define ZCL_SERVER_TOLD_MALFORMED_COMMAND 0x08

#define ZCL_SERVER_ZONE_ID 100              /* legacy's IAS_DEFAULT_ZONE, the same for every zone */
#define ZCL_SERVER_ZONE_WAIT_MS 10000       /* a read or write unanswered: start again */
#define ZCL_SERVER_ZONE_DELAY_MS 5000       /* before the Enroll Response unasked */
#define ZCL_SERVER_ZONE_AGAIN_MS 2000       /* after it, before reading again */

/* a zone's read or write held for a save leaves the network before the zone sends it again */
DC_STATIC_ASSERT(zcl_server_zone_outwaits_held, NET_HELD_TIMEOUT_MS + NET_HELD_MARGIN_MS <= ZCL_SERVER_ZONE_WAIT_MS);

/* legacy's endpoint, as its firmware had it (p3's aps_adapter.cpp, defaultEndpoints) */
static const uint16_t s_servers[] = { ZCL_CLUSTER_BASIC, ZCL_CLUSTER_ON_OFF, ZCL_CLUSTER_TIME, ZCL_CLUSTER_OTA_UPGRADE,
                                      ZCL_CLUSTER_IAS_ACE };
static const uint16_t s_clients[] = { ZCL_CLUSTER_POWER_CONFIGURATION, ZCL_CLUSTER_POLL_CONTROL, ZCL_CLUSTER_IAS_ZONE,
                                      ZCL_CLUSTER_IAS_WD };

void ZclServer_Init(ZclServer *server, Model *model, const ZclServerSink *sink)
{
    Dc_memset(server, 0, sizeof(*server));
    server->model = model;
    server->sink = *sink;
    Arena_Init(&server->scratch, server->scratchStorage, sizeof(server->scratchStorage));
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

void ZclServer_SetQuirks(ZclServer *server, const DdfQuirks *quirks)
{
    server->quirks = quirks;
}

/* The device's quirk, as this tree's files give it; 0 for none. */
static const DdfQuirk *zclServerQuirk(const ZclServer *server, const ModelDevice *device)
{
    if (!server->quirks || !device)
        return 0;

    return DdfQuirks_Find(server->quirks, server->model->atoms, device->manufacturer, device->model,
                          device->hasNodeDesc, ZdpCodec_ManufacturerCode(device->nodeDesc));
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
    out->profileId = ZCL_PROFILE_HA;
    out->deviceId = ZCL_SERVER_DEVICE_CONFIGURATION_TOOL;
    out->deviceVersion = 1;

    for (i = 0; i < sizeof(s_servers) / sizeof(s_servers[0]); i++)
    {
        out->inputClusters[out->inputClusterCount] = s_servers[i];
        out->inputClusterCount++;
    }

    for (i = 0; i < sizeof(s_clients) / sizeof(s_clients[0]); i++)
    {
        out->outputClusters[out->outputClusterCount] = s_clients[i];
        out->outputClusterCount++;
    }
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
    out->txOptions = NET_TX_OPTION_ACK;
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
   image, as p4 never has: no image, or the status the device's quirk names; with its
   sequence number.
   The request's field control, manufacturer, image type and file version, and a hardware
   version when the field says so: 9 or 11 octets, else it is malformed. */
static ZclCodecTaken zclServerOta(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                                  const ZclCodecHeader *header)
{
    uint32_t length = indication->asduLength - header->payloadOffset;
    const DdfQuirk *quirk = zclServerQuirk(server, device);
    uint8_t status = ZCL_STATUS_NO_IMAGE_AVAILABLE;
    NetDataRequest request;

    if ((header->frameControl & (ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT)) != ZCL_FC_CLUSTER_SPECIFIC ||
        header->command != ZCL_CMD_OTA_QUERY_NEXT_IMAGE_REQUEST)
        return ZCL_CODEC_NOT_TAKEN;

    if (length != 9 && length != 11)
        return ZCL_CODEC_MALFORMED;

    if (quirk && quirk->hasOtaStatus)
        status = quirk->otaStatus;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT |
                                                        ZCL_FC_DISABLE_DEFAULT_RESPONSE,
                                                    0, header->sequence, ZCL_CMD_OTA_QUERY_NEXT_IMAGE_RESPONSE,
                                                    &status, 1, request.asdu, NET_ASDU_MAX);
    server->model->stats.otaQueries++;
    (void)zclServerSend(server, device, &request);
    return ZCL_CODEC_ANSWERED;
}

static void zclServerString(U_BStream *bs, uint16_t attribute, const char *text)
{
    uint8_t value[ZCL_SERVER_NAME_MAX + 1];
    uint32_t length = Dc_strnlen(text, ZCL_SERVER_NAME_MAX);

    value[0] = (uint8_t)length;
    Dc_memcpy(value + 1, text, length);
    ZclCodec_ReadStatusRecord(bs, attribute, ZCL_TYPE_CHARACTER_STRING, value, length + 1);
}

void ZclServer_TimeOf(int64_t utcS, DcTimeUtcOffset offset, void *context, ZclServerTime *out)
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

    yearStart = (int64_t)(DcTime_YearStartMs((uint64_t)utcS * 1000u) / 1000u);
    out->time = (uint32_t)(utcS - ZCL_SERVER_J2000);
    out->status = ZCL_TIME_STATUS_MASTER | ZCL_TIME_STATUS_MASTER_ZONE_DST | ZCL_TIME_STATUS_SUPERSEDING;
    out->timeZone = DcTime_OffsetAt(offset, context, yearStart);
    out->standardTime = out->time + (uint32_t)out->timeZone;
    out->localTime = out->standardTime;
    out->validUntil = out->time + ZCL_SERVER_VALID_S;
    first = DcTime_NextOffsetChange(offset, context, yearStart);
    second = 0;

    if (first != 0)
        second = DcTime_NextOffsetChange(offset, context, first);

    if (first == 0 || second == 0)
        return;

    /* the change that puts the clock forward is DST's start, in either hemisphere; in the
       south the year starts in DST, and its standard offset is the one after the first */
    if (DcTime_OffsetAt(offset, context, first) > out->timeZone)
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
        out->timeZone = DcTime_OffsetAt(offset, context, first);
    }

    shift = DcTime_OffsetAt(offset, context, start) - out->timeZone;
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
    ZclCodec_ReadStatusRecord(bs, attribute, type, value, 4);
}

/* The attributes a Read Attributes asks, each answered by answer into its records; the
   response sent, as Basic's and Time's are: server to client, default response disabled,
   its sequence number and manufacturer code. MALFORMED for a payload of an odd length or
   of more than ZCL_SERVER_ATTRIBUTES_MAX attributes. */
typedef void (*ZclServerAttribute)(ZclServer *server, const ModelDevice *device, const void *data, uint16_t mf,
                                   uint16_t attribute, U_BStream *bs);

/* The quirk's answer to a read of the cluster's attribute, of mf's code or of none; 0 for none. */
static const DdfQuirkAnswer *zclServerQuirkAnswer(const DdfQuirk *quirk, uint16_t cluster, uint16_t attribute,
                                                  uint16_t mf)
{
    uint32_t i;

    for (i = 0; quirk && i < quirk->answerCount; i++)
    {
        if (quirk->answers[i].cluster == cluster && quirk->answers[i].attribute == attribute &&
            quirk->answers[i].manufacturerCode == mf)
            return &quirk->answers[i];
    }

    return 0;
}

static ZclCodecTaken zclServerAnswerRead(ZclServer *server, const ModelDevice *device,
                                         const NetDataIndication *indication, const ZclCodecHeader *header,
                                         ZclServerAttribute answer, const void *data)
{
    const uint8_t *payload = indication->asdu + header->payloadOffset;
    uint32_t length = indication->asduLength - header->payloadOffset;
    uint8_t frameControl = ZCL_FC_SERVER_TO_CLIENT | ZCL_FC_DISABLE_DEFAULT_RESPONSE;
    uint16_t mf = 0;
    uint8_t records[NET_ASDU_MAX - 5];      /* room for the header, a manufacturer's code in it */
    const DdfQuirk *quirk = zclServerQuirk(server, device);
    const DdfQuirkAnswer *quirked;
    NetDataRequest request;
    uint16_t attribute;
    U_BStream bs;
    uint32_t i;

    if ((header->frameControl & (ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT)) != 0 ||
        header->command != ZCL_CMD_READ_ATTRIBUTES)
        return ZCL_CODEC_NOT_TAKEN;

    if (length == 0 || (length % 2) != 0 || length / 2 > ZCL_SERVER_ATTRIBUTES_MAX)
        return ZCL_CODEC_MALFORMED;

    if (header->frameControl & ZCL_FC_MANUFACTURER_SPECIFIC)
    {
        frameControl |= ZCL_FC_MANUFACTURER_SPECIFIC;
        mf = header->manufacturerCode;
    }

    U_bstream_init(&bs, records, sizeof(records));

    for (i = 0; i + 1 < length; i += 2)
    {
        attribute = (uint16_t)ZclCodec_Unsigned(payload + i, 2);
        quirked = zclServerQuirkAnswer(quirk, indication->clusterId, attribute, mf);

        if (quirked)
            ZclCodec_ReadStatusRecord(&bs, attribute, quirked->type, quirked->value, quirked->length);
        else
            answer(server, device, data, mf, attribute, &bs);
    }

    if (bs.status != U_BSTREAM_OK)
        return ZCL_CODEC_MALFORMED;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(frameControl, mf, header->sequence,
                                                    ZCL_CMD_READ_ATTRIBUTES_RESPONSE, records,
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

    if (attribute == ZCL_ATTR_TIME_TIME)
        zclServerU32(bs, attribute, ZCL_TYPE_UTC_TIME, time->time);
    else if (attribute == ZCL_ATTR_TIME_TIME_STATUS)
        ZclCodec_ReadStatusRecord(bs, attribute, ZCL_TYPE_BITMAP8, &time->status, 1);
    else if (attribute == ZCL_ATTR_TIME_TIME_ZONE)
        zclServerU32(bs, attribute, ZCL_TYPE_INT32, (uint32_t)time->timeZone);
    else if (attribute == ZCL_ATTR_TIME_DST_START)
        zclServerU32(bs, attribute, ZCL_TYPE_UINT32, time->dstStart);
    else if (attribute == ZCL_ATTR_TIME_DST_END)
        zclServerU32(bs, attribute, ZCL_TYPE_UINT32, time->dstEnd);
    else if (attribute == ZCL_ATTR_TIME_DST_SHIFT)
        zclServerU32(bs, attribute, ZCL_TYPE_INT32, (uint32_t)time->dstShift);
    else if (attribute == ZCL_ATTR_TIME_STANDARD_TIME)
        zclServerU32(bs, attribute, ZCL_TYPE_UINT32, time->standardTime);
    else if (attribute == ZCL_ATTR_TIME_LOCAL_TIME)
        zclServerU32(bs, attribute, ZCL_TYPE_UINT32, time->localTime);
    else if (attribute == ZCL_ATTR_TIME_LAST_SET_TIME)    /* now, as legacy's */
        zclServerU32(bs, attribute, ZCL_TYPE_UTC_TIME, time->time);
    else if (attribute == ZCL_ATTR_TIME_VALID_UNTIL_TIME)
        zclServerU32(bs, attribute, ZCL_TYPE_UTC_TIME, time->validUntil);
    else
        ZclCodec_ReadStatusRecord(bs, attribute, 0, 0, 0);
}

/* A server's attribute it does not give: every one of a server without attributes of its own here. */
static void zclServerNoAttribute(ZclServer *server, const ModelDevice *device, const void *data, uint16_t mf,
                                 uint16_t attribute, U_BStream *bs)
{
    (void)server;
    (void)device;
    (void)data;
    (void)mf;
    ZclCodec_ReadStatusRecord(bs, attribute, 0, 0, 0);
}

/* Basic's attribute, as legacy's basic.cpp gives each; any other UNSUPPORTED_ATTRIBUTE. */
static void zclServerBasicAttribute(ZclServer *server, const ModelDevice *device, const void *data, uint16_t mf,
                                    uint16_t attribute, U_BStream *bs)
{
    uint8_t value[4];

    (void)device;
    (void)data;
    (void)mf;

    if (attribute == ZCL_ATTR_BASIC_ZCL_VERSION)
    {
        value[0] = ZCL_SERVER_ZCL_VERSION;
        ZclCodec_ReadStatusRecord(bs, attribute, ZCL_TYPE_UINT8, value, 1);
    }
    else if (attribute == ZCL_ATTR_BASIC_APPLICATION_VERSION)
    {
        value[0] = 0;
        ZclCodec_ReadStatusRecord(bs, attribute, ZCL_TYPE_UINT8, value, 1);
    }
    else if (attribute == ZCL_ATTR_BASIC_STACK_VERSION || attribute == ZCL_ATTR_BASIC_HW_VERSION)
    {
        value[0] = 0;
        ZclCodec_ReadStatusRecord(bs, attribute, ZCL_TYPE_UINT8, value, 1);
    }
    else if (attribute == ZCL_ATTR_BASIC_MANUFACTURER_NAME)
        zclServerString(bs, attribute, "dresden elektronik");
    else if (attribute == ZCL_ATTR_BASIC_MODEL_IDENTIFIER)
        zclServerString(bs, attribute, server->modelId);
    else if (attribute == ZCL_ATTR_BASIC_POWER_SOURCE)
    {
        value[0] = ZCL_BASIC_POWER_SOURCE_DC;
        ZclCodec_ReadStatusRecord(bs, attribute, ZCL_TYPE_ENUM8, value, 1);
    }
    else if (attribute == ZCL_ATTR_BASIC_SW_BUILD_ID)
        zclServerString(bs, attribute, server->swBuild);
    else
        ZclCodec_ReadStatusRecord(bs, attribute, 0, 0, 0);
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

        return zclServerAnswerRead(server, device, indication, header, zclServerTimeAttribute, &time);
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

    return zclServerAnswerRead(server, device, indication, header, zclServerTimeAttribute, &time);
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

/* IAS ACE, client to server, as deCONZ v2's ias_ace.cpp answers a keypad: an Arm by the alarm
   system the sink holds, "not ready" from a keypad in none, "invalid code" for a code longer than
   the frame; Get Panel Status the system's status and, in a delay, its seconds left, the default
   sound, an emergency in alarm, or "not ready" from a keypad in none. Each response server to
   client, default response disabled, with the request's sequence number. Emergency, Fire and
   Panic are told the sink and taken, as deCONZ v2 takes them unanswered; the rest are not
   supported. */
static ZclCodecTaken zclServerAce(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                                  const ZclCodecHeader *header)
{
    const ZclServerSink *sink = &server->sink;
    const uint8_t *payload = indication->asdu + header->payloadOffset;
    uint32_t length = indication->asduLength - header->payloadOffset;
    uint8_t answer[4];
    uint32_t answerLength = 0;
    uint8_t command = 0;
    int isWhole;
    NetDataRequest request;

    if ((header->frameControl & (ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT)) != ZCL_FC_CLUSTER_SPECIFIC ||
        !zclServerIsKeypad(server, device, indication->srcEndpoint))
        return ZCL_CODEC_NOT_TAKEN;

    if (header->command >= ZCL_CMD_IAS_ACE_EMERGENCY && header->command <= ZCL_CMD_IAS_ACE_PANIC)
    {
        if (sink->aceAlarm)
            sink->aceAlarm(sink->context, device, indication->srcEndpoint, header->command);

        return ZCL_CODEC_TAKEN;
    }

    if (header->command == ZCL_CMD_IAS_ACE_ARM)
    {
        /* its arm mode, the code's length, the code, the zone's id */
        if (length < 2 || payload[0] > ZCL_IAS_ACE_ARM_MODE_MAX)
            return ZCL_CODEC_MALFORMED;

        command = ZCL_CMD_IAS_ACE_ARM_RESPONSE;
        isWhole = payload[1] <= length - 2;
        answer[0] = ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM;

        if (!isWhole)
            answer[0] = ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE;

        if (sink->aceArm && isWhole)
            answer[0] = sink->aceArm(sink->context, device, indication->srcEndpoint, payload[0],
                                     DcStr_Make((const char *)payload + 2, payload[1]), 1);
        else if (sink->aceArm)
            answer[0] = sink->aceArm(sink->context, device, indication->srcEndpoint, payload[0], DC_STR(""), 0);

        answerLength = 1;
    }
    else if (header->command == ZCL_CMD_IAS_ACE_GET_PANEL_STATUS)
    {
        command = ZCL_CMD_IAS_ACE_GET_PANEL_STATUS_RESPONSE;
        answer[0] = ZCL_IAS_ACE_PANEL_STATUS_NOT_READY_TO_ARM;
        answer[1] = 0;                      /* seconds left */
        answer[2] = ZCL_IAS_ACE_AUDIBLE_NOTIFICATION_DEFAULT_SOUND;
        answer[3] = ZCL_IAS_ACE_ALARM_STATUS_NO_ALARM;

        if (sink->acePanel && !sink->acePanel(sink->context, device, &answer[0], &answer[1]))
        {
            answer[0] = ZCL_IAS_ACE_PANEL_STATUS_NOT_READY_TO_ARM;
            answer[1] = 0;
        }

        if (answer[0] == ZCL_IAS_ACE_PANEL_STATUS_IN_ALARM)
            answer[3] = ZCL_IAS_ACE_ALARM_STATUS_EMERGENCY;

        answerLength = 4;
    }
    else
    {
        return ZCL_CODEC_NOT_TAKEN;
    }

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT |
                                                        ZCL_FC_DISABLE_DEFAULT_RESPONSE,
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
            if (device->simple[i].inputClusters[c] == ZCL_CLUSTER_IAS_ZONE)
                return device->simple[i].endpoint;
        }
    }

    return 0;
}

/* A frame of zcl_server's own to the zone: IAS Zone, from the coordinator's endpoint to
   the zone's, its own sequence number, isResent when the zone's wait sends it again; 1
   when the network took it. */
static int zclServerZoneSend(ZclServer *server, const ModelDevice *device, uint8_t frameControl, uint8_t command,
                             const uint8_t *payload, uint32_t length, int isResent)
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
    request.profileId = ZCL_PROFILE_HA;
    request.clusterId = ZCL_CLUSTER_IAS_ZONE;
    request.txOptions = NET_TX_OPTION_ACK;
    request.isResent = (uint8_t)(isResent != 0);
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

void ZclServer_Enroll(ZclServer *server, const ModelDevice *device, uint32_t nowMs)
{
    static const uint8_t read[] = { ZCL_ATTR_IAS_ZONE_ZONE_STATE & 0xff, ZCL_ATTR_IAS_ZONE_ZONE_STATE >> 8,
                                    ZCL_ATTR_IAS_ZONE_ZONE_TYPE & 0xff, ZCL_ATTR_IAS_ZONE_ZONE_TYPE >> 8,
                                    ZCL_ATTR_IAS_ZONE_IAS_CIE_ADDRESS & 0xff, ZCL_ATTR_IAS_ZONE_IAS_CIE_ADDRESS >> 8 };
    static const uint8_t enroll[] = { ZCL_IAS_ZONE_ENROLL_RESPONSE_SUCCESS, ZCL_SERVER_ZONE_ID };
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
        if (zclServerZoneSend(server, device, ZCL_FC_DISABLE_DEFAULT_RESPONSE, ZCL_CMD_READ_ATTRIBUTES, read,
                              sizeof(read), 1))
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

        write[0] = (uint8_t)ZCL_ATTR_IAS_ZONE_IAS_CIE_ADDRESS;
        write[1] = (uint8_t)(ZCL_ATTR_IAS_ZONE_IAS_CIE_ADDRESS >> 8);
        write[2] = ZCL_TYPE_IEEE_ADDRESS;

        for (i = 0; i < 8; i++)
            write[3 + i] = (uint8_t)(coordinator >> (8 * i));

        if (zclServerZoneSend(server, device, ZCL_FC_DISABLE_DEFAULT_RESPONSE, ZCL_CMD_WRITE_ATTRIBUTES, write,
                              sizeof(write), 1))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_WAIT_WRITE, nowMs);
        break;

    case ZCL_SERVER_ZONE_DELAY_ENROLL:
        if (zclServerZoneWaited(zone, nowMs, ZCL_SERVER_ZONE_DELAY_MS))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_ENROLL, nowMs);

        if (zone->state != ZCL_SERVER_ZONE_ENROLL)
            break;

        /* fall through: the Enroll Response is due now */
    case ZCL_SERVER_ZONE_ENROLL:
        if (zclServerZoneSend(server, device, ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_DISABLE_DEFAULT_RESPONSE,
                              ZCL_CMD_IAS_ZONE_ZONE_ENROLL_RESPONSE, enroll, sizeof(enroll), 0))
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
    int isRead = header->command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE;
    ZclCodecAttribute attribute;
    uint32_t offset = 0;
    int isAllOnes;
    int isZero;
    uint32_t i;

    (void)server;

    while (ZclCodec_NextAttribute(payload, length, isRead, &offset, &attribute) == DC_OK)
    {
        if (attribute.status != ZCL_STATUS_SUCCESS)
            continue;

        if (attribute.attributeId == ZCL_ATTR_IAS_ZONE_ZONE_STATE && attribute.length == 1)
        {
            if (attribute.value[0] == ZCL_IAS_ZONE_STATE_ENROLLED)
                zone->pending &= (uint8_t)~ZCL_SERVER_ZONE_PENDING_ENROLL;
            else
                zone->pending |= ZCL_SERVER_ZONE_PENDING_ENROLL;
        }
        else if (attribute.attributeId == ZCL_ATTR_IAS_ZONE_IAS_CIE_ADDRESS && attribute.length == 8)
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
    static const uint8_t enroll[] = { ZCL_IAS_ZONE_ENROLL_RESPONSE_SUCCESS, ZCL_SERVER_ZONE_ID };
    uint32_t index = Model_IndexOf(server->model, device);
    int isCluster = (header->frameControl & ZCL_FC_CLUSTER_SPECIFIC) != 0;
    ZclServerZone *zone = 0;
    NetDataRequest request;

    if ((header->frameControl & ZCL_FC_SERVER_TO_CLIENT) == 0)
        return taken;

    if (index < MODEL_DEVICE_MAX && zclServerZoneEndpoint(device) != 0)
        zone = &server->zones[index];

    if (isCluster && header->command == ZCL_CMD_IAS_ZONE_ZONE_ENROLL_REQUEST)
    {
        zclServerAnswerTo(device, indication, &request);
        request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_DISABLE_DEFAULT_RESPONSE, 0,
                                                        header->sequence, ZCL_CMD_IAS_ZONE_ZONE_ENROLL_RESPONSE, enroll,
                                                        sizeof(enroll), request.asdu, NET_ASDU_MAX);

        /* answered, the enrolment's own Enroll Response is no longer due */
        if (zclServerSend(server, device, &request) && zone &&
            (zone->state == ZCL_SERVER_ZONE_DELAY_ENROLL || zone->state == ZCL_SERVER_ZONE_ENROLL))
            zclServerZoneEnter(zone, ZCL_SERVER_ZONE_WAIT_ENROLL, nowMs);

        taken = ZCL_CODEC_ANSWERED;
    }
    else if (isCluster && header->command == ZCL_CMD_IAS_ZONE_ZONE_STATUS_CHANGE_NOTIFICATION && taken == ZCL_CODEC_NOT_TAKEN)
    {
        taken = ZCL_CODEC_TAKEN;
    }
    else if (!isCluster && zone &&
             (header->command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE || header->command == ZCL_CMD_REPORT_ATTRIBUTES))
    {
        zclServerZoneRead(server, zone, indication, header, nowMs);
    }
    else if (!isCluster && zone && header->command == ZCL_CMD_WRITE_ATTRIBUTES_RESPONSE &&
             zone->state == ZCL_SERVER_ZONE_WAIT_WRITE)
    {
        zclServerZoneEnter(zone, ZCL_SERVER_ZONE_READ, nowMs);
    }

    ZclServer_Enroll(server, device, nowMs);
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

    if ((header->frameControl & (ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT)) !=
            (ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_SERVER_TO_CLIENT) ||
        header->command != ZCL_CMD_POLL_CONTROL_CHECK_IN)
        return ZCL_CODEC_NOT_TAKEN;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_DISABLE_DEFAULT_RESPONSE, 0,
                                                    header->sequence, ZCL_CMD_POLL_CONTROL_CHECK_IN_RESPONSE, noFastPoll,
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
    uint8_t bit = ZCL_SERVER_TOLD_MALFORMED_COMMAND;

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_DefaultResponse(header, status, request.asdu, NET_ASDU_MAX);

    if (!zclServerSend(server, device, &request))
        return;

    if (status == ZCL_STATUS_SUCCESS)
    {
        model->stats.defaultSuccess++;
        bit = ZCL_SERVER_TOLD_SUCCESS;
    }
    else if (status == ZCL_STATUS_UNSUP_COMMAND)
    {
        model->stats.defaultUnsupported++;
        bit = ZCL_SERVER_TOLD_UNSUP_COMMAND;
    }
    else if (status == ZCL_STATUS_UNSUPPORTED_CLUSTER)
    {
        model->stats.defaultNoCluster++;
        bit = ZCL_SERVER_TOLD_UNSUPPORTED_CLUSTER;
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
    event.isClusterCommand = (header->frameControl & ZCL_FC_CLUSTER_SPECIFIC) != 0;

    if (server->sink.event)
        server->sink.event(server->sink.context, &event);
}

/* A unicast ZCL frame, of any profile but ZDP and Green Power, to the coordinator's
   endpoint or the broadcast endpoint: a request to a server the coordinator plays
   answered, then the Default Response it is due (ZclCodec_DefaultStatus), sent to a
   device the model knows; one due to another is counted. */
/* A quirk's reply script's run: the request's payload, Param's utc and local. */
typedef struct ZclServerReply
{
    const uint8_t *payload;
    uint32_t length;
    uint8_t command;
    double utc;
    double local;
} ZclServerReply;

static DcStatus zclServerReplyAt(void *context, uint32_t index, uint8_t *out)
{
    const ZclServerReply *reply = (const ZclServerReply *)context;

    if (index >= reply->length)
        return DC_ERR_INVALID;

    *out = reply->payload[index];
    return DC_OK;
}

static DcStatus zclServerReplyFrame(void *context, const char *member, JsValue *out)
{
    const ZclServerReply *reply = (const ZclServerReply *)context;

    if (Dc_streq(member, "payloadSize"))
        *out = Js_Number(reply->length);
    else if (Dc_streq(member, "cmd"))
        *out = Js_Number(reply->command);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

static DcStatus zclServerReplyParam(void *context, Arena *arena, const char *name, JsValue *out)
{
    const ZclServerReply *reply = (const ZclServerReply *)context;

    (void)arena;

    if (Dc_streq(name, "utc"))
        *out = Js_Number(reply->utc);
    else if (Dc_streq(name, "local"))
        *out = Js_Number(reply->local);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

/* A cluster command a quirk answers, whatever else took it, as legacy answers Tuya's
   time sync: its reply script's payload, the time now and the zone's offset at it given; 1 when it was answered. */
static int zclServerQuirkReply(ZclServer *server, const ModelDevice *device, const NetDataIndication *indication,
                               const ZclCodecHeader *header)
{
    const DdfQuirk *quirk = DdfQuirks_FrameReply(server->quirks, indication->clusterId, header->command);
    ArenaMark mark = Arena_Mark(&server->scratch);
    uint8_t payload[NET_ASDU_MAX - 5];
    NetDataRequest request;
    ZclServerReply reply;
    uint32_t length = 0;
    JsValue result;
    JsValue text;
    JsError error;
    JsHost host;
    DcStatus status;
    int64_t utcS = 0;

    if (!quirk || !quirk->reply || (header->frameControl & ZCL_FC_FRAME_TYPE_MASK) != ZCL_FC_CLUSTER_SPECIFIC)
        return 0;

    if (server->sink.wallMs)
        utcS = (int64_t)(server->sink.wallMs(server->sink.context) / 1000u);

    reply.payload = indication->asdu + header->payloadOffset;
    reply.length = indication->asduLength - header->payloadOffset;
    reply.command = header->command;
    reply.utc = (double)utcS;
    reply.local = (double)(utcS + DcTime_OffsetAt(server->sink.utcOffset, server->sink.context, utcS));
    Dc_memset(&host, 0, sizeof(host));
    host.context = &reply;
    host.hasFrame = 1;
    host.hasParam = 1;
    host.srcEp = indication->srcEndpoint;
    host.clusterId = indication->clusterId;
    host.frameAt = zclServerReplyAt;
    host.frameGet = zclServerReplyFrame;
    host.paramGet = zclServerReplyParam;
    server->model->stats.functionScriptRuns++;
    status = Js_Run(quirk->reply, &host, &server->scratch, &result, &error);

    if (status == DC_OK && Js_ToString(&server->scratch, &result, &text) != DC_OK)
        status = DC_ERR_NO_SPACE;

    if (status == DC_OK)
        status = DcStr_HexOctets(DcStr_Make(text.text, text.length), payload, sizeof(payload), &length);

    Arena_Rewind(&server->scratch, mark);

    if (status != DC_OK)
    {
        server->model->stats.scriptErrors++;
        return 0;
    }

    zclServerAnswerTo(device, indication, &request);
    request.asduLength = (uint16_t)ZclCodec_Command(quirk->replyControl, 0,
                                                    server->sink.nextSequence(server->sink.context),
                                                    quirk->replyCommand, payload, length, request.asdu, NET_ASDU_MAX);
    (void)zclServerSend(server, device, &request);
    return 1;
}

void ZclServer_OnIndication(ZclServer *server, const NetDataIndication *indication, ZclCodecTaken taken,
                            uint32_t nowMs)
{
    Model *model = server->model;
    const ModelDevice *device = Model_ByAddress(model, indication->srcAddress);
    ZclCodecHeader header;
    uint8_t status = 0;
    int isUnicast = indication->dstAddrMode == NET_ADDR_MODE_IEEE ||
                    (indication->dstAddrMode == NET_ADDR_MODE_NWK && indication->dstAddress < ZCL_SERVER_BROADCAST_MIN);

    if (!isUnicast || indication->profileId == ZDP_PROFILE || indication->profileId == ZCL_SERVER_PROFILE_GP ||
        (indication->dstEndpoint != ZCL_SERVER_ENDPOINT && indication->dstEndpoint != ZCL_SERVER_ENDPOINT_BROADCAST) ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK)
        return;

    if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_CLUSTER_OTA_UPGRADE)
        taken = zclServerOta(server, device, indication, &header);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_CLUSTER_BASIC)
        taken = zclServerAnswerRead(server, device, indication, &header, zclServerBasicAttribute, 0);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_CLUSTER_TIME)
        taken = zclServerTime(server, device, indication, &header);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_CLUSTER_IAS_ACE)
        taken = zclServerAce(server, device, indication, &header);
    else if (device && indication->clusterId == ZCL_CLUSTER_IAS_ZONE)
        taken = zclServerZone(server, device, indication, &header, taken, nowMs);
    else if (device && taken == ZCL_CODEC_NOT_TAKEN && indication->clusterId == ZCL_CLUSTER_POLL_CONTROL)
        taken = zclServerPollControl(server, device, indication, &header);

    if (device && zclServerQuirkReply(server, device, indication, &header))
        taken = ZCL_CODEC_ANSWERED;

    /* every cluster has Read Attributes: one of a server the coordinator declares, On/Off's,
       OTA's or IAS ACE's, answered though it gives none of them */
    if (device && taken == ZCL_CODEC_NOT_TAKEN && ZclServer_IsServer(indication->clusterId))
        taken = zclServerAnswerRead(server, device, indication, &header, zclServerNoAttribute, 0);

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
