/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/js over every distinct script of legacy's DDFs (test/fixtures/js/corpus.txt), each run
   against the same 18 scripted hosts legacy's Duktape ran it against (corpus-expected.txt;
   the fixtures' README says how both were made): its result, Item.val afterwards and the
   R.item() values it wrote, compared with Duktape's. A host's values are the tables below,
   which are the oracle's; a matchexpr has R only, as in legacy. The suite's arguments are
   the two files. Each run has the 64 KiB of scratch the model gives one, the program
   being apart, as in the model's DDF arena. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "js_run.h"

#define TEST_HOSTS 18
#define TEST_LINE_MAX 65536
#define TEST_TEXT_MAX 512
#define TEST_WRITES_MAX 4096
#define TEST_RITEMS_MAX 16
#define TEST_PROGRAM_BYTES (1024 * 1024)
#define TEST_ARENA_BYTES (64 * 1024)            /* DEVICE_SCRATCH_BYTES: what a run has in the model */
#define TEST_SHOWN_MAX 40

/* As JSON, host by host: the oracle's __attr, __id, __item, __rval and __rattr. */
static const char *const s_attr[TEST_HOSTS] = {
    "0", "1", "2", "258", "100", "255", "1200", "65535", "-1550", "4294967295", "true", "false", "\"1.2.3\"", "2150",
    "254", "18", "45317", "11"
};
static const double s_id[TEST_HOSTS] = {
    0x0000, 0x0001, 0x014f, 0x0101, 0x0508, 0x0000, 0x4000, 0xff01, 0x0002, 0x0006, 0x0055, 0x00f7, 0x0021, 0x0020,
    0x0000, 0x0400, 0x0021, 0x0055
};
static const char *const s_item[TEST_HOSTS] = {
    "0", "1", "\"heat\"", "\"off\"", "true", "false", "23.5", "\"auto\"", "3", "\"on\"", "65535", "\"cool\"",
    "\"4660,7\"", "-5", "\"led\"", "2", "\"incandescent\"", "600"
};
static const char *const s_rval[TEST_HOSTS] = {
    "0", "1", "2", "100", "true", "false", "3", "\"on\"", "255", "-1", "12", "\"heat\"", "2700", "3000",
    "\"pir\"", "0", "1", "\"heat\""
};
static const double s_rattr[TEST_HOSTS] = {
    0x000d, 0x0028, 0x002b, 0x002a, 0, 0x23079631, 0x23079630, 1, 2, 3, 0x0015, 0x23079632, 0x000d, 0x0028,
    0x002b, 0, 0x002a, 0x000d
};
static const uint8_t s_endpoints[6][6] = {
    { 3, 0x01, 0x0b, 0x15 }, { 5, 0x0a, 0x0b, 0x15, 0x16, 0x1f }, { 2, 0x01, 0x0b }, { 4, 0x0a, 0x0b, 0x15, 0x16 },
    { 1, 0x01 }, { 4, 0x0a, 0x0b, 0x15, 0x1f }
};

typedef struct TestValue
{
    JsValue value;
    char text[TEST_TEXT_MAX];
} TestValue;

typedef struct TestHost
{
    uint32_t k;
    TestValue item;
    char names[TEST_RITEMS_MAX][64];
    TestValue values[TEST_RITEMS_MAX];
    uint32_t count;
    char writes[TEST_WRITES_MAX];
} TestHost;

static TestHost s_host;
static Arena s_arena;                   /* the runs', as the model's scratch */
static Arena s_programs;                /* the programs', as the DDF arena */
static uint32_t s_peak;
ARENA_STORAGE(s_storage, TEST_ARENA_BYTES);
ARENA_STORAGE(s_programStorage, TEST_PROGRAM_BYTES);

static void testKeep(TestValue *kept, const JsValue *value)
{
    uint32_t length = value->length;

    kept->value = *value;

    if (value->type != JS_STRING)
        return;

    if (length >= TEST_TEXT_MAX)
        length = TEST_TEXT_MAX - 1;

    memcpy(kept->text, value->text, length);
    kept->text[length] = '\0';
    kept->value.text = kept->text;
    kept->value.length = length;
}

