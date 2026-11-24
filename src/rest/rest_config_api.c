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
#include "ddf_json.h"
#include "u_sstream_ex.h"
#include "rest_config_api.h"

#define REST_CONFIG_TOKENS_MAX 128

static cj_token s_tokens[REST_CONFIG_TOKENS_MAX];   /* a PUT's, read on the core thread */

/* [{"success": {"/config/permitjoin": seconds}}], as legacy's */
static void restPermitAnswer(RestAnswer *answer, long seconds)
{
    answer->status = 200;
    JsonOut_ArrayBegin(&answer->json);
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("success"));
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("/config/permitjoin"));
    JsonOut_UInt(&answer->json, (uint32_t)seconds);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ArrayEnd(&answer->json);
}

RestCallResult RestConfigApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    const cj_token *token;
    uint32_t length;
    char text[64];
    cj_token_ref permit;
    DcStatus status;
    DdfJson json;
    long seconds = -1;
    U_SStream ss;

    if (call->route->partCount != 3)
        return REST_CALL_NO_PATH;

    if (call->method != HTTP_METHOD_PUT)
        return REST_CALL_NO_METHOD;

    if (DdfJson_Parse(&json, call->body, call->bodyLength, s_tokens, REST_CONFIG_TOKENS_MAX) != DC_OK ||
        !DdfJson_IsObject(&json, 0))
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/config"), DC_STR("body contains invalid JSON"));
        return REST_CALL_ANSWERED;
    }

    permit = DdfJson_Member(&json, 0, "permitjoin");

    if (permit == DDF_JSON_NONE)
    {
        RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/config"), DC_STR("missing parameters in body"));
        return REST_CALL_ANSWERED;
    }

    /* legacy's toInt and >= 0; 254 at most here, which one permit holds */
    if (json.ctx.tokens[permit].type != CJ_TOKEN_PRIMITIVE || cj_ref_to_long(&json.ctx, &seconds, permit) != 1 ||
        seconds < 0 || seconds > REST_CONFIG_PERMIT_MAX)
    {
        /* legacy's text, the value as it was given, its first octets */
        token = &json.ctx.tokens[permit];
        length = token->len;

        if (length > 16)
            length = 16;

        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_str(&ss, "invalid value, ");
        U_sstream_put_strn(&ss, (const char *)json.ctx.buf + token->pos, length);
        U_sstream_put_str(&ss, ", for parameter, permitjoin");
        RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/config/permitjoin"),
                      DcStr_Make(text, U_sstream_pos(&ss)));
        return REST_CALL_ANSWERED;
    }

    status = CoreActor_PermitJoin((uint8_t)seconds);

    if (status != DC_OK)
    {
        RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DC_STR("/config/permitjoin"),
                      DC_STR("the network is not up, or busy"));
        return REST_CALL_ANSWERED;
    }

    restPermitAnswer(answer, seconds);
    return REST_CALL_ANSWERED;
}
