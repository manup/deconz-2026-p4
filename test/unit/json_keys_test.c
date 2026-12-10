/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/json/json_keys: one JSON object's keys as deCONZ v2 walks a PUT's body, in a QMap's order
   of their names, each value's kind and its text as deCONZ v2's QVariant::toString gives it. */

#include "harness.h"
#include "dc_mem.h"
#include "json_keys.h"

static JsonKeys s_keys;

int main(void)
{
    static const char body[] = "{\"on\": true, \"bri\": 100, \"ct\": 2.5, \"alert\": \"select\", \"xy\": [0.1, 0.2], "
                               "\"effect\": null}";

    CHECK(JsonKeys_Parse(DC_STR(body), &s_keys) == DC_OK && s_keys.count == 6, "six keys read");
    CHECK(Dc_streq(s_keys.keys[0].name, "alert") && Dc_streq(s_keys.keys[1].name, "bri") &&
              Dc_streq(s_keys.keys[2].name, "ct") && Dc_streq(s_keys.keys[3].name, "effect") &&
              Dc_streq(s_keys.keys[4].name, "on") && Dc_streq(s_keys.keys[5].name, "xy"),
          "in a QMap's order of their names");
    CHECK(s_keys.keys[0].value == JSON_KEY_STRING && Dc_streq(s_keys.keys[0].text, "select"), "a string, its text");
    CHECK(s_keys.keys[1].value == JSON_KEY_NUMBER && s_keys.keys[1].isInteger && s_keys.keys[1].number == 100 &&
              Dc_streq(s_keys.keys[1].text, "100"),
          "an integer");
    CHECK(s_keys.keys[2].value == JSON_KEY_NUMBER && !s_keys.keys[2].isInteger && Dc_streq(s_keys.keys[2].text, "2.5"),
          "a number with a fraction");
    CHECK(s_keys.keys[3].value == JSON_KEY_OTHER && s_keys.keys[3].text[0] == '\0', "null: no text");
    CHECK(s_keys.keys[4].value == JSON_KEY_BOOL && s_keys.keys[4].number == 1 && Dc_streq(s_keys.keys[4].text, "true"),
          "a bool, 1 for true");
    CHECK(s_keys.keys[5].value == JSON_KEY_OTHER && DcStr_EqualText(s_keys.keys[5].raw, "[0.1, 0.2]"),
          "a list: other, its JSON as written");
    CHECK(JsonKeys_Find(&s_keys, "ct") == &s_keys.keys[2] && !JsonKeys_Find(&s_keys, "c") &&
              DcStr_EqualText(JsonKey_Text(JsonKeys_Find(&s_keys, "alert")), "select"),
          "a key found by its name, its text a view");
    CHECK(DcStr_EqualText(DcStr_Trimmed(DC_STR(" \t\v\f\r\nHall \n")), "Hall") &&
              DcStr_Trimmed(DC_STR(" \t ")).length == 0,
          "trimmed as QString::trimmed: space and \\t to \\r at both ends");
    CHECK(JsonKeys_Parse(DC_STR("{}"), &s_keys) == DC_ERR_INVALID &&
              JsonKeys_Parse(DC_STR("[1]"), &s_keys) == DC_ERR_INVALID &&
              JsonKeys_Parse(DC_STR("{\"on\":"), &s_keys) == DC_ERR_INVALID,
          "no key, no object, no JSON: invalid, deCONZ v2's invalid JSON");
    {
        static const char nested[] = "[1, {\"b\": [2], \"a\": 1}]";
        JsonParseToken tokens[16];
        JsonParse json;

        CHECK(JsonParse_Document(&json, nested, sizeof(nested) - 1, tokens, 16) == DC_OK &&
                  JsonKeys_Read(&json, JsonParse_Element(&json, 0, 1), &s_keys) == DC_OK && s_keys.count == 2 &&
                  Dc_streq(s_keys.keys[0].name, "a") && JsonParse_IsArray(&json, s_keys.keys[1].ref),
              "an object a caller parsed, inside a list: its keys in their order, each value's token");
        CHECK(JsonParse_Document(&json, "{}", 2, tokens, 16) == DC_OK && JsonKeys_Read(&json, 0, &s_keys) == DC_OK &&
                  s_keys.count == 0 && JsonKeys_Parse(DC_STR("{}"), &s_keys) == DC_ERR_INVALID,
              "an object of no key: read as none, where a body's parse refuses it");
    }

    return Harness_Finish("unit.json_keys");
}
