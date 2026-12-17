/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_db: rows deCONZ v2 wrote, of the bench's LEDVANCE plug, read back as
   the model's interview would have them, and written back the same without a row more; the
   coordinator's row left out; a changed address updated in place; a new device written as
   deCONZ v2 writes one; names from deCONZ v2's older tables, a newer descriptor row of an
   endpoint over an older one, a mac that is no mac; then each table p4 shares with
   deCONZ v2, written as deCONZ v2 writes it and read as it reads it: devices and their
   items, groups and config/group, zcl_values, lights' and sensors' ids, scenes, schedules,
   resource links, the alarm system, config2, rules, virtual sensors, a node's place on the
   map in device_gui, and a device deleted. Only rows that hold no key. */

#include <string.h>
#include "harness.h"
#include "model_db.h"
#include "dc_mem.h"

#define TEST_PLUG 0xF0D1B8BE240AD56Au
#define TEST_BULB 0x000B57FFFE13053Fu

static ModelDbLoaded s_loaded;

/* zll.db's rows for the plug as deCONZ v2 left them on the bench, and the coordinator's */
static const char s_deconzV2Rows[] =
    "INSERT INTO devices (id, mac, timestamp, nwk) VALUES (1, '00:21:2e:ff:ff:0e:21:2e', 1794571063, 0);"
    "INSERT INTO devices (id, mac, timestamp, nwk) VALUES (5, 'f0:d1:b8:be:24:0a:d5:6a', 1794676427, 46861);"
    "INSERT INTO device_descriptors (device_id, endpoint, type, data, timestamp) VALUES "
    "(5, 0, 2, X'01408E89114A9401002A940100', 1794676427),"
    "(5, 1, 4, X'0104010A01010A00000300040005000600050B040B020710FC07FC041900000401040604', 1794676427),"
    "(5, 242, 4, X'F2E0A161000000012100', 1794676427);"
    "INSERT INTO sub_devices (id, uniqueid, device_id, timestamp) VALUES "
    "(2, 'f0:d1:b8:be:24:0a:d5:6a-01', 5, 1794676427), (3, 'f0:d1:b8:be:24:0a:d5:6a-01-0702', 5, 1794676427);"
    "INSERT INTO resource_items (sub_device_id, item, value, source, timestamp) VALUES "
    "(2, 'attr/manufacturername', 'LEDVANCE', 'dev', 1794676427), (2, 'attr/modelid', 'PLUG EU EM T', 'dev', 1794676427),"
    "(3, 'attr/manufacturername', 'LEDVANCE', 'dev', 1794676427), (3, 'attr/modelid', 'PLUG EU EM T', 'dev', 1794676427),"
    "(2, 'state/on', 'true', 'dev', 1794704316), (2, 'config/on/startup', '255', 'dev', 1794677202),"
    "(2, 'attr/lastannounced', '2026-11-14T17:13:47Z', 'dev', 1794707198), (3, 'state/consumption', 1, 'dev', 1794685508);";

static int64_t testCount(SqlDb *db, const char *sql)
{
    SqlStatement *statement;
    int64_t count = -1;

    if (Sql_Prepare(db, sql, &statement) != DC_OK)
        return -1;

    if (Sql_Step(statement) == SQL_STEP_ROW)
        count = Sql_ColumnInt64(statement, 0);

    Sql_Finalize(statement);
    return count;
}

static const ModelDbDevice *testKept(uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < s_loaded.count; i++)
    {
        if (s_loaded.devices[i].ieee == ieee)
            return &s_loaded.devices[i];
    }

    return 0;
}

static void testDeconzV2Rows(SqlDb *db)
{
    static const uint8_t endpoint1[] = {0x01, 0x04, 0x01, 0x0a, 0x01, 0x01, 0x0a, 0x00, 0x00, 0x03, 0x00, 0x04,
                                        0x00, 0x05, 0x00, 0x06, 0x00, 0x05, 0x0b, 0x04, 0x0b, 0x02, 0x07, 0x10,
                                        0xfc, 0x07, 0xfc, 0x04, 0x19, 0x00, 0x00, 0x04, 0x01, 0x04, 0x06, 0x04};
    const ModelDbDevice *plug;
    uint8_t data[160];
    uint32_t length = 0;

    CHECK(ModelDb_Create(db) == DC_OK && Sql_Exec(db, s_deconzV2Rows) == DC_OK, "deCONZ v2's tables hold the plug");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.count == 1 && s_loaded.unreadable == 0,
          "one device read back: the coordinator's own row, at address 0, is none");
    plug = testKept(TEST_PLUG);
    CHECK(plug && plug->networkAddress == 46861 && plug->hasNodeDesc && ZdpCodec_ManufacturerCode(plug->nodeDesc) == 0x1189,
          "the plug at its address, its node descriptor naming LEDVANCE's code");

    if (!plug)
        return;

    CHECK(plug->simpleCount == 2 && plug->simple[0].endpoint == 0x01 && plug->simple[0].profileId == 0x0104 &&
          plug->simple[0].deviceId == 0x010a && plug->simple[0].inputCount == 10 && plug->simple[0].outputCount == 4 &&
          plug->simple[1].endpoint == 0xf2 && plug->simple[1].profileId == 0xa1e0,
          "both simple descriptors, as the interview reads them off the air");
    length = ZdpCodec_PutSimpleBody(&plug->simple[0], data, sizeof(data));
    CHECK(length == sizeof(endpoint1) && Dc_memcmp(data, endpoint1, length) == 0,
          "written again, endpoint 1's is the octets deCONZ v2 wrote");
    CHECK(Dc_streq(DC_TEXT_GET(plug->manufacturer).text, "LEDVANCE") && Dc_streq(DC_TEXT_GET(plug->model).text, "PLUG EU EM T"),
          "its manufacturer and model from its sub-devices' items");
    CHECK(plug->itemCount == 8 && plug->items == &s_loaded.items[0] && s_loaded.itemCount == 8,
          "and every item row of its sub-devices, in the read's pool");
    CHECK(plug->itemCount == 8 && Dc_streq(DC_TEXT_GET(plug->items[4].name).text, "state/on") &&
          Dc_streq(DC_TEXT_GET(plug->items[4].value).text, "true") && plug->items[4].timestampS == 1794704316 &&
          plug->items[4].endpoint == 0x01 && !plug->items[4].hasCluster,
          "each as text with its time and its sub-device, ordered by sub-device and name");
    CHECK(plug->itemCount == 8 && Dc_streq(DC_TEXT_GET(plug->items[7].name).text, "state/consumption") &&
          Dc_streq(DC_TEXT_GET(plug->items[7].value).text, "1") && plug->items[7].hasCluster &&
          plug->items[7].cluster == 0x0702, "a value kept as a number read as its text, of the metering sub-device");
}

/* Items written as deCONZ v2's DB_StoreSubDeviceItem writes them, its row replaced, and read back. */
static void testItemsWritten(SqlDb *db)
{
    static ModelDbItems items;
    const ModelDbDevice *plug;

    Dc_memset(&items, 0, sizeof(items));
    items.ieee = TEST_PLUG;
    items.count = 2;
    items.items[0].endpoint = 0x01;
    items.items[0].timestampS = 1794800000;
    (void)DC_TEXT_SET(items.items[0].name, DC_STR("state/on"));
    (void)DC_TEXT_SET(items.items[0].value, DC_STR("false"));
    items.items[1].endpoint = 0x01;
    items.items[1].hasCluster = 1;
    items.items[1].cluster = 0x0b04;
    items.items[1].timestampS = 1794800001;
    (void)DC_TEXT_SET(items.items[1].name, DC_STR("state/power"));
    (void)DC_TEXT_SET(items.items[1].value, DC_STR("40"));
    CHECK(ModelDb_WriteItems(db, &items) == DC_OK &&
          testCount(db, "SELECT count(*) FROM resource_items WHERE item = 'state/on'") == 1 &&
          testCount(db, "SELECT timestamp FROM resource_items WHERE item = 'state/on' AND value = 'false' AND "
                        "source = 'dev'") == 1794800000,
          "an item's row replaced, its value as text, source dev, its time");
    CHECK(testCount(db, "SELECT count(*) FROM resource_items WHERE item = 'state/power'") == 0,
          "none for a sub-device not kept: the power one has no sub_devices row");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && (plug = testKept(TEST_PLUG)) != 0 && plug->itemCount == 8,
          "read back with the others");
}

