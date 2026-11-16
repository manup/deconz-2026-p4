/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_group.h"
#include "dc_mem.h"

#define MODEL_GROUP_ENTRY_MAX 16            /* "auto", "null", "24999", "0x4E20" and their terminator */

typedef struct ModelGroupList
{
    uint32_t count;
    char entries[MODEL_GROUP_LIST_MAX][MODEL_GROUP_ENTRY_MAX];
} ModelGroupList;

void ModelGroups_Init(ModelGroups *groups)
{
    Dc_memset(groups, 0, sizeof(*groups));
}

int ModelGroups_Add(ModelGroups *groups, const ModelGroup *group)
{
    if (groups->count >= MODEL_GROUP_MAX)
    {
        groups->refused++;
        return 0;
    }

    groups->groups[groups->count] = *group;
    groups->count++;
    return 1;
}

/* A comma-separated text into its entries, the empty ones left out, as Qt's SkipEmptyParts. */
static void modelGroupSplit(const char *text, ModelGroupList *list)
{
    uint32_t length = 0;
    uint32_t i;

    Dc_memset(list, 0, sizeof(*list));

    if (!text)
        return;

    for (i = 0;; i++)
    {
        if (text[i] != ',' && text[i] != '\0')
        {
            if (length + 1 < MODEL_GROUP_ENTRY_MAX && list->count < MODEL_GROUP_LIST_MAX)
                list->entries[list->count][length] = text[i];

            length++;
            continue;
        }

        if (length > 0 && list->count < MODEL_GROUP_LIST_MAX)
            list->count++;

        length = 0;

        if (text[i] == '\0')
            return;
    }
}

static void modelGroupJoin(const ModelGroupList *list, char out[MODEL_GROUP_TEXT_MAX])
{
    uint32_t length = 0;
    uint32_t n;
    uint32_t i;

    for (i = 0; i < list->count; i++)
    {
        n = Dc_strnlen(list->entries[i], MODEL_GROUP_ENTRY_MAX);

        if (length + n + 2 > MODEL_GROUP_TEXT_MAX)
            break;

        if (i > 0)
        {
            out[length] = ',';
            length++;
        }

        Dc_memcpy(out + length, list->entries[i], n);
        length += n;
    }

    out[length] = '\0';
}

/* Qt's toUInt(&ok, 0): 0x hex, a leading 0 octal, else decimal; the whole text a number. */
static int modelGroupNumber(const char *text, uint32_t *out)
{
    uint32_t base = 10;
    uint32_t value = 0;
    uint32_t digit;
    uint32_t i = 0;
    char c;

    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
    {
        base = 16;
        i = 2;
    }
    else if (text[0] == '0' && text[1] != '\0')
    {
        base = 8;
        i = 1;
    }

    if (text[i] == '\0')
        return 0;

    for (; text[i] != '\0'; i++)
    {
        c = text[i];

        if (c >= '0' && c <= '9')
            digit = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            digit = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            digit = (uint32_t)(c - 'A' + 10);
        else
            return 0;

        if (digit >= base || value > 0x00ffffffu)
            return 0;

        value = value * base + digit;
    }

    *out = value;
    return 1;
}

/* Group::id(): the address in decimal. */
static void modelGroupId(uint16_t address, char out[MODEL_GROUP_ENTRY_MAX])
{
    char digits[6];
    uint32_t count = 0;
    uint32_t value = address;
    uint32_t i;

    do
    {
        digits[count] = (char)('0' + value % 10);
        count++;
        value /= 10;
    } while (value != 0);

    for (i = 0; i < count; i++)
        out[i] = digits[count - 1 - i];

    out[count] = '\0';
}

static int modelGroupStartsWith(const char *text, const char *prefix)
{
    uint32_t i;

    for (i = 0; prefix[i] != '\0'; i++)
    {
        if (text[i] != prefix[i])
            return 0;
    }

    return 1;
}

/* legacy's search of an entry: a group of the entry's id or of its uniqueid */
static ModelGroup *modelGroupFind(ModelGroups *groups, const char *entry, const char *uniqueId)
{
    char id[MODEL_GROUP_ENTRY_MAX];
    ModelGroup *group;
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        group = &groups->groups[i];

        if (group->isDeleted)
            continue;

        modelGroupId(group->address, id);

        if (Dc_streq(id, entry) || Dc_streq(group->uniqueId, uniqueId))
            return group;
    }

    return 0;
}

static ModelGroup *modelGroupOfUniqueId(ModelGroups *groups, const char *uniqueId)
{
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        if (!groups->groups[i].isDeleted && groups->groups[i].address != 0 &&
            Dc_streq(groups->groups[i].uniqueId, uniqueId))
            return &groups->groups[i];
    }

    return 0;
}

static int modelGroupIsTaken(const ModelGroups *groups, uint32_t address)
{
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        if (!groups->groups[i].isDeleted && groups->groups[i].address == address)
            return 1;
    }

    return 0;
}

/* A group made for entry i: legacy names it after the sub-device, then " i". */
static int modelGroupMake(ModelGroups *groups, uint32_t address, const char *uniqueId, const char *name, uint32_t i)
{
    ModelGroup group;
    uint32_t length;

    Dc_memset(&group, 0, sizeof(group));
    group.address = (uint16_t)address;
    Dc_memcpy(group.uniqueId, uniqueId, Dc_strnlen(uniqueId, MODEL_GROUP_UNIQUEID_MAX - 1));
    length = Dc_strnlen(name, MODEL_GROUP_NAME_MAX - 5);
    Dc_memcpy(group.name, name, length);
    group.name[length] = ' ';
    modelGroupId((uint16_t)i, group.name + length + 1);
    return ModelGroups_Add(groups, &group);
}

