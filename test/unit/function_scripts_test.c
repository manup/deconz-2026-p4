/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* devices/generic/functions/: every built-in function file compiles; xiaomi:special's script
   finds, in each special report of test/fixtures/zcl, the tag deCONZ v2's parseXiaomiZclTag
   finds, or none where it does, its Attr.val that of the value deCONZ v2's walk took; Tuya's
   scripts read and write datapoints as deCONZ v2's parseTuyaData and writeTuyaData do. The
   scripts run with a host of the test's own, as the device layer gives a scripted function's. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "ddf_functions.h"
#include "device_parse.h"
#include "js_run.h"
#include "zcl_codec.h"

#define TEST_ARENA_BYTES (256u * 1024u)
#define TEST_TOKENS 512

static uint8_t s_arenaStorage[TEST_ARENA_BYTES];
static uint8_t s_scratchStorage[TEST_ARENA_BYTES];
static Arena s_arena;
static Arena s_scratch;
static DdfGeneric s_generic;
static cj_token s_tokens[TEST_TOKENS];

#define TEST_PARAMS_MAX 6

/* The frame a script is run on, its Param, and what it set. */
typedef struct TestFrame
{
    const uint8_t *payload;
    uint32_t length;
    uint8_t command;
    uint16_t cluster;
    uint32_t paramCount;
    const char *paramNames[TEST_PARAMS_MAX];
    JsValue params[TEST_PARAMS_MAX];
    int hasVal;
    JsValue id;
    JsValue val;
} TestFrame;

static void testParam(TestFrame *frame, const char *name, JsValue value)
{
    if (frame->paramCount < TEST_PARAMS_MAX)
    {
        frame->paramNames[frame->paramCount] = name;
        frame->params[frame->paramCount] = value;
        frame->paramCount++;
    }
}

static DcStatus testFrameAt(void *context, uint32_t index, uint8_t *out)
{
    const TestFrame *frame = (const TestFrame *)context;

    if (index >= frame->length)
        return DC_ERR_INVALID;

    *out = frame->payload[index];
    return DC_OK;
}

static DcStatus testFrameGet(void *context, const char *member, JsValue *out)
{
    const TestFrame *frame = (const TestFrame *)context;

    if (Dc_streq(member, "cmd"))
        *out = Js_Number(frame->command);
    else if (Dc_streq(member, "payloadSize"))
        *out = Js_Number(frame->length);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

static uint32_t testFrameLength(void *context, uint32_t offset, uint32_t type)
{
    const TestFrame *frame = (const TestFrame *)context;

    if (offset >= frame->length)
        return 0;

    return ZclCodec_StreamLength((uint8_t)type, frame->payload + offset, frame->length - offset);
}

static DcStatus testFrameValue(void *context, Arena *arena, uint32_t offset, uint32_t type, JsValue *out)
{
    const TestFrame *frame = (const TestFrame *)context;
    uint32_t length = testFrameLength(context, offset, type);

    if (length == 0)
        return DC_ERR_INVALID;

    return DeviceParse_AttrValue((uint8_t)type, frame->payload + offset, length, arena, out);
}

static DcStatus testParamGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    const TestFrame *frame = (const TestFrame *)context;
    uint32_t i;

    (void)arena;

    for (i = 0; i < frame->paramCount; i++)
    {
        if (Dc_streq(name, frame->paramNames[i]))
        {
            *out = frame->params[i];
            return DC_OK;
        }
    }

    return DC_ERR_NOT_FOUND;
}

