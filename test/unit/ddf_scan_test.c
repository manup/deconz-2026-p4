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
   match theirs. */

#include "harness.h"
#include "ddf_scan.h"
#include "dc_mem.h"
#include "harness_atoms.h"

#define TEST_ARENA_BYTES (1024 * 1024)

static DdfIndex s_index;
static DdfScan s_scan;
static DdfGeneric s_generic;
static Arena s_arena;
ARENA_STORAGE(s_storage, TEST_ARENA_BYTES);

static void testScan(const char *root)
{
    DdfMatch match;

    DdfIndex_Init(&s_index, Harness_Atoms());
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
    Dc_memset(&s_scan.stats, 0, sizeof(s_scan.stats));
    CHECK(DdfScan_Directory(&s_scan, &s_index, &s_generic, &s_arena, root, DDF_LOCATION_SYSTEM) == DC_OK &&
          s_scan.stats.genericItems == 16 && s_scan.stats.compiled == 8 && s_scan.stats.compileRefused == 0,
          "with them, the generic items are read and every DDF is compiled");
    DdfIndex_Match(&s_index, "LEDVANCE", "PLUG EU EM T", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && s_index.entries[match.chosen].device &&
          s_index.entries[match.chosen].device->subDeviceCount == 3, "the plug's DDF compiled, beside its identity");
    CHECK(match.hasChoice && s_index.entries[match.chosen].device &&
          s_index.entries[match.chosen].device->subDevices[0].items[11].parse.cluster == 0x0006,
          "its state/on took its parse function from the generic item");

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
