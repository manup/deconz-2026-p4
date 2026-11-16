/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/ddf/ddf_index: a DDF's identity read, refused or left out, and the match of a
   device to it by legacy deCONZ's rules. */

#include "harness.h"
#include "ddf_index.h"
#include "dc_mem.h"
#include "harness_atoms.h"

static DdfIndex s_index;

static const char s_constants[] = "{ \"schema\": \"constants1.schema.json\", "
                                  "\"manufacturers\": { \"$MF_IKEA\": \"IKEA of Sweden\", \"$MF_LUMI\": \"LUMI\" }, "
                                  "\"device-types\": { \"$TYPE_SMART_PLUG\": \"Smart plug\" } }";

static DcStatus testAdd(const char *json, const char *path, DdfLocation location)
{
    return DdfIndex_AddFile(&s_index, json, Dc_strnlen(json, 4096), path, location);
}

static void testInit(void)
{
    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfIndex_AddConstants(&s_index, s_constants, sizeof(s_constants) - 1);
}

static void testConstantsAndIdentity(void)
{
    DdfMatch match;

    testInit();
    CHECK(s_index.constantCount == 3, "the constants of both groups are read");
    CHECK(Dc_streq(DdfIndex_Resolve(&s_index, "$MF_IKEA"), "IKEA of Sweden"), "a manufacturer constant resolves");
    CHECK(Dc_streq(DdfIndex_Resolve(&s_index, "$MF_NONE"), "$MF_NONE"), "one that names none stays as it is");
    CHECK(Dc_streq(DdfIndex_Resolve(&s_index, "LEDVANCE"), "LEDVANCE"), "and a plain name is itself");

    CHECK(testAdd("{\"manufacturername\": \"$MF_IKEA\", \"modelid\": \"TRADFRI bulb GU10 WS 400lm\", "
                  "\"status\": \"Gold\", \"sleeper\": false}", "ikea/gu10.json", DDF_LOCATION_SYSTEM) == DC_OK,
          "a DDF with one pair is added");
    CHECK(testAdd("{\"manufacturername\": [\"LUMI\", \"$MF_LUMI\"], \"modelid\": [\"lumi.weather\", \"lumi.sens\"], "
                  "\"status\": \"gold\", \"sleeper\": true}", "xiaomi/ht.json", DDF_LOCATION_SYSTEM) == DC_OK,
          "and one with two");
    CHECK(s_index.entryCount == 2 && s_index.pairCount == 3, "three pairs in two entries");
    CHECK(s_index.entries[1].isSleeper && !s_index.entries[0].isSleeper, "a sleeper is told");
    CHECK(s_index.entries[1].status == DDF_STATUS_GOLD, "a status is read but for case");

    DdfIndex_Match(&s_index, "IKEA of Sweden", "TRADFRI bulb GU10 WS 400lm", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "ikea/gu10.json"),
          "a device matches the DDF its constant named");
    DdfIndex_Match(&s_index, "ikea of sweden", "TRADFRI bulb GU10 WS 400lm", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice, "its manufacturer but for case too");
    CHECK(testAdd("{\"manufacturername\": \"\xc3\x84" "BC\", \"modelid\": \"x1\", \"status\": \"Gold\"}", "abc/x1.json",
                  DDF_LOCATION_SYSTEM) == DC_OK, "a DDF of a manufacturer that is not all ASCII");
    DdfIndex_Match(&s_index, "\xc3\x84" "bc", "x1", DDF_STATUS_DEFAULT, &match);
    CHECK(!match.hasChoice, "matches but for case not at all, as legacy's lower case hash leaves such a name as it is");
    DdfIndex_Match(&s_index, "\xc3\x84" "BC", "x1", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice, "and exactly as before");
    DdfIndex_Match(&s_index, "IKEA of Sweden", "tradfri bulb GU10 WS 400lm", DDF_STATUS_DEFAULT, &match);
    CHECK(!match.hasChoice && match.count == 0, "but its model only exactly");
    DdfIndex_Match(&s_index, "LUMI", "lumi.sens", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "xiaomi/ht.json"),
          "the second pair of a DDF matches it as well");
    DdfIndex_Match(&s_index, "IKEA of Sweden", "lumi.sens", DDF_STATUS_DEFAULT, &match);
    CHECK(!match.hasChoice, "a pair is a pair: another's manufacturer does not match");
}