/* A table's JSON: a number, a string or a bool. */
static void testJson(const char *text, TestValue *out)
{
    size_t length = strlen(text);

    if (strcmp(text, "true") == 0)
        out->value = Js_Bool(1);
    else if (strcmp(text, "false") == 0)
        out->value = Js_Bool(0);
    else if (text[0] != '"')
        out->value = Js_Number(strtod(text, 0));
    else
    {
        memcpy(out->text, text + 1, length - 2);
        out->text[length - 2] = '\0';
        out->value = Js_StaticString(out->text, (uint32_t)(length - 2));
    }
}

/* The oracle's __show(v). */
static void testShow(const JsValue *value, char *out, size_t cap)
{
    char number[32];
    JsValue json;

    if (value->type == JS_UNDEFINED)
        snprintf(out, cap, "undefined");
    else if (value->type == JS_NULL)
        snprintf(out, cap, "null");
    else if (value->type == JS_BOOL && value->number != 0)
        snprintf(out, cap, "boolean:true");
    else if (value->type == JS_BOOL)
        snprintf(out, cap, "boolean:false");
    else if (value->type == JS_NUMBER)
    {
        Js_NumberText(value->number, number, sizeof(number));
        snprintf(out, cap, "number:%s", number);
    }
    else if (Js_Stringify(&s_arena, value, &json) == DC_OK && json.type == JS_STRING)
    {
        if (value->type == JS_STRING)
            snprintf(out, cap, "string:%.*s", (int)json.length, json.text);
        else
            snprintf(out, cap, "object:%.*s", (int)json.length, json.text);
    }
    else
        snprintf(out, cap, "?");
}

static int testFind(const char *name)
{
    uint32_t i;

    for (i = 0; i < s_host.count; i++)
    {
        if (strcmp(s_host.names[i], name) == 0)
            return (int)i;
    }

    return -1;
}

static DcStatus testItemGet(void *context, Arena *arena, const char *name, JsValue *out)
{
    static TestValue fixed;
    int found;

    (void)context;
    (void)arena;

    if (!name)
    {
        *out = s_host.item.value;
        return DC_OK;
    }

    found = testFind(name);

    if (found >= 0)
    {
        *out = s_host.values[found].value;
        return DC_OK;
    }

    if (strcmp(name, "state/lastupdated") == 0)
        *out = Js_StaticString("2026-11-15T10:20:30.400", 23);
    else if (strcmp(name, "attr/swversion") == 0)
        *out = Js_StaticString("24.4.5", 6);
    else if (strcmp(name, "attr/modelid") == 0 || strcmp(name, "attr/manufacturername") == 0)
    {
        snprintf(fixed.text, sizeof(fixed.text), "abc_%u", (unsigned)s_host.k);
        *out = Js_StaticString(fixed.text, (uint32_t)strlen(fixed.text));
    }
    else if (strncmp(name, "attr/", 5) == 0)
        *out = Js_Number(s_rattr[s_host.k]);
    else
    {
        testJson(s_rval[s_host.k], &fixed);
        *out = fixed.value;
    }

    return DC_OK;
}

static DcStatus testItemSet(void *context, const char *name, const JsValue *value)
{
    char shown[TEST_TEXT_MAX + 16];
    size_t used = strlen(s_host.writes);
    int found;

    (void)context;

    if (value->type != JS_BOOL && value->type != JS_NUMBER && value->type != JS_STRING)
        return DC_ERR_INVALID;

    if (!name)
    {
        testKeep(&s_host.item, value);
        return DC_OK;
    }

    found = testFind(name);

    if (found < 0 && s_host.count < TEST_RITEMS_MAX)
    {
        found = (int)s_host.count;
        s_host.count++;
        snprintf(s_host.names[found], sizeof(s_host.names[found]), "%s", name);
    }

    if (found >= 0)
        testKeep(&s_host.values[found], value);

    testShow(value, shown, sizeof(shown));
    snprintf(s_host.writes + used, sizeof(s_host.writes) - used, "%s=%s;", name, shown);
    return DC_OK;
}

