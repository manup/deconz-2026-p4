/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "model_rest_id.h"

/* the old Daylight sensor's id, which the sensor draw starts below */
#define MODEL_REST_ID_DAYLIGHT_OLD 1000

static int modelRestIdIsUsed(const ModelRestIds *ids, uint32_t id)
{
    return (ids->used[id / 8] & (uint8_t)(1u << (id % 8))) != 0;
}

static ModelRestId *modelRestIdFind(ModelRestIds *ids, uint64_t ieee, uint8_t endpoint, int hasCluster,
                                    uint16_t cluster)
{
    ModelRestId *entry;
    uint32_t i;

    for (i = 0; i < ids->count; i++)
    {
        entry = &ids->entries[i];

        if (entry->ieee == ieee && entry->endpoint == endpoint && entry->hasCluster == (uint8_t)(hasCluster != 0) &&
            (!hasCluster || entry->cluster == cluster))
            return entry;
    }

    return 0;
}

static ModelRestId *modelRestIdAdd(ModelRestIds *ids, uint64_t ieee, uint8_t endpoint, int hasCluster,
                                   uint16_t cluster, uint16_t id)
{
    ModelRestId *entry;

    if (ids->count == MODEL_REST_ID_MAX)
    {
        ids->dropped++;
        return 0;
    }

    entry = &ids->entries[ids->count];
    ids->count++;
    Dc_memset(entry, 0, sizeof(*entry));
    entry->ieee = ieee;
    entry->endpoint = endpoint;
    entry->hasCluster = (uint8_t)(hasCluster != 0);
    entry->cluster = cluster;
    entry->id = id;
    (void)DC_TEXT_SET(entry->name, DcStr_Make("", 0));
    ModelRestIds_Use(ids, id);
    return entry;
}

/* The first id a draw may give: 1, or the sensor draw's largest held below 1000. */
static uint32_t modelRestIdFirst(const ModelRestIds *ids)
{
    uint32_t id;

    if (ids->draw != MODEL_REST_ID_AFTER_LARGEST)
        return 1;

    for (id = MODEL_REST_ID_DAYLIGHT_OLD - 1; id > 1; id--)
    {
        if (modelRestIdIsUsed(ids, id))
            return id;
    }

    return 1;
}

void ModelRestIds_Init(ModelRestIds *ids, ModelRestIdDraw draw)
{
    Dc_memset(ids, 0, sizeof(*ids));
    ids->draw = draw;
}

void ModelRestIds_Use(ModelRestIds *ids, uint32_t id)
{
    if (id >= MODEL_REST_ID_LIMIT)
    {
        ids->beyond++;
        return;
    }

    ids->used[id / 8] |= (uint8_t)(1u << (id % 8));
}

int ModelRestIds_Load(ModelRestIds *ids, uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster,
                      uint16_t id, DcStr name)
{
    ModelRestId *entry;

    /* a uniqueid kept twice, as deCONZ v2's upper-case rows beside lower-case ones: the first */
    if (id == 0 || modelRestIdFind(ids, ieee, endpoint, hasCluster, cluster))
        return 0;

    entry = modelRestIdAdd(ids, ieee, endpoint, hasCluster, cluster, id);

    if (!entry)
        return 0;

    if (name.length <= MODEL_REST_NAME_MAX)
        (void)DC_TEXT_SET(entry->name, name);

    return 1;
}

/* The id the table's draw gives next; MODEL_REST_ID_LIMIT when none is left. */
static uint32_t modelRestIdNext(const ModelRestIds *ids)
{
    uint32_t id;

    for (id = modelRestIdFirst(ids); id < MODEL_REST_ID_LIMIT; id++)
    {
        if (!modelRestIdIsUsed(ids, id))
            break;
    }

    return id;
}

uint16_t ModelRestIds_Draw(ModelRestIds *ids)
{
    uint32_t id = modelRestIdNext(ids);

    if (id == MODEL_REST_ID_LIMIT)
    {
        ids->dropped++;
        return 0;
    }

    ModelRestIds_Use(ids, id);
    return (uint16_t)id;
}

ModelRestId *ModelRestIds_Assign(ModelRestIds *ids, uint64_t ieee, uint8_t endpoint, int hasCluster,
                                 uint16_t cluster)
{
    ModelRestId *entry = modelRestIdFind(ids, ieee, endpoint, hasCluster, cluster);
    uint32_t id;

    if (entry)
        return entry;

    id = modelRestIdNext(ids);

    if (id == MODEL_REST_ID_LIMIT)
    {
        ids->dropped++;
        return 0;
    }

    entry = modelRestIdAdd(ids, ieee, endpoint, hasCluster, cluster, (uint16_t)id);

    if (entry)
        entry->isNew = 1;

    return entry;
}