static void testWriteBack(SqlDb *db)
{
    ModelDbDevice plug;
    int64_t stamp;

    plug = *testKept(TEST_PLUG);
    plug.subCount = 2;
    plug.subs[0].endpoint = 0x01;
    plug.subs[1].endpoint = 0x01;
    plug.subs[1].hasCluster = 1;
    plug.subs[1].cluster = 0x0702;
    CHECK(ModelDb_Write(db, &plug) == DC_OK, "the plug is written back");
    CHECK(testCount(db, "SELECT count(*) FROM devices") == 2 && testCount(db, "SELECT count(*) FROM device_descriptors") == 3 &&
          testCount(db, "SELECT count(*) FROM sub_devices") == 2 &&
          testCount(db, "SELECT count(*) FROM resource_items WHERE item IN ('attr/manufacturername', 'attr/modelid')") == 4,
          "without a row more");
    CHECK(testCount(db, "SELECT count(*) FROM device_descriptors WHERE timestamp != 1794676427") == 0 &&
          testCount(db, "SELECT count(*) FROM resource_items WHERE item IN ('attr/manufacturername', 'attr/modelid') "
                        "AND timestamp != 1794676427") == 0,
          "and none touched: each holds the same");

    plug.networkAddress = 0x1ff6;
    plug.subCount = 3;
    plug.subs[2].endpoint = 0x01;
    plug.subs[2].hasCluster = 1;
    plug.subs[2].cluster = 0x0b04;
    CHECK(ModelDb_Write(db, &plug) == DC_OK &&
          testCount(db, "SELECT nwk FROM devices WHERE mac = 'f0:d1:b8:be:24:0a:d5:6a'") == 0x1ff6 &&
          testCount(db, "SELECT timestamp FROM devices WHERE mac = 'f0:d1:b8:be:24:0a:d5:6a'") == 1794676427,
          "at a new address: the row's address updated, its time kept, as deCONZ v2's pushDeviceDb");
    CHECK(testCount(db, "SELECT count(*) FROM sub_devices WHERE uniqueid = 'f0:d1:b8:be:24:0a:d5:6a-01-0b04'") == 1 &&
          testCount(db, "SELECT count(*) FROM resource_items WHERE item IN ('attr/manufacturername', 'attr/modelid')") == 6,
          "a third sub-device and its two items added");

    plug.simple[1].deviceId = 0x0066;
    CHECK(ModelDb_Write(db, &plug) == DC_OK && testCount(db, "SELECT count(*) FROM device_descriptors") == 3 &&
          testCount(db, "SELECT count(*) FROM device_descriptors WHERE endpoint = 242 AND timestamp != 1794676427") == 1,
          "a changed descriptor is updated in place, its time the clock's");
    stamp = testCount(db, "SELECT timestamp FROM device_descriptors WHERE endpoint = 242");
    CHECK(stamp > 1794676427, "a time of the clock, in seconds since the epoch");
}

static void testNewDevice(SqlDb *db)
{
    const ModelDbDevice *bulb;
    ModelDbDevice device;

    Dc_memset(&device, 0, sizeof(device));
    device.ieee = TEST_BULB;
    device.networkAddress = 15153;
    device.hasNodeDesc = 1;
    device.nodeDesc[3] = 0x7c;
    device.nodeDesc[4] = 0x11;
    device.simpleCount = 1;
    device.simple[0].endpoint = 0x01;
    device.simple[0].profileId = 0x0104;
    device.simple[0].deviceId = 0x010c;
    device.simple[0].inputCount = 2;
    device.simple[0].inputClusters[0] = 0x0000;
    device.simple[0].inputClusters[1] = 0x0006;
    (void)DC_TEXT_SET(device.manufacturer, DC_STR("IKEA of Sweden"));
    (void)DC_TEXT_SET(device.model, DC_STR("TRADFRI bulb E14 WS opal 400lm"));
    device.subCount = 1;
    device.subs[0].endpoint = 0x01;
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
          testCount(db, "SELECT count(*) FROM devices WHERE mac = '00:0b:57:ff:fe:13:05:3f' AND timestamp > 0") == 1,
          "a new device: its row, the mac as deCONZ v2 writes it, its time the clock's");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.count == 2, "read back beside the plug");
    bulb = testKept(TEST_BULB);
    CHECK(bulb && bulb->networkAddress == 15153 && ZdpCodec_ManufacturerCode(bulb->nodeDesc) == 0x117c &&
          bulb->simpleCount == 1 && bulb->simple[0].deviceId == 0x010c && bulb->simple[0].inputClusters[1] == 0x0006 &&
          Dc_streq(DC_TEXT_GET(bulb->model).text, "TRADFRI bulb E14 WS opal 400lm"), "as it was written");
}

static void testOlderTables(SqlDb *db)
{
    const ModelDbDevice *sensor;
    const ModelDbDevice *light;

    CHECK(Sql_Exec(db, "CREATE TABLE IF NOT EXISTS nodes (mac TEXT PRIMARY KEY, id TEXT, state TEXT, name TEXT, groups TEXT, "
                       "endpoint TEXT, modelid TEXT, manufacturername TEXT, swbuildid TEXT, ritems TEXT);"
                       "CREATE TABLE IF NOT EXISTS sensors (sid TEXT PRIMARY KEY, name TEXT, type TEXT, modelid TEXT, "
                       "manufacturername TEXT, uniqueid TEXT, swversion TEXT, state TEXT, config TEXT, "
                       "fingerprint TEXT, deletedState TEXT, mode TEXT, lastseen TEXT, lastannounced TEXT);"
                       "INSERT INTO devices (id, mac, timestamp, nwk) VALUES (7, '00:15:8d:00:01:0f:fd:66', 1, 40166),"
                       "(8, '00:0d:6f:ff:fe:9f:7f:52', 1, 17391), (9, 'not a mac', 1, 5);"
                       "INSERT INTO sensors (sid, modelid, manufacturername, uniqueid) VALUES "
                       "('2', 'lumi.sensor_ht', 'LUMI', '00:15:8d:00:01:0f:fd:66-01-0402');"
                       "INSERT INTO nodes (mac, modelid, manufacturername) VALUES "
                       "('00:0d:6f:ff:fe:9f:7f:52-01', 'TRADFRI signal repeater', 'IKEA of Sweden');"
                       "INSERT INTO device_descriptors (device_id, endpoint, type, data, timestamp) VALUES "
                       "(8, 1, 4, X'0104010A010101000000', 1), (8, 1, 4, X'01040108010101000000', 2);") == DC_OK,
          "deCONZ v2's older tables, and a device with two rows of one endpoint");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.count == 4 && s_loaded.unreadable == 1,
          "four devices; the row whose mac is no mac is left out and counted");
    sensor = testKept(0x00158D00010FFD66u);
    light = testKept(0x000D6FFFFE9F7F52u);
    CHECK(sensor && Dc_streq(DC_TEXT_GET(sensor->manufacturer).text, "LUMI") && Dc_streq(DC_TEXT_GET(sensor->model).text, "lumi.sensor_ht") &&
          !sensor->hasNodeDesc && sensor->simpleCount == 0, "the sensor's names from the sensors table, no descriptors");
    CHECK(light && Dc_streq(DC_TEXT_GET(light->model).text, "TRADFRI signal repeater") && light->simpleCount == 1 &&
          light->simple[0].deviceId == 0x0108, "the repeater's from the nodes table, its newer descriptor row taken");
}

