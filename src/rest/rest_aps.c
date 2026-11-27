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
#include "json_parse.h"
#include "u_sstream_ex.h"
#include "rest_aps.h"

#define REST_APS_TOKENS_MAX 8u
#define REST_APS_WINDOW_MS 1000u

void RestAps_Init(RestAps *events)
{
    Dc_memset(events, 0, sizeof(*events));
}

int RestAps_Add(RestAps *events, const CoreAps *aps, uint32_t nowMs)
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

const CoreAps *RestAps_Oldest(RestAps *events, uint32_t nowMs)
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

void RestAps_Event(const CoreAps *aps, uint32_t startMs, JsonWrite *out)
{
    /* the keys in legacy's order, as JsonWrite takes them */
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
        JsonWrite_Bool(out, aps->isOk);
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

int RestAps_Command(DcStr text, uint8_t *kinds)
{
    JsonParseToken tokens[REST_APS_TOKENS_MAX];
    JsonParseRef ref;
    int isOn;
    JsonParse json;

    if (JsonParse_Document(&json, text.text, text.length, tokens, REST_APS_TOKENS_MAX) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
        return 0;

    ref = JsonParse_Member(&json, 0, "aps");

    if (ref == JSON_PARSE_NONE)
        return 0;

    /* true or false, nothing else */
    if (!JsonParse_Bool(&json, ref, &isOn))
        return 0;

    *kinds = 0;

    if (isOn)
        *kinds = REST_KIND_APS;

    return 1;
}