void ModelRestIds_SetGroupsText(ModelRestIds *ids, uint16_t id, DcStr text)
{
    ModelRestId *entry = 0;
    uint32_t number = 0;
    uint32_t digits = 0;
    uint32_t i;

    for (i = 0; i < ids->count && !entry; i++)
    {
        if (ids->entries[i].id == id)
            entry = &ids->entries[i];
    }

    if (!entry)
        return;

    entry->groupCount = 0;

    for (i = 0; i <= text.length; i++)
    {
        if (i < text.length && text.text[i] >= '0' && text.text[i] <= '9')
        {
            if (number <= 0xffff)
                number = number * 10 + (uint32_t)(text.text[i] - '0');

            digits++;
            continue;
        }

        if (digits > 0 && number > 0 && number <= 0xffff && entry->groupCount < MODEL_REST_GROUPS_MAX)
        {
            entry->groups[entry->groupCount] = (uint16_t)number;
            entry->groupCount++;
        }

        number = 0;
        digits = 0;
    }
}

void ModelRestIds_Forget(ModelRestIds *ids, uint16_t id)
{
    uint32_t i;

    for (i = 0; i < ids->count; i++)
    {
        if (ids->entries[i].id == id)
        {
            ids->count--;
            ids->entries[i] = ids->entries[ids->count];
            return;
        }
    }
}

const ModelRestId *ModelRestIds_ById(const ModelRestIds *ids, uint16_t id)
{
    uint32_t i;

    for (i = 0; i < ids->count; i++)
    {
        if (ids->entries[i].id == id)
            return &ids->entries[i];
    }

    return 0;
}

int ModelRestId_HasGroup(const ModelRestId *entry, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < entry->groupCount; i++)
    {
        if (entry->groups[i] == address)
            return 1;
    }

    return 0;
}

int ModelRestId_Parse(DcStr text, uint16_t *id)
{
    uint32_t value = 0;
    uint32_t i;

    if (text.length == 0 || text.length > 5 || (text.text[0] == '0' && text.length > 1))
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9')
            return 0;

        value = value * 10 + (uint32_t)(text.text[i] - '0');
    }

    if (value > 0xffff)
        return 0;

    *id = (uint16_t)value;
    return 1;
}

int ModelRestId_ParseAddress(DcStr address, ModelRestAddress *out)
{
    static const char *const prefixes[] = { "/sensors/", "/lights/", "/groups/" };
    DcStr prefix;
    DcStr rest;
    DcStr segment;
    uint32_t id = 0;
    uint32_t kind;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));

    for (kind = 0; kind < 3; kind++)
    {
        prefix = DcStr_Bounded(prefixes[kind], 16);

        if (DcStr_StartsWith(address, prefix))
            break;
    }

    if (kind == 3)
        return 0;

    rest = DcStr_Make(address.text + prefix.length, address.length - prefix.length);
    (void)DcStr_Split(&rest, '/', &segment);

    /* past 0xffff it is held there, an id too large */
    for (i = 0; i < segment.length && segment.text[i] >= '0' && segment.text[i] <= '9'; i++)
    {
        if (id <= 0xffff)
            id = id * 10 + (uint32_t)(segment.text[i] - '0');
    }

    if (segment.length == 0 || (i == segment.length && (id == 0 || id > 0xffff)))
        return 0;

    if (i < segment.length)
    {
        if (kind + 1 == MODEL_REST_KIND_GROUPS)
            return 0;

        out->uniqueId = segment;
        id = 0;
    }

    out->kind = (uint8_t)(kind + 1);
    out->id = (uint16_t)id;
    out->item = DcStr_Make(rest.text, rest.length);
    return 1;
}

uint16_t ModelRestIds_IdOf(const ModelRestIds *ids, uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster)
{
    const ModelRestId *entry;
    uint32_t i;

    for (i = 0; i < ids->count; i++)
    {
        entry = &ids->entries[i];

        if (entry->ieee == ieee && entry->endpoint == endpoint && entry->hasCluster == (uint8_t)(hasCluster != 0) &&
            (!hasCluster || entry->cluster == cluster))
            return entry->id;
    }

    return 0;
}
