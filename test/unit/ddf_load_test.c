/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/ddf/ddf_load over a copy of test/fixtures/ddf, the suite's first argument, made in
   the directory of its second: the system's DDFs and a user's, indexed, then each compiled
   when it is asked for, from its copy as it is then. */

#include "harness.h"
#include "ddf_items.h"
#include "ddf_load.h"
#include "ddf_scan.h"
#include "dc_mem.h"
#include "harness_atoms.h"

#define TEST_ARENA_BYTES (4 * 1024 * 1024)
#define TEST_SMALL_ARENA_BYTES 4096

static DdfIndex s_index;
static DdfScan s_scan;
static DdfReader s_reader;
static DdfGeneric s_generic;
static DdfLoad s_load;
static DdfLoad s_other;             /* over another arena or other roots */
static Arena s_arena;
ARENA_STORAGE(s_storage, TEST_ARENA_BYTES);
static char s_system[PL_PATH_MAX];
static char s_user[PL_PATH_MAX];

static const char *const s_systemFiles[] = {
    "generic/constants.json",
    "ledvance/ledvance_plug_eu_em_t.json",
    "ikea/rodret_dimmer.json",
    "ikea/tradfri_bulb_gu10_ws_400lm.json",
    "xiaomi/xiaomi_wsdcgq01lm_temp_hum_sensor.json",
};

/* a DDF the index takes and the compile refuses: its sub-devices are no list */
static const char s_invalid[] = "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", "
                                "\"modelid\": \"invalid\", \"status\": \"Gold\", \"subdevices\": 5}";

