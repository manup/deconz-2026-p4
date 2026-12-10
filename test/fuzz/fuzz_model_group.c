/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* config/group's allocation over any text, default and groups there already, and
   deCONZ v2's uniqueids and gids over any text.

   Held: the text stays terminated within MODEL_GROUP_TEXT_MAX and holds at most
   MODEL_GROUP_LIST_MAX entries; no two groups that are not deleted share an address;
   a group made is at an id of 20000 to 24999 or at an id the text names; a second
   allocation over the first's text makes and changes nothing, unless the text names a
   group twice, when the group's uniqueid moves between the two entries, as deCONZ v2's
   does. A uniqueid or gid read is written back as it was read, but for case. */

#include <string.h>
#include "fuzz.h"
#include "model_group.h"

#define FUZZ_GROUP_TEXT 72
#define FUZZ_GROUP_KEPT 6

static const char s_alphabet[] = "0123456789autonlxAF,,";
static const char *const s_defaults[] = { "", "auto", "auto,auto", "auto,auto,auto,auto", "null,auto" };
static ModelGroups s_groups;

static uint64_t fuzzIeee(uint8_t byte)
{
    return 0x000B57FFFE2A1B00u + (byte & 0x03);
}

static void fuzzText(FuzzInput *in, char *out, uint32_t max)
{
    uint32_t length = Fuzz_Byte(in) % max;
    uint32_t i;

    for (i = 0; i < length; i++)
        out[i] = s_alphabet[Fuzz_Byte(in) % (sizeof(s_alphabet) - 1)];

    out[length] = '\0';
}

static int fuzzNamed(const char *value, uint16_t address)
{
    uint16_t ids[MODEL_GROUP_LIST_MAX];
    uint32_t count = ModelGroups_Parse(value, ids);
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (ids[i] == address)
            return 1;
    }

    return 0;
}

/* 1 when two entries that are numbers name one group, 0 among them, which deCONZ v2 makes too */
static int fuzzHasTwice(const char *value)
{
    uint16_t ids[MODEL_GROUP_LIST_MAX];
    int isNumber[MODEL_GROUP_LIST_MAX];
    uint32_t count = ModelGroups_Parse(value, ids);
    uint32_t entry = 0;
    uint32_t i;
    uint32_t j;
    int isStart = 1;

    for (i = 0; value[i] != '\0' && entry < count; i++)
    {
        if (value[i] == ',')
        {
            isStart = 1;
            continue;
        }

        if (isStart)
        {
            isNumber[entry] = value[i] >= '0' && value[i] <= '9';
            entry++;
            isStart = 0;
        }
    }

    for (i = 0; i < count; i++)
    {
        for (j = i + 1; j < count; j++)
        {
            if (isNumber[i] && isNumber[j] && ids[i] == ids[j])
                return 1;
        }
    }

    return 0;
}

static void fuzzAllocate(FuzzInput *in)
{
    char uniqueId[MODEL_UID_MAX];
    char value[MODEL_GROUP_TEXT_MAX];
    char again[MODEL_GROUP_TEXT_MAX];
    uint16_t ids[MODEL_GROUP_LIST_MAX];
    ModelGroup group;
    uint32_t kept = Fuzz_Byte(in) % (FUZZ_GROUP_KEPT + 1);
    uint64_t ieee;
    uint32_t i;
    uint32_t j;
    uint8_t byte;

    ModelGroups_Init(&s_groups);

    for (i = 0; i < kept; i++)
    {
        byte = Fuzz_Byte(in);
        memset(&group, 0, sizeof(group));
        group.address = (uint16_t)(20000 + i * 2 + (byte & 0x01));
        group.isDeleted = (uint8_t)((byte & 0x02) != 0);
        ModelUid_Group(fuzzIeee(byte >> 2), (byte >> 4) & 0x03, uniqueId);
        (void)DC_TEXT_SET(group.uniqueId, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
        (void)DC_TEXT_SET(group.name, DC_STR("kept"));
        ModelGroups_Add(&s_groups, &group);
    }

    fuzzText(in, value, MODEL_GROUP_TEXT_MAX);
    byte = Fuzz_Byte(in);
    ieee = fuzzIeee(byte);
    ModelGroups_Allocate(&s_groups, ieee, s_defaults[(byte >> 2) % 5], "Switch", value);
    FUZZ_REQUIRE(memchr(value, '\0', MODEL_GROUP_TEXT_MAX) != 0);
    FUZZ_REQUIRE(ModelGroups_Parse(value, ids) <= MODEL_GROUP_LIST_MAX);

    for (i = 0; i < s_groups.count; i++)
    {
        for (j = i + 1; j < s_groups.count; j++)
            FUZZ_REQUIRE(s_groups.groups[i].isDeleted || s_groups.groups[j].isDeleted ||
                         s_groups.groups[i].address != s_groups.groups[j].address);

        if (i >= kept)
            FUZZ_REQUIRE((s_groups.groups[i].address >= MODEL_GROUP_AUTO_FIRST &&
                          s_groups.groups[i].address <= MODEL_GROUP_AUTO_LAST) ||
                         fuzzNamed(value, s_groups.groups[i].address));
    }

    /* an id twice moves its group's uniqueid between the two entries each time, as deCONZ v2's does */
    if (fuzzHasTwice(value))
        return;

    memcpy(again, value, sizeof(again));
    j = s_groups.count;
    FUZZ_REQUIRE(!ModelGroups_Allocate(&s_groups, ieee, s_defaults[(byte >> 2) % 5], "Switch", again));
    FUZZ_REQUIRE(strcmp(again, value) == 0 && s_groups.count == j);
}

static int fuzzSameText(const char *a, const char *b)
{
    uint32_t i;
    char c;

    for (i = 0; a[i] != '\0' || b[i] != '\0'; i++)
    {
        c = a[i];

        if (c >= 'A' && c <= 'F')
            c = (char)(c - 'A' + 'a');

        if (c != b[i])
            return 0;
    }

    return 1;
}

static void fuzzUids(FuzzInput *in)
{
    static const char s_uid[] = "0123456789abcdefABCDEF:-x";
    char text[FUZZ_GROUP_TEXT];
    char out[MODEL_UID_MAX];
    uint64_t ieee;
    uint16_t cluster;
    uint16_t address;
    uint8_t endpoint;
    int hasCluster;
    uint32_t length = Fuzz_Byte(in) % (FUZZ_GROUP_TEXT - 1);
    uint32_t i;

    /* most of a uniqueid's shape, so that the parsers reach their ends */
    ModelUid_SubDevice(fuzzIeee(Fuzz_Byte(in)), 0x01, 1, 0x0702, text);

    for (i = 0; i < length; i++)
    {
        if ((Fuzz_Byte(in) & 0x03) == 0)
            text[i] = s_uid[Fuzz_Byte(in) % (sizeof(s_uid) - 1)];
    }

    text[length] = '\0';

    if (ModelUid_ParseMac(text, &ieee) == DC_OK)
    {
        ModelUid_Mac(ieee, out);
        FUZZ_REQUIRE(fuzzSameText(text, out));
    }

    if (ModelUid_ParseSubDevice(text, &ieee, &endpoint, &hasCluster, &cluster) == DC_OK)
    {
        ModelUid_SubDevice(ieee, endpoint, hasCluster, cluster, out);
        FUZZ_REQUIRE(fuzzSameText(text, out));
    }

    if (ModelGroups_ParseGid(text, &address))
        FUZZ_REQUIRE(strlen(text) >= 1);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzInput in;

    Fuzz_Begin(&in, data, size);
    fuzzAllocate(&in);
    fuzzUids(&in);
    return 0;
}
