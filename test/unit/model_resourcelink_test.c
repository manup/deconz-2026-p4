/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_resourcelink: resource links as deCONZ v2 keeps them: made with its defaults
   and in its order, set, deleted; the lowest id from 1 never given twice in a run; a row taken
   back written in its order, one that is no object or of a member twice refused; a link too long,
   no entry and no room in the pool each refused, the link left as it was. */

#include "harness.h"
#include "dc_mem.h"
#include "model_resourcelink.h"

static ModelResourceLinks s_links;
static char s_long[MODEL_RESOURCELINK_TEXT_MAX + 64];

static ModelResourceLinkInput testInput(const char *name, const char *classid, const char *links)
{
    ModelResourceLinkInput input;

    Dc_memset(&input, 0, sizeof(input));
    input.name = DcStr_Bounded(name, 256);
    input.classid = DcStr_Bounded(classid, 16);
    input.links = DcStr_Bounded(links, sizeof(s_long));
    return input;
}

static int testTextIs(uint16_t id, const char *text)
{
    const ModelResourceLink *link = ModelResourceLinks_Find(&s_links, id);

    return link && DcStr_EqualText(ModelResourceLinks_Text(&s_links, link), text);
}

/* a list of addresses of about length octets */
static const char *testLongLinks(uint32_t length)
{
    uint32_t at = 0;

    s_long[at] = '[';
    at++;

    while (at + 12 < length)
    {
        Dc_memcpy(s_long + at, "\"/lights/1\",", 12);
        at += 12;
    }

    Dc_memcpy(s_long + at, "\"/x\"]", 6);
    return s_long;
}

static void testMade(void)
{
    ModelResourceLinkInput input = testInput("\"opt_x\"", "3001", "[\"/groups/1\",\"/sensors/2\"]");
    ModelResourceLinkRefusal refusal;
    uint16_t id;

    ModelResourceLinks_Init(&s_links);
    id = ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal);
    CHECK(id == 1 && refusal == MODEL_RESOURCELINK_REFUSED_NONE &&
              testTextIs(1, "{\"classid\":3001,\"description\":\"\",\"links\":[\"/groups/1\",\"/sensors/2\"],"
                            "\"name\":\"opt_x\",\"owner\":\"12345\",\"recycle\":false,\"type\":\"Link\"}") &&
              ModelResourceLinks_Find(&s_links, 1)->isSaveDue,
          "made: id 1, deCONZ v2's members in their order, type Link, the owner, description and recycle's "
          "defaults; its row due");

    input.description = DC_STR("\"switch\"");
    input.recycle = DC_STR("true");
    CHECK(ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) == 2 &&
              testTextIs(2, "{\"classid\":3001,\"description\":\"switch\",\"links\":[\"/groups/1\",\"/sensors/2\"],"
                            "\"name\":\"opt_x\",\"owner\":\"12345\",\"recycle\":true,\"type\":\"Link\"}"),
          "a description and recycle given: theirs, the next id");

    CHECK(ModelResourceLinks_Delete(&s_links, 1) && !ModelResourceLinks_Find(&s_links, 1) &&
              !ModelResourceLinks_Delete(&s_links, 1) &&
              ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) == 3,
          "deleted: not found, not deleted twice; its id not given again in the run");
    ModelResourceLinks_Saved(&s_links, &s_links.entries[0]);
    CHECK(s_links.entries[0].id == 0 && ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) == 4,
          "a deleted link saved: its entry free, its id still not given");
}

static void testSet(void)
{
    ModelResourceLinkInput input;

    Dc_memset(&input, 0, sizeof(input));
    input.name = DC_STR("\"renamed\"");
    input.links = DC_STR("[\"/rules/1\"]");
    s_links.entries[1].isSaveDue = 0;
    CHECK(ModelResourceLinks_Set(&s_links, 2, &input) == MODEL_RESOURCELINK_REFUSED_NONE &&
              testTextIs(2, "{\"classid\":3001,\"description\":\"switch\",\"links\":[\"/rules/1\"],"
                            "\"name\":\"renamed\",\"owner\":\"12345\",\"recycle\":true,\"type\":\"Link\"}") &&
              s_links.entries[1].isSaveDue,
          "set: the keys given, the others and the owner as they were; its row due");

    Dc_memset(&input, 0, sizeof(input));
    s_links.entries[1].isSaveDue = 0;
    CHECK(ModelResourceLinks_Set(&s_links, 2, &input) == MODEL_RESOURCELINK_REFUSED_NONE &&
              s_links.entries[1].isSaveDue,
          "set of no key: its row written again, as deCONZ v2 saves it");

    input.links = DcStr_Bounded(testLongLinks(MODEL_RESOURCELINK_TEXT_MAX), sizeof(s_long));
    CHECK(ModelResourceLinks_Set(&s_links, 2, &input) == MODEL_RESOURCELINK_REFUSED_TOO_LONG &&
              testTextIs(2, "{\"classid\":3001,\"description\":\"switch\",\"links\":[\"/rules/1\"],"
                            "\"name\":\"renamed\",\"owner\":\"12345\",\"recycle\":true,\"type\":\"Link\"}") &&
              s_links.stats.tooLong == 1,
          "set past its length: refused, counted, the link as it was");
    CHECK(ModelResourceLinks_Set(&s_links, 9, &input) == MODEL_RESOURCELINK_REFUSED_NOT_FOUND,
          "set of none: not found");
}