/* a system DDF of a type only the user's constants name */
static const char s_userTyped[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"typed\", "
    "\"status\": \"Gold\", \"subdevices\": [{\"type\": \"$TYPE_TEST_THING\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], \"items\": [{\"name\": \"state/on\"}]}]}";

static const char s_userConstants[] = "{\"manufacturers\": {}, \"device-types\": {\"$TYPE_TEST_THING\": \"ZHATestThing\"}}";

static const char s_userOn[] = "{\"schema\": \"resourceitem1.schema.json\", \"id\": \"state/on\", "
                               "\"datatype\": \"String\", \"access\": \"R\", \"public\": true, \"description\": \"\"}";

static int testWrite(const char *root, const char *relative, const char *text, uint32_t length)
{
    char path[PL_PATH_MAX];
    char directory[PL_PATH_MAX];
    uint32_t end;

    if (Pl_PathJoin(path, sizeof(path), root, relative) != DC_OK)
        return 0;

    end = Dc_strnlen(path, sizeof(path));

    while (end > 0 && path[end - 1] != '/')
        end--;

    Dc_memcpy(directory, path, end);
    directory[end] = '\0';
    return Pl_MakeDirs(directory) == DC_OK && Pl_WriteFile(path, (const uint8_t *)text, length, 0) == DC_OK;
}

/* A fixture's text into root, as it is, or with its byte at change one higher. */
static int testCopy(const char *fixtures, const char *root, const char *relative, int32_t change)
{
    static char text[DDF_READER_FILE_MAX];
    const char *read = 0;
    uint32_t length = 0;

    if (DdfReader_File(&s_reader, fixtures, relative, &read, &length) != DC_OK)
        return 0;

    Dc_memcpy(text, read, length);

    if (change >= 0 && (uint32_t)change < length)
        text[change]++;

    return testWrite(root, relative, text, length);
}

static uint32_t testEntry(const char *path, DdfLocation location)
{
    uint32_t i;

    for (i = 0; i < s_index.entryCount; i++)
    {
        if (s_index.entries[i].location == location && Dc_streq(DdfIndex_Path(&s_index, i), path))
            return i;
    }

    return DDF_INDEX_MAX;
}

/* Both copies made and indexed, the built-in items and the user's read; nothing compiled. */
static int testIndex(const char *fixtures, const char *work)
{
    const char *refusal = 0;
    uint32_t i;
    int isMade;

    isMade = Pl_PathJoin(s_system, sizeof(s_system), work, "system") == DC_OK &&
             Pl_PathJoin(s_user, sizeof(s_user), work, "user") == DC_OK;

    for (i = 0; isMade && i < sizeof(s_systemFiles) / sizeof(s_systemFiles[0]); i++)
        isMade = testCopy(fixtures, s_system, s_systemFiles[i], -1);

    isMade = isMade && testWrite(s_system, "m/invalid.json", s_invalid, sizeof(s_invalid) - 1) &&
             testWrite(s_system, "m/typed.json", s_userTyped, sizeof(s_userTyped) - 1) &&
             testWrite(s_user, "generic/constants.json", s_userConstants, sizeof(s_userConstants) - 1) &&
             testWrite(s_user, "generic/items/state_on_item.json", s_userOn, sizeof(s_userOn) - 1) &&
             testCopy(fixtures, s_user, "xiaomi/xiaomi_wsdcgq11lm_temp_hum_sensor.json", -1) &&
             testCopy(fixtures, s_user, "xiaomi/xiaomi_battery.js", -1);

    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    Arena_Init(&s_arena, s_storage, TEST_ARENA_BYTES);
    DdfScan_Init(&s_scan, &s_reader);
    isMade = isMade && DdfScan_Constants(&s_scan, &s_index, s_system) == DC_OK &&
             DdfScan_Constants(&s_scan, &s_index, s_user) == DC_OK &&
             DdfItems_Load(&s_generic, &s_arena, s_reader.tokens, DDF_TOKEN_MAX, &refusal) > 0 &&
             DdfScan_Items(&s_scan, &s_generic, &s_arena, s_user) == DC_OK && s_scan.stats.genericItems == 1 &&
             DdfScan_Directory(&s_scan, &s_index, s_system, DDF_LOCATION_SYSTEM) == DC_OK &&
             DdfScan_Directory(&s_scan, &s_index, s_user, DDF_LOCATION_USER) == DC_OK;
    DdfLoad_Init(&s_load, &s_index, &s_generic, &s_arena, &s_reader, s_system, s_user);
    return isMade && s_index.entryCount == 7;
}

static void testAsked(void)
{
    uint32_t plug = testEntry("ledvance/ledvance_plug_eu_em_t.json", DDF_LOCATION_SYSTEM);
    uint32_t used = s_arena.used;
    const DdfDevice *first = 0;
    const DdfDevice *again = 0;

    CHECK(plug != DDF_INDEX_MAX && DdfLoad_Compiled(&s_load, plug) == 0 && s_load.triedCount == 0,
          "an indexed DDF is not compiled until it is asked for");
    CHECK(DdfLoad_Device(&s_load, plug, &first) == DC_OK && first && first->subDeviceCount == 3 &&
              s_arena.used > used, "asked for, it is read and compiled: the plug's three sub-devices");
    used = s_arena.used;
    CHECK(DdfLoad_Device(&s_load, plug, &again) == DC_OK && again == first && s_arena.used == used &&
              s_load.stats.compiled == 1 && s_load.triedCount == 1 && DdfLoad_Compiled(&s_load, plug) == first,
          "asked again, it is the same DDF, compiled once");
}

/* The user's item file and constants are read before any DDF is compiled, so they reach the system's. */
static void testUsersReachSystem(void)
{
    uint32_t plug = testEntry("ledvance/ledvance_plug_eu_em_t.json", DDF_LOCATION_SYSTEM);
    uint32_t typed = testEntry("m/typed.json", DDF_LOCATION_SYSTEM);
    const DdfDevice *device = DdfLoad_Compiled(&s_load, plug);
    const DdfItem *on = 0;
    DcAtom string = 0;
    DcAtom thing = 0;
    DcAtom name = 0;
    uint32_t i;

    (void)DcAtoms_Find(Harness_Atoms(), DC_STR("state/on"), &name);

    for (i = 0; device && i < device->subDevices[0].itemCount; i++)
    {
        if (device->subDevices[0].items[i].name == name)
            on = &device->subDevices[0].items[i];
    }

    CHECK(DcAtoms_Find(Harness_Atoms(), DC_STR("String"), &string) == DC_OK && on && on->datatype == string,
          "a user's generic item reaches a system DDF compiled after it");
    device = 0;
    CHECK(DdfLoad_Device(&s_load, typed, &device) == DC_OK &&
              DcAtoms_Find(Harness_Atoms(), DC_STR("ZHATestThing"), &thing) == DC_OK &&
              device->subDevices[0].type == thing,
          "and a user's constant names a system DDF's type");
}

static void testUsersRoot(void)
{
    uint32_t sensor = testEntry("xiaomi/xiaomi_wsdcgq11lm_temp_hum_sensor.json", DDF_LOCATION_USER);
    const DdfDevice *device = 0;
    uint32_t scripts = s_load.stats.scripts;

    CHECK(DdfLoad_Device(&s_load, sensor, &device) == DC_OK && DdfLoad_Entry(&s_load, sensor)->scriptsRefused == 0 &&
              s_load.stats.scripts > scripts,
          "a user's DDF is read from the user's directory, its script beside it there");
}

static void testRefusals(const char *fixtures)
{
    uint32_t rodret = testEntry("ikea/rodret_dimmer.json", DDF_LOCATION_SYSTEM);
    uint32_t bulb = testEntry("ikea/tradfri_bulb_gu10_ws_400lm.json", DDF_LOCATION_SYSTEM);
    uint32_t sensor = testEntry("xiaomi/xiaomi_wsdcgq01lm_temp_hum_sensor.json", DDF_LOCATION_SYSTEM);
    uint32_t invalid = testEntry("m/invalid.json", DDF_LOCATION_SYSTEM);
    uint32_t tried = s_load.triedCount;
    uint32_t used = s_arena.used;
    const DdfDevice *device = 0;
    static char longer[DDF_READER_FILE_MAX];
    const char *read = 0;
    uint32_t length = 0;

    if (DdfReader_File(&s_reader, fixtures, "xiaomi/xiaomi_wsdcgq01lm_temp_hum_sensor.json", &read, &length) == DC_OK)
    {
        Dc_memcpy(longer, read, length);
        longer[length] = '\n';
    }

    CHECK(testWrite(s_system, "ikea/rodret_dimmer.json", "", 0) &&
              testCopy(fixtures, s_system, "ikea/tradfri_bulb_gu10_ws_400lm.json", 100) && length > 0 &&
              testWrite(s_system, "xiaomi/xiaomi_wsdcgq01lm_temp_hum_sensor.json", longer, length + 1),
          "after the index, one file is emptied, one has a byte changed and one a byte more");

    CHECK(DdfLoad_Device(&s_load, rodret, &device) == DC_ERR_NOT_FOUND && !device &&
              DdfLoad_Entry(&s_load, rodret)->state == DDF_LOAD_CHANGED,
          "an emptied file is changed, and refused");
    CHECK(DdfLoad_Device(&s_load, bulb, &device) == DC_ERR_NOT_FOUND &&
              DdfLoad_Entry(&s_load, bulb)->state == DDF_LOAD_CHANGED,
          "so is one of the same length and one byte changed");
    CHECK(DdfLoad_Device(&s_load, sensor, &device) == DC_ERR_NOT_FOUND &&
              DdfLoad_Entry(&s_load, sensor)->state == DDF_LOAD_CHANGED && s_load.stats.changed == 3,
          "and one with a byte more");
    CHECK(DdfLoad_Device(&s_load, invalid, &device) == DC_ERR_INVALID &&
              DdfLoad_Entry(&s_load, invalid)->state == DDF_LOAD_INVALID && DdfLoad_Entry(&s_load, invalid)->refusal,
          "one the compile refuses is invalid, with its reason");
    CHECK(s_arena.used == used, "and none of them leaves anything in the arena");
    CHECK(DdfLoad_Device(&s_load, invalid, &device) == DC_ERR_INVALID &&
              DdfLoad_Device(&s_load, bulb, &device) == DC_ERR_NOT_FOUND && s_load.triedCount == tried + 4 &&
              s_load.stats.invalid == 1 && s_load.stats.changed == 3,
          "a refusal is kept: asked again, it is not tried again");
}

static void testUnreadable(void)
{
    static const char gone[] = "{\"manufacturername\": \"M\", \"modelid\": \"gone\", \"status\": \"Gold\"}";
    const DdfDevice *device = 0;

    CHECK(DdfIndex_AddFile(&s_index, gone, sizeof(gone) - 1, "m/gone.json", DDF_LOCATION_SYSTEM, s_reader.tokens, DDF_TOKEN_MAX) == DC_OK,
          "a DDF indexed whose file is not there");
    DdfLoad_Init(&s_other, &s_index, &s_generic, &s_arena, &s_reader, s_system, 0);
    CHECK(DdfLoad_Device(&s_other, s_index.entryCount - 1, &device) == DC_ERR_NOT_FOUND &&
              DdfLoad_Entry(&s_other, s_index.entryCount - 1)->state == DDF_LOAD_UNREADABLE && s_other.stats.unreadable == 1,
          "is unreadable");
    CHECK(DdfLoad_Device(&s_other, testEntry("xiaomi/xiaomi_wsdcgq11lm_temp_hum_sensor.json", DDF_LOCATION_USER),
                         &device) == DC_ERR_NOT_FOUND && s_other.stats.unreadable == 2,
          "so is a user's, without the user's directory");
}

static void testFull(void)
{
    static uint8_t storage[TEST_SMALL_ARENA_BYTES];
    const DdfDevice *device = 0;
    Arena small;
    uint32_t plug = testEntry("ledvance/ledvance_plug_eu_em_t.json", DDF_LOCATION_SYSTEM);

    Arena_Init(&small, storage, sizeof(storage));
    DdfLoad_Init(&s_other, &s_index, &s_generic, &small, &s_reader, s_system, s_user);
    CHECK(DdfLoad_Device(&s_other, plug, &device) == DC_ERR_NO_SPACE && !device &&
              DdfLoad_Entry(&s_other, plug)->state == DDF_LOAD_FULL && s_other.stats.full == 1 && small.used == 0,
          "one the arena has no room for is full, the arena as it was");
}

static void testCompileGiven(void)
{
    static const char text[] =
        "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"given\", "
        "\"status\": \"Gold\", \"subdevices\": [{\"type\": \"$TYPE_SMART_PLUG\", \"restapi\": \"/lights\", "
        "\"uuid\": [\"$address.ext\", \"0x01\"], \"items\": [{\"name\": \"state/on\"}]}]}";
    const DdfDevice *device = 0;
    const DdfDevice *again = 0;

    DdfLoad_Init(&s_other, &s_index, &s_generic, &s_arena, &s_reader, 0, 0);
    CHECK(DdfIndex_AddFile(&s_index, text, sizeof(text) - 1, "m/given.json", DDF_LOCATION_SYSTEM, s_reader.tokens, DDF_TOKEN_MAX) == DC_OK &&
              DdfLoad_CompileText(&s_other, s_index.entryCount - 1, text, sizeof(text) - 1, &device) == DC_OK && device &&
              DdfLoad_Device(&s_other, s_index.entryCount - 1, &again) == DC_OK && again == device,
          "a DDF given as text is compiled without its file, and asked for after is the same");
}

int main(int argc, char **argv)
{
    CHECK(argc == 3, "the suite is given the fixtures' directory and one to copy them to");

    if (argc == 3)
    {
        CHECK(testIndex(argv[1], argv[2]), "the system's DDFs and a user's are copied and indexed");
        testAsked();
        testUsersReachSystem();
        testUsersRoot();
        testRefusals(argv[1]);
        testUnreadable();
        testFull();
        testCompileGiven();
    }

    return Harness_Finish("unit.ddf_load");
}
