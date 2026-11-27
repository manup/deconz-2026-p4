/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* devices/generic/functions/ (docs/internal/ddf-function-scripts.md): every built-in function
   file compiles; xiaomi:special's script finds, in each special report of
   test/fixtures/zcl, the tag legacy's parseXiaomiZclTag finds, or none where it does, its
   Attr.val that of the value legacy's walk took. The scripts run here with a host of the
   test's own, as the device layer gives a scripted function's. */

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

/* The frame a script is run on, and what it set. */
typedef struct TestFrame
{
    const uint8_t *payload;
    uint32_t length;
    uint8_t command;
    double idx;
    int hasVal;
    JsValue id;
    JsValue val;
} TestFrame;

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

    (void)arena;

    if (!Dc_streq(name, "idx"))
        return DC_ERR_NOT_FOUND;

    *out = Js_Number(frame->idx);
    return DC_OK;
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

/* 1 when the script found something in frame, a report of Basic from endpoint 1. */
static int testRun(const JsProgram *program, TestFrame *frame)
{
    JsHost host;
    JsValue result;
    JsError error;

    Dc_memset(&host, 0, sizeof(host));
    host.context = frame;
    host.hasAttr = 1;
    host.hasFrame = 1;
    host.hasParam = 1;
    host.srcEp = 1;
    host.clusterId = 0x0000;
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

    if (Js_Run(program, &host, &s_scratch, &result, &error) != DC_OK)
    {
        printf("  the script failed: %s\n", error.message);
        return -1;
    }

    return Js_ToBoolean(&result) && frame->hasVal;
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

/* each case's payload, its tag, and legacy's answer: none, or the tag, the type and the value's octets */
static void testXiaomiSpecial(const char *casesPath, const char *expectedPath)
{
    const DdfFunctionFile *file = 0;
    char line[2048];
    char expected[2048];
    uint8_t octets[1024];
    uint8_t value[1024];
    FILE *cases = fopen(casesPath, "r");
    FILE *answers = fopen(expectedPath, "r");
    JsValue legacy;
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

        frame.idx = (double)strtoul(strchr(line, '\t') + 1, 0, 16);
        found = testRun(file->parse.program, &frame);
        total++;

        if (Dc_streq(expected, "none"))
        {
            if (found == 0)
                agreed++;
            else
                printf("  differs: %s    the script found tag %g, legacy none\n", line, frame.id.number);
        }
        else
        {
            tag = (unsigned)strtoul(expected, &field, 16);
            type = (unsigned)strtoul(field + 1, &field, 16);
            field++;

            if (DeviceParse_AttrValue((uint8_t)type, value, testHex(field, value, sizeof(value)), &s_scratch,
                                      &legacy) != DC_OK)
                legacy = Js_Undefined();

            if (found == 1 && frame.id.type == JS_NUMBER && frame.id.number == tag &&
                Js_StrictEquals(&frame.val, &legacy))
                agreed++;
            else
                printf("  differs: %s    legacy %s\n", line, expected);
        }

        Arena_Rewind(&s_scratch, mark);
    }

    fclose(cases);
    fclose(answers);
    CHECK(total > 600 && agreed == total, "every special report gives the tag legacy's walk finds and its value, or "
                                          "none where it does");
}

int main(int argc, char **argv)
{
    Arena_Init(&s_arena, s_arenaStorage, sizeof(s_arenaStorage));
    Arena_Init(&s_scratch, s_scratchStorage, sizeof(s_scratchStorage));
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    testLoad();

    if (argc >= 3)
        testXiaomiSpecial(argv[1], argv[2]);

    return Harness_Finish("unit.function_scripts");
}