/* A dimmer's group, written as deCONZ v2's saveDb writes one, beside groups deCONZ v2 left. */
static void testGroups(SqlDb *db)
{
    const ModelDbDevice *dimmer = 0;
    ModelDbDevice device;
    uint32_t i;
    int isFound = 0;

    CHECK(Sql_Exec(db, "INSERT INTO groups (gid, name, state, mids, devicemembership, lightsequence, hidden, type, "
                       "class, uniqueid) VALUES ('0xFFF0', 'All', 'normal', '', '', '', 'false', 'LightGroup', 'Other', ''),"
                       "('0x4E21', 'Gone', 'deleted', '', '', '', 'false', 'LightGroup', 'Other', ''),"
                       "('0xZZZZ', 'Bad', 'normal', '', '', '', 'false', 'LightGroup', 'Other', ''),"
                       "('0x4E22', '', 'normal', '', '', '', 'false', 'LightGroup', 'Other', '');") == DC_OK,
          "deCONZ v2's groups: All, a deleted one, one with no gid, one with no name");
    Dc_memset(&device, 0, sizeof(device));
    device.ieee = 0x000B57FFFE2A1B3Cu;
    device.networkAddress = 0x5a5a;
    device.hasNodeDesc = 1;
    device.subCount = 1;
    device.subs[0].endpoint = 0x01;
    device.subs[0].hasCluster = 1;
    device.subs[0].cluster = 0x1000;
    (void)DC_TEXT_SET(device.subs[0].configGroup, DC_STR("20000"));
    device.groupCount = 1;
    device.groups[0].address = 20000;
    (void)DC_TEXT_SET(device.groups[0].uniqueId, DC_STR("00:0b:57:ff:fe:2a:1b:3c"));
    (void)DC_TEXT_SET(device.groups[0].name, DC_STR("RODRET Dimmer 0"));
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
          testCount(db, "SELECT count(*) FROM groups WHERE gid = '0x4E20' AND name = 'RODRET Dimmer 0' AND "
                        "state = 'normal' AND hidden = 'false' AND type = 'LightGroup' AND class = 'Other' AND "
                        "uniqueid = '00:0b:57:ff:fe:2a:1b:3c' AND devicemembership = ''") == 1,
          "its group: a row as deCONZ v2's, gid in hex, no device membership");
    CHECK(testCount(db, "SELECT count(*) FROM resource_items r JOIN sub_devices s ON s.id = r.sub_device_id WHERE "
                        "s.uniqueid = '00:0b:57:ff:fe:2a:1b:3c-01-1000' AND r.item = 'config/group' AND "
                        "r.value = '20000'") == 1, "and its sub-device's config/group, the group's id in decimal");
    CHECK(Sql_Exec(db, "UPDATE groups SET mids = '1', devicemembership = '7' WHERE gid = '0x4E20'") == DC_OK &&
          ModelDb_Write(db, &device) == DC_OK &&
          testCount(db, "SELECT count(*) FROM groups WHERE gid = '0x4E20' AND devicemembership = '7' AND mids = '1'") == 1 &&
          testCount(db, "SELECT count(*) FROM groups") == 5,
          "written again: no row more, deCONZ v2's columns as it left them");

    /* a deleted row at the gid of a group p4 made, as deCONZ v2 leaves one: written as its REPLACE would */
    device.groups[0].address = 0x4e21;
    (void)DC_TEXT_SET(device.groups[0].uniqueId, DC_STR("00:0b:57:ff:fe:2a:1b:3c-1"));
    (void)DC_TEXT_SET(device.groups[0].name, DC_STR("RODRET Dimmer 1"));
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
          testCount(db, "SELECT count(*) FROM groups WHERE gid = '0x4E21' AND state = 'normal' AND "
                        "name = 'RODRET Dimmer 1' AND uniqueid = '00:0b:57:ff:fe:2a:1b:3c-1'") == 1,
          "a deleted row at a gid p4 made a group at comes back normal, with p4's name and uniqueid");
    CHECK(Sql_Exec(db, "UPDATE groups SET state = 'deleted' WHERE gid = '0x4E21'") == DC_OK, "deleted again");

    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.groupCount == 3 && s_loaded.unreadable == 3,
          "read back: All, the deleted one and the dimmer's; the two deCONZ v2 would not load are counted");

    for (i = 0; i < s_loaded.groupCount; i++)
    {
        if (s_loaded.groups[i].address == 0x4e21)
            isFound = s_loaded.groups[i].isDeleted;

        if (s_loaded.groups[i].address == 0xfff0)
            isFound = isFound && Dc_streq(DC_TEXT_GET(s_loaded.groups[i].name).text, "All");
    }

    CHECK(isFound, "a deleted group is read as deleted");
    dimmer = testKept(0x000B57FFFE2A1B3Cu);
    CHECK(dimmer && dimmer->subCount == 1 && dimmer->subs[0].endpoint == 0x01 && dimmer->subs[0].hasCluster &&
          dimmer->subs[0].cluster == 0x1000 && Dc_streq(DC_TEXT_GET(dimmer->subs[0].configGroup).text, "20000"),
          "and the dimmer's config/group with its sub-device");
}

/* The network's own tables name nodes no devices row does: their IEEE addresses alone. */
static void testNetworkNodes(SqlDb *db)
{
    CHECK(Sql_Exec(db, "CREATE TABLE net_child (net INTEGER, idx INTEGER, ieee INTEGER, nwk INTEGER);"
                       "CREATE TABLE net_keypair (net INTEGER, idx INTEGER, ieee INTEGER, short INTEGER);"
                       "INSERT INTO net_child VALUES (0, 0, 1188188167815380838, 1), (0, 1, 1206960693713720160, 2);"
                       "INSERT INTO net_keypair VALUES (0, 0, 0, 0), (0, 1, 1206960693713720160, 2), "
                       "(0, 2, 346985566227570560, 3);") == DC_OK,
          "the network's children and link-key holders, as zigbee_state_db keeps them");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.nodeCount == 3 && s_loaded.nodesDropped == 0,
          "three nodes read: one named twice counted once, the empty slot's 0 left out");
}

/* A zone type the interview read, written as deCONZ v2's DB_StoreZclValue writes one: a row
   when the last of its endpoint differs, none when it holds the same, none for 0 or for a
   value not read in the run. */
static void testZclValuesWritten(SqlDb *db)
{
    ModelDbDevice sensor;
    const ModelDbDevice *read;
    int64_t before = testCount(db, "SELECT count(*) FROM zcl_values");

    sensor = *testKept(0x00158D00010FFD66u);
    sensor.zoneType = 0x002b;
    sensor.otaVersion = 7;
    CHECK(ModelDb_Write(db, &sensor) == DC_OK && testCount(db, "SELECT count(*) FROM zcl_values") == before,
          "values not read in this run are not written");
    sensor.zoneTypeEndpoint = 1;
    CHECK(ModelDb_Write(db, &sensor) == DC_OK && testCount(db, "SELECT count(*) FROM zcl_values") == before + 1 &&
          testCount(db, "SELECT data FROM zcl_values ORDER BY id DESC LIMIT 1") == 0x002b,
          "a zone type read is a new row, the last of its endpoint holding another");
    CHECK(ModelDb_Write(db, &sensor) == DC_OK && testCount(db, "SELECT count(*) FROM zcl_values") == before + 1,
          "written again, it holds the same: no row");
    sensor.zoneType = 0;
    CHECK(ModelDb_Write(db, &sensor) == DC_OK && testCount(db, "SELECT count(*) FROM zcl_values") == before + 1,
          "0 is never written: deCONZ v2's load would take it for none");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && (read = testKept(0x00158D00010FFD66u)) != 0 &&
          read->zoneType == 0x002b && read->hasZoneType, "and read back, it is the device's zone type");
    CHECK(testCount(db, "SELECT count(*) FROM dev_resource_items WHERE device_id = 7 AND item = 'attr/zonetype' AND "
                        "value = '43' AND timestamp > 1000000000000") == 1,
          "written as the device's own item too, in decimal, its time in milliseconds");

    sensor.otaVersion = 0x23079630;
    sensor.otaVersionEndpoint = 1;
    CHECK(ModelDb_Write(db, &sensor) == DC_OK &&
          testCount(db, "SELECT value FROM dev_resource_items WHERE device_id = 7 AND item = 'attr/otaversion'") ==
              0x23079630 &&
          testCount(db, "SELECT data FROM zcl_values WHERE device_id = 7 AND cluster = 25 ORDER BY id DESC LIMIT 1") ==
              0x23079630, "an OTA version taken in the run, in both tables");

    /* dev_resource_items first: zcl_values only where it has none, or one that is no integer */
    CHECK(Sql_Exec(db, "UPDATE dev_resource_items SET value = '44' WHERE device_id = 7 AND item = 'attr/zonetype';"
                       "UPDATE dev_resource_items SET value = 'x' WHERE device_id = 7 AND item = 'attr/otaversion';") ==
              DC_OK && ModelDb_Read(db, &s_loaded) == DC_OK && (read = testKept(0x00158D00010FFD66u)) != 0 &&
              read->zoneType == 44 && read->otaVersion == 0x23079630 && !read->hasOtaVersion,
          "the device's own items win over zcl_values, which stands in for one that is no integer");
}

/* zcl_values, as deCONZ v2's DB_LoadZclValue reads it for a device's attr/otaversion and
   attr/zonetype: of any endpoint, the last row's value, none when it is 0, and none when a
   row is no integer, which fails deCONZ v2's load. */
static void testZclValues(SqlDb *db)
{
    const ModelDbDevice *plug;
    const ModelDbDevice *sensor;

    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && (plug = testKept(TEST_PLUG)) != 0 && plug->otaVersion == 0 &&
          plug->zoneType == 0, "no zcl_values rows: no OTA version and no zone type");
    CHECK(Sql_Exec(db, "INSERT INTO zcl_values (device_id, endpoint, cluster, attribute, data, timestamp) VALUES "
                       "(5, 1, 25, 2, 100, 1), (5, 2, 25, 2, 587757105, 2), (5, 1, 1280, 1, 40, 3), "
                       "(5, 1, 1280, 1, 'abc', 4), (5, 1, 25, 3, 7, 5), (5, 1, 6, 2, 9, 6), "
                       "(7, 1, 25, 2, 5, 7), (7, 1, 25, 2, 0, 8), (7, 1, 1280, 1, 40, 9);") == DC_OK,
          "rows in deCONZ v2's zcl_values, which the keep makes in its schema where a file has none");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK, "read again");
    plug = testKept(TEST_PLUG);
    sensor = testKept(0x00158D00010FFD66u);
    CHECK(plug && plug->otaVersion == 587757105, "the OTA version is the last row's, of any endpoint");
    CHECK(plug && plug->zoneType == 0, "a zone type none of whose rows may be no integer");
    CHECK(sensor && sensor->otaVersion == 0 && sensor->zoneType == 40,
          "a last row of 0 is none, and the zone type is read");
    testZclValuesWritten(db);
}

