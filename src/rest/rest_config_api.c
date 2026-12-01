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
#include "rest_groups.h"
#include "rest_rules.h"
#include "rest_resourcelinks.h"
#include "rest_alarmsystems.h"
#include "rest_schedules.h"
#include "rest_lights.h"
#include "rest_sensors.h"
#include "u_sstream_ex.h"
#include "dc_time.h"
#include "rest_config_api.h"

#define REST_CONFIG_VERSION_MAX 32
#define REST_CONFIG_NAME "Phoscon-GW"   /* legacy's gateway name until one is set */

#define REST_CONFIG_DEVICE_NAME_MAX 32
#define REST_CONFIG_BRIDGE_ID_SIZE 17   /* 16 hex digits, and their end */
#define REST_CONFIG_FIRMWARE_SIZE 11    /* "0x" and 8 hex digits, and their end */

static uint16_t s_httpPort;
static char s_version[REST_CONFIG_VERSION_MAX];
static char s_deviceName[REST_CONFIG_DEVICE_NAME_MAX];

static void restConfigCopy(char *out, uint32_t cap, DcStr text)
{
    Dc_memset(out, 0, cap);

    if (text.length < cap)
        Dc_memcpy(out, text.text, text.length);
}

void RestConfigApi_Init(uint16_t httpPort, DcStr version, DcStr deviceName)
{
    s_httpPort = httpPort;
    restConfigCopy(s_version, sizeof(s_version), version);
    restConfigCopy(s_deviceName, sizeof(s_deviceName), deviceName);
}

/* deCONZ v2's gwBridgeId: the coordinator's IEEE address, the id kept in zll.db until the
   network is up, 0 while neither is known */
static uint64_t restConfigBridgeIdOf(const Model *model)
{
    if (model->coordinator != 0)
        return model->coordinator;

    return model->keptBridgeId;
}

/* the bridge id in hex, zeros while it is not known */
static DcStr restConfigBridgeId(const Model *model, char *out)
{
    U_SStream ss;

    U_sstream_init(&ss, out, REST_CONFIG_BRIDGE_ID_SIZE);
    U_sstream_put_hex_u64(&ss, restConfigBridgeIdOf(model), 16, 1);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

DC_STATIC_ASSERT(rest_config_uuid_sizes, MODEL_UUID_SIZE == DISCOVERY_SSDP_UUID_SIZE);

/* the uuid kept in zll.db, else one made of the bridge id */
static void restConfigUuid(const Model *model, char *out)
{
    if (model->keptUuid[0] == '\0')
    {
        DiscoverySsdp_UuidOf(restConfigBridgeIdOf(model), out);
        return;
    }

    Dc_memcpy(out, model->keptUuid, MODEL_UUID_SIZE);
    out[MODEL_UUID_SIZE - 1] = '\0';
}

void RestConfigApi_Identity(const Model *model, DiscoveryIdentity *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->bridgeId = restConfigBridgeIdOf(model);
    restConfigUuid(model, out->uuid);
    Dc_memcpy(out->name, REST_CONFIG_NAME, sizeof(REST_CONFIG_NAME));
    out->httpPort = s_httpPort;
}

/* deCONZ v2's fwversion, "0x" and 8 hex digits: phoscon_rcp's minor and patch in the first two
   octets, its major in the third, where deCONZ v2's firmware has its platform, the fourth 0;
   zeros until the radio's version is known */
static DcStr restConfigFirmware(const NetVersion *firmware, char *out)
{
    U_SStream ss;

    U_sstream_init(&ss, out, REST_CONFIG_FIRMWARE_SIZE);
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, (uint64_t)firmware->minor << 24 | (uint64_t)firmware->patch << 16 |
                                   (uint64_t)firmware->major << 8, 8, 0);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

void RestConfigApi_Basic(const RestReads *reads, JsonWrite *out)
{
    char bridgeId[REST_CONFIG_BRIDGE_ID_SIZE];
    DcStr version = DcStr_Bounded(s_version, sizeof(s_version));

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("apiversion"));
    JsonWrite_String(out, version);
    JsonWrite_Key(out, DC_STR("bridgeid"));
    JsonWrite_String(out, restConfigBridgeId(reads->state->model, bridgeId));
    JsonWrite_Key(out, DC_STR("datastoreversion"));
    JsonWrite_String(out, DC_STR("93"));
    JsonWrite_Key(out, DC_STR("devicename"));
    JsonWrite_String(out, DcStr_Bounded(s_deviceName, sizeof(s_deviceName)));
    JsonWrite_Key(out, DC_STR("factorynew"));
    JsonWrite_Bool(out, 0);
    JsonWrite_Key(out, DC_STR("modelid"));
    JsonWrite_String(out, DC_STR("deCONZ"));
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_STR(REST_CONFIG_NAME));
    JsonWrite_Key(out, DC_STR("replacesbridgeid"));
    JsonWrite_Null(out);
    JsonWrite_Key(out, DC_STR("starterkitid"));
    JsonWrite_String(out, DC_STR(""));
    JsonWrite_Key(out, DC_STR("swversion"));
    JsonWrite_String(out, version);
    JsonWrite_ObjectEnd(out);
}

