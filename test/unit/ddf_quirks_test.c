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
#include "js_run.h"
#include "zcl_spec.h"

#define TEST_TOKENS 128

#define TEST_ARENA_BYTES (64u * 1024u)

static DdfIndex s_index;
static cj_token s_tokens[TEST_TOKENS];
static DdfQuirks s_quirks;
static uint8_t s_arenaStorage[TEST_ARENA_BYTES];
static Arena s_arena;

static const char s_constants[] = "{ \"manufacturers\": { \"$MF_IKEA\": \"IKEA of Sweden\" } }";

static DcStatus testAdd(const char *text)
{
    return DdfQuirks_Add(&s_quirks, Harness_Atoms(), &s_index, text, Dc_strnlen(text, 1024), "/test.json", 0,
                         &s_arena, s_tokens,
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
    Arena_Init(&s_arena, s_arenaStorage, sizeof(s_arenaStorage));
    DdfIndex_Init(&s_index, Harness_Atoms());
    DdfIndex_AddConstants(&s_index, s_constants, sizeof(s_constants) - 1, s_tokens, TEST_TOKENS);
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
    CHECK(testAdd("{ \"manufacturername\": \"A\", \"frame\": { \"cl\": 1, \"cmd\": 2 }, \"coordinator\": "
                  "{ \"reply\": { \"cmd\": 2, \"fc\": 17, \"script\": \"x.js\" } } }") == DC_ERR_INVALID &&
              testAdd("{ \"frame\": { \"cl\": 1, \"cmd\": 2 }, \"coordinator\": "
                      "{ \"reply\": { \"cmd\": 2, \"fc\": 17, \"script\": \"x.js\" } } }") == DC_ERR_INVALID &&
              s_quirks.count == 0,
          "a frame's quirk naming a device too, or whose script cannot be read");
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

/* the reply script's run: a request's payload, and Param's utc and local */
static const uint8_t *s_payload;
static uint32_t s_payloadLength;
static double s_utc;
static double s_local;

static DcStatus testFrameAt(void *context, uint32_t index, uint8_t *out)
{
    (void)context;

    if (index >= s_payloadLength)
        return DC_ERR_INVALID;

    *out = s_payload[index];
    return DC_OK;
}

static DcStatus testFrameGet(void *context, const char *member, JsValue *out)
{
    (void)context;

    if (!Dc_streq(member, "payloadSize"))
        return DC_ERR_NOT_FOUND;

    *out = Js_Number(s_payloadLength);
    return DC_OK;
}

static DcStatus testParamGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    (void)context;
    (void)arena;

    if (Dc_streq(name, "utc"))
        *out = Js_Number(s_utc);
    else if (Dc_streq(name, "local"))
        *out = Js_Number(s_local);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

/* 1 when the reply's script gave expected for payload at utc and local */
static int testReply(const DdfQuirk *quirk, const uint8_t *payload, uint32_t length, double utc, double local,
                     const char *expected)
{
    uint8_t scratchStorage[4096];
    Arena scratch;
    JsValue result;
    JsError error;
    JsHost host;

    Arena_Init(&scratch, scratchStorage, sizeof(scratchStorage));
    s_payload = payload;
    s_payloadLength = length;
    s_utc = utc;
    s_local = local;
    Dc_memset(&host, 0, sizeof(host));
    host.hasFrame = 1;
    host.hasParam = 1;
    host.srcEp = 1;
    host.clusterId = 0xef00;
    host.frameAt = testFrameAt;
    host.frameGet = testFrameGet;
    host.paramGet = testParamGet;

    return quirk && Js_Run(quirk->reply, &host, &scratch, &result, &error) == DC_OK && result.type == JS_STRING &&
           DcStr_Equal(DcStr_Make(result.text, result.length), DcStr_Bounded(expected, 64));
}

static void testBuiltIn(void)
{
    static const uint8_t request[] = { 0x00, 0x2a };
    const char *refused = (const char *)1;
    const DdfQuirk *sync;
    uint32_t files = 0;
    uint32_t taken;
    uint32_t i;

    testInit();

    for (i = 0; i < DdfQuirkFiles()->count; i++)
        files += DcStr_EndsWith(DcStr_Make(DdfQuirkFiles()->files[i].path, DdfQuirkFiles()->files[i].pathLength),
                                DC_STR(".json"));

    taken = DdfQuirks_Load(&s_quirks, Harness_Atoms(), &s_index, &s_arena, s_tokens, TEST_TOKENS, &refused);
    CHECK(taken == files && taken >= 4 && refused == 0, "every .json of devices/quirks/ taken, its script with it");
    sync = DdfQuirks_FrameReply(&s_quirks, 0xef00, 0x24);
    CHECK(sync && sync->reply && sync->replyCommand == 0x24 && sync->replyControl == 0x11 &&
              !DdfQuirks_FrameReply(&s_quirks, 0xef00, 0x02),
          "Tuya's time sync answered by a frame's quirk, its command 0x24 alone");
    CHECK(testReply(sync, request, sizeof(request), 1795523317, 1795526917, "002a6b0582f56b059105") &&
              testReply(sync, request, 1, 1795523317, 1795512517, "00006b0582f56b0558c5"),
          "its payload as deCONZ v2's: the request's sequence number, 0 without one, UTC and local time, big-endian");
    CHECK(DdfQuirks_Find(&s_quirks, Harness_Atoms(), testAtom("_TZE200_abc"), 0, 1, 0x1002) == 0,
          "a frame's quirk is no device's");
}

int main(void)
{
    testRead();
    testRefused();
    testFind();
    testBuiltIn();
    return Harness_Finish("unit.ddf_quirks");
}