/* deCONZ v2's lights in nodes: a row's id and name read by its uniqueid, every row's id
   counted, a deleted one's too; a light's row written where none is, never one there
   replaced but its name made the light's, and a deleted one taken back. */
static void testLights(SqlDb *db)
{
    const ModelRestId *light;
    ModelDbDevice device;

    CHECK(Sql_Exec(db, "INSERT INTO nodes (mac, id, state, name, endpoint, ritems) VALUES "
                       "('00:0b:57:ff:fe:13:05:3f-01', '3', 'normal', 'Desk', '1', '{\"kept\":1}'),"
                       "('00:0b:57:ff:fe:aa:bb:cc-01', '1', 'deleted', 'Gone', '1', ''),"
                       "('00:0b:57:ff:fe:aa:bb:cd-01', 'x', 'normal', 'No id', '1', '');") == DC_OK,
          "deCONZ v2's rows: a light, a deleted one, one of no id");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK, "read");

    light = ModelRestIds_ById(&s_loaded.lights, 3);
    CHECK(light && light->ieee == TEST_BULB && light->endpoint == 0x01 && !light->hasCluster &&
          Dc_streq(DC_TEXT_GET(light->name).text, "Desk"), "the light by its uniqueid, its id and name");
    CHECK(!ModelRestIds_ById(&s_loaded.lights, 1) && (s_loaded.lights.used[0] & 0x0a) == 0x0a,
          "the deleted row is no light, its id taken all the same");

    Dc_memset(&device, 0, sizeof(device));
    device.ieee = TEST_BULB;
    device.networkAddress = 15153;
    (void)DC_TEXT_SET(device.manufacturer, DC_STR("IKEA of Sweden"));
    (void)DC_TEXT_SET(device.model, DC_STR("TRADFRI bulb E14 WS opal 400lm"));
    device.restIdCount = 2;
    device.restIds[0].isLight = 1;
    device.restIds[0].entry = *light;
    (void)DC_TEXT_SET(device.restIds[0].entry.name, DC_STR("Renamed"));
    device.restIds[1].isLight = 1;
    device.restIds[1].entry.endpoint = 0x02;
    device.restIds[1].entry.id = 2;
    (void)DC_TEXT_SET(device.restIds[1].entry.name, DC_STR("Dimmable light 2"));
    CHECK(ModelDb_Write(db, &device) == DC_OK, "written");
    CHECK(testCount(db, "SELECT count(*) FROM nodes WHERE mac = '00:0b:57:ff:fe:13:05:3f-01' AND name = 'Renamed' "
                        "AND ritems = '{\"kept\":1}'") == 1,
          "a row there is not replaced, but its name is the light's, as a rename leaves it");
    CHECK(testCount(db, "SELECT count(*) FROM nodes WHERE mac = '00:0b:57:ff:fe:13:05:3f-02' AND id = '2' AND "
                        "state = 'normal' AND name = 'Dimmable light 2' AND endpoint = '2' AND "
                        "modelid = 'TRADFRI bulb E14 WS opal 400lm' AND manufacturername = 'IKEA of Sweden'") == 1,
          "a new light's row as deCONZ v2's saveDb writes one");
    CHECK(Sql_Exec(db, "CREATE TEMP TRIGGER test_name_written AFTER UPDATE OF name ON nodes BEGIN "
                           "UPDATE nodes SET ritems = 'rewritten' WHERE mac = new.mac; END") == DC_OK &&
              ModelDb_Write(db, &device) == DC_OK &&
              testCount(db, "SELECT count(*) FROM nodes WHERE ritems = 'rewritten'") == 0 &&
              Sql_Exec(db, "DROP TRIGGER test_name_written") == DC_OK,
          "a name the row holds already: the row not written again");
    (void)DC_TEXT_SET(device.restIds[0].entry.name, DC_STR(""));
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
              testCount(db, "SELECT count(*) FROM nodes WHERE mac = '00:0b:57:ff:fe:13:05:3f-01' AND "
                            "name = 'Renamed'") == 1,
          "a light of no name leaves its row's");

    Dc_memset(&device, 0, sizeof(device));
    device.ieee = 0x000B57FFFEAABBCCu;
    device.networkAddress = 4660;
    device.restIdCount = 1;
    device.restIds[0].isLight = 1;
    device.restIds[0].entry.endpoint = 0x01;
    device.restIds[0].entry.id = 4;
    (void)DC_TEXT_SET(device.restIds[0].entry.name, DC_STR("Back"));
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
          testCount(db, "SELECT count(*) FROM nodes WHERE mac = '00:0b:57:ff:fe:aa:bb:cc-01' AND id = '4' AND "
                        "state = 'normal' AND name = 'Back'") == 1,
          "a deleted row taken back by the light that came again, at its new id");

    device.restIds[0].entry.groups[0] = 5;
    device.restIds[0].entry.groups[1] = 20000;
    device.restIds[0].entry.groupCount = 2;
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
          testCount(db, "SELECT count(*) FROM nodes WHERE mac = '00:0b:57:ff:fe:aa:bb:cc-01' AND groups IS NULL") == 1,
          "its groups not changed in this run: the row's left as it is");
    device.restIds[0].entry.isGroupsChanged = 1;
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
          testCount(db, "SELECT count(*) FROM nodes WHERE mac = '00:0b:57:ff:fe:aa:bb:cc-01' AND groups = '5,20000'") == 1,
          "changed: written as deCONZ v2's saveDb lists them, decimal ids");
}

/* a scene's row as deCONZ v2's saveDb writes one: read, written back the same text; deleted with
   its group */
static void testSceneRows(SqlDb *db)
{
    static const char ct[] = "[{\"bri\":200,\"cl\":false,\"clTime\":0,\"cm\":\"ct\",\"ct\":383,\"lid\":\"5\","
                             "\"on\":true,\"tt\":10,\"x\":0,\"y\":0},{\"bri\":12,\"cm\":\"none\",\"lid\":\"4\","
                             "\"on\":false,\"tt\":10}]";
    static const char hs[] = "[{\"bri\":254,\"cl\":false,\"clTime\":15,\"cm\":\"hs\",\"ehue\":8000,\"lid\":\"8\","
                             "\"on\":true,\"sat\":200,\"tt\":10,\"x\":20000,\"y\":21000}]";
    char lights[512];
    ModelScene *scene;
    SqlStatement *statement;
    int isSame = 0;

    CHECK(Sql_Exec(db, "DELETE FROM scenes") == DC_OK, "no scenes");
    Sql_Prepare(db, "INSERT INTO scenes (gsid, gid, sid, name, transitiontime, lights) VALUES ('0x002A03', '0x002A', "
                    "'0x03', 'Evening', '10', ?1), ('0x002A0B', '0x002A', '0x0B', 'Party', '25', ?2)",
                &statement);
    Sql_BindText(statement, 1, ct);
    Sql_BindText(statement, 2, hs);
    CHECK(Sql_Step(statement) == SQL_STEP_DONE, "two scenes written in deCONZ v2's text");
    Sql_Finalize(statement);
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK, "read");
    scene = ModelScenes_Find(&s_loaded.scenes, 0x2a, 3);
    CHECK(scene && Dc_streq(DC_TEXT_GET(scene->name).text, "Evening") && scene->tt == 10 && scene->lightCount == 2 &&
              scene->lights[0].lightId == 5 && scene->lights[0].on && scene->lights[0].bri == 200 &&
              scene->lights[0].ct == 383 && Dc_streq(scene->lights[0].colormode, "ct") &&
              scene->lights[1].lightId == 4 && !scene->lights[1].on && Dc_streq(scene->lights[1].colormode, "none"),
          "its group, id, name, transition time and lights, as jsonToLights reads them");
    CHECK(ModelDb_SceneLights(scene, lights, sizeof(lights)) > 0 && Dc_streq(lights, ct),
          "its lights written as lightsToString writes them: the same text");
    scene = ModelScenes_Find(&s_loaded.scenes, 0x2a, 11);
    CHECK(scene && scene->tt == 25 && ModelDb_SceneLights(scene, lights, sizeof(lights)) > 0 && Dc_streq(lights, hs),
          "a colour light's, hue and saturation, the same text");

    (void)DC_TEXT_SET(scene->name, DC_STR("Dance"));
    CHECK(ModelDb_WriteScene(db, scene) == DC_OK &&
              testCount(db, "SELECT count(*) FROM scenes WHERE gsid = '0x002A0B' AND gid = '0x002A' AND sid = '0x0B' "
                            "AND name = 'Dance' AND transitiontime = '25'") == 1 &&
              testCount(db, "SELECT count(*) FROM scenes") == 2,
          "written back: deCONZ v2's gsid, gid and sid, its row replaced");

    if (Sql_Prepare(db, "SELECT lights FROM scenes WHERE gsid = '0x002A0B'", &statement) == DC_OK)
    {
        isSame = Sql_Step(statement) == SQL_STEP_ROW && Sql_ColumnText(statement, 0, lights, sizeof(lights)) > 0 &&
                 Dc_streq(lights, hs);
        Sql_Finalize(statement);
    }

    CHECK(isSame, "its lights as they were");
    scene->isDeleted = 1;
    CHECK(ModelDb_WriteScene(db, scene) == DC_OK && testCount(db, "SELECT count(*) FROM scenes") == 1,
          "a deleted scene's row deleted, as deCONZ v2 deletes it");
}

