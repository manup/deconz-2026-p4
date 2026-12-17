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
#include "model_inner.h"
#include "model_virtual.h"

int ModelVirtuals_Define(ModelVirtuals *virtuals, const ModelVirtualSpec *spec)
{
    uint32_t i;

    for (i = 0; i < virtuals->specCount && virtuals->specs[i].type != spec->type; i++)
    {
    }

    if (i == MODEL_VIRTUAL_TYPE_MAX)
        return 0;

    virtuals->specs[i] = *spec;

    if (i == virtuals->specCount)
        virtuals->specCount++;

    return 1;
}

const ModelVirtualSpec *ModelVirtuals_Spec(const ModelVirtuals *virtuals, DcAtom type)
{
    uint32_t i;

    for (i = 0; type != 0 && i < virtuals->specCount; i++)
    {
        if (virtuals->specs[i].type == type)
            return &virtuals->specs[i];
    }

    return 0;
}

/* The sensor's item made from the type's spec of index, at its default. */
static ModelItem *modelVirtualMake(ModelVirtual *virtual, const ModelVirtualSpec *spec, uint32_t index)
{
    const ModelItemSpec *item = &spec->items[index];
    ModelItem *made;

    if (virtual->itemCount == MODEL_VIRTUAL_ITEM_MAX)
        return 0;

    made = &virtual->items[virtual->itemCount];
    virtual->itemCount++;
    ModelItem_Init(made, item->def);
    made->isPublic = item->isPublic;
    made->refreshS = -1;
    made->hasRange = item->hasRange;
    made->rangeMin = item->rangeMin;
    made->rangeMax = item->rangeMax;
    ModelInner_SetDefault(made, &item->defaultValue);
    return made;
}

ModelVirtual *ModelVirtuals_Add(ModelVirtuals *virtuals, DcAtom type, uint16_t id)
{
    const ModelVirtualSpec *spec = ModelVirtuals_Spec(virtuals, type);
    ModelVirtual *virtual = 0;
    uint32_t i;

    if (!spec || id == 0 || ModelVirtuals_ById(virtuals, id))
    {
        virtuals->dropped++;
        return 0;
    }

    for (i = 0; i < MODEL_VIRTUAL_MAX && !virtual; i++)
    {
        if (!virtuals->entries[i].isUsed)
            virtual = &virtuals->entries[i];
    }

    if (!virtual)
    {
        virtuals->dropped++;
        return 0;
    }

    Dc_memset(virtual, 0, sizeof(*virtual));
    virtual->isUsed = 1;
    virtual->id = id;
    virtual->type = type;

    for (i = 0; i < spec->itemCount; i++)
    {
        if (!spec->isOptional[i])
            (void)modelVirtualMake(virtual, spec, i);
    }

    return virtual;
}

/* the index of the sensor's item of name; its count for none */
static uint32_t modelVirtualItemIndex(const ModelVirtual *virtual, DcAtom name)
{
    uint32_t i;

    for (i = 0; i < virtual->itemCount; i++)
    {
        if (virtual->items[i].def && virtual->items[i].def->name == name)
            return i;
    }

    return virtual->itemCount;
}

const ModelItem *ModelVirtuals_ItemOf(const ModelVirtual *virtual, DcAtom name)
{
    uint32_t index = modelVirtualItemIndex(virtual, name);

    if (index == virtual->itemCount)
        return 0;

    return &virtual->items[index];
}

ModelItem *ModelVirtuals_Item(ModelVirtuals *virtuals, ModelVirtual *virtual, DcAtom name, int isMade)
{
    const ModelVirtualSpec *spec;
    uint32_t index = modelVirtualItemIndex(virtual, name);
    uint32_t i;

    if (index < virtual->itemCount)
        return &virtual->items[index];

    spec = ModelVirtuals_Spec(virtuals, virtual->type);

    for (i = 0; isMade && spec && i < spec->itemCount; i++)
    {
        if (spec->isOptional[i] && spec->items[i].def && spec->items[i].def->name == name)
            return modelVirtualMake(virtual, spec, i);
    }

    return 0;
}

int ModelVirtuals_SetName(ModelVirtuals *virtuals, uint16_t id, DcStr name)
{
    ModelVirtual *virtual = ModelVirtuals_ById(virtuals, id);

    if (!virtual || name.length == 0)
        return 0;

    if (DC_TEXT_SET(virtual->name, name) != DC_OK)
        return 0;

    virtual->isSaveDue = 1;
    return 1;
}

void ModelVirtuals_Saved(ModelVirtual *virtual)
{
    virtual->isSaveDue = 0;
}

ModelVirtual *ModelVirtuals_ByType(ModelVirtuals *virtuals, DcAtom type)
{
    uint32_t i;

    for (i = 0; i < MODEL_VIRTUAL_MAX; i++)
    {
        if (virtuals->entries[i].isUsed && virtuals->entries[i].type == type)
            return &virtuals->entries[i];
    }

    return 0;
}

int ModelVirtuals_HasType(const ModelVirtuals *virtuals, DcAtom type)
{
    uint32_t i;

    for (i = 0; i < MODEL_VIRTUAL_MAX; i++)
    {
        if (virtuals->entries[i].isUsed && virtuals->entries[i].type == type)
            return 1;
    }

    return 0;
}

ModelVirtual *ModelVirtuals_NextSaveDue(ModelVirtuals *virtuals)
{
    uint32_t i;

    for (i = 0; i < MODEL_VIRTUAL_MAX; i++)
    {
        if (virtuals->entries[i].isUsed && virtuals->entries[i].isSaveDue)
            return &virtuals->entries[i];
    }

    return 0;
}

ModelVirtual *ModelVirtuals_ById(ModelVirtuals *virtuals, uint16_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < MODEL_VIRTUAL_MAX; i++)
    {
        if (virtuals->entries[i].isUsed && virtuals->entries[i].id == id)
            return &virtuals->entries[i];
    }

    return 0;
}

const ModelVirtual *ModelVirtuals_ByIdConst(const ModelVirtuals *virtuals, uint16_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < MODEL_VIRTUAL_MAX; i++)
    {
        if (virtuals->entries[i].isUsed && virtuals->entries[i].id == id)
            return &virtuals->entries[i];
    }

    return 0;
}

const ModelVirtual *ModelVirtuals_ByUniqueId(const ModelVirtuals *virtuals, DcStr uniqueId)
{
    uint32_t i;

    for (i = 0; uniqueId.length > 0 && i < MODEL_VIRTUAL_MAX; i++)
    {
        if (virtuals->entries[i].isUsed &&
            DcStr_EqualCaseless(DC_TEXT_GET(virtuals->entries[i].uniqueId), uniqueId))
            return &virtuals->entries[i];
    }

    return 0;
}

void ModelVirtuals_Remove(ModelVirtuals *virtuals, uint16_t id)
{
    ModelVirtual *virtual = ModelVirtuals_ById(virtuals, id);

    if (virtual)
        Dc_memset(virtual, 0, sizeof(*virtual));
}
