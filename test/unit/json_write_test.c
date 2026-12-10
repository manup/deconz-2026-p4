/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/json/json_write.h: its structure and refusals, and every case of
   test/fixtures/json/cases.txt as deCONZ v2's Json::serialize writes it,
   but where p4 writes valid JSON and deCONZ v2 does not. */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harness.h"
#include "json_write.h"

#define TEST_TEXT_MAX 8192

static int testIs(JsonWrite *out, const char *expected)
{
    DcStr text;

    return JsonWrite_Finish(out, &text) == DC_OK && text.length == strlen(expected) &&
           memcmp(text.text, expected, text.length) == 0 && text.text[text.length] == '\0';
}

static void testStructure(void)
{
    char buffer[256];
    JsonWrite out;

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Key(&out, DC_STR("a"));
    JsonWrite_ArrayBegin(&out);
    JsonWrite_Int(&out, -5);
    JsonWrite_UInt(&out, 18446744073709551615ull);
    JsonWrite_Bool(&out, 1);
    JsonWrite_Bool(&out, 0);
    JsonWrite_Null(&out);
    JsonWrite_ObjectBegin(&out);
    JsonWrite_ObjectEnd(&out);
    JsonWrite_ArrayBegin(&out);
    JsonWrite_ArrayEnd(&out);
    JsonWrite_ArrayEnd(&out);
    JsonWrite_Key(&out, DC_STR("b"));
    JsonWrite_Double(&out, 21.5);
    JsonWrite_Key(&out, DC_STR("c"));
    JsonWrite_String(&out, DC_STR("x"));
    JsonWrite_ObjectEnd(&out);
    CHECK(testIs(&out, "{\"a\":[-5,18446744073709551615,true,false,null,{},[]],\"b\":21.5,\"c\":\"x\"}"),
          "objects and arrays, separated as deCONZ v2 writes them, with no space");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_String(&out, DC_STR("top"));
    CHECK(testIs(&out, "\"top\""), "a lone value at the top");
    JsonWrite_Null(&out);
    CHECK(out.status == DC_ERR_INVALID, "a second one is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Int(&out, 1);
    CHECK(out.status == DC_ERR_INVALID, "a value where a key is due is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Key(&out, DC_STR("a"));
    JsonWrite_Key(&out, DC_STR("b"));
    CHECK(out.status == DC_ERR_INVALID, "a key where its value is due is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ArrayBegin(&out);
    JsonWrite_Key(&out, DC_STR("a"));
    CHECK(out.status == DC_ERR_INVALID, "a key in an array is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Key(&out, DC_STR("a"));
    JsonWrite_ObjectEnd(&out);
    CHECK(out.status == DC_ERR_INVALID, "an object closed before its value is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ArrayBegin(&out);
    JsonWrite_ObjectEnd(&out);
    CHECK(out.status == DC_ERR_INVALID, "an array closed as an object is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ArrayBegin(&out);
    CHECK(JsonWrite_Finish(&out, &(DcStr){0, 0}) == DC_ERR_INVALID, "a value not whole is not finished");
}

static void testKeys(void)
{
    char buffer[256];
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Key(&out, DC_STR("b"));
    JsonWrite_Int(&out, 1);
    JsonWrite_Key(&out, DC_STR("a"));
    JsonWrite_Int(&out, 2);
    CHECK(out.status == DC_ERR_INVALID && JsonWrite_Finish(&out, &text) == DC_ERR_INVALID, "a key out of order is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Key(&out, DC_STR("a"));
    JsonWrite_Int(&out, 1);
    JsonWrite_Key(&out, DC_STR("a"));
    CHECK(out.status == DC_ERR_INVALID, "a key twice is refused");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Key(&out, DC_STR("a\"b"));
    JsonWrite_Int(&out, 1);
    JsonWrite_Key(&out, DC_STR("a\\"));
    JsonWrite_Int(&out, 2);
    JsonWrite_Key(&out, DC_STR("a\x01"));
    CHECK(out.status == DC_ERR_INVALID, "a key is compared with the last as written, its escapes undone");

    JsonWrite_Init(&out, buffer, sizeof(buffer));
    JsonWrite_ObjectBegin(&out);
    JsonWrite_Key(&out, DC_STR("\xef\xbb\xbfz"));
    JsonWrite_Int(&out, 1);
    JsonWrite_Key(&out, DC_STR("y"));
    CHECK(out.status == DC_ERR_INVALID, "a key's leading byte order mark does not count");

    CHECK(JsonWrite_KeyCompare(DC_STR("\xf0\x9f\x98\x80"), DC_STR("\xef\xbf\xbf")) < 0 &&
              JsonWrite_KeyCompare(DC_STR("\x80"), DC_STR("\xef\xbf\xbd")) == 0 && JsonWrite_KeyCompare(DC_STR(""), DC_STR("a")) < 0,
          "keys compare by UTF-16 units, an ill-formed octet a U+FFFD");
}

static void testRoom(void)
{
    static const char whole[] = "{\"key\":[\"text\\n\",-1.5,null]}";
    char buffer[sizeof(whole)];
    uint32_t fitting = 0;
    uint32_t size;
    JsonWrite out;

    for (size = 0; size <= sizeof(whole); size++)
    {
        JsonWrite_Init(&out, buffer, size);
        JsonWrite_ObjectBegin(&out);
        JsonWrite_Key(&out, DC_STR("key"));
        JsonWrite_ArrayBegin(&out);
        JsonWrite_String(&out, DC_STR("text\n"));
        JsonWrite_Double(&out, -1.5);
        JsonWrite_Null(&out);
        JsonWrite_ArrayEnd(&out);
        JsonWrite_ObjectEnd(&out);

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

/* deCONZ v2's answer as p4 writes it: its controls not escaped as \u00xx, its NaN and
   infinities as null. */
static uint32_t testAsP4(const uint8_t *deconzV2, uint32_t length, char *out)
{
    uint32_t at = 0;
    uint32_t i;

    if ((length == 3 && memcmp(deconzV2, "nan", 3) == 0) || (length == 3 && memcmp(deconzV2, "inf", 3) == 0) ||
        (length == 4 && memcmp(deconzV2, "-inf", 4) == 0))
    {
        memcpy(out, "null", 4);
        return 4;
    }

    for (i = 0; i < length; i++)
    {
        if (deconzV2[i] < 0x20)
            at += (uint32_t)snprintf(out + at, 7, "\\u%04x", (unsigned)deconzV2[i]);
        else
        {
            out[at] = (char)deconzV2[i];
            at++;
        }
    }

    return at;
}

/* The keys of a case in the order deCONZ v2's QMap wrote them, from its answer {"k":0,...}. */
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
    JsonWrite out;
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

    JsonWrite_Init(&out, buffer, TEST_TEXT_MAX);
    JsonWrite_ObjectBegin(&out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(&out, ordered[i]);
        JsonWrite_Int(&out, 0);

        if (!DcStr_Equal(ordered[i], given[i]))
            isSameOrder = 0;
    }

    JsonWrite_ObjectEnd(&out);

    if (JsonWrite_Finish(&out, &text) != DC_OK || text.length != answerLength || memcmp(text.text, answer, answerLength) != 0)
        return 0;

    /* in the case's own order, refused unless it is deCONZ v2's */
    JsonWrite_Init(&out, buffer, TEST_TEXT_MAX);
    JsonWrite_ObjectBegin(&out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(&out, given[i]);
        JsonWrite_Int(&out, 0);
    }

    JsonWrite_ObjectEnd(&out);
    return (JsonWrite_Finish(&out, &text) == DC_OK) == isSameOrder;
}

static void testFixtures(const char *casesPath, const char *expectedPath)
{
    static char line[TEST_TEXT_MAX];
    static char expectedLine[TEST_TEXT_MAX];
    static uint8_t deconzV2[TEST_TEXT_MAX];
    static char wanted[TEST_TEXT_MAX];
    static char buffer[TEST_TEXT_MAX];
    static uint8_t octets[1024];
    FILE *cases = fopen(casesPath, "r");
    FILE *answers = fopen(expectedPath, "r");
    uint32_t total = 0;
    uint32_t agreed = 0;
    uint32_t deconzV2Length;
    uint32_t wantedLength;
    uint64_t bits;
    double value;
    char *kind;
    char *field;
    JsonWrite out;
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
        deconzV2Length = testUnhex(expectedLine, deconzV2, sizeof(deconzV2));
        wantedLength = testAsP4(deconzV2, deconzV2Length, wanted);
        JsonWrite_Init(&out, buffer, sizeof(buffer));
        isAgreed = 0;

        if (strcmp(kind, "double") == 0)
        {
            bits = strtoull(field, 0, 16);
            memcpy(&value, &bits, sizeof(value));
            JsonWrite_Double(&out, value);
        }
        else if (strcmp(kind, "string") == 0)
            JsonWrite_String(&out, DcStr_Make((const char *)octets, testUnhex(field, octets, sizeof(octets))));
        else
            isAgreed = testOneKeys(field, (const char *)deconzV2, deconzV2Length, buffer);

        if (strcmp(kind, "keys") != 0)
            isAgreed = JsonWrite_Finish(&out, &text) == DC_OK && text.length == wantedLength &&
                       memcmp(text.text, wanted, wantedLength) == 0;

        total++;

        if (isAgreed)
            agreed++;
        else
            printf("  differs: %s %s, deCONZ v2 %s\n", kind, field, expectedLine);
    }

    fclose(cases);
    fclose(answers);
    CHECK(total > 700 && agreed == total,
          "every value and object is written as deCONZ v2 writes it, or valid where deCONZ v2's is not");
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

    return Harness_Finish("unit.json_write");
}