/* a schedule's row: its id and its JSON as they were written, every id that is a number held, a
   dropped row's too; replaced, deleted */
static void testScheduleRows(SqlDb *db)
{
    static const char json[] = "{\"command\":{\"address\":\"/a\",\"body\":{},\"method\":\"PUT\"},\"name\":\"O'Neil\","
                               "\"time\":\"PT00:00:30\"}";

    CHECK(ModelDb_WriteSchedule(db, 3, json, (uint32_t)(sizeof(json) - 1), 0) == DC_OK &&
              ModelDb_WriteSchedule(db, 3, json, (uint32_t)(sizeof(json) - 1), 0) == DC_OK &&
              testCount(db, "SELECT count(*) FROM schedules WHERE id = '3'") == 1,
          "written, a quote in its name bound, its row replaced");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.schedules.count == 1 && s_loaded.schedules.ids[0] == 3 &&
              s_loaded.schedules.length[0] == sizeof(json) - 1 &&
              Dc_memcmp(s_loaded.schedules.pool + s_loaded.schedules.at[0], json, sizeof(json) - 1) == 0 &&
              DcIdSet_Has(&s_loaded.schedules.held, 3) && !DcIdSet_Has(&s_loaded.schedules.held, 2),
          "read back: its id and its JSON as written, its id held");
    CHECK(Sql_Exec(db, "INSERT INTO schedules (id, json) VALUES ('5', ''), ('x', '{}')") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.schedules.count == 1 &&
              s_loaded.schedules.dropped == 2 && DcIdSet_Has(&s_loaded.schedules.held, 5),
          "a row of no JSON dropped, its id held; one of an id no number dropped");
    CHECK(Sql_Exec(db, "DELETE FROM schedules WHERE id IN ('5', 'x')") == DC_OK &&
              ModelDb_WriteSchedule(db, 3, 0, 0, 1) == DC_OK && testCount(db, "SELECT count(*) FROM schedules") == 0,
          "deleted: its row deleted");
}

/* resource links' rows: read by their ids' number, their JSON as written; a row of an id that is no
   number left out, every number's id held, a row of no JSON's too; written with a quote bound,
   replaced, deleted */
static void testResourceLinkRows(SqlDb *db)
{
    static const char phoscon[] = "{\"classid\":3001,\"description\":\"Resourcelink for switch rule\","
                                  "\"links\":[\"/groups/1\",\"/sensors/2\"],\"name\":\"opt_x\",\"owner\":\"12345\","
                                  "\"recycle\":false,\"type\":\"Link\"}";
    static const char quoted[] = "{\"name\":\"O'Neil\"}";
    const ModelDbResourceLinks *links = &s_loaded.resourceLinks;

    CHECK(Sql_Exec(db, "INSERT INTO resourcelinks (id, json) VALUES ('10', '{\"name\":\"ten\"}'), "
                       "('x', '{}'), ('05', '{}'), ('7', NULL), ('3', '{\"name\":')") == DC_OK &&
              ModelDb_WriteResourceLink(db, 2, DcStr_Make(phoscon, sizeof(phoscon) - 1), 0) == DC_OK,
          "rows as deCONZ v2 and Phoscon's app leave them, one written");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && links->count == 3 && links->ids[0] == 2 && links->ids[1] == 3 &&
              links->ids[2] == 10 && links->length[0] == sizeof(phoscon) - 1 &&
              Dc_memcmp(links->pool + links->at[0], phoscon, sizeof(phoscon) - 1) == 0 && links->unreadable == 3 && links->dropped == 0,
          "read by their ids' number, the JSON as written; ids x and 05 and a row of no JSON left out, counted "
          "unreadable");
    CHECK(DcIdSet_Has(&links->held, 2) && DcIdSet_Has(&links->held, 3) && DcIdSet_Has(&links->held, 7) &&
              DcIdSet_Has(&links->held, 10) && !DcIdSet_Has(&links->held, 5),
          "every id that is a number held, 7's of no JSON among them; 05 not, being no id deCONZ v2 draws");
    CHECK(ModelDb_WriteResourceLink(db, 2, DcStr_Make(quoted, sizeof(quoted) - 1), 0) == DC_OK &&
              testCount(db, "SELECT count(*) FROM resourcelinks WHERE id = '2' AND json = '{\"name\":\"O''Neil\"}'") == 1,
          "written again: replaced, a quote bound");
    CHECK(ModelDb_WriteResourceLink(db, 2, DC_STR(""), 1) == DC_OK &&
              testCount(db, "SELECT count(*) FROM resourcelinks WHERE id = '2'") == 0,
          "deleted: its row deleted");
}

/* alarm system 1's rows as deCONZ v2 writes them, its code's hash a stand-in */
static void testAlarmRows(SqlDb *db)
{
    const ModelDbAlarm *alarm = &s_loaded.alarm;
    ModelDbAlarmRow row;

    Dc_memset(&row, 0, sizeof(row));
    CHECK(Sql_Exec(db, "INSERT INTO alarm_systems_ritems (suffix, as_id, value, timestamp) VALUES "
                       "('attr/name', 1, 'default', 1), ('config/armmode', 1, 'armed_away', 1); "
                       "INSERT INTO alarm_systems_devices (uniqueid, as_id, flags, timestamp) VALUES "
                       "('00:15:8d:00:01:02:03:04-01-0406', 1, 256, 1), ('x', 2, 8, 1); "
                       "INSERT INTO secrets (uniqueid, secret, state) VALUES ('other', 'not read', 1)") == DC_OK,
          "system 1's rows as deCONZ v2 leaves them, a device of another system, another secret");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && alarm->itemCount == 2 &&
              strcmp(alarm->items[1].suffix, "config/armmode") == 0 && strcmp(alarm->items[1].value, "armed_away") == 0 &&
              alarm->deviceCount == 1 && alarm->devices[0].flags == 256 && alarm->codeLength == 0,
          "its items and its device read; no code: only as_1_code0 is");

    row.kind = MODEL_DB_ALARM_CODE;
    row.value = "$scrypt$stand-in";
    CHECK(ModelDb_WriteAlarm(db, &row) == DC_OK &&
              testCount(db, "SELECT count(*) FROM secrets WHERE uniqueid = 'as_1_code0' AND state = 1") == 1,
          "the code's row written as deCONZ v2's");
    row.kind = MODEL_DB_ALARM_ITEM;
    row.suffix = "config/armed_away_exit_delay";
    row.value = "5";
    CHECK(ModelDb_WriteAlarm(db, &row) == DC_OK && ModelDb_WriteAlarm(db, &row) == DC_OK &&
              testCount(db, "SELECT count(*) FROM alarm_systems_ritems WHERE suffix = 'config/armed_away_exit_delay' "
                            "AND as_id = 1 AND value = '5' AND timestamp > 1700000000000") == 1,
          "an item's row, replaced, its timestamp in milliseconds");
    row.kind = MODEL_DB_ALARM_SYSTEM;
    CHECK(ModelDb_WriteAlarm(db, &row) == DC_OK && ModelDb_WriteAlarm(db, &row) == DC_OK &&
              testCount(db, "SELECT count(*) FROM alarm_systems WHERE id = 1") == 1,
          "the system's row, once");
    row.kind = MODEL_DB_ALARM_DEVICE;
    row.uniqueId = "00:15:8d:00:01:02:03:04-01-0406";
    row.flags = 0x300;
    CHECK(ModelDb_WriteAlarm(db, &row) == DC_OK &&
              testCount(db, "SELECT count(*) FROM alarm_systems_devices WHERE flags = 768 AND as_id = 1") == 1,
          "a device's row replaced");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && alarm->codeLength == 16 && alarm->itemCount == 3,
          "read back: the code's hash, three items");
    row.kind = MODEL_DB_ALARM_DEVICE_DELETED;
    CHECK(ModelDb_WriteAlarm(db, &row) == DC_OK &&
              testCount(db, "SELECT count(*) FROM alarm_systems_devices WHERE as_id = 1") == 0,
          "a device's row deleted");
}