/* GET /config, its keys in a QMap's order as deCONZ v2's: the WebSocket on the HTTP port, as p4
   serves both on one; the whitelist without its keys, which deCONZ v2 lists to any key's holder. */
static void restConfig(const RestReads *reads, JsonWrite *out)
{
    const NetInfo *network = &reads->state->devices->network;
    char uuid[MODEL_UUID_SIZE];
    char bridgeId[REST_CONFIG_BRIDGE_ID_SIZE];
    char firmware[REST_CONFIG_FIRMWARE_SIZE];
    char utc[DC_TIME_TEXT_LENGTH + 1];
    char local[DC_TIME_TEXT_LENGTH + 1];
    DcStr version = DcStr_Bounded(s_version, sizeof(s_version));

    /* deCONZ v2's UTC, localtime and timezone, the wall clock in UTC and in the zone's time */
    DcTime_UtcText(reads->wallMs, utc);
    DcTime_UtcText((uint64_t)((int64_t)reads->wallMs + (int64_t)reads->utcOffsetS * 1000), local);

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("UTC"));
    JsonWrite_String(out, DcStr_Bounded(utc, sizeof(utc)));
    JsonWrite_Key(out, DC_STR("apiversion"));
    JsonWrite_String(out, version);
    JsonWrite_Key(out, DC_STR("bridgeid"));
    JsonWrite_String(out, restConfigBridgeId(reads->state->model, bridgeId));
    JsonWrite_Key(out, DC_STR("datastoreversion"));
    JsonWrite_String(out, DC_STR("93"));
    JsonWrite_Key(out, DC_STR("devicename"));
    JsonWrite_String(out, DcStr_Bounded(s_deviceName, sizeof(s_deviceName)));
    JsonWrite_Key(out, DC_STR("factorynew"));
    JsonWrite_Bool(out, 0);
    JsonWrite_Key(out, DC_STR("fwversion"));
    JsonWrite_String(out, restConfigFirmware(&network->firmware, firmware));
    JsonWrite_Key(out, DC_STR("linkbutton"));
    JsonWrite_Bool(out, reads->isUnlocked);
    JsonWrite_Key(out, DC_STR("localtime"));
    JsonWrite_String(out, DcStr_Bounded(local, sizeof(local)));
    JsonWrite_Key(out, DC_STR("modelid"));
    JsonWrite_String(out, DC_STR("deCONZ"));
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_STR(REST_CONFIG_NAME));
    JsonWrite_Key(out, DC_STR("panid"));
    JsonWrite_UInt(out, network->panId);
    JsonWrite_Key(out, DC_STR("permitjoin"));
    JsonWrite_UInt(out, reads->permitLeftS);
    JsonWrite_Key(out, DC_STR("replacesbridgeid"));
    JsonWrite_Null(out);
    JsonWrite_Key(out, DC_STR("starterkitid"));
    JsonWrite_String(out, DC_STR(""));
    JsonWrite_Key(out, DC_STR("swversion"));
    JsonWrite_String(out, version);
    JsonWrite_Key(out, DC_STR("timezone"));
    JsonWrite_String(out, DcStr_Bounded(reads->timeZone, sizeof(reads->timeZone)));
    restConfigUuid(reads->state->model, uuid);
    JsonWrite_Key(out, DC_STR("uuid"));
    JsonWrite_String(out, DcStr_Bounded(uuid, sizeof(uuid)));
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

void RestConfigApi_FullState(const RestReads *reads, JsonWrite *out)
{
    /* in a QMap's order of the resources */
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("alarmsystems"));
    RestAlarmSystems_List(reads->state->alarm, out);
    JsonWrite_Key(out, DC_STR("config"));
    restConfig(reads, out);
    JsonWrite_Key(out, DC_STR("groups"));
    RestGroups_List(reads->state->model, out);
    JsonWrite_Key(out, DC_STR("lights"));
    RestLights_List(reads->state->model, out);
    JsonWrite_Key(out, DC_STR("resourcelinks"));
    RestResourceLinks_List(&reads->state->model->resourceLinks, out);
    JsonWrite_Key(out, DC_STR("rules"));
    RestRules_List(reads->state->rules, out);
    JsonWrite_Key(out, DC_STR("schedules"));
    RestSchedules_List(reads->state->schedules, out);
    JsonWrite_Key(out, DC_STR("sensors"));
    RestSensors_List(reads->state->model, reads->nowMs, reads->wallMs, out);
    JsonWrite_ObjectEnd(out);
}

void RestConfigApi_Get(const ApiRoute *route, const ApiStateFound *found, const RestReads *reads, JsonWrite *out)
{
    (void)route;
    (void)found;
    restConfig(reads, out);
}

RestCallResult RestConfigApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestConfigApi_Get);
}
