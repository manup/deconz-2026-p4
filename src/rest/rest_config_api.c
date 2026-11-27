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
#include "core_actor.h"
#include "device.h"
#include "pl.h"
#include "rest_groups.h"
#include "rest_rules.h"
#include "rest_schedules.h"
#include "rest_lights.h"
#include "rest_sensors.h"
#include "pl.h"
#include "json_parse.h"
#include "u_sstream_ex.h"
#include "dc_time.h"
#include "rest_config_api.h"

#define REST_CONFIG_TOKENS_MAX 128

static JsonParseToken s_tokens[REST_CONFIG_TOKENS_MAX];   /* a PUT's, read on the core thread */

#define REST_CONFIG_VERSION_MAX 32
#define REST_CONFIG_NAME "Phoscon-GW"   /* legacy's gateway name until one is set */

static uint16_t s_httpPort;
static char s_version[REST_CONFIG_VERSION_MAX];
static uint8_t s_isUnlocked;            /* PUT /config's unlock: keys made from any host until */
static uint32_t s_unlockedUntilMs;

/* One {"success": {address: seconds}} of the list. */
static void restSuccess(JsonWrite *out, const char *address, long seconds)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("success"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DcStr_Bounded(address, 32));
    JsonWrite_UInt(out, (uint32_t)seconds);
    JsonWrite_ObjectEnd(out);
    JsonWrite_ObjectEnd(out);
}

/* A key's seconds, 0 to max; else legacy's invalid value, the value as it was given, its
   first octets, answered: 0. */
static int restSeconds(RestAnswer *answer, JsonParse *json, JsonParseRef ref, const char *key, long max,
                       long *seconds)
{
    DcStr written = JsonParse_Raw(json, ref);
    char address[32];
    char text[64];
    uint32_t length = written.length;
    U_SStream ss;

    *seconds = -1;

    if (JsonParse_Long(json, ref, seconds) && *seconds >= 0 && *seconds <= max)
        return 1;

    if (length > 16)
        length = 16;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/config/");
    U_sstream_put_str(&ss, key);
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "invalid value, ");
    U_sstream_put_strn(&ss, written.text, length);
    U_sstream_put_str(&ss, ", for parameter, ");
    U_sstream_put_str(&ss, key);
    RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                  DcStr_Make(text, U_sstream_pos(&ss)));
    return 0;
}

int RestConfigApi_IsUnlocked(uint32_t nowMs)
{
    return s_isUnlocked && (int32_t)(s_unlockedUntilMs - nowMs) > 0;
}

/* PUT /config as legacy's putConfig takes permitjoin and unlock: each checked in its turn,
   the first fault answered alone; else a success of each, permitjoin's first. */
