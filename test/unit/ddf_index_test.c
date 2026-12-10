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
   device to it by deCONZ v2's rules. */

#include "harness.h"
#include "ddf_index.h"
#include "dc_digest.h"
#include "dc_mem.h"
#include "harness_atoms.h"

static DdfIndex s_index;
static cj_token s_tokens[DDF_TOKEN_MAX];

static const char s_constants[] = "{ \"schema\": \"constants1.schema.json\", "
                                  "\"manufacturers\": { \"$MF_IKEA\": \"IKEA of Sweden\", \"$MF_LUMI\": \"LUMI\" }, "
                                  "\"device-types\": { \"$TYPE_SMART_PLUG\": \"Smart plug\" } }";

static DcStatus testAdd(const char *json, const char *path, DdfLocation location)
{
    return DdfIndex_AddFile(&s_index, json, Dc_strnlen(json, 4096), path, location, s_tokens, DDF_TOKEN_MAX);
}

static void testInit(void)
{
    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfIndex_AddConstants(&s_index, s_constants, sizeof(s_constants) - 1, s_tokens, DDF_TOKEN_MAX);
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
    CHECK(s_index.entries[0].length == 109 &&
              s_index.entries[0].hash == DcFnv1a_64(DC_FNV1A_64_OFFSET,
                                                    "{\"manufacturername\": \"$MF_IKEA\", \"modelid\": "
                                                    "\"TRADFRI bulb GU10 WS 400lm\", \"status\": \"Gold\", "
                                                    "\"sleeper\": false}", 109),
          "and its file's length and hash, to tell the text compiled is the one indexed");

    DdfIndex_Match(&s_index, "IKEA of Sweden", "TRADFRI bulb GU10 WS 400lm", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "ikea/gu10.json"),
          "a device matches the DDF its constant named");
    DdfIndex_Match(&s_index, "ikea of sweden", "TRADFRI bulb GU10 WS 400lm", DDF_STATUS_DEFAULT, &match);
    CHECK(match.hasChoice, "its manufacturer but for case too");
    CHECK(testAdd("{\"manufacturername\": \"\xc3\x84" "BC\", \"modelid\": \"x1\", \"status\": \"Gold\"}", "abc/x1.json",
                  DDF_LOCATION_SYSTEM) == DC_OK, "a DDF of a manufacturer that is not all ASCII");
    DdfIndex_Match(&s_index, "\xc3\x84" "bc", "x1", DDF_STATUS_DEFAULT, &match);
    CHECK(!match.hasChoice, "matches but for case not at all, as deCONZ v2's lower case hash leaves such a name as it is");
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

/* a test of the matchexprs: true for the entries of s_true, refused for s_refused's, each
   call counted */
static uint32_t s_true[4];
static uint32_t s_trueCount;
static uint32_t s_refused = DDF_INDEX_MAX;
static uint32_t s_tested;

static DdfMatchVerdict testTrueOf(void *context, uint32_t entry)
{
    uint32_t i;

    (void)context;
    s_tested++;

    if (entry == s_refused)
        return DDF_MATCH_REFUSED;

    for (i = 0; i < s_trueCount; i++)
    {
        if (s_true[i] == entry)
            return DDF_MATCH_TRUE;
    }

    return DDF_MATCH_FALSE;
}

static void testMatchTested(const char *manufacturer, const char *model, DdfMatch *match)
{
    DcAtom manufacturerAtom = 0;
    DcAtom modelAtom = 0;

    (void)DcAtoms_Find(Harness_Atoms(), DcStr_Bounded(manufacturer, DDF_ID_MAX), &manufacturerAtom);
    (void)DcAtoms_Find(Harness_Atoms(), DcStr_Bounded(model, DDF_ID_MAX), &modelAtom);
    s_tested = 0;
    DdfIndex_MatchAtoms(&s_index, manufacturerAtom, modelAtom, DDF_STATUS_DEFAULT, testTrueOf, 0, match);
}

