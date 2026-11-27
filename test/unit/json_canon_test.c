/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/json/json_canon: a value written again as legacy's Json::serialize writes it, members
   ordered and set. */

#include <string.h>
#include "harness.h"
#include "json_canon.h"

static char s_out[512];

static int testCanon(const char *in, const JsonCanonMember *members, uint32_t count, const char *expected)
{
    JsonParseToken tokens[64];
    JsonParse json;
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_out, sizeof(s_out));
    return JsonParse_Document(&json, in, (uint32_t)strlen(in), tokens, 64) == DC_OK &&
           JsonCanon_Write(&json, 0, members, count, &out) == DC_OK && JsonWrite_Finish(&out, &text) == DC_OK &&
           strcmp(s_out, expected) == 0;
}

int main(void)
{
    JsonCanonMember members[3];

    CHECK(testCanon("{ \"time\": \"PT00:01:00\", \"command\": {\"method\": \"PUT\", \"body\": {\"on\": true, \"bri\": 1.50},"
                    " \"address\": \"/api/x/lights/1/state\"}, \"name\": \"a\\\"b\" }",
                    0, 0,
                    "{\"command\":{\"address\":\"/api/x/lights/1/state\",\"body\":{\"bri\":1.50,\"on\":true},\"method\":"
                    "\"PUT\"},\"name\":\"a\\\"b\",\"time\":\"PT00:01:00\"}"),
          "no space, each object's members by their names, strings and numbers as written");
    CHECK(testCanon("[3, {\"b\": 1, \"a\": [2, 1]}, null]", 0, 0, "[3,{\"a\":[2,1],\"b\":1},null]"),
          "lists in their order");
    members[0].name = "status";
    members[0].raw = DC_STR("\"disabled\"");
    members[1].name = "etag";
    members[1].raw = DC_STR("\"0123\"");
    members[2].name = "name";
    members[2].raw = DC_STR("");
    CHECK(testCanon("{\"status\": \"enabled\", \"name\": \"x\", \"time\": \"t\"}", members, 3,
                    "{\"etag\":\"0123\",\"status\":\"disabled\",\"time\":\"t\"}"),
          "the top object's members set, one added, one taken out");
    return Harness_Finish("unit.json_canon");
}