static DcStatus testAttrGet(void *context, Arena *arena, const char *member, JsValue *out)
{
    const TestFrame *frame = (const TestFrame *)context;

    (void)arena;

    if (Dc_streq(member, "val"))
        *out = frame->val;
    else if (Dc_streq(member, "id"))
        *out = frame->id;
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

static DcStatus testAttrSet(void *context, Arena *arena, const char *member, const JsValue *value)
{
    TestFrame *frame = (TestFrame *)context;

    (void)arena;

    if (Dc_streq(member, "val"))
    {
        frame->val = *value;
        frame->hasVal = 1;
    }
    else if (Dc_streq(member, "id"))
    {
        frame->id = *value;
    }

    return DC_OK;
}

/* The script's result on frame, from endpoint 1; -1 when it failed. */
static int testRunFor(const JsProgram *program, TestFrame *frame, JsValue *result)
{
    JsHost host;
    JsError error;

    Dc_memset(&host, 0, sizeof(host));
    host.context = frame;
    host.hasAttr = 1;
    host.hasFrame = 1;
    host.hasParam = 1;
    host.srcEp = 1;
    host.clusterId = frame->cluster;
    host.attrGet = testAttrGet;
    host.attrSet = testAttrSet;
    host.frameAt = testFrameAt;
    host.frameGet = testFrameGet;
    host.frameLength = testFrameLength;
    host.frameValue = testFrameValue;
    host.paramGet = testParamGet;
    frame->hasVal = 0;
    frame->id = Js_Undefined();
    frame->val = Js_Undefined();

    if (Js_Run(program, &host, &s_scratch, result, &error) != DC_OK)
    {
        printf("  the script failed: %s\n", error.message);
        return -1;
    }

    return 0;
}

/* 1 when a parse script found the item's value in frame. */
static int testRun(const JsProgram *program, TestFrame *frame)
{
    JsValue result;

    if (testRunFor(program, frame, &result) != 0)
        return -1;

    return Js_ToBoolean(&result) && frame->hasVal;
}

static const DdfFunctionFile *testFile(const char *name)
{
    DcAtom atom = 0;

    (void)DcAtoms_Find(Harness_Atoms(), DcStr_Bounded(name, 32), &atom);
    return DdfGeneric_Function(&s_generic, atom);
}

static uint32_t testHex(const char *hex, uint8_t *out, uint32_t max)
{
    uint32_t count = 0;
    unsigned value;

    while (count < max && hex[0] && hex[1] && strchr("0123456789abcdef", hex[0]) &&
           strchr("0123456789abcdef", hex[1]) && sscanf(hex, "%2x", &value) == 1)
    {
        out[count] = (uint8_t)value;
        count++;
        hex += 2;
    }

    return count;
}

static void testLoad(void)
{
    const char *refusal = 0;
    uint32_t files = 0;
    uint32_t taken;
    uint32_t i;

    for (i = 0; i < DdfFunctionFiles()->count; i++)
    {
        if (strstr(DdfFunctionFiles()->files[i].path, ".json"))
            files++;
    }

    taken = DdfFunctions_Load(&s_generic, &s_arena, s_tokens, TEST_TOKENS, &refusal);
    CHECK(taken == files && files >= 1 && refusal == 0, "every built-in function file compiles, its scripts with it");
}

/* each case's payload, its tag, and deCONZ v2's answer: none, or the tag, the type and the value's octets */
static void testXiaomiSpecial(const char *casesPath, const char *expectedPath)
{
    const DdfFunctionFile *file = 0;
    char line[2048];
    char expected[2048];
    uint8_t octets[1024];
    uint8_t value[1024];
    FILE *cases = fopen(casesPath, "r");
    FILE *answers = fopen(expectedPath, "r");
    JsValue deconzV2;
    TestFrame frame;
    DcAtom name = 0;
    uint32_t total = 0;
    uint32_t agreed = 0;
    unsigned tag;
    unsigned type;
    char *field;
    int found;

    (void)DcAtoms_Find(Harness_Atoms(), DC_STR("xiaomi:special"), &name);
    file = DdfGeneric_Function(&s_generic, name);
    CHECK(file && file->parse.program, "xiaomi:special's file: a parse script");
    CHECK(cases && answers, "the Xiaomi special report fixtures are there");

    if (!file || !file->parse.program || !cases || !answers)
        return;

    while (fgets(line, sizeof(line), cases) && fgets(expected, sizeof(expected), answers))
    {
        ArenaMark mark = Arena_Mark(&s_scratch);

        expected[strcspn(expected, "\n")] = '\0';
        Dc_memset(&frame, 0, sizeof(frame));
        frame.payload = octets;
        frame.command = 0x0a;

        if (line[0] != '-')
            frame.length = testHex(line, octets, sizeof(octets));

        testParam(&frame, "idx", Js_Number((double)strtoul(strchr(line, '\t') + 1, 0, 16)));
        found = testRun(file->parse.program, &frame);
        total++;

        if (Dc_streq(expected, "none"))
        {
            if (found == 0)
                agreed++;
            else
                printf("  differs: %s    the script found tag %g, deCONZ v2 none\n", line, frame.id.number);
        }
        else
        {
            tag = (unsigned)strtoul(expected, &field, 16);
            type = (unsigned)strtoul(field + 1, &field, 16);
            field++;

            if (DeviceParse_AttrValue((uint8_t)type, value, testHex(field, value, sizeof(value)), &s_scratch,
                                      &deconzV2) != DC_OK)
                deconzV2 = Js_Undefined();

            if (found == 1 && frame.id.type == JS_NUMBER && frame.id.number == tag &&
                Js_StrictEquals(&frame.val, &deconzV2))
                agreed++;
            else
                printf("  differs: %s    deCONZ v2 %s\n", line, expected);
        }

        Arena_Rewind(&s_scratch, mark);
    }

    fclose(cases);
    fclose(answers);
    CHECK(total > 600 && agreed == total, "every special report gives the tag deCONZ v2's walk finds and its value, or "
                                          "none where it does");
}

/* Tuya's datapoint in the frame of payload, asked for dpid: 1 found, Attr in frame. */
static int testTuyaParse(const char *payload, uint8_t command, double dpid, int hasEval, TestFrame *frame)
{
    static uint8_t octets[64];
    const DdfFunctionFile *file = testFile("tuya");

    Dc_memset(frame, 0, sizeof(*frame));
    frame->payload = octets;
    frame->length = testHex(payload, octets, sizeof(octets));
    frame->command = command;
    frame->cluster = 0xef00;
    testParam(frame, "dpid", Js_Number(dpid));

    if (hasEval)
        testParam(frame, "eval", Js_Number(1));

    if (!file || !file->parse.program)
        return -1;

    return testRun(file->parse.program, frame);
}

/* deCONZ v2's parseTuyaData, quirks and all */
static void testTuyaReports(void)
{
    TestFrame frame;

    CHECK(testTuyaParse("00010101000101020400010204020004ffffff9c", 0x02, 1, 1, &frame) == 1 &&
              frame.id.number == 1 && frame.val.type == JS_BOOL && frame.val.number == 1,
          "a report's bool datapoint: true");
    CHECK(testTuyaParse("00010101000101020400010204020004ffffff9c", 0x01, 4, 1, &frame) == 1 &&
              frame.val.type == JS_NUMBER && frame.val.number == -100,
          "a response's signed value, big-endian: -100");
    CHECK(testTuyaParse("00010101000101020400010204020004ffffff9c", 0x06, 2, 1, &frame) == 1 &&
              frame.val.number == 2,
          "a status search's enum");
    CHECK(testTuyaParse("000107050002010203", 0x02, 7, 1, &frame) == 1 && frame.val.number == 258,
          "a bitmap of 2 octets");
    CHECK(testTuyaParse("0001050000040604000103", 0x02, 6, 1, &frame) == 1 && frame.val.number == 3,
          "a raw datapoint's value not skipped: the next datapoint read from inside it");
    CHECK(testTuyaParse("0001010300026162020400010005", 0x02, 2, 1, &frame) == 0,
          "a string ends the frame: what follows it is not read");
    CHECK(testTuyaParse("0001010100010102050003aabbcc", 0x02, 2, 1, &frame) == 1 && frame.val.type == JS_BOOL &&
              frame.val.number == 0,
          "a bitmap of 3 octets read as nothing, keeping the bool the datapoint before it had");
    CHECK(testTuyaParse("00010102000400", 0x02, 1, 1, &frame) == 1 && frame.val.number == 0,
          "a value cut short reads as 0");
    CHECK(testTuyaParse("00010101000101", 0x02, 1, 0, &frame) == 0, "an item without an eval: never, as deCONZ v2's");
    CHECK(testTuyaParse("00010101000101", 0x00, 1, 1, &frame) == 0, "a request, not a report: none");
}

/* The payload Tuya's write script makes of value as dt for dpid, into text; 0 when it makes none. */
static int testTuyaWrite(JsValue value, double dt, int hasEval, char *text, uint32_t cap)
{
    const DdfFunctionFile *file = testFile("tuya");
    JsValue result;
    TestFrame frame;

    Dc_memset(&frame, 0, sizeof(frame));
    testParam(&frame, "dpid", Js_Number(2));
    testParam(&frame, "dt", Js_Number(dt));
    testParam(&frame, "value", value);
    testParam(&frame, "sequence", Js_Number(0x1234));

    if (hasEval)
        testParam(&frame, "eval", Js_Number(1));

    if (!file || !file->write.program || testRunFor(file->write.program, &frame, &result) != 0 ||
        result.type != JS_STRING || result.length + 1 > cap)
        return 0;

    Dc_memcpy(text, result.text, result.length);
    text[result.length] = '\0';
    return 1;
}

/* deCONZ v2's writeTuyaData: its types, its rounding, its octets */
static void testTuyaRequests(void)
{
    char text[64];

    CHECK(testTuyaWrite(Js_Bool(1), 0x10, 1, text, sizeof(text)) && Dc_streq(text, "1234020100010" "1"),
          "a bool: its sequence number, the datapoint, Tuya's bool, length 1, 1");
    CHECK(testTuyaWrite(Js_Number(-100), 0x2b, 1, text, sizeof(text)) && Dc_streq(text, "12340202" "0004ffffff9c"),
          "a signed value, big-endian, two's complement");
    CHECK(testTuyaWrite(Js_Number(2.5), 0x30, 1, text, sizeof(text)) && Dc_streq(text, "123402040001" "03"),
          "an enum, a half rounded up as Qt's QVariant rounds one");
    CHECK(testTuyaWrite(Js_Number(0x1ff), 0x18, 1, text, sizeof(text)) && Dc_streq(text, "123402050001" "ff"),
          "a bitmap of 8 bits: the value cut to its octet");
    CHECK(testTuyaWrite(Js_Number(0x10203), 0x1b, 1, text, sizeof(text)) && Dc_streq(text, "123402050004" "00010203"),
          "a bitmap of 32 bits");
    CHECK(!testTuyaWrite(Js_Number(1), 0x20, 1, text, sizeof(text)) && !testTuyaWrite(Js_Number(1), 0x10, 0, text,
                                                                                         sizeof(text)) &&
              !testTuyaWrite(Js_Undefined(), 0x10, 1, text, sizeof(text)),
          "none of another type, of an item without an eval, or of no value");
}

int main(int argc, char **argv)
{
    Arena_Init(&s_arena, s_arenaStorage, sizeof(s_arenaStorage));
    Arena_Init(&s_scratch, s_scratchStorage, sizeof(s_scratchStorage));
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    testLoad();

    if (argc >= 3)
        testXiaomiSpecial(argv[1], argv[2]);

    testTuyaReports();
    testTuyaRequests();

    return Harness_Finish("unit.function_scripts");
}
