/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* GET /config and GET /api/<key>'s full state as legacy's configToMap and getFullState write
   them, of a model, a network and the clocks of the call. */

#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "harness_rest.h"
#include "rest_config_api.h"
#include "dc_mem.h"

#define TEST_WALL_MS 1795867200000u         /* 2026-11-28 12:00:00 UTC */
#define TEST_COORDINATOR 0x00212EFFFF0012ABu

static Model s_model;
static Devices s_devices;
static Rules s_rules;
static Schedules s_schedules;
static AlarmSystem s_alarm;
static ApiState s_state = { .model = &s_model, .devices = &s_devices, .rules = &s_rules,
                                   .schedules = &s_schedules, .alarm = &s_alarm };
static RestReads s_reads = { .state = &s_state };
static ApiWrite s_write;
static HarnessRest s_rest = { .reads = &s_reads, .get = RestConfigApi_Get, .write = &s_write };
static char s_json[16384];

static void testInit(void)
{
    ModelSink sink;
    RuleSink ruleSink;
    ScheduleSink scheduleSink;
    AlarmSink alarmSink;

    Dc_memset(&sink, 0, sizeof(sink));
    Dc_memset(&ruleSink, 0, sizeof(ruleSink));
    Dc_memset(&scheduleSink, 0, sizeof(scheduleSink));
    Model_Init(&s_model, &sink, Harness_Atoms());
    Rules_Init(&s_rules, &ruleSink);
    Schedules_Init(&s_schedules, &scheduleSink);
    Dc_memset(&alarmSink, 0, sizeof(alarmSink));
    Alarm_Init(&s_alarm, &alarmSink);
    Alarm_Start(&s_alarm, ALARM_START_NEW, 0);
    s_model.coordinator = TEST_COORDINATOR;
    s_devices.network.panId = 0x4237;
    s_devices.network.channel = 12;
    s_devices.network.firmware.major = 0;
    s_devices.network.firmware.minor = 3;
    s_devices.network.firmware.patch = 1;
    RestConfigApi_Init(8080, DC_STR("2.27.0"), DC_STR("ConBee II"));
    s_reads.wallMs = TEST_WALL_MS;
    s_reads.utcOffsetS = 3600;
    Dc_memcpy(s_reads.timeZone, "Europe/Berlin", sizeof("Europe/Berlin"));
    s_reads.permitLeftS = 60;
    s_reads.isUnlocked = 1;
}

static void testConfig(void)
{
    CHECK(HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/config", "", 200, 0), "GET /config through the dispatch");
    CHECK(strstr(s_rest.json, "\"UTC\":\"2026-11-28T12:00:00\"") &&
              strstr(s_rest.json, "\"localtime\":\"2026-11-28T13:00:00\"") &&
              strstr(s_rest.json, "\"timezone\":\"Europe/Berlin\""),
          "the wall clock in UTC and in the zone's time, and the zone");
    CHECK(strstr(s_rest.json, "\"apiversion\":\"2.27.0\"") && strstr(s_rest.json, "\"swversion\":\"2.27.0\"") &&
              strstr(s_rest.json, "\"bridgeid\":\"00212EFFFF0012AB\"") &&
              strstr(s_rest.json, "\"websocketport\":8080"),
          "the version, the bridge's id of the coordinator, the WebSocket's port");
    CHECK(strstr(s_rest.json, "\"linkbutton\":true") && strstr(s_rest.json, "\"permitjoin\":60") &&
              strstr(s_rest.json, "\"panid\":16951") && strstr(s_rest.json, "\"zigbeechannel\":12"),
          "the gateway's windows and the network");

    CHECK(strstr(s_rest.json, "\"datastoreversion\":\"93\",\"devicename\":\"ConBee II\",\"factorynew\":false,"
                              "\"fwversion\":\"0x03010000\",\"linkbutton\":") != 0,
          "the radio's name, and its firmware's version as deCONZ v2 writes one: minor, patch, major, no platform");

    s_model.coordinator = 0;
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/config", "", 200, 0);
    CHECK(strstr(s_rest.json, "\"bridgeid\":\"0000000000000000\"") != 0, "no coordinator yet and none kept: zeros");
    s_model.keptBridgeId = 0x00212EFFFF0E212Eu;
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/config", "", 200, 0);
    CHECK(strstr(s_rest.json, "\"bridgeid\":\"00212EFFFF0E212E\"") != 0, "no coordinator yet: the id kept");
    s_model.coordinator = TEST_COORDINATOR;
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/config", "", 200, 0);
    CHECK(strstr(s_rest.json, "\"bridgeid\":\"00212EFFFF0012AB\"") != 0, "the coordinator's before the id kept");
    s_model.keptBridgeId = 0;

    Dc_memset(&s_devices.network.firmware, 0, sizeof(s_devices.network.firmware));
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/config", "", 200, 0);
    CHECK(strstr(s_rest.json, "\"fwversion\":\"0x00000000\"") != 0, "the firmware's version not known: zeros");
    s_devices.network.firmware.major = 1;
    s_devices.network.firmware.minor = 12;
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/config", "", 200, 0);
    CHECK(strstr(s_rest.json, "\"fwversion\":\"0x0c000100\"") != 0, "1.12.0: minor, patch, major, each its octet");
    s_devices.network.firmware.major = 0;
    s_devices.network.firmware.minor = 3;
    s_devices.network.firmware.patch = 1;
}

static void testBasic(void)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestConfigApi_Basic(&s_reads, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK &&
              strcmp(s_json, "{\"apiversion\":\"2.27.0\",\"bridgeid\":\"00212EFFFF0012AB\",\"datastoreversion\":\"93\","
                             "\"devicename\":\"ConBee II\",\"factorynew\":false,\"modelid\":\"deCONZ\","
                             "\"name\":\"Phoscon-GW\",\"replacesbridgeid\":null,\"starterkitid\":\"\","
                             "\"swversion\":\"2.27.0\"}") == 0,
          "the basic config: deCONZ v2's keys but mac, in a QMap's order; no UTC, no whitelist");
}

