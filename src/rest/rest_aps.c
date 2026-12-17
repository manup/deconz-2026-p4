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
#include "u_sstream_ex.h"
#include "rest_aps.h"

#define REST_APS_WINDOW_MS 1000u

void RestAps_Init(RestAps *events)
{
    Dc_memset(events, 0, sizeof(*events));
}

void RestAps_Want(RestAps *events, int isWanted)
{
    if (!isWanted)
        RestAps_Init(events);

    events->isWanted = isWanted != 0;
}

static void restApsForgetAwaited(RestAps *events, uint32_t at)
{
    uint32_t i;

    for (i = at + 1; i < events->awaitedCount; i++)
        events->awaited[i - 1] = events->awaited[i];

    events->awaitedCount--;
}

static void restApsForgetUnconfirmed(RestAps *events, uint32_t nowMs)
{
    while (events->awaitedCount > 0 && nowMs - events->awaited[0].event.atMs > REST_APS_CONFIRM_WITHIN_MS)
        restApsForgetAwaited(events, 0);
}

void RestAps_Sent(RestAps *events, const ZigbeeApsDataRequest *request, uint32_t nowMs)
{
    RestApsAwaited *awaited;

    restApsForgetUnconfirmed(events, nowMs);

    if (events->awaitedCount == REST_APS_AWAITED_MAX)
    {
        events->awaitedRefused++;
        return;
    }

    awaited = &events->awaited[events->awaitedCount];
    Dc_memset(awaited, 0, sizeof(*awaited));
    awaited->tag = request->tag;
    awaited->event.atMs = nowMs;
    awaited->event.dst = request->dstAddress;
    awaited->event.clusterId = request->clusterId;
    awaited->event.profileId = request->profileId;
    awaited->event.isRequest = 1;
    awaited->event.isGroup = request->dstAddrMode == ZIGBEE_ADDR_MODE_GROUP;
    events->awaitedCount++;
}

int RestAps_Confirmed(RestAps *events, const ZigbeeApsDataConfirm *confirm, RestApsEvent *out)
{
    uint32_t i;

    for (i = 0; i < events->awaitedCount; i++)
    {
        if (events->awaited[i].tag != confirm->tag)
            continue;

        if (events->awaited[i].event.dst != confirm->dstAddress)
            continue;

        *out = events->awaited[i].event;
        out->isDelivered = confirm->status == ZIGBEE_CONFIRM_SUCCESS;
        restApsForgetAwaited(events, i);
        return 1;
    }

    return 0;
}

void RestAps_Received(const ZigbeeApsDataIndication *indication, uint32_t nowMs, RestApsEvent *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->atMs = nowMs;
    out->src = indication->srcAddress;
    out->dst = indication->dstAddress;
    out->clusterId = indication->clusterId;
    out->profileId = indication->profileId;
    out->isGroup = indication->dstAddrMode == ZIGBEE_ADDR_MODE_GROUP;
    out->lqi = indication->linkQuality;
}

int RestAps_Add(RestAps *events, const RestApsEvent *aps, uint32_t nowMs)
{
    if (nowMs - events->windowMs >= REST_APS_WINDOW_MS)
    {
        events->windowMs = nowMs;
        events->inWindow = 0;
    }

    if (events->inWindow >= REST_APS_PER_S || events->count == REST_APS_MAX)
    {
        events->dropped++;
        return 0;
    }

    events->inWindow++;
    events->waiting[(events->head + events->count) % REST_APS_MAX] = *aps;
    events->keptMs[(events->head + events->count) % REST_APS_MAX] = nowMs;
    events->count++;
    return 1;
}

void RestAps_Pop(RestAps *events)
{
    if (events->count == 0)
        return;

    events->head = (events->head + 1) % REST_APS_MAX;
    events->count--;
}

const RestApsEvent *RestAps_Oldest(RestAps *events, uint32_t nowMs)
{
    while (events->count > 0 && nowMs - events->keptMs[events->head] > REST_APS_STALE_MS)
    {
        RestAps_Pop(events);
        events->dropped++;
    }

    if (events->count == 0)
        return 0;

    return &events->waiting[events->head];
}

static void restApsHex(JsonWrite *out, const char *key, uint32_t value)
{
    char text[8];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, value, 4, 0);
    JsonWrite_Key(out, DcStr_Bounded(key, 16));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
}

void RestAps_Event(const RestApsEvent *aps, uint32_t startMs, JsonWrite *out)
{
    /* the keys in deCONZ v2's order, as JsonWrite takes them */
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("at"));
    JsonWrite_Int(out, aps->atMs - startMs);
    restApsHex(out, "cluster", aps->clusterId);
    restApsHex(out, "dst", aps->dst);
    JsonWrite_Key(out, DC_STR("e"));

    if (aps->isRequest)
        JsonWrite_String(out, DC_STR("aps_req"));
    else
        JsonWrite_String(out, DC_STR("aps_ind"));

    if (aps->isGroup)
    {
        JsonWrite_Key(out, DC_STR("group"));
        JsonWrite_Bool(out, 1);
    }

    if (aps->isRequest)
    {
        JsonWrite_Key(out, DC_STR("ok"));
        JsonWrite_Bool(out, aps->isDelivered);
    }
    else
    {
        JsonWrite_Key(out, DC_STR("lqi"));
        JsonWrite_Int(out, aps->lqi);
    }

    restApsHex(out, "profile", aps->profileId);
    restApsHex(out, "src", aps->src);
    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_ObjectEnd(out);
}
