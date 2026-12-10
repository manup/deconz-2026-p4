/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_group: config/group allocated as deCONZ v2's DEV_AllocateGroup does: the
   default taken and padded, "auto" found by uniqueid or made at the first free id from
   20000, an id's group made when missing, a uniqueid put right, "null" left, deleted
   groups out of the way, two devices apart, the range spent; and the list read back as
   deCONZ v2's binding check reads it. */

#include "harness.h"
#include "model_group.h"
#include "dc_mem.h"

#define TEST_REMOTE 0x000B57FFFE2A1B3Cu
#define TEST_OTHER 0x000B57FFFE2A1B3Du

static ModelGroups s_groups;

static const ModelGroup *testGroup(uint16_t address)
{
    uint32_t i;

    for (i = 0; i < s_groups.count; i++)
    {
        if (s_groups.groups[i].address == address && !s_groups.groups[i].isDeleted)
            return &s_groups.groups[i];
    }

    return 0;
}

static void testGroupRow(uint16_t address, const char *uniqueId, int isDeleted)
{
    ModelGroup group;

    Dc_memset(&group, 0, sizeof(group));
    group.address = address;
    group.isDeleted = (uint8_t)isDeleted;
    (void)DC_TEXT_SET(group.uniqueId, DcStr_Bounded(uniqueId, MODEL_GROUP_UNIQUEID_MAX + 1));
    (void)DC_TEXT_SET(group.name, DC_STR("kept"));
    ModelGroups_Add(&s_groups, &group);
}

static void testAuto(void)
{
    char value[MODEL_GROUP_TEXT_MAX] = "";
    const ModelGroup *group;

    ModelGroups_Init(&s_groups);
    testGroupRow(0xfff0, "", 0);
    CHECK(ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", "RODRET Dimmer", value) && Dc_streq(value, "20000"),
          "an empty config/group takes the default, and auto a new group at 20000, the first id free");
    group = testGroup(20000);
    CHECK(group && Dc_streq(DC_TEXT_GET(group->uniqueId).text, "00:0b:57:ff:fe:2a:1b:3c") && Dc_streq(DC_TEXT_GET(group->name).text, "RODRET Dimmer 0"),
          "the group's uniqueid is the device's mac, its name the sub-device's and its index");
    CHECK(!ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", "RODRET Dimmer", value) && Dc_streq(value, "20000") &&
          s_groups.count == 2, "allocated again, its id finds its group: nothing made, nothing to store");

    Dc_memcpy(value, "auto", 5);
    CHECK(ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", "RODRET Dimmer", value) && Dc_streq(value, "20000") &&
          s_groups.count == 2, "auto again finds the group of the device's uniqueid, as after a reset of the item");

    value[0] = '\0';
    CHECK(ModelGroups_Allocate(&s_groups, TEST_OTHER, "auto,auto", "Switch", value) && Dc_streq(value, "20001,20002"),
          "a second device in the same run gets the next free ids, one an entry");
    group = testGroup(20002);
    CHECK(group && Dc_streq(DC_TEXT_GET(group->uniqueId).text, "00:0b:57:ff:fe:2a:1b:3d-1") && Dc_streq(DC_TEXT_GET(group->name).text, "Switch 1"),
          "the second entry's uniqueid is the mac and -1");
}