static void testFullState(void)
{
    static const char head[] = "{\"alarmsystems\":{\"1\":{\"config\":{\"armed_away_entry_delay\":120,"
                               "\"armed_away_exit_delay\":120,\"armed_away_trigger_duration\":120,"
                               "\"armed_night_entry_delay\":120,\"armed_night_exit_delay\":120,"
                               "\"armed_night_trigger_duration\":120,\"armed_stay_entry_delay\":120,"
                               "\"armed_stay_exit_delay\":120,\"armed_stay_trigger_duration\":120,"
                               "\"armmode\":\"disarmed\",\"configured\":false,\"disarmed_entry_delay\":0,"
                               "\"disarmed_exit_delay\":0},\"devices\":{},\"name\":\"default\","
                               "\"state\":{\"armstate\":\"disarmed\",\"seconds_remaining\":0}}},"
                               "\"config\":{\"UTC\":";
    ModelResourceLinkInput link;
    ModelResourceLinkRefusal refusal;
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestConfigApi_FullState(&s_reads, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strncmp(s_json, head, sizeof(head) - 1) == 0 &&
              strstr(s_json, "},\"groups\":{},\"lights\":{},\"resourcelinks\":{},\"rules\":{},\"schedules\":{},"
                             "\"sensors\":{}}") != 0,
          "the full state: each resource in a QMap's order, alarm system 1 first as deCONZ v2 writes it, empty ones as "
          "objects");

    Dc_memset(&link, 0, sizeof(link));
    link.name = DC_STR("\"n\"");
    (void)ModelResourceLinks_Make(&s_model.resourceLinks, &link, DC_STR("KEY"), &refusal);
    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestConfigApi_FullState(&s_reads, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK &&
              strstr(s_json, "\"resourcelinks\":{\"1\":{\"classid\":0,\"description\":\"\",\"links\":[],\"name\":"
                             "\"n\",\"owner\":\"KEY\",\"recycle\":false,\"type\":\"Link\"}},\"rules\":{}") != 0,
          "a resource link there: in the full state by its id, as GET /resourcelinks lists it");
}

/* what the discovery actor is told: the bridge id as /config tells it, the uuid kept, the name
   and the port */
static void testIdentity(void)
{
    DiscoveryIdentity identity;

    s_model.coordinator = 0;
    s_model.keptBridgeId = 0;
    RestConfigApi_Identity(&s_model, &identity);
    CHECK(identity.bridgeId == 0 && strcmp(identity.name, "Phoscon-GW") == 0 && identity.httpPort == 8080,
          "neither coordinator nor id kept: no bridge id; the name and the port");
    s_model.coordinator = TEST_COORDINATOR;
    RestConfigApi_Identity(&s_model, &identity);
    CHECK(strcmp(identity.uuid, "00212eff-ff00-8000-8000-0000000012ab") == 0, "no uuid kept: one made of the bridge id");
    s_model.coordinator = 0;
    s_model.keptBridgeId = 0x00212EFFFF0E212Eu;
    memcpy(s_model.keptUuid, "4238efb5-566d-481b-a0db-a9e972c9f4c3", MODEL_UUID_SIZE);
    RestConfigApi_Identity(&s_model, &identity);
    CHECK(identity.bridgeId == 0x00212EFFFF0E212Eu && strcmp(identity.uuid, "4238efb5-566d-481b-a0db-a9e972c9f4c3") == 0,
          "the id and the uuid kept");
    s_model.coordinator = TEST_COORDINATOR;
    RestConfigApi_Identity(&s_model, &identity);
    CHECK(identity.bridgeId == TEST_COORDINATOR, "the coordinator's before the id kept");
    (void)HarnessRest_Answers(&s_rest, HTTP_METHOD_GET, "/config", "", 200, 0);
    CHECK(strstr(s_rest.json, "\"timezone\":") && strstr(s_rest.json, "\"uuid\":\"4238efb5-566d-481b-a0db-a9e972c9f4c3\","
                                                            "\"websocketnotifyall\"") != 0,
          "/config tells the uuid kept, in its key's place");
    s_model.keptBridgeId = 0;
    s_model.keptUuid[0] = '\0';
}

int main(void)
{
    testInit();
    testConfig();
    testBasic();
    testFullState();
    testIdentity();
    return Harness_Finish("rest_config");
}