static void testRefusals(void)
{
    static const char tooLong[] = "{\"manufacturername\": \"A\", \"modelid\": "
                                  "\"0123456789012345678901234567890123456789012345678901234567890123\"}";
    uint32_t pool;
    uint32_t pairs;

    testInit();
    pool = s_index.poolUsed;
    pairs = s_index.pairCount;
    CHECK(testAdd("{\"manufacturername\": [\"A\", \"B\"], \"modelid\": [\"x\"]}", "a.json", DDF_LOCATION_SYSTEM) ==
          DC_ERR_INVALID, "pairs that do not pair are refused");
    CHECK(testAdd("{\"manufacturername\": [\"A\", 1], \"modelid\": [\"x\", \"y\"]}", "b.json", DDF_LOCATION_SYSTEM) ==
          DC_ERR_INVALID, "and a name that is no string");
    CHECK(testAdd(tooLong, "c.json", DDF_LOCATION_SYSTEM) == DC_ERR_INVALID, "and an identifier longer than kept");
    CHECK(testAdd("{\"manufacturername\": \"A\", \"modelid\": \"x\"", "d.json", DDF_LOCATION_SYSTEM) == DC_ERR_INVALID,
          "and JSON cut short");
    CHECK(testAdd("[\"A\"]", "e.json", DDF_LOCATION_SYSTEM) == DC_ERR_INVALID, "and a document that is no object");
    CHECK(s_index.poolUsed == pool && s_index.pairCount == pairs && s_index.entryCount == 0,
          "a refused DDF leaves nothing of itself");
    CHECK(testAdd("{\"schema\": \"resourceitem1.schema.json\", \"name\": \"state/on\"}", "f.json",
                  DDF_LOCATION_SYSTEM) == DC_ERR_NOT_FOUND, "JSON without a modelid is no device DDF");
    CHECK(s_index.stats.refused == 5 && s_index.stats.notDevices == 1, "each is counted for what it was");
}

static void testChoice(void)
{
    DdfMatch match;

    testInit();
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"draft\", \"status\": \"Draft\"}", "1.json",
            DDF_LOCATION_SYSTEM);
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"draft\", \"status\": \"Gold\"}", "2.json", DDF_LOCATION_SYSTEM);
    DdfIndex_Match(&s_index, "M", "draft", DDF_STATUS_DEFAULT, &match);
    CHECK(match.count == 1 && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "2.json"),
          "a Draft is not among the statuses enabled by default");
    DdfIndex_Match(&s_index, "M", "draft", 0xffffffffu, &match);
    CHECK(match.count == 2 && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "2.json"),
          "with every status enabled, a later DDF that is no Draft wins over a Draft");

    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"own\", \"status\": \"Gold\"}", "3.json", DDF_LOCATION_SYSTEM);
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"own\", \"status\": \"Gold\"}", "4.json", DDF_LOCATION_USER);
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"own\", \"status\": \"Gold\"}", "5.json", DDF_LOCATION_SYSTEM);
    DdfIndex_Match(&s_index, "M", "own", DDF_STATUS_DEFAULT, &match);
    CHECK(match.count == 3 && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "4.json"),
          "the user's own DDF wins over the system's, before or after it");

    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"script\", \"status\": \"Gold\", "
            "\"matchexpr\": \"R.endpoints.length === 1\"}", "6.json", DDF_LOCATION_SYSTEM);
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"script\", \"status\": \"Gold\", "
            "\"matchexpr\": \"R.endpoints.length === 2\"}", "7.json", DDF_LOCATION_SYSTEM);
    DdfIndex_Match(&s_index, "M", "script", DDF_STATUS_DEFAULT, &match);
    CHECK(match.count == 2 && match.withScript == 2 && !match.hasChoice,
          "DDFs told apart only by a matchexpr are found, and none is chosen without the interpreter");
    CHECK(Dc_streq(DdfIndex_MatchExpr(&s_index, match.candidates[0]), "R.endpoints.length === 1"),
          "their matchexpr is kept as written");

    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"script\", \"status\": \"Gold\"}", "8.json", DDF_LOCATION_SYSTEM);
    DdfIndex_Match(&s_index, "M", "script", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "8.json") && match.isTentative,
          "a plain DDF beside them is chosen, marked tentative: a matchexpr might have chosen otherwise");
    CHECK(DdfIndex_MatchExpr(&s_index, match.chosen) == 0, "the choice never has a matchexpr of its own");
}

int main(void)
{
    testConstantsAndIdentity();
    testRefusals();
    testChoice();
    return Harness_Finish("unit.ddf_index");
}
