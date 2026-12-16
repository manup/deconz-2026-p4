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
#include "dc_str.h"
#include "u_sstream_ex.h"

#define MODEL_GROUP_ID_MAX 6                /* "65535" and its terminator */
#define MODEL_GROUP_ID_LEN (MODEL_GROUP_ID_MAX - 1)

/* The entries of a config/group text as views of it, or of an id written for one. */
typedef struct ModelGroupList
{
    uint32_t count;
    DcStr entries[MODEL_GROUP_LIST_MAX];
    char ids[MODEL_GROUP_LIST_MAX][MODEL_GROUP_ID_MAX];
} ModelGroupList;

void ModelGroups_Init(ModelGroups *groups)
{
    Dc_memset(groups, 0, sizeof(*groups));
}

void ModelGroups_MarkSaveDue(ModelGroups *groups, uint16_t address)
{
    ModelGroup *group = ModelGroups_ByAddress(groups, address);

    if (group)
        group->isSaveDue = 1;
}

void ModelGroups_Saved(ModelGroup *group)
{
    group->isSaveDue = 0;
}

ModelGroup *ModelGroups_NextSaveDue(ModelGroups *groups)
{
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        if (groups->groups[i].isSaveDue)
            return &groups->groups[i];
    }

    return 0;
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

/* text into its entries, the empty ones left out; those past MODEL_GROUP_LIST_MAX dropped. */
static void modelGroupSplit(DcStr text, ModelGroupList *list)
{
    DcStr entry;

    list->count = 0;

    while (list->count < MODEL_GROUP_LIST_MAX && DcStr_Split(&text, ',', &entry))
    {
        if (entry.length == 0)
            continue;

        list->entries[list->count] = entry;
        list->count++;
    }
}

/* The entries joined by commas; modelGroupFits made sure they fit. */
static void modelGroupJoin(const ModelGroupList *list, char out[MODEL_GROUP_TEXT_MAX])
{
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, out, MODEL_GROUP_TEXT_MAX);
    out[0] = '\0';

    for (i = 0; i < list->count; i++)
    {
        if (i > 0)
            U_sstream_put_char(&ss, ',');

        U_sstream_put_strn(&ss, list->entries[i].text, list->entries[i].length);
    }
}

/* 1 when the list, each entry turned into an id at most, surely fits a text. */
static int modelGroupFits(const ModelGroupList *list)
{
    uint32_t length = 0;
    uint32_t i;

    for (i = 0; i < list->count; i++)
    {
        length += list->entries[i].length + (i > 0);

        if (list->entries[i].length < MODEL_GROUP_ID_LEN)
            length += MODEL_GROUP_ID_LEN - list->entries[i].length;
    }

    return length < MODEL_GROUP_TEXT_MAX;
}

/* 0x hex, a leading 0 octal, else decimal; the whole text a number. */
static int modelGroupNumber(DcStr text, uint32_t *out)
{
    unsigned long long value;
    const char *end;
    unsigned base = 10;
    uint32_t at = 0;
    int err;

    if (text.length >= 2 && text.text[0] == '0' && (text.text[1] == 'x' || text.text[1] == 'X'))
    {
        base = 16;
        at = 2;
    }
    else if (text.length >= 2 && text.text[0] == '0')
    {
        base = 8;
        at = 1;
    }

    value = U_strtou64(text.text + at, text.length - at, base, &end, &err);

    if (err != 0 || end != text.text + text.length || value > 0xffffffffu)
        return 0;

    *out = (uint32_t)value;
    return 1;
}

/* The address in decimal, into the list's room for entry i. */
static void modelGroupPutId(ModelGroupList *list, uint32_t i, uint16_t address)
{
    U_SStream ss;

    U_sstream_init(&ss, list->ids[i], MODEL_GROUP_ID_MAX);
    U_sstream_put_ulonglong(&ss, address);
    list->entries[i] = DcStr_Make(list->ids[i], U_sstream_pos(&ss));
}

/* a group of the entry's id or of its uniqueid */
static ModelGroup *modelGroupFind(ModelGroups *groups, DcStr entry, DcStr uniqueId)
{
    ModelGroupList id;
    ModelGroup *group;
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        group = &groups->groups[i];

        if (group->isDeleted)
            continue;

        modelGroupPutId(&id, 0, group->address);

        if (DcStr_Equal(id.entries[0], entry) ||
            DcStr_Equal(DC_TEXT_GET(group->uniqueId), uniqueId))
            return group;
    }

    return 0;
}