static void restPut(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    JsonParseRef permit;
    JsonParseRef unlock;
    long permitS = -1;
    long unlockS = -1;
    JsonParse json;

    if (JsonParse_Document(&json, call->body, call->bodyLength, s_tokens, REST_CONFIG_TOKENS_MAX) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/config"), DC_STR("body contains invalid JSON"));
        return;
    }

    permit = JsonParse_Member(&json, 0, "permitjoin");
    unlock = JsonParse_Member(&json, 0, "unlock");

    if (permit == JSON_PARSE_NONE && unlock == JSON_PARSE_NONE)
    {
        RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/config"), DC_STR("missing parameters in body"));
        return;
    }

    /* legacy's toInt and >= 0; 254 at most here, which one permit holds */
    if (permit != JSON_PARSE_NONE && !restSeconds(answer, &json, permit, "permitjoin", REST_CONFIG_PERMIT_MAX, &permitS))
        return;

    if (permit != JSON_PARSE_NONE && CoreActor_PermitJoin((uint8_t)permitS) != DC_OK)
    {
        RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DC_STR("/config/permitjoin"),
                      DC_STR("the network is not up, or busy"));
        return;
    }

    if (unlock != JSON_PARSE_NONE && !restSeconds(answer, &json, unlock, "unlock", REST_CONFIG_UNLOCK_MAX, &unlockS))
        return;

    if (unlock != JSON_PARSE_NONE)
    {
        s_isUnlocked = unlockS > 0;
        s_unlockedUntilMs = (uint32_t)Pl_MonotonicMs() + (uint32_t)unlockS * 1000u;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);

    if (permit != JSON_PARSE_NONE)
        restSuccess(&answer->json, "/config/permitjoin", permitS);

    if (unlock != JSON_PARSE_NONE)
        restSuccess(&answer->json, "/config/unlock", unlockS);

    JsonWrite_ArrayEnd(&answer->json);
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
static void restConfig(JsonWrite *out)
{
    const Model *model = CoreActor_Model();
    const NetInfo *network = &CoreActor_Devices()->network;
    char bridgeId[17];
    char utc[DC_TIME_TEXT_LENGTH + 1];
    char local[DC_TIME_TEXT_LENGTH + 1];
    char zone[64];
    int32_t offsetS = 0;
    uint64_t wallMs = Pl_WallClockMs();
    U_SStream ss;
    DcStr version = DcStr_Bounded(s_version, sizeof(s_version));

    /* legacy's UTC, localtime and timezone, the wall clock in UTC and in the zone's time */
    (void)Pl_UtcOffset((int64_t)(wallMs / 1000u), &offsetS);
    DcTime_UtcText(wallMs, utc);
    DcTime_UtcText((uint64_t)((int64_t)wallMs + (int64_t)offsetS * 1000), local);
    Pl_TimeZoneName(zone, sizeof(zone));

    U_sstream_init(&ss, bridgeId, sizeof(bridgeId));

    if (model->coordinator != 0)
        U_sstream_put_hex_u64(&ss, model->coordinator, 16, 1);

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("UTC"));
    JsonWrite_String(out, DcStr_Bounded(utc, sizeof(utc)));
    JsonWrite_Key(out, DC_STR("apiversion"));
    JsonWrite_String(out, version);
    JsonWrite_Key(out, DC_STR("bridgeid"));
    JsonWrite_String(out, DcStr_Make(bridgeId, U_sstream_pos(&ss)));
    JsonWrite_Key(out, DC_STR("datastoreversion"));
    JsonWrite_String(out, DC_STR("93"));
    JsonWrite_Key(out, DC_STR("factorynew"));
    JsonWrite_Bool(out, 0);
    JsonWrite_Key(out, DC_STR("linkbutton"));
    JsonWrite_Bool(out, RestConfigApi_IsUnlocked((uint32_t)Pl_MonotonicMs()));
    JsonWrite_Key(out, DC_STR("localtime"));
    JsonWrite_String(out, DcStr_Bounded(local, sizeof(local)));
    JsonWrite_Key(out, DC_STR("modelid"));
    JsonWrite_String(out, DC_STR("deCONZ"));
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_STR(REST_CONFIG_NAME));
    JsonWrite_Key(out, DC_STR("panid"));
    JsonWrite_UInt(out, network->panId);
    JsonWrite_Key(out, DC_STR("permitjoin"));
    JsonWrite_UInt(out, CoreActor_PermitLeft());
    JsonWrite_Key(out, DC_STR("replacesbridgeid"));
    JsonWrite_Null(out);
    JsonWrite_Key(out, DC_STR("starterkitid"));
    JsonWrite_String(out, DC_STR(""));
    JsonWrite_Key(out, DC_STR("swversion"));
    JsonWrite_String(out, version);
    JsonWrite_Key(out, DC_STR("timezone"));
    JsonWrite_String(out, DcStr_Bounded(zone, sizeof(zone)));
    JsonWrite_Key(out, DC_STR("websocketnotifyall"));
    JsonWrite_Bool(out, 1);
    JsonWrite_Key(out, DC_STR("websocketport"));
    JsonWrite_UInt(out, s_httpPort);
    JsonWrite_Key(out, DC_STR("whitelist"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_ObjectEnd(out);
    JsonWrite_Key(out, DC_STR("zigbeechannel"));
    JsonWrite_UInt(out, network->channel);
    JsonWrite_ObjectEnd(out);
}

void RestConfigApi_FullState(JsonWrite *out)
{
    static const char *const empty[] = { 0, 0, "resourcelinks", 0, 0, 0 };
    uint32_t i;

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("config"));
    restConfig(out);

    for (i = 0; i < sizeof(empty) / sizeof(empty[0]); i++)
    {
        /* in a QMap's order, the groups first, the lights second and the sensors last */
        if (i == 0)
        {
            JsonWrite_Key(out, DC_STR("groups"));
            RestGroups_List(CoreActor_Model(), out);
            continue;
        }

        if (i == 1)
        {
            JsonWrite_Key(out, DC_STR("lights"));
            RestLights_List(CoreActor_Model(), out);
            continue;
        }

        if (i == 3)
        {
            JsonWrite_Key(out, DC_STR("rules"));
            RestRules_List(CoreActor_Rules(), out);
            continue;
        }

        if (i == 4)
        {
            JsonWrite_Key(out, DC_STR("schedules"));
            RestSchedules_List(CoreActor_Schedules(), out);
            continue;
        }

        if (i == 5)
        {
            JsonWrite_Key(out, DC_STR("sensors"));
            RestSensors_List(CoreActor_Model(), (uint32_t)Pl_MonotonicMs(), Pl_WallClockMs(), out);
            continue;
        }

        JsonWrite_Key(out, DcStr_Bounded(empty[i], 16));
        JsonWrite_ObjectBegin(out);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ObjectEnd(out);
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