static void testLongName(void)
{
    char value[MODEL_GROUP_TEXT_MAX] = "";
    char name[201];
    const ModelGroup *group;

    Dc_memset(name, 'n', 200);
    name[200] = '\0';
    ModelGroups_Init(&s_groups);
    CHECK(ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", name, value), "a sub-device of a long name gets a group");
    group = testGroup(20000);
    CHECK(group && DC_TEXT_GET(group->name).length == 202 && DC_TEXT_GET(group->name).text[201] == '0',
          "whose name is the sub-device's whole, never cut, and its index");
}

static void testNamed(void)
{
    char value[MODEL_GROUP_TEXT_MAX];
    const ModelGroup *group;

    ModelGroups_Init(&s_groups);
    Dc_memcpy(value, "20005", 6);
    CHECK(ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", "RODRET Dimmer", value) && Dc_streq(value, "20005"),
          "a kept id whose group is missing has it made at that id, not a new one");
    group = testGroup(20005);
    CHECK(group && Dc_streq(DC_TEXT_GET(group->uniqueId).text, "00:0b:57:ff:fe:2a:1b:3c"), "with the device's uniqueid");

    ModelGroups_Init(&s_groups);
    testGroupRow(20007, "00:0b:57:ff:fe:2a:1b:3c-1", 0);
    Dc_memcpy(value, "20007", 6);
    CHECK(ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", "RODRET Dimmer", value) &&
          Dc_streq(DC_TEXT_GET(testGroup(20007)->uniqueId).text, "00:0b:57:ff:fe:2a:1b:3c"),
          "a group of the device under the wrong index's uniqueid is put right");

    ModelGroups_Init(&s_groups);
    testGroupRow(20009, "", 0);
    Dc_memcpy(value, "20009,null", 11);
    CHECK(!ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto,auto", "Switch", value) &&
          Dc_streq(value, "20009,null") && s_groups.count == 1,
          "a group of the id that is someone else's is used as it is, and null left alone");

    Dc_memcpy(value, "000000000000000000000020009,000000000000000000000000020009,auto", 64);
    CHECK(!ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto,auto,auto", "Switch", value) &&
          value[0] == '0' && Dc_strnlen(value, MODEL_GROUP_TEXT_MAX) == 63 && s_groups.overlong == 1,
          "a list that might not fit its text rewritten is left as it is, never cut, and counted");

    Dc_memcpy(value, "0x4E2A,20009,auto,auto,auto", 28);
    CHECK(ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto,auto", "Switch", value) &&
          Dc_streq(value, "0x4E2A,20009") && testGroup(0x4e2a),
          "a longer list is cut to the default's length; a hex id is read as deCONZ v2's toUInt reads it");
}

static void testDeletedAndFull(void)
{
    char value[MODEL_GROUP_TEXT_MAX] = "";
    uint32_t address;

    ModelGroups_Init(&s_groups);
    testGroupRow(20000, "00:0b:57:ff:fe:2a:1b:3c", 1);
    CHECK(ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", "RODRET Dimmer", value) && Dc_streq(value, "20000") &&
          s_groups.count == 2, "a deleted group is not found by its uniqueid, and its id is free again");

    ModelGroups_Init(&s_groups);

    for (address = MODEL_GROUP_AUTO_FIRST; address < MODEL_GROUP_AUTO_FIRST + MODEL_GROUP_MAX; address++)
        testGroupRow((uint16_t)address, "", 0);

    value[0] = '\0';
    CHECK(!ModelGroups_Allocate(&s_groups, TEST_REMOTE, "auto", "RODRET Dimmer", value) && Dc_streq(value, "auto") &&
          s_groups.refused == 1, "no room for a group: the entry stays auto, and the refusal is counted");
}

static void testParse(void)
{
    uint16_t ids[MODEL_GROUP_LIST_MAX];
    ModelGroup out[4];

    CHECK(ModelGroups_Parse("20000,auto,null,0x4E21,,0", ids) == 5 && ids[0] == 20000 && ids[1] == 0 && ids[2] == 0 &&
          ids[3] == 0x4e21 && ids[4] == 0, "a list read as the binding check reads it: auto, null and 0 name none");
    CHECK(ModelGroups_Parse("", ids) == 0, "an empty one has no entry");
    CHECK(ModelGroups_ParseGid("0x4E20", &ids[0]) && ids[0] == 0x4e20 && ModelGroups_ParseGid("fff0", &ids[1]) &&
          ids[1] == 0xfff0, "a gid read as deCONZ v2 reads groups.gid: hex, its 0x optional");
    CHECK(!ModelGroups_ParseGid("", &ids[0]) && !ModelGroups_ParseGid("0x", &ids[0]) &&
          !ModelGroups_ParseGid("0x10000", &ids[0]) && !ModelGroups_ParseGid("0xZZZZ", &ids[0]),
          "none from an empty one, a bare 0x, one past 0xffff or one that is no hex");

    ModelGroups_Init(&s_groups);
    testGroupRow(20000, "00:0b:57:ff:fe:2a:1b:3c", 0);
    testGroupRow(20001, "00:0b:57:ff:fe:2a:1b:3d", 0);
    testGroupRow(20002, "00:0b:57:ff:fe:2a:1b:3c-1", 0);
    testGroupRow(20003, "00:0b:57:ff:fe:2a:1b:3c-2", 1);
    CHECK(ModelGroups_OfDevice(&s_groups, TEST_REMOTE, out, 4) == 2 && out[0].address == 20000 &&
          out[1].address == 20002, "a device's own groups are those of its mac, a deleted one left out");
}

static void testById(void)
{
    ModelGroups_Init(&s_groups);
    s_groups.allAddress = 0xfff0;
    testGroupRow(0xfff0, "", 0);
    testGroupRow(5, "", 0);
    testGroupRow(6, "", 1);
    CHECK(ModelGroups_ById(&s_groups, 0) && ModelGroups_ById(&s_groups, 0)->address == 0xfff0 &&
          ModelGroups_ById(&s_groups, 5) && ModelGroups_ById(&s_groups, 5)->address == 5,
          "a group by deCONZ v2's id: 0 the All group, another its address");
    CHECK(!ModelGroups_ById(&s_groups, 6) && !ModelGroups_ById(&s_groups, 7),
          "none for a deleted one, nor one unknown");
}

int main(void)
{
    testAuto();
    testNamed();
    testLongName();
    testDeletedAndFull();
    testParse();
    testById();
    return Harness_Finish("unit.model_group");
}
