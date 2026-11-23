/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model.h"
#include "dc_mem.h"
#include "model_inner.h"



/* what model_keep.h keeps fits the model's table and an atom's text */
typedef char modelKeepFits[1 - 2 * (MODEL_KEEP_DEVICE_MAX != MODEL_DEVICE_MAX || MODEL_KEEP_NAME_MAX < DC_ATOM_LENGTH_MAX)];


uint32_t Model_IndexOf(const Model *model, const ModelDevice *device)
{
    return (uint32_t)(device - model->devices);
}

ModelDevice *Model_ByIeee(Model *model, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].ieee == ieee)
            return &model->devices[i];
    }

    return 0;
}

ModelDevice *Model_ByAddress(Model *model, uint16_t networkAddress)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].networkAddress == networkAddress)
            return &model->devices[i];
    }

    return 0;
}

ModelDevice *Model_Add(Model *model, uint64_t ieee)
{
    ModelDevice *device;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        if (device->isUsed)
            continue;

        Dc_memset(device, 0, sizeof(*device));
        device->isUsed = 1;
        device->ieee = ieee;
        Interview_Init(&device->interview);
        return device;
    }

    return 0;
}

void Model_Tell(Model *model, ModelEventType type, const ModelDevice *device, uint64_t ieee)
{
    ModelEvent event;

    if (!model->sink.event)
        return;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.device = device;
    event.ieee = ieee;
    model->sink.event(model->sink.context, &event);
}

static ModelItem *modelItemNamed(Model *model, const ModelResource *resource, DcAtom name)
{
    uint32_t i;

    for (i = 0; name != 0 && i < resource->itemCount; i++)
    {
        if (model->items[resource->firstItem + i].ddf->name == name)
            return &model->items[resource->firstItem + i];
    }

    return 0;
}

/* A kept sub-device's config/group, when it had one. */
static DcStr modelKeptConfigGroup(const ModelKeptDevice *kept, const ModelResource *resource)
{
    const ModelKeptSub *sub;
    uint32_t i;

    for (i = 0; kept && i < kept->subCount; i++)
    {
        sub = &kept->subs[i];

        if (sub->endpoint == resource->endpoint && sub->hasCluster == resource->ddf->hasCluster &&
            (!sub->hasCluster || sub->cluster == resource->ddf->cluster) && DC_TEXT_GET(sub->configGroup).length > 0)
            return DC_TEXT_GET(sub->configGroup);
    }

    return DcStr_Make("", 0);
}

/* Each sub-device's config/group, kept or its default, allocated as legacy's
   DEV_AllocateGroup does; the groupcast bindings take the first sub-device's, as legacy's
   binding check takes them. The name a group gets is the device's model until the REST
   API names sub-devices. */
void ModelInner_AllocateGroups(Model *model, ModelDevice *device, const ModelKeptDevice *kept)
{
    char value[MODEL_GROUP_TEXT_MAX];
    uint16_t groups[MODEL_GROUP_LIST_MAX];
    const ModelResource *resource;
    const char *defaultValue;
    DcStr from;
    ModelItem *item;
    JsValue text;
    uint32_t count;
    uint32_t i;
    int hasGroups = 0;

    for (i = 0; i < device->resourceCount; i++)
    {
        resource = &model->resources[device->firstResource + i];
        item = modelItemNamed(model, resource, model->names.configGroup);

        if (!item)
            continue;

        defaultValue = 0;

        if (item->ddf->defaultValue.kind == DDF_VALUE_STRING)
            defaultValue = item->ddf->defaultValue.text;

        from = modelKeptConfigGroup(kept, resource);

        if (from.length == 0 && item->isSet && item->type == MODEL_ITEM_STRING)
            from = DC_TEXT_GET(item->text);

        /* never cut: a list longer than its text is left as it is, as one that would not fit rewritten */
        if (from.length >= MODEL_GROUP_TEXT_MAX)
        {
            model->groups.overlong++;
            continue;
        }

        Dc_memcpy(value, from.text, from.length);
        value[from.length] = '\0';

        (void)ModelGroups_Allocate(&model->groups, device->ieee, defaultValue,
                                   DcAtoms_Text(model->atoms, device->model).text, value);
        text = Js_StaticString(value, Dc_strnlen(value, MODEL_GROUP_TEXT_MAX));
        (void)ModelItem_Set(item, &text);

        if (!hasGroups)
        {
            hasGroups = 1;
            count = ModelGroups_Parse(value, groups);
            ModelBind_SetGroups(&device->bind, groups, count);
        }
    }
}

