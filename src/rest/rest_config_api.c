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

#define REST_CONFIG_VERSION_MAX 32
#define REST_CONFIG_NAME "Phoscon-GW"   /* legacy's gateway name until one is set */

static uint16_t s_httpPort;
static char s_version[REST_CONFIG_VERSION_MAX];

/* What one PUT takes and answers; the REST thread's alone. */
static RuleActionWrite s_write;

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
    JsonWrite_Bool(out, CoreActor_IsUnlocked((uint32_t)Pl_MonotonicMs()));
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

    RuleAction_Config(&s_write, CoreActor_Model(), CoreActor_ActionSink(), call->body, call->bodyLength);
    RestApi_WriteAnswers(call->answer, &s_write);
    return REST_CALL_ANSWERED;
}