static DcStatus testAttrGet(void *context, Arena *arena, const char *member, JsValue *out)
{
    static TestValue attr;

    (void)context;
    (void)arena;

    if (strcmp(member, "id") == 0)
    {
        *out = Js_Number(s_id[s_host.k]);
        return DC_OK;
    }

    if (strcmp(member, "val") != 0)
        return DC_ERR_NOT_FOUND;

    testJson(s_attr[s_host.k], &attr);
    *out = attr.value;
    return DC_OK;
}

static uint32_t testFrameLength(void)
{
    return 3 + (s_host.k * 5) % 14;
}

static DcStatus testFrameAt(void *context, uint32_t index, uint8_t *out)
{
    (void)context;

    if (index >= testFrameLength())
        return DC_ERR_INVALID;

    /* small octets on every third host, so counts and indices taken from the frame stay in it */
    if (s_host.k % 3 == 2)
        *out = (uint8_t)((index * 3 + s_host.k) % 5);
    else
        *out = (uint8_t)((s_host.k * 73 + index * 41 + 7) & 0xff);

    return DC_OK;
}

static DcStatus testFrameGet(void *context, const char *member, JsValue *out)
{
    (void)context;

    if (strcmp(member, "cmd") == 0)
        *out = Js_Number(s_host.k % 8);
    else if (strcmp(member, "payloadSize") == 0)
        *out = Js_Number(testFrameLength());
    else if (strcmp(member, "isClCmd") == 0)
        *out = Js_Bool((s_host.k & 1) == 1);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

static int testHasCluster(void *context, uint32_t endpoint, uint32_t cluster)
{
    (void)context;

    return (endpoint == 1 || endpoint == 0x0b) && (s_host.k & 1) == 1 && (cluster == 0 || cluster == 6 || cluster == 0xfc03);
}

static void testHost(JsHost *host, uint32_t k, int isMatch)
{
    const uint8_t *endpoints = s_endpoints[k % 6];

    memset(&s_host, 0, sizeof(s_host));
    s_host.k = k;
    testJson(s_item[k], &s_host.item);
    memset(host, 0, sizeof(*host));
    host->hasItem = !isMatch;
    host->hasAttr = !isMatch;
    host->hasFrame = !isMatch;
    host->srcEp = (int32_t)(1 + k % 3);
    host->clusterId = 6;
    host->nowMs = 1789000000000.0 + k * 1000.0;
    host->endpointCount = endpoints[0];
    memcpy(host->endpoints, endpoints + 1, endpoints[0]);
    host->itemGet = testItemGet;
    host->itemSet = testItemSet;
    host->attrGet = testAttrGet;
    host->frameAt = testFrameAt;
    host->frameGet = testFrameGet;
    host->hasCluster = testHasCluster;
}

static void testUnescape(char *s)
{
    char *out = s;

    for (; *s; s++)
    {
        if (s[0] == '\\' && (s[1] == 'n' || s[1] == 't' || s[1] == 'r' || s[1] == '\\'))
        {
            s++;

            if (*s == 'n')
                *out = '\n';
            else if (*s == 't')
                *out = '\t';
            else if (*s == 'r')
                *out = '\r';
            else
                *out = '\\';
        }
        else
        {
            *out = *s;
        }

        out++;
    }

    *out = '\0';
}

/* One source against one host, as the oracle prints it. */
static void testRun(const JsProgram *program, DcStatus compiled, const JsError *compileError, uint32_t number,
                    uint32_t k, int isMatch, char *out, size_t cap)
{
    char shown[TEST_TEXT_MAX + 16];
    char item[TEST_TEXT_MAX + 16];
    JsHost host;
    JsValue result;
    JsError error = *compileError;
    ArenaMark mark = Arena_Mark(&s_arena);
    DcStatus status = compiled;

    testHost(&host, k, isMatch);

    if (status == DC_OK)
        status = Js_Run(program, &host, &s_arena, &result, &error);

    if (status == DC_OK)
        testShow(&result, shown, sizeof(shown));
    else
        snprintf(shown, sizeof(shown), "error:%s", Js_ErrorName(error.kind));

    if (isMatch)
        snprintf(item, sizeof(item), "-");
    else
        testShow(&s_host.item.value, item, sizeof(item));

    snprintf(out, cap, "%u/%u\t%s\t%s\t%s", (unsigned)number, (unsigned)k, shown, item, s_host.writes);
    if (s_arena.used > s_peak)
        s_peak = s_arena.used;

    Arena_Rewind(&s_arena, mark);
}

static char s_line[TEST_LINE_MAX];
static char s_expected[TEST_WRITES_MAX + 2 * TEST_TEXT_MAX];
static char s_got[TEST_WRITES_MAX + 2 * TEST_TEXT_MAX];

static void testChomp(char *s)
{
    size_t length = strlen(s);

    if (length > 0 && s[length - 1] == '\n')
        s[length - 1] = '\0';
}

int main(int argc, char **argv)
{
    const JsProgram *program;
    FILE *sources;
    FILE *answers;
    JsError error;
    DcStatus compiled;
    char *source;
    uint32_t number = 0;
    uint32_t runs = 0;
    uint32_t passed = 0;
    uint32_t shown = 0;
    uint32_t k;
    int isMatch;

    CHECK(argc == 3, "the suite is given the corpus and Duktape's answers");

    if (argc != 3)
        return Harness_Finish("unit.js_corpus");

    sources = fopen(argv[1], "r");
    answers = fopen(argv[2], "r");
    CHECK(sources && answers, "both are read");

    if (!sources || !answers)
        return Harness_Finish("unit.js_corpus");

    Arena_Init(&s_arena, s_storage, TEST_ARENA_BYTES);
    Arena_Init(&s_programs, s_programStorage, TEST_PROGRAM_BYTES);

    while (fgets(s_line, sizeof(s_line), sources))
    {
        testChomp(s_line);
        source = strchr(s_line, '\t');

        if (!source)
            continue;

        number++;
        *source = '\0';
        source++;
        isMatch = strcmp(s_line, "match") == 0;
        testUnescape(source);
        Arena_Reset(&s_arena);
        Arena_Reset(&s_programs);
        program = 0;
        memset(&error, 0, sizeof(error));
        compiled = Js_Compile(source, (uint32_t)strlen(source), &s_programs, &program, &error);

        for (k = 0; k < TEST_HOSTS; k++)
        {
            if (!fgets(s_expected, sizeof(s_expected), answers))
                break;

            testChomp(s_expected);
            testRun(program, compiled, &error, number, k, isMatch, s_got, sizeof(s_got));
            runs++;

            if (strcmp(s_got, s_expected) == 0)
            {
                passed++;
            }
            else if (shown < TEST_SHOWN_MAX)
            {
                printf("source %u, host %u: %.200s\n  duktape: %s\n  p4:      %s\n", (unsigned)number, (unsigned)k,
                       source, s_expected, s_got);
                shown++;
            }
        }
    }

    printf("unit.js_corpus: %u of %u runs (%u sources, %u hosts) as Duktape answers them, %u octets of scratch at most\n",
           (unsigned)passed, (unsigned)runs, (unsigned)number, (unsigned)TEST_HOSTS, (unsigned)s_peak);
    CHECK(number > 400 && runs == number * TEST_HOSTS, "the corpus and its answers are all there");
    CHECK(passed == runs, "every script of legacy's DDFs gives what legacy's Duktape gives");
    fclose(sources);
    fclose(answers);
    return Harness_Finish("unit.js_corpus");
}