static void testRestored(void)
{
    ModelResourceLinkInput input = testInput("\"n\"", "1", "[]");
    ModelResourceLinkRefusal refusal;
    uint8_t held[MODEL_RESOURCELINK_IDS / 8];

    ModelResourceLinks_Init(&s_links);
    CHECK(ModelResourceLinks_Restore(&s_links, 1,
                                     DC_STR("{ \"type\": \"Link\", \"name\": \"pir\", \"links\": [ \"/groups/3\" ],"
                                            " \"classid\": 2020, \"owner\": \"12345\", \"recycle\": false }")) &&
              testTextIs(1, "{\"classid\":2020,\"description\":\"\",\"links\":[\"/groups/3\"],\"name\":\"pir\","
                            "\"owner\":\"12345\",\"recycle\":false,\"type\":\"Link\"}") &&
              !s_links.entries[0].isSaveDue,
          "a row taken back: in deCONZ v2's order, without spaces, description \"\" where missing; no row due");
    CHECK(ModelResourceLinks_Restore(&s_links, 2, DC_STR("{\"description\":null,\"name\":\"a\"}")) &&
              testTextIs(2, "{\"description\":\"\",\"name\":\"a\"}"),
          "a description of null: \"\", as deCONZ v2's load sets it");
    CHECK(!ModelResourceLinks_Restore(&s_links, 3, DC_STR("{\"name\":")) &&
              !ModelResourceLinks_Restore(&s_links, 4, DC_STR("[1]")) &&
              !ModelResourceLinks_Restore(&s_links, 5, DC_STR("")) &&
              !ModelResourceLinks_Restore(&s_links, 6, DC_STR("{\"name\":\"a\",\"name\":\"b\"}")) &&
              s_links.stats.unreadable == 4 && !ModelResourceLinks_Find(&s_links, 3) &&
              !ModelResourceLinks_Find(&s_links, 6),
          "rows of bad JSON, of no object, of none, of a member twice: not taken back, counted");

    Dc_memset(held, 0, sizeof(held));
    held[0] = 0x80;
    ModelResourceLinks_HoldIds(&s_links, held);
    CHECK(ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) == 8,
          "every id read held, a refused row's and one held alone among them: the next made is 8");
}

static void testFull(void)
{
    ModelResourceLinkInput input = testInput("\"n\"", "1", "[]");
    ModelResourceLinkRefusal refusal = MODEL_RESOURCELINK_REFUSED_NONE;
    uint32_t made = 0;
    uint32_t i;

    ModelResourceLinks_Init(&s_links);
    input.links = DcStr_Bounded(testLongLinks(MODEL_RESOURCELINK_TEXT_MAX + 32), sizeof(s_long));
    CHECK(ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) == 0 &&
              refusal == MODEL_RESOURCELINK_REFUSED_TOO_LONG,
          "made past its length: refused");
    input.links = DC_STR("[]");
    CHECK(ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) == 1, "no id taken by it");

    for (i = 1; i < MODEL_RESOURCELINKS_MAX; i++)
        made += ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) != 0;

    CHECK(made == MODEL_RESOURCELINKS_MAX - 1 && ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) == 0 &&
              refusal == MODEL_RESOURCELINK_REFUSED_FULL,
          "every entry taken: refused full");

    ModelResourceLinks_Init(&s_links);
    input.links = DcStr_Bounded(testLongLinks(MODEL_RESOURCELINK_TEXT_MAX - 200), sizeof(s_long));
    made = 0;
    refusal = MODEL_RESOURCELINK_REFUSED_NONE;

    for (i = 0; i < MODEL_RESOURCELINKS_MAX && refusal == MODEL_RESOURCELINK_REFUSED_NONE; i++)
        made += ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) != 0;

    CHECK(refusal == MODEL_RESOURCELINK_REFUSED_FULL && made < MODEL_RESOURCELINKS_MAX &&
              s_links.textBytes <= MODEL_RESOURCELINK_POOL_BYTES && s_links.stats.full == 1,
          "links of the longest: refused full once the pool has no room, counted");
    CHECK(ModelResourceLinks_Delete(&s_links, 1) &&
              ModelResourceLinks_Make(&s_links, &input, DC_STR("12345"), &refusal) != 0,
          "one deleted: its room taken by the next");
}

int main(void)
{
    testMade();
    testSet();
    testRestored();
    testFull();
    return Harness_Finish("unit.model_resourcelink");
}
