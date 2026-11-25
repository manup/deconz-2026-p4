/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "cj_ex.h"
#include "core_actor.h"
#include "pl.h"
#include "ddf_json.h"
#include "u_sstream_ex.h"
#include "rest_config_api.h"

#define REST_CONFIG_TOKENS_MAX 128

static cj_token s_tokens[REST_CONFIG_TOKENS_MAX];   /* a PUT's, read on the core thread */

static uint8_t s_isUnlocked;            /* PUT /config's unlock: keys made from any host until */
static uint32_t s_unlockedUntilMs;

/* One {"success": {address: seconds}} of the list. */
static void restSuccess(JsonOut *out, const char *address, long seconds)
{
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("success"));
    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DcStr_Bounded(address, 32));
    JsonOut_UInt(out, (uint32_t)seconds);
    JsonOut_ObjectEnd(out);
    JsonOut_ObjectEnd(out);
}

/* A key's seconds, 0 to max; else legacy's invalid value, the value as it was given, its
   first octets, answered: 0. */
static int restSeconds(RestAnswer *answer, DdfJson *json, cj_token_ref ref, const char *key, long max,
                       long *seconds)
{
    const cj_token *token = &json->ctx.tokens[ref];
    char address[32];
    char text[64];
    uint32_t length = token->len;
    U_SStream ss;

    *seconds = -1;

    if (token->type == CJ_TOKEN_PRIMITIVE && cj_ref_to_long(&json->ctx, seconds, ref) == 1 && *seconds >= 0 &&
        *seconds <= max)
        return 1;

    if (length > 16)
        length = 16;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/config/");
    U_sstream_put_str(&ss, key);
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "invalid value, ");
    U_sstream_put_strn(&ss, (const char *)json->ctx.buf + token->pos, length);
    U_sstream_put_str(&ss, ", for parameter, ");
    U_sstream_put_str(&ss, key);
    RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                  DcStr_Make(text, U_sstream_pos(&ss)));
    return 0;
}

int RestConfig_IsUnlocked(uint32_t nowMs)
{
    return s_isUnlocked && (int32_t)(s_unlockedUntilMs - nowMs) > 0;
}

/* PUT /config as legacy's putConfig takes permitjoin and unlock: each checked in its turn,
   the first fault answered alone; else a success of each, permitjoin's first. */
static void restPut(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    cj_token_ref permit;
    cj_token_ref unlock;
    long permitS = -1;
    long unlockS = -1;
    DdfJson json;

    if (DdfJson_Parse(&json, call->body, call->bodyLength, s_tokens, REST_CONFIG_TOKENS_MAX) != DC_OK ||
        !DdfJson_IsObject(&json, 0))
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/config"), DC_STR("body contains invalid JSON"));
        return;
    }

    permit = DdfJson_Member(&json, 0, "permitjoin");
    unlock = DdfJson_Member(&json, 0, "unlock");

    if (permit == DDF_JSON_NONE && unlock == DDF_JSON_NONE)
    {
        RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/config"), DC_STR("missing parameters in body"));
        return;
    }

    /* legacy's toInt and >= 0; 254 at most here, which one permit holds */
    if (permit != DDF_JSON_NONE && !restSeconds(answer, &json, permit, "permitjoin", REST_CONFIG_PERMIT_MAX, &permitS))
        return;

    if (permit != DDF_JSON_NONE && CoreActor_PermitJoin((uint8_t)permitS) != DC_OK)
    {
        RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DC_STR("/config/permitjoin"),
                      DC_STR("the network is not up, or busy"));
        return;
    }

    if (unlock != DDF_JSON_NONE && !restSeconds(answer, &json, unlock, "unlock", REST_CONFIG_UNLOCK_MAX, &unlockS))
        return;

    if (unlock != DDF_JSON_NONE)
    {
        s_isUnlocked = unlockS > 0;
        s_unlockedUntilMs = (uint32_t)Pl_MonotonicMs() + (uint32_t)unlockS * 1000u;
    }

    answer->status = 200;
    JsonOut_ArrayBegin(&answer->json);

    if (permit != DDF_JSON_NONE)
        restSuccess(&answer->json, "/config/permitjoin", permitS);

    if (unlock != DDF_JSON_NONE)
        restSuccess(&answer->json, "/config/unlock", unlockS);

    JsonOut_ArrayEnd(&answer->json);
}

RestCallResult RestConfigApi_Call(const RestCall *call)
{
    if (call->route->partCount != 3)
        return REST_CALL_NO_PATH;

    if (call->method != HTTP_METHOD_PUT)
        return REST_CALL_NO_METHOD;

    restPut(call);
    return REST_CALL_ANSWERED;
}
