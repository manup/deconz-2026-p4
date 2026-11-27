/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/json/json_parse: a document parsed into the caller's tokens; its members, elements,
   strings, numbers and booleans looked up by token; an object's members walked in turn,
   nested values passed over; a text that is no JSON, and tokens that run out. */

#include "harness.h"
#include "dc_mem.h"
#include "json_parse.h"

#define TEST_TOKENS 64

static JsonParseToken s_tokens[TEST_TOKENS];

static DcStatus testParse(JsonParse *json, const char *text)
{
    return JsonParse_Document(json, text, Dc_strnlen(text, 1024), s_tokens, TEST_TOKENS);
}

static void testLookups(void)
{
    static const char text[] = "{\"name\": \"plug \\\"4\\\"\", \"on\": true, \"bri\": 128, \"ct\": 2.5, "
                               "\"list\": [1, \"two\", null], \"off\": false}";
    JsonParseRef list;
    char out[16];
    long number;
    int flag;
    JsonParse json;

    CHECK(testParse(&json, text) == DC_OK && JsonParse_IsObject(&json, 0), "an object parsed");
    CHECK(JsonParse_String(&json, JsonParse_Member(&json, 0, "name"), out, sizeof(out)) && Dc_streq(out, "plug \"4\""),
          "a string by its key, unescaped");
    CHECK(!JsonParse_String(&json, JsonParse_Member(&json, 0, "name"), out, 4), "not copied where it does not fit");
    CHECK(JsonParse_Member(&json, 0, "absent") == JSON_PARSE_NONE, "a key it has not: none");
    CHECK(JsonParse_Long(&json, JsonParse_Member(&json, 0, "bri"), &number) && number == 128, "a whole number");
    CHECK(!JsonParse_Long(&json, JsonParse_Member(&json, 0, "ct"), &number) &&
              !JsonParse_Long(&json, JsonParse_Member(&json, 0, "name"), &number),
          "a fraction or a string is no whole number");
    CHECK(JsonParse_Bool(&json, JsonParse_Member(&json, 0, "on"), &flag) && flag == 1 &&
              JsonParse_Bool(&json, JsonParse_Member(&json, 0, "off"), &flag) && flag == 0,
          "true and false");
    CHECK(!JsonParse_Bool(&json, JsonParse_Member(&json, 0, "bri"), &flag), "a number is no boolean");
    CHECK(DcStr_Equal(JsonParse_Raw(&json, JsonParse_Member(&json, 0, "ct")), DC_STR("2.5")) &&
              JsonParse_IsPrimitive(&json, JsonParse_Member(&json, 0, "ct")),
          "a number as it is written");
    list = JsonParse_Member(&json, 0, "list");
    CHECK(JsonParse_IsArray(&json, list) && JsonParse_Count(&json, list) == 3 &&
              JsonParse_IsString(&json, JsonParse_Element(&json, list, 1)) &&
              JsonParse_Element(&json, list, 3) == JSON_PARSE_NONE,
          "an array's elements by index, none past the last");
    CHECK(DcStr_Equal(JsonParse_Extent(&json, list), DC_STR("[1, \"two\", null]")) &&
              DcStr_Equal(JsonParse_Extent(&json, JsonParse_Element(&json, list, 1)), DC_STR("\"two\"")) &&
              DcStr_Equal(JsonParse_Extent(&json, JsonParse_Member(&json, 0, "ct")), DC_STR("2.5")) &&
              JsonParse_Extent(&json, 0).length == sizeof(text) - 1,
          "a value's whole extent: a list to its end, a string with its quotes, the document whole");
}

/* each member in turn, its name and its value; a nested object's members not among them */
static void testMembers(void)
{
    static const char text[] = "{\"a\": 1, \"b\": {\"inner\": 2}, \"c\": [3, 4], \"d\": \"x\"}";
    static const char *const names[] = { "a", "b", "c", "d" };
    JsonParseRef name = JSON_PARSE_NONE;
    JsonParseRef value;
    char out[8];
    uint32_t count = 0;
    int isRight = 1;
    JsonParse json;

    CHECK(testParse(&json, text) == DC_OK, "parsed");

    while ((name = JsonParse_NextMember(&json, 0, name, &value)) != JSON_PARSE_NONE && count < 8)
    {
        isRight = isRight && count < 4 && JsonParse_String(&json, name, out, sizeof(out)) && Dc_streq(out, names[count]);
        count++;
    }

    CHECK(count == 4 && isRight, "four members, in their order; the nested object's own not among them");
    CHECK(JsonParse_NextMember(&json, JsonParse_Member(&json, 0, "b"), JSON_PARSE_NONE, &value) != JSON_PARSE_NONE &&
              DcStr_Equal(JsonParse_Raw(&json, value), DC_STR("2")),
          "and the nested object's walked on its own");
}

static void testRefused(void)
{
    JsonParse json;

    CHECK(testParse(&json, "{\"a\": ") == DC_ERR_INVALID && testParse(&json, "") == DC_ERR_INVALID,
          "a text that is no JSON value");
    CHECK(JsonParse_Document(&json, "[1, 2, 3, 4, 5, 6, 7, 8, 9]", 27, s_tokens, 8) == DC_ERR_NO_SPACE,
          "tokens that run out");
    CHECK(JsonParse_Document(&json, "[1]", 3, s_tokens, 7) == DC_ERR_INVALID, "fewer than 8 tokens: refused, cj's least");
}

int main(void)
{
    testLookups();
    testMembers();
    testRefused();
    return Harness_Finish("unit.json_parse");
}
