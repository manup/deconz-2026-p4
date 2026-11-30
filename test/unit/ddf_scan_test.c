/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/ddf/ddf_scan over test/fixtures/ddf, real DDFs of legacy deCONZ's, whose path is
   the suite's argument: they are read as deconz reads them, and the bench's devices
   match theirs; and the built-in generic items (ddf_items.h) before them, a user's taking
   their place. */

#include "harness.h"
#include "ddf_items.h"
#include "ddf_scan.h"
#include "dc_mem.h"
#include "harness_atoms.h"
#include "model_item.h"

#define TEST_ARENA_BYTES (4 * 1024 * 1024)

static DdfIndex s_index;
static DdfScan s_scan;
static DdfReader s_reader;
static DdfGeneric s_generic;
static Arena s_arena;
ARENA_STORAGE(s_storage, TEST_ARENA_BYTES);

/* The built-in time items served: -1 when one's format is none p4 knows. */
static int testTimes(void)
{
    ModelItemDef def;
    const DdfItem *item;
    const char *zone;
    DcStatus status;
    DcAtom time;
    uint32_t i;
    int served = 0;

    if (DcAtoms_Find(Harness_Atoms(), DC_STR("ISO 8601 timestamp"), &time) != DC_OK)
        return -1;

    for (i = 0; i < s_generic.count; i++)
    {
        item = &s_generic.items[i];

        if (item->datatype != time || item->format == 0)
            continue;

        zone = 0;

        if (item->zone != 0)
            zone = DcAtoms_Text(Harness_Atoms(), item->zone).text;

        status = ModelItem_DefineTime(&def, DcAtoms_Text(Harness_Atoms(), item->format).text, zone);

        if (status == DC_OK)
            served++;
        else if (status != DC_ERR_UNSUPPORTED)
            return -1;
    }

    return served;
}

/* The built-in items first: the program's directory's are not read then, a user's are,
   each taking the place of the built-in one of its id. */
static void testBuiltIn(const char *root)
{
    static const char userOn[] = "{\"schema\": \"resourceitem1.schema.json\", \"id\": \"state/on\", "
                                 "\"datatype\": \"String\", \"access\": \"R\", \"public\": true, "
                                 "\"description\": \"\"}";
    const char *refusal = 0;
    DdfCompileReport report;
    const DdfItem *item;
    uint32_t builtIn;
    DcAtom on = 0;
    DcAtom string = 0;

    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    Arena_Init(&s_arena, s_storage, TEST_ARENA_BYTES);
    DdfScan_Init(&s_scan, &s_reader);
    builtIn = DdfItems_Load(&s_generic, &s_arena, s_index.tokens, DDF_TOKEN_MAX, &refusal);
    CHECK(builtIn == DdfItemFiles()->count && builtIn >= 232 && refusal == 0, "every built-in item is taken");
    CHECK(s_generic.deviceItemCount == 14, "and the device's own resource with them, its fourteen items");
    CHECK(testTimes() == 8, "the built-in times' formats are p4's, eight of them served");
    CHECK(s_generic.virtualTypeCount == 19, "the virtual sensors' types with them: legacy's 18 CLIP types and Daylight");
    CHECK(DcAtoms_Find(Harness_Atoms(), DC_STR("state/presence"), &on) == DC_OK &&
              (item = DdfGeneric_Item(&s_generic, on)) != 0 && item->isNotKept &&
              DcAtoms_Find(Harness_Atoms(), DC_STR("attr/mode"), &on) == DC_OK &&
              (item = DdfGeneric_Item(&s_generic, on)) != 0 && !item->isNotKept && item->keepExceptCount == 1 &&
              item->keepExcept[0] == 1,
          "presence is not kept, attr/mode not in scenes mode, as their item files say");
    CHECK(DdfScan_Directory(&s_scan, &s_index, &s_generic, &s_arena, root, DDF_LOCATION_SYSTEM) == DC_OK &&
          s_scan.stats.genericItems == 0 && s_scan.stats.compiled == 8 && s_generic.count == builtIn,
          "then the program's directory's items are not read, and its DDFs compile with the built-in ones");

    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfScan_Init(&s_scan, &s_reader);
    CHECK(DdfScan_Directory(&s_scan, &s_index, &s_generic, &s_arena, root, DDF_LOCATION_USER) == DC_OK &&
          s_scan.stats.genericItems == 19 && s_generic.count == builtIn,
          "a user's are, each in the place of the built-in one of its id");

    CHECK(DdfGeneric_AddFile(&s_generic, userOn, sizeof(userOn) - 1, "generic/items/state_on_item.json", 0,
                             &s_arena, s_index.tokens, DDF_TOKEN_MAX, &report) == DC_OK &&
          s_generic.count == builtIn, "an item of an id taken replaces it");
    CHECK(DcAtoms_Find(Harness_Atoms(), DC_STR("state/on"), &on) == DC_OK &&
          DcAtoms_Find(Harness_Atoms(), DC_STR("String"), &string) == DC_OK, "their names are atoms");
    item = DdfGeneric_Item(&s_generic, on);
    CHECK(item && item->datatype == string, "and the later one stands");
}

