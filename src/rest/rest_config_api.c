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
#include "dc_mem.h"
#include "core_actor.h"
#include "device.h"
#include "rest_lights.h"
#include "pl.h"
#include "ddf_json.h"
#include "u_sstream_ex.h"
#include "rest_config_api.h"

#define REST_CONFIG_TOKENS_MAX 128

static cj_token s_tokens[REST_CONFIG_TOKENS_MAX];   /* a PUT's, read on the core thread */

#define REST_CONFIG_VERSION_MAX 32
#define REST_CONFIG_NAME "Phoscon-GW"   /* legacy's gateway name until one is set */

static uint16_t s_httpPort;
static char s_version[REST_CONFIG_VERSION_MAX];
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

void RestConfigApi_Init(uint16_t httpPort, DcStr version)
{
    s_httpPort = httpPort;
    Dc_memset(s_version, 0, sizeof(s_version));

    if (version.length < sizeof(s_version))
        Dc_memcpy(s_version, version.text, version.length);
}

/* GET /config, its keys in a QMap's order as legacy's: the bridge's id the coordinator's
   IEEE address in hex, as legacy's gwBridgeId; the WebSocket on the HTTP port, as p4 serves
   both on one; the whitelist without its keys, which legacy lists to any key's holder. */
static void restConfig(JsonOut *out)
{
    const Model *model = CoreActor_Model();
    const NetInfo *network = &CoreActor_Devices()->network;
    char bridgeId[17];
    U_SStream ss;
    DcStr version = DcStr_Bounded(s_version, sizeof(s_version));

    U_sstream_init(&ss, bridgeId, sizeof(bridgeId));

    if (model->coordinator != 0)
        U_sstream_put_hex_u64(&ss, model->coordinator, 16, 1);

    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("apiversion"));
    JsonOut_String(out, version);
    JsonOut_Key(out, DC_STR("bridgeid"));
    JsonOut_String(out, DcStr_Make(bridgeId, U_sstream_pos(&ss)));
    JsonOut_Key(out, DC_STR("datastoreversion"));
    JsonOut_String(out, DC_STR("93"));
    JsonOut_Key(out, DC_STR("factorynew"));
    JsonOut_Bool(out, 0);
    JsonOut_Key(out, DC_STR("linkbutton"));
    JsonOut_Bool(out, RestConfig_IsUnlocked((uint32_t)Pl_MonotonicMs()));
    JsonOut_Key(out, DC_STR("modelid"));
    JsonOut_String(out, DC_STR("deCONZ"));
    JsonOut_Key(out, DC_STR("name"));
    JsonOut_String(out, DC_STR(REST_CONFIG_NAME));
    JsonOut_Key(out, DC_STR("panid"));
    JsonOut_UInt(out, network->panId);
    JsonOut_Key(out, DC_STR("permitjoin"));
    JsonOut_UInt(out, CoreActor_PermitLeft());
    JsonOut_Key(out, DC_STR("replacesbridgeid"));
    JsonOut_Null(out);
    JsonOut_Key(out, DC_STR("starterkitid"));
    JsonOut_String(out, DC_STR(""));
    JsonOut_Key(out, DC_STR("swversion"));
    JsonOut_String(out, version);
    JsonOut_Key(out, DC_STR("websocketnotifyall"));
    JsonOut_Bool(out, 1);
    JsonOut_Key(out, DC_STR("websocketport"));
    JsonOut_UInt(out, s_httpPort);
    JsonOut_Key(out, DC_STR("whitelist"));
    JsonOut_ObjectBegin(out);
    JsonOut_ObjectEnd(out);
    JsonOut_Key(out, DC_STR("zigbeechannel"));
    JsonOut_UInt(out, network->channel);
    JsonOut_ObjectEnd(out);
}

void RestConfigApi_FullState(JsonOut *out)
{
    static const char *const empty[] = { "groups", 0, "resourcelinks", "rules", "schedules", "sensors" };
    uint32_t i;

    JsonOut_ObjectBegin(out);
    JsonOut_Key(out, DC_STR("config"));
    restConfig(out);

    for (i = 0; i < sizeof(empty) / sizeof(empty[0]); i++)
    {
        /* the second, in a QMap's order, the lights */
        if (i == 1)
        {
            JsonOut_Key(out, DC_STR("lights"));
            RestLights_List(CoreActor_Model(), out);
            continue;
        }

        JsonOut_Key(out, DcStr_Bounded(empty[i], 16));
        JsonOut_ObjectBegin(out);
        JsonOut_ObjectEnd(out);
    }

    JsonOut_ObjectEnd(out);
}

RestCallResult RestConfigApi_Call(const RestCall *call)
{
    if (call->route->partCount != 3)
        return REST_CALL_NO_PATH;

    if (call->method == HTTP_METHOD_GET || call->method == HTTP_METHOD_HEAD)
    {
        call->answer->status = 200;
        restConfig(&call->answer->json);
        return REST_CALL_ANSWERED;
    }

    if (call->method != HTTP_METHOD_PUT)
        return REST_CALL_NO_METHOD;

    restPut(call);
    return REST_CALL_ANSWERED;
}
