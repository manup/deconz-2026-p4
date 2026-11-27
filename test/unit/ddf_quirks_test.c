/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/ddf/ddf_quirks: a file's match and what the coordinator answers, a constant resolved;
   files of another shape refused; the most specific match a device's; this tree's files
   built in. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "ddf_quirks.h"
#include "zcl_spec.h"

#define TEST_TOKENS 128

static DdfIndex s_index;
static DdfQuirks s_quirks;

static const char s_constants[] = "{ \"manufacturers\": { \"$MF_IKEA\": \"IKEA of Sweden\" } }";

static DcStatus testAdd(const char *text)
{
    return DdfQuirks_Add(&s_quirks, Harness_Atoms(), &s_index, text, Dc_strnlen(text, 1024), s_index.tokens,
                         TEST_TOKENS);
}

static DcAtom testAtom(const char *text)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(text, 64), &atom);
    return atom;
}

static void testInit(void)
{
    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfIndex_AddConstants(&s_index, s_constants, sizeof(s_constants) - 1);
    Dc_memset(&s_quirks, 0, sizeof(s_quirks));
}

static void testRead(void)
{
    const DdfQuirkAnswer *answer;
    const DdfQuirk *quirk;

    testInit();
    CHECK(testAdd("{ \"manufacturername\": \"$MF_IKEA\", \"modelid\": \"TRADFRI remote control\", \"coordinator\": "
                  "{ \"answers\": [ { \"cluster\": \"0x0000\", \"attribute\": \"0xf000\", \"mf\": \"0x1021\", "
                  "\"type\": \"0x23\", \"value\": \"0xd5\" } ], \"ota\": { \"status\": \"ABORT\" } } }") == DC_OK,
          "a file read");
    quirk = &s_quirks.quirks[0];
    answer = &quirk->answers[0];
    CHECK(s_quirks.count == 1 && quirk->manufacturer == testAtom("IKEA of Sweden") &&
              quirk->model == testAtom("TRADFRI remote control") && !quirk->hasManufacturerCode,
          "its manufacturer, a constant resolved, and its model");
    CHECK(quirk->answerCount == 1 && answer->cluster == 0x0000 && answer->attribute == 0xf000 &&
              answer->manufacturerCode == 0x1021 && answer->type == ZCL_TYPE_UINT32 && answer->length == 4 &&
              answer->value[0] == 0xd5 && answer->value[1] == 0 && answer->value[3] == 0,
          "an answer: its attribute, the read's manufacturer code, its value low octet first");
    CHECK(quirk->hasOtaStatus && quirk->otaStatus == ZCL_STATUS_ABORT, "the OTA answer's status by its R8 name");
    CHECK(testAdd("{ \"manufacturercode\": \"0x112e\", \"coordinator\": { \"answers\": [ { \"cluster\": 0, "
                  "\"attribute\": 1, \"type\": \"0x20\", \"value\": 17 } ] } }") == DC_OK &&
              s_quirks.quirks[1].hasManufacturerCode && s_quirks.quirks[1].manufacturerCode == 0x112e &&
              s_quirks.quirks[1].answers[0].value[0] == 17 && !s_quirks.quirks[1].hasOtaStatus,
          "by a manufacturer code alone, numbers as JSON integers");
}

static void testRefused(void)
{
    testInit();
    CHECK(testAdd("{ \"coordinator\": { } }") == DC_ERR_INVALID, "no manufacturer and no code: it would match every device");
    CHECK(testAdd("{ \"modelid\": \"x\", \"manufacturercode\": 1, \"coordinator\": { } }") == DC_ERR_INVALID,
          "a model without its manufacturer");
    CHECK(testAdd("{ \"manufacturername\": \"A\" }") == DC_ERR_INVALID, "nothing for the coordinator");
    CHECK(testAdd("{ \"manufacturername\": \"A\", \"coordinator\": { \"ota\": { \"status\": \"LATER\" } } }") ==
              DC_ERR_INVALID,
          "a status the OTA answer cannot take");
    CHECK(testAdd("{ \"manufacturername\": \"A\", \"coordinator\": { \"answers\": [ { \"cluster\": 0, \"attribute\": 1, "
                  "\"type\": \"0x42\", \"value\": 0 } ] } }") == DC_ERR_INVALID &&
              testAdd("{ \"manufacturername\": \"A\", \"coordinator\": { \"answers\": [ { \"cluster\": 0, \"attribute\": 1, "
                      "\"type\": \"0x20\", \"value\": 256 } ] } }") == DC_ERR_INVALID,
          "an answer of a string, or a value too long for its type");
    CHECK(testAdd("not json") == DC_ERR_INVALID && s_quirks.count == 0, "no JSON; none of them taken");
}

static void testFind(void)
{
    DcAtoms *atoms = Harness_Atoms();
    DcAtom ikea = testAtom("IKEA of Sweden");
    DcAtom remote = testAtom("TRADFRI remote control");
    DcAtom bulb = testAtom("TRADFRI bulb");

    testInit();
    (void)testAdd("{ \"manufacturercode\": \"0x117c\", \"coordinator\": { } }");
    (void)testAdd("{ \"manufacturername\": \"ikea of sweden\", \"coordinator\": { } }");
    (void)testAdd("{ \"manufacturername\": \"$MF_IKEA\", \"modelid\": \"TRADFRI remote control\", \"coordinator\": { } }");
    CHECK(DdfQuirks_Find(&s_quirks, atoms, ikea, remote, 1, 0x117c) == &s_quirks.quirks[2],
          "its model's before its manufacturer's, before its code's");
    CHECK(DdfQuirks_Find(&s_quirks, atoms, ikea, bulb, 1, 0x117c) == &s_quirks.quirks[1],
          "its manufacturer's, but for case, for another model");
    CHECK(DdfQuirks_Find(&s_quirks, atoms, 0, 0, 1, 0x117c) == &s_quirks.quirks[0] &&
              DdfQuirks_Find(&s_quirks, atoms, 0, 0, 0, 0x117c) == 0,
          "a device not named yet by its node descriptor's code, none without one");
    CHECK(DdfQuirks_Find(&s_quirks, atoms, testAtom("LUMI"), 0, 1, 0x115f) == 0, "another's: none");
}

static void testBuiltIn(void)
{
    const char *refused = (const char *)1;
    uint32_t taken;

    testInit();
    taken = DdfQuirks_Load(&s_quirks, Harness_Atoms(), &s_index, s_index.tokens, TEST_TOKENS, &refused);
    CHECK(taken == DdfQuirkFiles()->count && taken >= 3 && refused == 0, "every file of devices/quirks/ taken");
}

int main(void)
{
    testRead();
    testRefused();
    testFind();
    testBuiltIn();
    return Harness_Finish("unit.ddf_quirks");
}
