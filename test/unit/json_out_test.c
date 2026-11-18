/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/json/json_out.h: its structure and refusals, and every case of
   test/fixtures/json/cases.txt as legacy's Json::serialize writes it (its README.md),
   but where p4 writes valid JSON and legacy does not. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "json_out.h"

#define TEST_TEXT_MAX 8192

static int testIs(JsonOut *out, const char *expected)
{
    DcStr text;

    return JsonOut_Finish(out, &text) == DC_OK && text.length == strlen(expected) &&
           memcmp(text.text, expected, text.length) == 0 && text.text[text.length] == '\0';
}

static void testStructure(void)
{
    char buffer[256];
    JsonOut out;

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Key(&out, DC_STR("a"));
    JsonOut_ArrayBegin(&out);
    JsonOut_Int(&out, -5);
    JsonOut_UInt(&out, 18446744073709551615ull);
    JsonOut_Bool(&out, 1);
    JsonOut_Bool(&out, 0);
    JsonOut_Null(&out);
    JsonOut_ObjectBegin(&out);
    JsonOut_ObjectEnd(&out);
    JsonOut_ArrayBegin(&out);
    JsonOut_ArrayEnd(&out);
    JsonOut_ArrayEnd(&out);
    JsonOut_Key(&out, DC_STR("b"));
    JsonOut_Double(&out, 21.5);
    JsonOut_Key(&out, DC_STR("c"));
    JsonOut_String(&out, DC_STR("x"));
    JsonOut_ObjectEnd(&out);
    CHECK(testIs(&out, "{\"a\":[-5,18446744073709551615,true,false,null,{},[]],\"b\":21.5,\"c\":\"x\"}"),
          "objects and arrays, separated as legacy writes them, with no space");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_String(&out, DC_STR("top"));
    CHECK(testIs(&out, "\"top\""), "a lone value at the top");
    JsonOut_Null(&out);
    CHECK(out.status == DC_ERR_INVALID, "a second one is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Int(&out, 1);
    CHECK(out.status == DC_ERR_INVALID, "a value where a key is due is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Key(&out, DC_STR("a"));
    JsonOut_Key(&out, DC_STR("b"));
    CHECK(out.status == DC_ERR_INVALID, "a key where its value is due is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ArrayBegin(&out);
    JsonOut_Key(&out, DC_STR("a"));
    CHECK(out.status == DC_ERR_INVALID, "a key in an array is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Key(&out, DC_STR("a"));
    JsonOut_ObjectEnd(&out);
    CHECK(out.status == DC_ERR_INVALID, "an object closed before its value is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ArrayBegin(&out);
    JsonOut_ObjectEnd(&out);
    CHECK(out.status == DC_ERR_INVALID, "an array closed as an object is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ArrayBegin(&out);
    CHECK(JsonOut_Finish(&out, &(DcStr){0, 0}) == DC_ERR_INVALID, "a value not whole is not finished");
}

static void testKeys(void)
{
    char buffer[256];
    JsonOut out;
    DcStr text;

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Key(&out, DC_STR("b"));
    JsonOut_Int(&out, 1);
    JsonOut_Key(&out, DC_STR("a"));
    JsonOut_Int(&out, 2);
    CHECK(out.status == DC_ERR_INVALID && JsonOut_Finish(&out, &text) == DC_ERR_INVALID, "a key out of order is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Key(&out, DC_STR("a"));
    JsonOut_Int(&out, 1);
    JsonOut_Key(&out, DC_STR("a"));
    CHECK(out.status == DC_ERR_INVALID, "a key twice is refused");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Key(&out, DC_STR("a\"b"));
    JsonOut_Int(&out, 1);
    JsonOut_Key(&out, DC_STR("a\\"));
    JsonOut_Int(&out, 2);
    JsonOut_Key(&out, DC_STR("a\x01"));
    CHECK(out.status == DC_ERR_INVALID, "a key is compared with the last as written, its escapes undone");

    JsonOut_Init(&out, buffer, sizeof(buffer));
    JsonOut_ObjectBegin(&out);
    JsonOut_Key(&out, DC_STR("\xef\xbb\xbfz"));
    JsonOut_Int(&out, 1);
    JsonOut_Key(&out, DC_STR("y"));
    CHECK(out.status == DC_ERR_INVALID, "a key's leading byte order mark does not count");

    CHECK(JsonOut_KeyCompare(DC_STR("\xf0\x9f\x98\x80"), DC_STR("\xef\xbf\xbf")) < 0 &&
              JsonOut_KeyCompare(DC_STR("\x80"), DC_STR("\xef\xbf\xbd")) == 0 && JsonOut_KeyCompare(DC_STR(""), DC_STR("a")) < 0,
          "keys compare by UTF-16 units, an ill-formed octet a U+FFFD");
}

static void testRoom(void)
{
    static const char whole[] = "{\"key\":[\"text\\n\",-1.5,null]}";
    char buffer[sizeof(whole)];
    uint32_t fitting = 0;
    uint32_t size;
    JsonOut out;

    for (size = 0; size <= sizeof(whole); size++)
    {
        JsonOut_Init(&out, buffer, size);
        JsonOut_ObjectBegin(&out);
        JsonOut_Key(&out, DC_STR("key"));
        JsonOut_ArrayBegin(&out);
        JsonOut_String(&out, DC_STR("text\n"));
        JsonOut_Double(&out, -1.5);
        JsonOut_Null(&out);
        JsonOut_ArrayEnd(&out);
        JsonOut_ObjectEnd(&out);

        if (size < sizeof(whole) && out.status == DC_ERR_NO_SPACE)
            fitting++;
        else if (size == sizeof(whole) && testIs(&out, whole))
            fitting++;
    }

    CHECK(fitting == sizeof(whole) + 1, "too small a buffer is refused at every size, the text whole in one just enough");
}

static uint32_t testUnhex(const char *hex, uint8_t *out, uint32_t cap)
{
    uint32_t count = 0;
    unsigned value;

    if (hex[0] == '-')
        return 0;

    while (count < cap && sscanf(hex + 2 * count, "%2x", &value) == 1)
    {
        out[count] = (uint8_t)value;
        count++;
    }

    return count;
}

/* Legacy's answer as p4 writes it: its controls not escaped as \u00xx, its NaN and
   infinities as null (docs/internals/http-parity.md). */
static uint32_t testAsP4(const uint8_t *legacy, uint32_t length, char *out)
{
    uint32_t at = 0;
    uint32_t i;

    if ((length == 3 && memcmp(legacy, "nan", 3) == 0) || (length == 3 && memcmp(legacy, "inf", 3) == 0) ||
        (length == 4 && memcmp(legacy, "-inf", 4) == 0))
    {
        memcpy(out, "null", 4);
        return 4;
    }

    for (i = 0; i < length; i++)
    {
        if (legacy[i] < 0x20)
            at += (uint32_t)snprintf(out + at, 7, "\\u%04x", (unsigned)legacy[i]);
        else
        {
            out[at] = (char)legacy[i];
            at++;
        }
    }

    return at;
}

/* The keys of a case in the order legacy's QMap wrote them, from its answer {"k":0,...}. */
static uint32_t testKeysOf(const char *answer, uint32_t length, DcStr *keys, uint32_t cap)
{
    uint32_t count = 0;
    uint32_t at = 1;
    uint32_t end;

    while (at + 1 < length && count < cap && answer[at] == '"')
    {
        end = at + 1;

        while (end < length && answer[end] != '"')
            end++;

        keys[count] = DcStr_Make(answer + at + 1, end - at - 1);
        count++;
        at = end + 4;               /* past ":0, */
    }

    return count;
}

static int testOneKeys(const char *hexList, const char *answer, uint32_t answerLength, char *buffer)
{
    static uint8_t raw[16][64];
    DcStr given[16];
    DcStr ordered[16];
    uint32_t count = 0;
    uint32_t orderedCount;
    const char *at = hexList;
    int isSameOrder = 1;
    JsonOut out;
    DcStr text;
    uint32_t i;

    while (count < 16)
    {
        given[count] = DcStr_Make((const char *)raw[count], testUnhex(at, raw[count], sizeof(raw[count])));
        count++;
        at = strchr(at, ',');

        if (!at)
            break;

        at++;
    }

    orderedCount = testKeysOf(answer, answerLength, ordered, 16);

    if (orderedCount != count)
        return 0;

    JsonOut_Init(&out, buffer, TEST_TEXT_MAX);
    JsonOut_ObjectBegin(&out);

    for (i = 0; i < count; i++)
    {
        JsonOut_Key(&out, ordered[i]);
        JsonOut_Int(&out, 0);

        if (!DcStr_Equal(ordered[i], given[i]))
            isSameOrder = 0;
    }

    JsonOut_ObjectEnd(&out);

    if (JsonOut_Finish(&out, &text) != DC_OK || text.length != answerLength || memcmp(text.text, answer, answerLength) != 0)
        return 0;

    /* in the case's own order, refused unless it is legacy's */
    JsonOut_Init(&out, buffer, TEST_TEXT_MAX);
    JsonOut_ObjectBegin(&out);

    for (i = 0; i < count; i++)
    {
        JsonOut_Key(&out, given[i]);
        JsonOut_Int(&out, 0);
    }

    JsonOut_ObjectEnd(&out);
    return (JsonOut_Finish(&out, &text) == DC_OK) == isSameOrder;
}

static void testFixtures(const char *casesPath, const char *expectedPath)
{
    static char line[TEST_TEXT_MAX];
    static char expectedLine[TEST_TEXT_MAX];
    static uint8_t legacy[TEST_TEXT_MAX];
    static char wanted[TEST_TEXT_MAX];
    static char buffer[TEST_TEXT_MAX];
    static uint8_t octets[1024];
    FILE *cases = fopen(casesPath, "r");
    FILE *answers = fopen(expectedPath, "r");
    uint32_t total = 0;
    uint32_t agreed = 0;
    uint32_t legacyLength;
    uint32_t wantedLength;
    uint64_t bits;
    double value;
    char *kind;
    char *field;
    JsonOut out;
    DcStr text;
    int isAgreed;

    CHECK(cases && answers, "the JSON fixtures are there");

    if (!cases || !answers)
        return;

    while (fgets(line, sizeof(line), cases) && fgets(expectedLine, sizeof(expectedLine), answers))
    {
        expectedLine[strcspn(expectedLine, "\n")] = '\0';
        kind = line;
        field = strchr(line, '\t');

        if (!field)
            continue;

        *field = '\0';
        field++;
        *strchr(field, '\t') = '\0';
        legacyLength = testUnhex(expectedLine, legacy, sizeof(legacy));
        wantedLength = testAsP4(legacy, legacyLength, wanted);
        JsonOut_Init(&out, buffer, sizeof(buffer));
        isAgreed = 0;

        if (strcmp(kind, "double") == 0)
        {
            bits = strtoull(field, 0, 16);
            memcpy(&value, &bits, sizeof(value));
            JsonOut_Double(&out, value);
        }
        else if (strcmp(kind, "string") == 0)
            JsonOut_String(&out, DcStr_Make((const char *)octets, testUnhex(field, octets, sizeof(octets))));
        else
            isAgreed = testOneKeys(field, (const char *)legacy, legacyLength, buffer);

        if (strcmp(kind, "keys") != 0)
            isAgreed = JsonOut_Finish(&out, &text) == DC_OK && text.length == wantedLength &&
                       memcmp(text.text, wanted, wantedLength) == 0;

        total++;

        if (isAgreed)
            agreed++;
        else
            printf("  differs: %s %s, legacy %s\n", kind, field, expectedLine);
    }

    fclose(cases);
    fclose(answers);
    CHECK(total > 700 && agreed == total, "every value and object is written as legacy writes it, or valid where legacy's is not");
}

int main(int argc, char **argv)
{
    testStructure();
    testKeys();
    testRoom();

    if (argc > 2)
        testFixtures(argv[1], argv[2]);
    else
        CHECK(0, "the fixtures are named");

    return Harness_Finish("unit.json_out");
}
