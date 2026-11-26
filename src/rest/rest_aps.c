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
#include "ddf_json.h"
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

static void restApsHex(JsonOut *out, const char *key, uint32_t value)
{
    char text[8];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, value, 4, 0);
    JsonOut_Key(out, DcStr_Bounded(key, 16));
    JsonOut_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
}

void RestAps_Event(const CoreAps *aps, uint32_t startMs, JsonOut *out)
{
    /* the keys in legacy's order, as JsonOut takes them */
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("at"));
    JsonOut_Int(out, aps->atMs - startMs);
    restApsHex(out, "cluster", aps->clusterId);
    restApsHex(out, "dst", aps->dst);
    JsonOut_Key(out, DC_STR("e"));

    if (aps->isRequest)
        JsonOut_String(out, DC_STR("aps_req"));
    else
        JsonOut_String(out, DC_STR("aps_ind"));

    if (aps->isGroup)
    {
        JsonOut_Key(out, DC_STR("group"));
        JsonOut_Bool(out, 1);
    }

    if (aps->isRequest)
    {
        JsonOut_Key(out, DC_STR("ok"));
        JsonOut_Bool(out, aps->isOk);
    }
    else
    {
        JsonOut_Key(out, DC_STR("lqi"));
        JsonOut_Int(out, aps->lqi);
    }

    restApsHex(out, "profile", aps->profileId);
    restApsHex(out, "src", aps->src);
    JsonOut_Key(out, DC_STR("t"));
    JsonOut_String(out, DC_STR("event"));
    JsonOut_ObjectEnd(out);
}

int RestAps_Command(DcStr text, uint8_t *kinds)
{
    cj_token tokens[REST_APS_TOKENS_MAX];
    const cj_token *token;
    cj_token_ref ref;
    DdfJson json;

    if (DdfJson_Parse(&json, text.text, text.length, tokens, REST_APS_TOKENS_MAX) != DC_OK ||
        !DdfJson_IsObject(&json, 0))
        return 0;

    ref = DdfJson_Member(&json, 0, "aps");

    if (ref == DDF_JSON_NONE)
        return 0;

    token = &json.ctx.tokens[ref];

    /* true or false, nothing else */
    if (token->type != CJ_TOKEN_PRIMITIVE)
        return 0;

    if (DcStr_Equal(DcStr_Make((const char *)json.ctx.buf + token->pos, token->len), DC_STR("true")))
        *kinds = REST_KIND_APS;
    else if (DcStr_Equal(DcStr_Make((const char *)json.ctx.buf + token->pos, token->len), DC_STR("false")))
        *kinds = 0;
    else
        return 0;

    return 1;
}