/* config2's rows p4 reads: the All group's address, the bridge's id and the gateway's uuid, each only in its form */
static void testConfigRows(SqlDb *db)
{
    CHECK(Sql_Exec(db, "CREATE TABLE config2 (key text PRIMARY KEY, value text)") == DC_OK &&
              Sql_Exec(db, "INSERT INTO config2 VALUES ('group0', '65520'), ('bridgeid', '00212EFFFF0E212E')") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.allGroup == 0xfff0 &&
              s_loaded.bridgeId == 0x00212EFFFF0E212Eu,
          "the All group's address in decimal, the bridge's id in 16 hex digits");
    CHECK(Sql_Exec(db, "UPDATE config2 SET value = '00212EFFFF0E212' WHERE key = 'bridgeid'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.bridgeId == 0,
          "a bridge id of 15 digits: none");
    CHECK(Sql_Exec(db, "UPDATE config2 SET value = '00212EFFFF0E212X' WHERE key = 'bridgeid'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.bridgeId == 0,
          "nor one that is no hex number");
    CHECK(s_loaded.uuid[0] == '\0' &&
              Sql_Exec(db, "INSERT INTO config2 VALUES ('uuid', '{4238EFB5-566d-481b-a0db-a9e972c9f4c3}')") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && Dc_streq(s_loaded.uuid, "4238EFB5-566d-481b-a0db-a9e972c9f4c3"),
          "no uuid row: none; a uuid in braces kept without them");
    CHECK(Sql_Exec(db, "UPDATE config2 SET value = '4238efb5-566d-481b-a0db-a9e972c9f4c' WHERE key = 'uuid'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.uuid[0] == '\0' &&
              Sql_Exec(db, "UPDATE config2 SET value = '4238efb5-566d-481b-a0db-a9e972c9f4cg' WHERE key = 'uuid'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.uuid[0] == '\0' &&
              Sql_Exec(db, "UPDATE config2 SET value = '4238efb5-566d-481b-a0db.a9e972c9f4c3' WHERE key = 'uuid'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.uuid[0] == '\0',
          "a uuid short of a digit, with no hex digit or a dash out of place: none");
    CHECK(Sql_Exec(db, "UPDATE config2 SET value = '0' WHERE key = 'group0'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.allGroup == 0 &&
              Sql_Exec(db, "UPDATE config2 SET value = '65528' WHERE key = 'group0'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.allGroup == 0 &&
              Sql_Exec(db, "UPDATE config2 SET value = 'abc' WHERE key = 'group0'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.allGroup == 0,
          "an All group of 0, of a reserved address or of no number: none");
    CHECK(Sql_Exec(db, "DROP TABLE config2") == DC_OK && ModelDb_Read(db, &s_loaded) == DC_OK &&
              s_loaded.bridgeId == 0 && s_loaded.allGroup == 0,
          "no config2: neither");
}

/* a rule's row: written new with its owner, read back without it, updated leaving it */
static void testRuleRows(SqlDb *db)
{
    ModelDbRuleRow row;

    Dc_memset(&row, 0, sizeof(row));
    row.id = 2;
    row.isNew = 1;
    row.name = "Switch";
    row.created = "2026-11-27T07:20:00";
    row.etag = "0123";
    row.lastTriggered = "none";
    row.owner = "FIXTURE";
    row.status = "enabled";
    row.periodicMs = 0;
    row.actions = "[{\"address\":\"/groups/1/action\",\"body\":{\"on\":true},\"method\":\"PUT\"}]";
    row.conditions = "[{\"address\":\"/sensors/4/state/lastupdated\",\"operator\":\"dx\"}]";
    CHECK(ModelDb_WriteRule(db, &row) == DC_OK &&
              testCount(db, "SELECT count(*) FROM rules WHERE rid = '2' AND name = 'Switch' AND owner = 'FIXTURE' AND "
                            "lasttriggered = 'none' AND periodic = '0'") == 1,
          "a new rule's row, its owner with it");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.rules.count == 1 && s_loaded.rules.rows[0].id == 2 &&
              Dc_streq(s_loaded.rules.rows[0].name, "Switch") && Dc_streq(s_loaded.rules.rows[0].status, "enabled") &&
              s_loaded.rules.rows[0].conditionsLength == strlen(row.conditions) &&
              DcIdSet_Has(&s_loaded.rules.held, 2) && !DcIdSet_Has(&s_loaded.rules.held, 1),
          "read back: its columns but the owner, its id held");
    CHECK(Sql_Exec(db, "INSERT INTO rules (rid, name, status) VALUES ('6', 'Long', 'enabled and more'), ('x', 'X', "
                       "'enabled')") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.rules.count == 1 && s_loaded.rules.dropped == 2 &&
              DcIdSet_Has(&s_loaded.rules.held, 6),
          "a row of a status too long dropped, its id held; one of an id no number dropped");
    CHECK(Sql_Exec(db, "DELETE FROM rules WHERE rid IN ('6', 'x')") == DC_OK, "those rows gone");
    row.isNew = 0;
    row.owner = 0;
    row.status = "disabled";
    row.timesTriggered = 3;
    CHECK(ModelDb_WriteRule(db, &row) == DC_OK &&
              testCount(db, "SELECT count(*) FROM rules WHERE rid = '2' AND status = 'disabled' AND timestriggered = '3' "
                            "AND owner = 'FIXTURE'") == 1,
          "a kept rule written: its owner as it was");
    row.isDeleted = 1;
    CHECK(ModelDb_WriteRule(db, &row) == DC_OK && testCount(db, "SELECT count(*) FROM rules") == 0, "deleted");
}

/* a group's row written as deCONZ v2's saveDb writes one, deleted by its state */
static void testGroupRow(SqlDb *db)
{
    ModelGroup group;

    Dc_memset(&group, 0, sizeof(group));
    group.address = 0x002a;
    (void)DC_TEXT_SET(group.name, DC_STR("Living"));
    (void)DC_TEXT_SET(group.type, DC_STR("Room"));
    (void)DC_TEXT_SET(group.className, DC_STR("Living room"));
    (void)DC_TEXT_SET(group.lightSequence, DC_STR("3,4"));
    group.isHidden = 1;
    CHECK(ModelDb_WriteGroupRow(db, &group) == DC_OK &&
          testCount(db, "SELECT count(*) FROM groups WHERE gid = '0x002A' AND name = 'Living' AND state = 'normal' AND "
                        "type = 'Room' AND class = 'Living room' AND hidden = 'true' AND lightsequence = '3,4'") == 1,
          "a new group's row inserted, deCONZ v2's gid");
    group.isDeleted = 1;
    group.address = 0x002a;
    CHECK(ModelDb_WriteGroupRow(db, &group) == DC_OK && testCount(db, "SELECT count(*) FROM scenes") == 0,
          "a deleted group's scenes deleted with it");
    CHECK(ModelDb_WriteGroupRow(db, &group) == DC_OK &&
          testCount(db, "SELECT count(*) FROM groups WHERE gid = '0x002A'") == 1 &&
          testCount(db, "SELECT count(*) FROM groups WHERE gid = '0x002A' AND state = 'deleted'") == 1,
          "deleted: the same row, its state deleted");
}

static void testVirtualItem(ModelDbVirtualWrite *write, int isConfig, const char *key, const char *json)
{
    ModelDbVirtualItem *item = &write->items[write->count];

    write->count++;

    item->isConfig = (uint8_t)isConfig;
    Dc_memcpy(item->key, key, Dc_strnlen(key, sizeof(item->key) - 1));
    Dc_memcpy(item->json, json, Dc_strnlen(json, sizeof(item->json) - 1));
}

/* a virtual sensor's row written as deCONZ v2's saveDb writes it: its items merged into the row's
   JSON, every key it does not model kept as written; a new one's row inserted, then deleted */
static void testVirtualWrite(SqlDb *db)
{
    ModelDbVirtualWrite write;

    CHECK(Sql_Exec(db, "UPDATE sensors SET config = '{\"lat\":\"51.0\",\"on\":true,\"sunriseoffset\":30}', "
                       "state = '{\"dark\":null}' WHERE sid = '1000'") == DC_OK,
          "the Daylight row's JSON, a key the model has not among it");
    Dc_memset(&write, 0, sizeof(write));
    write.id = 1000;
    (void)DC_TEXT_SET(write.name, DC_STR("Daylight"));
    testVirtualItem(&write, 1, "on", "false");
    testVirtualItem(&write, 0, "dark", "true");
    testVirtualItem(&write, 0, "daylight", "null");
    CHECK(ModelDb_WriteVirtual(db, &write) == DC_OK &&
              testCount(db, "SELECT count(*) FROM sensors WHERE sid = '1000' AND config = "
                            "'{\"lat\":\"51.0\",\"on\":false,\"sunriseoffset\":30}' AND state = "
                            "'{\"dark\":true,\"daylight\":null}' AND type = 'Daylight'") == 1,
          "merged: its items' values, the others kept, in a QMap's order");

    Dc_memset(&write, 0, sizeof(write));
    write.id = 50;
    (void)DC_TEXT_SET(write.type, DC_STR("CLIPGenericFlag"));
    (void)DC_TEXT_SET(write.name, DC_STR("Away"));
    (void)DC_TEXT_SET(write.modelId, DC_STR("flag"));
    (void)DC_TEXT_SET(write.manufacturer, DC_STR("Phoscon"));
    (void)DC_TEXT_SET(write.swVersion, DC_STR("1.0"));
    (void)DC_TEXT_SET(write.uniqueId, DC_STR("clip-away"));
    testVirtualItem(&write, 0, "flag", "true");
    testVirtualItem(&write, 1, "on", "true");
    CHECK(ModelDb_WriteVirtual(db, &write) == DC_OK &&
              testCount(db, "SELECT count(*) FROM sensors WHERE sid = '50' AND type = 'CLIPGenericFlag' AND name = "
                            "'Away' AND uniqueid = 'clip-away' AND state = '{\"flag\":true}' AND config = '{\"on\":true}' "
                            "AND deletedState = 'normal' AND mode = '1'") == 1,
          "a new virtual sensor's row inserted with deCONZ v2's columns");
    CHECK(ModelDb_DeleteSensor(db, 50) == DC_OK && testCount(db, "SELECT count(*) FROM sensors WHERE sid = '50'") == 0,
          "and deleted");
}

/* deCONZ v2's sensors: every row's sid counted, a deleted one's too; a row of deletedState
   "normal" kept by its uniqueid with its name; a new sensor's row written as deCONZ v2's
   saveDb writes one, never one there replaced; a deleted device's rows deleted. */
static void testSensors(SqlDb *db)
{
    const ModelRestId *sensor;
    ModelDbDevice device;

    CHECK(Sql_Exec(db, "DELETE FROM sensors; INSERT INTO sensors (sid, name, type, uniqueid, deletedState) VALUES "
                       "('2', 'Hall', 'ZHATemperature', '00:15:8d:00:01:0f:fd:66-01-0402', 'normal'),"
                       "('6', 'Gone', 'ZHAHumidity', '00:15:8d:00:01:0f:fd:66-01-0405', 'deleted'),"
                       "('1000', 'Daylight', 'Daylight', '00:21:2e:ff:ff:00:00:01-01', 'normal'),"
                       "('y', 'No id', 'ZHASwitch', '00:15:8d:00:01:0f:fd:67-01-0006', 'normal');") == DC_OK,
          "deCONZ v2's rows: a sensor, a deleted one, the old Daylight's, one of no id");
    CHECK(Sql_Exec(db, "CREATE TABLE IF NOT EXISTS rules (rid TEXT PRIMARY KEY, name TEXT, created TEXT, etag TEXT, "
                       "lasttriggered TEXT, owner TEXT, status TEXT, timestriggered TEXT, actions TEXT, conditions TEXT, "
                       "periodic TEXT); DELETE FROM rules; INSERT INTO rules (rid, name, conditions) VALUES "
                       "('1', 'Switch', '[{\"address\":\"/sensors/9/state/buttonevent\",\"operator\":\"eq\","
                       "\"value\":\"1002\"},{\"address\":\"/sensors/00:15:8d:00:01:0f:fd:66-01-0402/state/"
                       "temperature\",\"operator\":\"gt\",\"value\":\"2000\"},{\"address\":\"/config/localtime\","
                       "\"operator\":\"in\",\"value\":\"T08:00:00/T09:00:00\"}]'),"
                       "('2', 'Broken', 'not json');") == DC_OK,
          "deCONZ v2's rules: one on sensor 9, by a uniqueid and on the time; one that does not parse");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK, "read");
    CHECK((s_loaded.sensors.used[1] & 0x02) == 0x02,
          "a sensor id a rule names never drawn, as deCONZ v2's getFreeSensorId");
    CHECK(s_loaded.rulesUnreadable == 1, "the broken rule counted, apart from the device rows");

    sensor = ModelRestIds_ById(&s_loaded.sensors, 2);
    CHECK(sensor && sensor->ieee == 0x00158D00010FFD66u && sensor->endpoint == 0x01 && sensor->hasCluster &&
              sensor->cluster == 0x0402 && Dc_streq(DC_TEXT_GET(sensor->name).text, "Hall"),
          "the sensor by its uniqueid, its id and name");
    CHECK(!ModelRestIds_ById(&s_loaded.sensors, 6) && (s_loaded.sensors.used[0] & 0x44) == 0x44 &&
              s_loaded.sensors.beyond == 0 && s_loaded.sensors.draw == MODEL_REST_ID_AFTER_LARGEST,
          "the deleted row is no sensor, its id taken all the same; drawn as deCONZ v2's sensors are");
    CHECK(s_loaded.virtualCount == 1 && s_loaded.virtuals[0].id == 1000 &&
              Dc_streq(DC_TEXT_GET(s_loaded.virtuals[0].type).text, "Daylight") &&
              Dc_streq(DC_TEXT_GET(s_loaded.virtuals[0].name).text, "Daylight") &&
              !ModelRestIds_ById(&s_loaded.sensors, 1000),
          "the Daylight row a virtual sensor by its type, no sub-device of the gateway's mac");

    testVirtualWrite(db);

    Dc_memset(&device, 0, sizeof(device));
    device.ieee = 0x00158D00010FFD66u;
    device.networkAddress = 0x9ce6;
    (void)DC_TEXT_SET(device.manufacturer, DC_STR("LUMI"));
    (void)DC_TEXT_SET(device.model, DC_STR("lumi.sensor_ht"));
    device.restIdCount = 2;
    device.restIds[0].entry = *sensor;
    (void)DC_TEXT_SET(device.restIds[0].entry.name, DC_STR("Renamed"));
    (void)DC_TEXT_SET(device.restIds[0].type, DC_STR("ZHATemperature"));
    device.restIds[1].entry.endpoint = 0x01;
    device.restIds[1].entry.hasCluster = 1;
    device.restIds[1].entry.cluster = 0x0405;
    device.restIds[1].entry.id = 7;
    (void)DC_TEXT_SET(device.restIds[1].entry.name, DC_STR("Humidity 7"));
    (void)DC_TEXT_SET(device.restIds[1].type, DC_STR("ZHAHumidity"));
    CHECK(ModelDb_Write(db, &device) == DC_OK, "written");
    CHECK(testCount(db, "SELECT count(*) FROM sensors WHERE uniqueid = '00:15:8d:00:01:0f:fd:66-01-0402'") == 1 &&
              testCount(db, "SELECT count(*) FROM sensors WHERE sid = '2' AND name = 'Renamed'") == 1,
          "a row there is not replaced, but its name is the sensor's, as a rename leaves it");
    CHECK(testCount(db, "SELECT count(*) FROM sensors WHERE sid = '7' AND name = 'Humidity 7' AND type = "
                        "'ZHAHumidity' AND modelid = 'lumi.sensor_ht' AND manufacturername = 'LUMI' AND uniqueid = "
                        "'00:15:8d:00:01:0f:fd:66-01-0405' AND deletedState = 'normal' AND mode = '1' AND state = "
                        "'{}' AND config = '{}'") == 1,
          "a new sensor's row as deCONZ v2's saveDb writes one, beside the deleted row of its uniqueid");
    CHECK(ModelDb_Write(db, &device) == DC_OK &&
              testCount(db, "SELECT count(*) FROM sensors WHERE uniqueid LIKE '00:15:8d:00:01:0f:fd:66-%'") == 3,
          "written again, no row more");
    CHECK(ModelDb_Delete(db, 0x00158D00010FFD66u) == DC_OK &&
              testCount(db, "SELECT count(*) FROM sensors WHERE uniqueid LIKE '00:15:8d:00:01:0f:fd:66-%'") == 0 &&
              testCount(db, "SELECT count(*) FROM sensors") == 2,
          "a deleted device's sensors' rows deleted, as deleteDeviceDb's, the others left");
}

/* A node's place on the map in device_gui: deCONZ v2's GUI's own row read as no place and
   its coordinates kept, p4's bit set and cleared beside the GUI's, its rewrite of the
   row taken as letting it go. The plug is device 5. */
static void testPins(SqlDb *db)
{
    const ModelDbDevice *kept;
    ModelDbDevice plug;

    CHECK(testCount(db, "SELECT count(*) FROM device_gui JOIN devices ON devices.id = device_id WHERE flags = 0 AND "
                        "scene_x = 0 AND scene_y = 0 AND mac IN ('f0:d1:b8:be:24:0a:d5:6a', '00:0b:57:ff:fe:13:05:3f', "
                        "'00:0b:57:ff:fe:aa:bb:cc')") == 3,
          "each device written has its row, at 0, 0 and no place, as deCONZ v2's load joins by it");
    CHECK(Sql_Exec(db, "UPDATE device_gui SET scene_x = -94.0, scene_y = 40.5 WHERE device_id = 5") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && (kept = testKept(TEST_PLUG)) != 0 && !kept->isPinned,
          "a place deCONZ v2's GUI gave is none of the map's");

    plug = *testKept(TEST_PLUG);
    CHECK(ModelDb_Write(db, &plug) == DC_OK &&
              testCount(db, "SELECT count(*) FROM device_gui WHERE device_id = 5 AND flags = 0 AND scene_x = -94.0 AND "
                            "scene_y = 40.5") == 1,
          "written again without a place, the GUI's coordinates kept");

    plug.isPinned = 1;
    plug.pinX = 120;
    plug.pinY = -40;
    CHECK(ModelDb_Write(db, &plug) == DC_OK &&
              testCount(db, "SELECT count(*) FROM device_gui WHERE device_id = 5 AND flags = 1 AND scene_x = 120 AND "
                            "scene_y = -40") == 1,
          "a place written with p4's bit");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && (kept = testKept(TEST_PLUG)) != 0 && kept->isPinned &&
              kept->pinX == 120 && kept->pinY == -40,
          "and read back");

    CHECK(Sql_Exec(db, "UPDATE device_gui SET flags = 6 WHERE device_id = 5") == DC_OK &&
              ModelDb_Write(db, &plug) == DC_OK &&
              testCount(db, "SELECT flags FROM device_gui WHERE device_id = 5") == 7,
          "the other bits of flags kept");
    plug.isPinned = 0;
    CHECK(ModelDb_Write(db, &plug) == DC_OK &&
              testCount(db, "SELECT count(*) FROM device_gui WHERE device_id = 5 AND flags = 6 AND scene_x = 120") == 1,
          "let go: the bit cleared, the others and the coordinates kept");

    CHECK(Sql_Exec(db, "UPDATE device_gui SET flags = 1 WHERE device_id = 5;"
                       "INSERT OR REPLACE INTO device_gui (device_id, scene_x, scene_y) VALUES (5, 10, 20)") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && (kept = testKept(TEST_PLUG)) != 0 && !kept->isPinned,
          "deCONZ v2's GUI moving the node writes its row again with flags 0: placed by the map again");

    CHECK(Sql_Exec(db, "UPDATE device_gui SET flags = 1, scene_x = 100001 WHERE device_id = 5") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && (kept = testKept(TEST_PLUG)) != 0 && !kept->isPinned,
          "a place beyond MODEL_DB_PIN_MAX is none");
}

/* The coordinator's place on the map: its devices row's of network address 0, deCONZ v2's,
   written as a device's and read by the network's own address, net_network's; a coordinator
   with no row given one as deCONZ v2 gives it; an older stick's place never read for another.
   The bench's coordinator is device 1. */
static void testCoordinatorPin(SqlDb *db)
{
    const uint64_t coordinator = 0x00212EFFFF0E212Eu;
    const uint64_t other = 0x00212EFFFF001234u;

    CHECK(ModelDb_WriteCoordinatorPin(db, coordinator, 1, 300, -150) == DC_OK &&
              testCount(db, "SELECT count(*) FROM device_gui WHERE device_id = 1 AND flags = 1 AND scene_x = 300 AND "
                            "scene_y = -150") == 1 &&
              testCount(db, "SELECT count(*) FROM devices WHERE nwk = 0") == 1,
          "placed: its own row's device_gui row, no other devices row");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.pinnedCoordinator == 0,
          "while the network keeps no address of its own: none read");

    CHECK(Sql_Exec(db, "CREATE TABLE net_network (net INTEGER, name TEXT, value INTEGER, data BLOB, "
                       "PRIMARY KEY(net, name)); INSERT INTO net_network (net, name, value) VALUES (0, 'ieee', "
                       "9340351262105902)") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.pinnedCoordinator == coordinator &&
              s_loaded.coordinatorPinX == 300 && s_loaded.coordinatorPinY == -150,
          "read back by the network's own address");

    CHECK(ModelDb_WriteCoordinatorPin(db, coordinator, 0, 0, 0) == DC_OK &&
              testCount(db, "SELECT count(*) FROM device_gui WHERE device_id = 1 AND flags = 0 AND scene_x = 300") == 1 &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.pinnedCoordinator == 0,
          "let go: the bit cleared, the coordinates kept, none read");

    CHECK(ModelDb_WriteCoordinatorPin(db, coordinator, 1, 1, 2) == DC_OK &&
              ModelDb_WriteCoordinatorPin(db, other, 1, 10, 20) == DC_OK &&
              testCount(db, "SELECT count(*) FROM devices JOIN device_gui ON device_id = devices.id WHERE "
                            "mac = '00:21:2e:ff:ff:00:12:34' AND nwk = 0 AND flags = 1") == 1,
          "another stick of no row: its row inserted, of network address 0, as deCONZ v2 inserts it");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.pinnedCoordinator == coordinator &&
              s_loaded.coordinatorPinX == 1 && !testKept(other),
          "of two placed, the network's own, the other read as no device");
    CHECK(Sql_Exec(db, "UPDATE net_network SET value = 9340351261184564 WHERE name = 'ieee'") == DC_OK &&
              ModelDb_Read(db, &s_loaded) == DC_OK && s_loaded.pinnedCoordinator == other &&
              s_loaded.coordinatorPinX == 10,
          "the stick swapped: the new one's, though the old one's row is older");

    CHECK(Sql_Exec(db, "DELETE FROM device_gui WHERE device_id IN (SELECT id FROM devices WHERE mac = "
                       "'00:21:2e:ff:ff:00:12:34'); DELETE FROM devices WHERE mac = '00:21:2e:ff:ff:00:12:34';"
                       "DROP TABLE net_network") == DC_OK,
          "the other stick's rows and the network's address gone again");
    CHECK(ModelDb_WriteCoordinatorPin(db, 0, 1, 0, 0) == DC_ERR_INVALID, "no address: refused");
}

/* A device deleted as deCONZ v2's deleteDeviceDb deletes it: its devices row and all that
   hangs from it, its lights' nodes rows marked deleted; another device's rows untouched. */
static void testDelete(SqlDb *db)
{
    int64_t others = testCount(db, "SELECT count(*) FROM devices WHERE mac != 'f0:d1:b8:be:24:0a:d5:6a'");

    CHECK(Sql_Exec(db, "INSERT INTO nodes (mac, id, state, name, endpoint) VALUES "
                       "('f0:d1:b8:be:24:0a:d5:6a-01', '9', 'normal', 'Plug', '1')") == DC_OK &&
              testCount(db, "SELECT count(*) FROM devices WHERE mac = 'f0:d1:b8:be:24:0a:d5:6a'") == 1,
          "the plug kept, with a light's row");
    CHECK(ModelDb_Delete(db, TEST_PLUG) == DC_OK, "deleted");
    CHECK(testCount(db, "SELECT count(*) FROM devices WHERE mac = 'f0:d1:b8:be:24:0a:d5:6a'") == 0 &&
              testCount(db, "SELECT count(*) FROM device_descriptors WHERE device_id = 5") == 0 &&
              testCount(db, "SELECT count(*) FROM device_gui WHERE device_id = 5") == 0 &&
              testCount(db, "SELECT count(*) FROM sub_devices WHERE uniqueid LIKE 'f0:d1:b8:be:24:0a:d5:6a%'") == 0 &&
              testCount(db, "SELECT count(*) FROM resource_items WHERE sub_device_id IN (2, 3)") == 0 &&
              testCount(db, "SELECT count(*) FROM dev_resource_items WHERE device_id = 5") == 0 &&
              testCount(db, "SELECT count(*) FROM zcl_values WHERE device_id = 5") == 0,
          "its row and every row that hangs from it gone");
    CHECK(testCount(db, "SELECT count(*) FROM nodes WHERE mac = 'f0:d1:b8:be:24:0a:d5:6a-01' AND state = 'deleted' "
                        "AND id = '9'") == 1,
          "its light's row marked deleted, its id kept from being given again");
    CHECK(testCount(db, "SELECT count(*) FROM devices WHERE mac != 'f0:d1:b8:be:24:0a:d5:6a'") == others && others > 0,
          "the other devices' rows untouched");
    CHECK(ModelDb_Read(db, &s_loaded) == DC_OK && !testKept(TEST_PLUG), "read back: no plug");
}

int main(void)
{
    SqlDb *db = 0;

    CHECK(Sql_Init() == DC_OK && Sql_Open(":memory:", &db) == DC_OK, "a database in memory");

    if (db)
    {
        testDeconzV2Rows(db);
        testItemsWritten(db);
        testWriteBack(db);
        testNewDevice(db);
        testOlderTables(db);
        testGroups(db);
        testNetworkNodes(db);
        testZclValues(db);
        testLights(db);
        testSceneRows(db);
        testScheduleRows(db);
        testResourceLinkRows(db);
        testAlarmRows(db);
        testConfigRows(db);
        testRuleRows(db);
        testGroupRow(db);
        testSensors(db);
        testPins(db);
        testCoordinatorPin(db);
        testDelete(db);
        Sql_Close(db);
    }

    return Harness_Finish("unit.model_db");
}