static ModelGroup *modelGroupOfUniqueId(ModelGroups *groups, DcStr uniqueId)
{
    ModelGroup *group;
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        group = &groups->groups[i];

        if (!group->isDeleted && group->address != 0 &&
            DcStr_Equal(DC_TEXT_GET(group->uniqueId), uniqueId))
            return group;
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

static void modelGroupSetUniqueId(ModelGroup *group, DcStr uniqueId)
{
    (void)DC_TEXT_SET(group->uniqueId, uniqueId);
}

/* A group made for entry i, named name and " i". */
static int modelGroupMake(ModelGroups *groups, uint32_t address, DcStr uniqueId, const char *name, uint32_t i)
{
    char text[MODEL_GROUP_NAME_MAX + 1];
    ModelGroup group;
    U_SStream ss;

    Dc_memset(&group, 0, sizeof(group));
    group.address = (uint16_t)address;
    modelGroupSetUniqueId(&group, uniqueId);
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_strn(&ss, name, Dc_strnlen(name, DC_ATOM_LENGTH_MAX + 1));
    U_sstream_put_char(&ss, ' ');
    U_sstream_put_ulonglong(&ss, i);

    /* never cut: a name longer than a model's is refused with the group */
    if (ss.status != U_SSTREAM_OK || DC_TEXT_SET(group.name, DcStr_Make(text, U_sstream_pos(&ss))) != DC_OK)
    {
        groups->refused++;
        return 0;
    }

    return ModelGroups_Add(groups, &group);
}

/* An "auto" entry: the device's group of that uniqueid, else a new one at the first free id. */
static int modelGroupAuto(ModelGroups *groups, ModelGroupList *list, uint32_t i, DcStr uniqueId, const char *name)
{
    ModelGroup *group = modelGroupOfUniqueId(groups, uniqueId);
    uint32_t address;

    if (group)
    {
        modelGroupPutId(list, i, group->address);
        return 1;
    }

    for (address = MODEL_GROUP_AUTO_FIRST; address <= MODEL_GROUP_AUTO_LAST; address++)
    {
        if (modelGroupIsTaken(groups, address))
            continue;

        if (!modelGroupMake(groups, address, uniqueId, name, i))
            return 0;

        modelGroupPutId(list, i, (uint16_t)address);
        return 1;
    }

    return 0;
}

/* An id entry: its group, made when missing, its uniqueid put right when it is the device's. */
static int modelGroupNamed(ModelGroups *groups, DcStr entry, uint32_t i, DcStr mac, DcStr uniqueId, const char *name)
{
    ModelGroup *group = modelGroupFind(groups, entry, uniqueId);
    DcStr kept;
    uint32_t address;

    /* none made at an address another group holds ("0x4E20" beside 20000) */
    if (!group)
    {
        if (!modelGroupNumber(entry, &address) || address >= 0xffff || modelGroupIsTaken(groups, address))
            return 0;

        return modelGroupMake(groups, address, uniqueId, name, i);
    }

    kept = DC_TEXT_GET(group->uniqueId);

    if (DcStr_StartsWith(kept, mac) && !DcStr_Equal(kept, uniqueId))
    {
        modelGroupSetUniqueId(group, uniqueId);
        return 1;
    }

    return 0;
}

int ModelGroups_Allocate(ModelGroups *groups, uint64_t ieee, const char *defaultValue, const char *name,
                         char value[MODEL_GROUP_TEXT_MAX])
{
    char text[MODEL_GROUP_TEXT_MAX];
    char uniqueId[MODEL_UID_MAX];
    char mac[MODEL_UID_MAC_MAX];
    ModelGroupList defaults;
    ModelGroupList list;
    uint32_t allocated = 0;
    uint32_t i;

    /* the entries are views of the text, which is rewritten from them */
    Dc_memcpy(text, value, MODEL_GROUP_TEXT_MAX);
    text[MODEL_GROUP_TEXT_MAX - 1] = '\0';
    modelGroupSplit(DcStr_Bounded(text, MODEL_GROUP_TEXT_MAX), &list);
    defaults.count = 0;

    if (defaultValue)
        modelGroupSplit(DcStr_Bounded(defaultValue, MODEL_GROUP_TEXT_MAX * 4), &defaults);

    ModelUid_Mac(ieee, mac);

    /* the default's entries fill what the list lacks, and set its length */
    if (defaults.count > 0 && list.count != defaults.count)
    {
        for (i = list.count; i < defaults.count; i++)
            list.entries[i] = defaults.entries[i];

        list.count = defaults.count;
    }

    if (!modelGroupFits(&list))
    {
        groups->overlong++;
        return 0;
    }

    for (i = 0; i < list.count; i++)
    {
        ModelUid_Group(ieee, i, uniqueId);

        if (DcStr_Equal(list.entries[i], DC_STR("null")))
            continue;

        if (DcStr_Equal(list.entries[i], DC_STR("auto")))
            allocated += (uint32_t)modelGroupAuto(groups, &list, i, DcStr_Bounded(uniqueId, sizeof(uniqueId)), name);
        else
            allocated += (uint32_t)modelGroupNamed(groups, list.entries[i], i, DcStr_Bounded(mac, sizeof(mac)),
                                                   DcStr_Bounded(uniqueId, sizeof(uniqueId)), name);
    }

    modelGroupJoin(&list, value);
    return allocated > 0;
}

uint32_t ModelGroups_Parse(const char *value, uint16_t out[MODEL_GROUP_LIST_MAX])
{
    ModelGroupList list;
    uint32_t number;
    uint32_t i;

    modelGroupSplit(DcStr_Bounded(value, MODEL_GROUP_TEXT_MAX), &list);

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
    DcStr text = DcStr_Bounded(gid, MODEL_GROUP_TEXT_MAX);
    unsigned long long value;
    const char *end;
    uint32_t at = 0;
    int err;

    if (text.length >= 2 && text.text[0] == '0' && (text.text[1] == 'x' || text.text[1] == 'X'))
        at = 2;

    value = U_strtou64(text.text + at, text.length - at, 16, &end, &err);

    if (err != 0 || end != text.text + text.length || value > 0xffff)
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
        if (!groups->groups[i].isDeleted &&
            DcStr_StartsWith(DC_TEXT_GET(groups->groups[i].uniqueId),
                             DcStr_Bounded(mac, sizeof(mac))))
        {
            out[count] = groups->groups[i];
            count++;
        }
    }

    return count;
}