static void testScan(const char *root)
{
    DdfMatch match;

    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfScan_Init(&s_scan, &s_reader);
    CHECK(DdfScan_Directory(&s_scan, &s_index, 0, 0, root, DDF_LOCATION_SYSTEM) == DC_OK, "the fixtures are read");
    CHECK(s_scan.stats.files == 8 && s_index.entryCount == 8 && s_index.stats.refused == 0,
          "every DDF in them, and none refused");
    CHECK(s_index.constantCount == 56, "the constants come from generic/, which is not read as DDFs");

    DdfIndex_Match(&s_index, "LEDVANCE", "PLUG EU EM T", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "ledvance/ledvance_plug_eu_em_t.json"),
          "the bench's plug matches its DDF");
    DdfIndex_Match(&s_index, "IKEA of Sweden", "TRADFRI bulb GU10 WS 400lm", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "ikea/tradfri_bulb_gu10_ws_400lm.json"),
          "and the GU10 bulb its own, through $MF_IKEA");
    DdfIndex_Match(&s_index, "IKEA of Sweden", "RODRET Dimmer", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "ikea/rodret_dimmer.json"),
          "the RODRET dimmer, whose bindings are groupcast, its own");
    DdfIndex_Match(&s_index, "LUMI", "lumi.weather", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && s_index.entries[match.chosen].isSleeper, "the Xiaomi sensor its own, a sleeper");
    DdfIndex_Match(&s_index, "LUMI", "lumi.sensor_ht", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && s_index.entries[match.chosen].isSleeper, "and the bench's older one its own");
    DdfIndex_Match(&s_index, "eWeLink", "SNZB-03", DDF_STATUS_DEFAULT, &match);
    CHECK(match.count == 2 && match.withScript == 2 && !match.hasChoice,
          "the SNZB-03 has two DDFs a matchexpr tells apart: no choice yet");
    DdfIndex_Match(&s_index, "LiXee", "ZLinky_TIC", DDF_STATUS_DEFAULT, &match);
    CHECK(match.count == 0, "a Draft is left out by default");
    DdfIndex_Match(&s_index, "LiXee", "ZLinky_TIC", 0xffffffffu, &match);
    CHECK(match.count >= 1, "and found when Drafts are enabled");

    CHECK(s_index.entries[0].device == 0, "read without a generic table and an arena, nothing is compiled");

    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    Arena_Init(&s_arena, s_storage, TEST_ARENA_BYTES);
    DdfScan_Init(&s_scan, &s_reader);
    CHECK(DdfScan_Directory(&s_scan, &s_index, &s_generic, &s_arena, root, DDF_LOCATION_SYSTEM) == DC_OK &&
          s_scan.stats.genericItems == 19 && s_scan.stats.compiled == 8 && s_scan.stats.compileRefused == 0,
          "with them, the generic items are read and every DDF is compiled");
    DdfIndex_Match(&s_index, "LEDVANCE", "PLUG EU EM T", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && s_index.entries[match.chosen].device &&
          s_index.entries[match.chosen].device->subDeviceCount == 3, "the plug's DDF compiled, beside its identity");
    CHECK(match.hasChoice && s_index.entries[match.chosen].device &&
          s_index.entries[match.chosen].device->subDevices[0].items[11].parse.cluster == 0x0006,
          "its state/on took its parse function from the generic item");

    testBuiltIn(root);

    DdfIndex_Init(&s_index, Harness_Atoms());
    CHECK(DdfScan_Directory(&s_scan, &s_index, 0, 0, "/nonexistent/ddf", DDF_LOCATION_SYSTEM) == DC_ERR_NOT_FOUND,
          "a directory that is not there is told");
}

int main(int argc, char **argv)
{
    CHECK(argc == 2, "the suite is given the fixtures' directory");

    if (argc == 2)
        testScan(argv[1]);

    return Harness_Finish("unit.ddf_scan");
}