/* The resources of a device matched without doubt, one a sub-device, packed after the others'. */
void Model_MakeResources(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs)
{
    const DdfDevice *ddf;
    const DdfSubDevice *sub;
    ModelResource *resource;
    uint32_t items = 0;
    uint32_t i;
    uint32_t j;

    if (!device->ddf.hasChoice || device->resourceCount > 0)
        return;

    ddf = model->ddf->entries[device->ddf.chosen].device;

    if (!ddf)
        return;

    for (i = 0; i < ddf->subDeviceCount; i++)
        items += ddf->subDevices[i].itemCount;

    if (model->resourceCount + ddf->subDeviceCount > MODEL_RESOURCE_MAX || model->itemCount + items > MODEL_ITEM_MAX)
    {
        model->stats.resourcesRefused++;
        return;
    }

    device->ddfDevice = ddf;
    device->firstResource = model->resourceCount;
    device->resourceCount = ddf->subDeviceCount;

    for (i = 0; i < ddf->subDeviceCount; i++)
    {
        sub = &ddf->subDevices[i];
        resource = &model->resources[model->resourceCount];
        model->resourceCount++;
        resource->ddf = sub;
        resource->endpoint = sub->endpoint;
        resource->firstItem = model->itemCount;
        resource->itemCount = sub->itemCount;

        for (j = 0; j < sub->itemCount; j++)
        {
            ModelItem_Init(&model->items[model->itemCount], &sub->items[j], model->atoms);
            model->itemCount++;
        }
    }

    ModelBind_Init(&device->bind, ddf, device->ieee, (device->capability & MODEL_CAPABILITY_RX_ON) != 0);
    ModelRead_Init(&device->read, (device->capability & MODEL_CAPABILITY_RX_ON) != 0);
    model->stats.bindingsNotMade += device->bind.dropped;
    ModelRestore_Items(model, device, kept, nowMs);
    ModelInner_AllocateGroups(model, device, kept);
    Model_Tell(model, MODEL_EVENT_RESOURCES, device, device->ieee);
}

/* A name as the atom it is; none when the table refuses it, counted. */
DcAtom Model_Name(Model *model, DcStr text)
{
    DcAtom atom = 0;

    if (DcAtoms_Add(model->atoms, text, &atom) != DC_OK)
        model->stats.stringsRefused++;

    return atom;
}

void Model_Init(Model *model, const ModelSink *sink, DcAtoms *atoms)
{
    Dc_memset(model, 0, sizeof(*model));
    model->sink = *sink;
    model->atoms = atoms;
    (void)DcAtoms_Add(atoms, DC_STR("config/group"), &model->names.configGroup);
    (void)DcAtoms_Add(atoms, DC_STR("attr/zonetype"), &model->names.zoneType);
    (void)DcAtoms_Add(atoms, DC_STR("attr/otaversion"), &model->names.otaVersion);
    (void)Arena_Init(&model->scratch, model->scratchStorage, sizeof(model->scratchStorage));
}

void Model_SetWallClock(Model *model, uint64_t wallMs)
{
    model->wallMs = wallMs;
}

const ModelDevice *Model_DeviceOf(const Model *model, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].ieee == ieee)
            return &model->devices[i];
    }

    return 0;
}

const ModelItem *Model_ItemOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name)
{
    const ModelResource *r;
    DcAtom atom;
    uint32_t i;

    /* a name no DDF has is no atom, and none is made for it */
    if (DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK || atom == 0)
        return 0;

    if (resource >= device->resourceCount)
        return 0;

    r = &model->resources[device->firstResource + resource];

    for (i = 0; i < r->itemCount; i++)
    {
        if (model->items[r->firstItem + i].ddf->name == atom)
            return &model->items[r->firstItem + i];
    }

    return 0;
}