/* the index of the group of address; groups->count for none */
static uint32_t modelGroupsIndex(const ModelGroups *groups, uint16_t address)
{
    uint32_t i;

    for (i = 0; address != 0 && i < groups->count; i++)
    {
        if (groups->groups[i].address == address)
            return i;
    }

    return groups->count;
}

ModelGroup *ModelGroups_ByAddress(ModelGroups *groups, uint16_t address)
{
    uint32_t i = modelGroupsIndex(groups, address);

    if (i == groups->count)
        return 0;

    return &groups->groups[i];
}

const ModelGroup *ModelGroups_Of(const ModelGroups *groups, uint16_t address)
{
    uint32_t i = modelGroupsIndex(groups, address);

    if (i == groups->count)
        return 0;

    return &groups->groups[i];
}

const ModelGroup *ModelGroups_ById(const ModelGroups *groups, uint16_t id)
{
    const ModelGroup *group;
    uint16_t address = id;

    if (id == 0)
        address = groups->allAddress;

    group = ModelGroups_Of(groups, address);

    if (group && group->isDeleted)
        return 0;

    return group;
}

uint16_t ModelGroups_FreeAddress(const ModelGroups *groups)
{
    uint32_t address;
    uint32_t i;
    int isTaken;

    if (groups->count == MODEL_GROUP_MAX)
        return 0;

    for (address = 1; address < 0xfff0; address++)
    {
        isTaken = address == groups->allAddress;

        for (i = 0; i < groups->count && !isTaken; i++)
            isTaken = groups->groups[i].address == address;

        if (!isTaken)
            return (uint16_t)address;
    }

    return 0;
}

static DcStatus modelGroupSetText(ModelGroup *group, ModelGroupField field, DcStr text)
{
    switch (field)
    {
    case MODEL_GROUP_FIELD_NAME:
        return DC_TEXT_SET(group->name, text);
    case MODEL_GROUP_FIELD_CLASS:
        return DC_TEXT_SET(group->className, text);
    case MODEL_GROUP_FIELD_LIGHT_SEQUENCE:
        return DC_TEXT_SET(group->lightSequence, text);
    case MODEL_GROUP_FIELD_MULTI_DEVICE_IDS:
        return DC_TEXT_SET(group->multiDeviceIds, text);
    }

    return DC_ERR_INVALID;
}

int ModelGroups_SetText(ModelGroups *groups, uint16_t address, ModelGroupField field, DcStr text)
{
    ModelGroup *group = ModelGroups_ByAddress(groups, address);

    if (!group)
        return 0;

    if (modelGroupSetText(group, field, text) != DC_OK)
        return 0;

    group->isSaveDue = 1;
    return 1;
}

int ModelGroups_SetHidden(ModelGroups *groups, uint16_t address, int isHidden)
{
    ModelGroup *group = ModelGroups_ByAddress(groups, address);

    if (!group)
        return 0;

    group->isHidden = (uint8_t)(isHidden != 0);
    group->isSaveDue = 1;
    return 1;
}

uint16_t ModelGroups_Make(ModelGroups *groups, DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    uint16_t address = ModelGroups_FreeAddress(groups);
    ModelGroup group;

    if (address == 0)
        return 0;

    Dc_memset(&group, 0, sizeof(group));
    group.address = address;
    group.isSaveDue = 1;

    if (DC_TEXT_SET(group.name, name) != DC_OK)
        return 0;

    (void)DC_TEXT_SET(group.type, type);
    (void)DC_TEXT_SET(group.className, className);
    (void)DC_TEXT_SET(group.uniqueId, uniqueId);

    if (!ModelGroups_Add(groups, &group))
        return 0;

    return address;
}
