/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_resourcelinks: /resourcelinks' objects as deCONZ v2 writes them: a link its JSON as
   the model keeps it, the list by the ids' text, 10 before 2, a deleted link left out. */

#include "harness.h"
#include "dc_mem.h"
#include "rest_resourcelinks.h"

static ModelResourceLinks s_links;
static char s_json[1024];

static int testListIs(const char *expected)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestResourceLinks_List(&s_links, &out);
    return JsonWrite_Finish(&out, &text) == DC_OK && DcStr_EqualText(text, expected);
}

int main(void)
{
    ModelResourceLinkInput input;
    ModelResourceLinkRefusal refusal;
    DcIdSet held;
    uint16_t id;
    JsonWrite out;
    DcStr text;

    ModelResourceLinks_Init(&s_links);
    CHECK(testListIs("{}"), "no links: {}");

    Dc_memset(&held, 0, sizeof(held));

    for (id = 1; id <= 9; id++)
        DcIdSet_Add(&held, id);

    ModelResourceLinks_HoldIds(&s_links, &held);
    Dc_memset(&input, 0, sizeof(input));
    input.name = DC_STR("\"ten\"");
    (void)ModelResourceLinks_Make(&s_links, &input, DC_STR("KEY"), &refusal);
    CHECK(ModelResourceLinks_Restore(&s_links, 2, DC_STR("{\"name\": \"two\"}")) &&
              ModelResourceLinks_Restore(&s_links, 3, DC_STR("{\"name\": \"three\"}")) &&
              ModelResourceLinks_Delete(&s_links, 3),
          "links 10 and 2 there, 3 deleted");
    CHECK(testListIs("{\"10\":{\"classid\":0,\"description\":\"\",\"links\":[],\"name\":\"ten\",\"owner\":\"KEY\","
                     "\"recycle\":false,\"type\":\"Link\"},\"2\":{\"description\":\"\",\"name\":\"two\"}}"),
          "the list by the ids' text, as a QMap orders them; the deleted one left out");

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestResourceLinks_Write(&s_links, ModelResourceLinks_Find(&s_links, 2), &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && DcStr_EqualText(text, "{\"description\":\"\",\"name\":\"two\"}"),
          "one link: its JSON as kept");
    return Harness_Finish("unit.rest_resourcelinks");
}