/* An "auto" entry: the device's group of that uniqueid, else a new one at the first free id. */
static int modelGroupAuto(ModelGroups *groups, ModelGroupList *list, uint32_t i, const char *uniqueId,
                          const char *name)
{
    ModelGroup *group = modelGroupOfUniqueId(groups, uniqueId);
    uint32_t address;

    if (group)
    {
        modelGroupId(group->address, list->entries[i]);
        return 1;
    }

    for (address = MODEL_GROUP_AUTO_FIRST; address <= MODEL_GROUP_AUTO_LAST; address++)
    {
        if (modelGroupIsTaken(groups, address))
            continue;

        if (!modelGroupMake(groups, address, uniqueId, name, i))
            return 0;

        modelGroupId((uint16_t)address, list->entries[i]);
        return 1;
    }

    return 0;
}

/* An id entry: its group, made when missing, its uniqueid put right when it is the device's. */
static int modelGroupNamed(ModelGroups *groups, const char *entry, uint32_t i, const char *mac, const char *uniqueId,
                           const char *name)
{
    ModelGroup *group = modelGroupFind(groups, entry, uniqueId);
    uint32_t address;

    /* legacy makes one even at an address another group holds, as "0x4E20" beside 20000,
       and its next save overwrites that one's row; p4 leaves the entry to name that group */
    if (!group)
    {
        if (!modelGroupNumber(entry, &address) || address >= 0xffff || modelGroupIsTaken(groups, address))
            return 0;

        return modelGroupMake(groups, address, uniqueId, name, i);
    }

    if (modelGroupStartsWith(group->uniqueId, mac) && !Dc_streq(group->uniqueId, uniqueId))
    {
        Dc_memset(group->uniqueId, 0, sizeof(group->uniqueId));
        Dc_memcpy(group->uniqueId, uniqueId, Dc_strnlen(uniqueId, MODEL_GROUP_UNIQUEID_MAX - 1));
        return 1;
    }

    return 0;
}

int ModelGroups_Allocate(ModelGroups *groups, uint64_t ieee, const char *defaultValue, const char *name,
                         char value[MODEL_GROUP_TEXT_MAX])
{
    char uniqueId[MODEL_GROUP_UNIQUEID_MAX];
    char mac[MODEL_UID_MAC_MAX];
    ModelGroupList defaults;
    ModelGroupList list;
    uint32_t allocated = 0;
    uint32_t i;

    modelGroupSplit(value, &list);
    modelGroupSplit(defaultValue, &defaults);
    ModelUid_Mac(ieee, mac);

    /* the default's entries fill what the list lacks, and set its length */
    if (defaults.count > 0 && list.count != defaults.count)
    {
        for (i = list.count; i < defaults.count; i++)
            Dc_memcpy(list.entries[i], defaults.entries[i], MODEL_GROUP_ENTRY_MAX);

        list.count = defaults.count;
    }

    for (i = 0; i < list.count; i++)
    {
        ModelUid_Group(ieee, i, uniqueId);

        if (Dc_streq(list.entries[i], "null"))
            continue;

        if (Dc_streq(list.entries[i], "auto"))
            allocated += (uint32_t)modelGroupAuto(groups, &list, i, uniqueId, name);
        else
            allocated += (uint32_t)modelGroupNamed(groups, list.entries[i], i, mac, uniqueId, name);
    }

    modelGroupJoin(&list, value);
    return allocated > 0;
}

uint32_t ModelGroups_Parse(const char *value, uint16_t out[MODEL_GROUP_LIST_MAX])
{
    ModelGroupList list;
    uint32_t number;
    uint32_t i;

    modelGroupSplit(value, &list);

    for (i = 0; i < list.count; i++)
    {
        out[i] = 0;

        if (modelGroupNumber(list.entries[i], &number) && number <= 0xffff)
            out[i] = (uint16_t)number;
    }

    return list.count;
}

int ModelGroups_ParseGid(const char *gid, uint16_t *address)
{
    uint32_t value = 0;
    uint32_t digits = 0;
    uint32_t i = 0;
    char c;

    if (gid[0] == '0' && (gid[1] == 'x' || gid[1] == 'X'))
        i = 2;

    for (; gid[i] != '\0'; i++)
    {
        c = gid[i];

        if (c >= '0' && c <= '9')
            value = value * 16 + (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            value = value * 16 + (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            value = value * 16 + (uint32_t)(c - 'A' + 10);
        else
            return 0;

        digits++;

        if (value > 0xffff)
            return 0;
    }

    if (digits == 0)
        return 0;

    *address = (uint16_t)value;
    return 1;
}

uint32_t ModelGroups_OfDevice(const ModelGroups *groups, uint64_t ieee, ModelGroup *out, uint32_t max)
{
    char mac[MODEL_UID_MAC_MAX];
    uint32_t count = 0;
    uint32_t i;

    ModelUid_Mac(ieee, mac);

    for (i = 0; i < groups->count && count < max; i++)
    {
        if (!groups->groups[i].isDeleted && modelGroupStartsWith(groups->groups[i].uniqueId, mac))
        {
            out[count] = groups->groups[i];
            count++;
        }
    }

    return count;
}