/* With a test, as deCONZ v2's DeviceDescriptions::get: a matchexpr is evaluated as its DDF is
   found, one false is no candidate, one true is a candidate as a plain DDF is. */
static void testChoiceTested(void)
{
    DdfMatch match;

    testInit();
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"script\", \"status\": \"Gold\", "
            "\"matchexpr\": \"R.endpoints.length === 1\"}", "0.json", DDF_LOCATION_SYSTEM);
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"script\", \"status\": \"Gold\", "
            "\"matchexpr\": \"R.endpoints.length === 2\"}", "1.json", DDF_LOCATION_SYSTEM);
    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"script\", \"status\": \"Gold\"}", "2.json",
            DDF_LOCATION_SYSTEM);

    s_true[0] = 1;
    s_trueCount = 1;
    testMatchTested("M", "script", &match);
    CHECK(s_tested == 2 && match.count == 2 && match.scriptsFalse == 1 && match.withScript == 0,
          "each matchexpr is tested once, the false one left out");
    CHECK(match.hasChoice && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "1.json") && !match.isTentative,
          "a true one is chosen as the first found, before a plain DDF read after it");

    s_trueCount = 0;
    testMatchTested("M", "script", &match);
    CHECK(match.count == 1 && match.scriptsFalse == 2 && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "2.json"),
          "with both false, the plain DDF is chosen");

    testAdd("{\"manufacturername\": \"M\", \"modelid\": \"script\", \"status\": \"Gold\", "
            "\"matchexpr\": \"true\"}", "3.json", DDF_LOCATION_USER);
    s_true[0] = 3;
    s_trueCount = 1;
    testMatchTested("M", "script", &match);
    CHECK(match.count == 2 && Dc_streq(DdfIndex_Path(&s_index, match.chosen), "3.json"),
          "a user's DDF whose matchexpr is true wins over the system's plain one, as deCONZ v2's order has it");

    testAdd("{\"manufacturername\": [\"M\", \"m\"], \"modelid\": [\"twice\", \"twice\"], \"status\": \"Gold\", "
            "\"matchexpr\": \"false\"}", "4.json", DDF_LOCATION_SYSTEM);
    s_trueCount = 0;
    testMatchTested("M", "twice", &match);
    CHECK(s_tested == 1 && match.scriptsFalse == 1 && match.count == 0 && !match.hasChoice,
          "a DDF two of whose pairs match is tested once, and false is no match");

    s_true[0] = 1;
    s_true[1] = 3;
    s_trueCount = 2;
    s_refused = 3;
    testMatchTested("M", "script", &match);
    CHECK(match.count == 2 && match.refused == 1 && match.scriptsFalse == 1 &&
              Dc_streq(DdfIndex_Path(&s_index, match.chosen), "1.json"),
          "one whose DDF cannot be compiled is left out, counted apart from the false ones");
    s_refused = DDF_INDEX_MAX;
    DdfIndex_RefuseChosen(&s_index, &match);
    CHECK(match.count == 1 && match.refused == 2 && match.hasChoice &&
              Dc_streq(DdfIndex_Path(&s_index, match.chosen), "2.json"),
          "a chosen one dropped gives way to the next");
    DdfIndex_RefuseChosen(&s_index, &match);
    CHECK(match.count == 0 && !match.hasChoice && match.refused == 3, "and the last leaves no choice");

    DdfIndex_Match(&s_index, "M", "script", DDF_STATUS_DEFAULT, &match);
    CHECK(match.count == 4 && match.withScript == 3 && match.isTentative && match.scriptsFalse == 0,
          "without a test, they are reported as before and the choice is tentative");
}

int main(void)
{
    testConstantsAndIdentity();
    testRefusals();
    testChoice();
    testChoiceTested();
    return Harness_Finish("unit.ddf_index");
}
