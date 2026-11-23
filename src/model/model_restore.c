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

#define MODEL_SENSOR_MODE_SCENES 1      /* legacy's Sensor::ModeScenes: an attr/mode it does not keep */

/* Legacy's storeDelay for a changed state/ item: 30 minutes on Linux on ARM (its
   ARCH_ARM), else 10; three quarters of the item's refresh interval when that is longer. */
static int64_t modelStoreDelayS(const ModelItem *item)
{
#if defined(__linux__) && !defined(__x86_64__) && !defined(__i386__)
    int64_t delayS = 1800;
#else
    int64_t delayS = 600;
#endif

    if (item->ddf->refreshInterval > 0 && item->ddf->refreshInterval > delayS)
        delayS = (int64_t)item->ddf->refreshInterval * 3 / 4;

    return delayS;
}

/* 1 when the item is one legacy keeps: of a type it writes as text, and not one it skips
   (state/presence, attr/mode in scenes mode); config/group is the device save's. */
int ModelRestore_IsKeptType(const Model *model, const ModelItem *item)
{
    DcStr name = DcAtoms_Text(model->atoms, item->ddf->name);

    if (item->type != MODEL_ITEM_BOOL && item->type != MODEL_ITEM_INTEGER && item->type != MODEL_ITEM_INTEGER64 &&
        item->type != MODEL_ITEM_REAL && item->type != MODEL_ITEM_STRING)
        return 0;

    if (item->ddf->name == model->names.configGroup || DcStr_Equal(name, DC_STR("state/presence")))
        return 0;

    return !(DcStr_Equal(name, DC_STR("attr/mode")) && item->number == MODEL_SENSOR_MODE_SCENES);
}

/* A kept item's sub-device and name are the resource's and the item's. */
static int modelIsKeptItem(const Model *model, const ModelKeptItem *kept, const ModelResource *resource,
                           const ModelItem *item)
{
    return kept->endpoint == resource->endpoint && kept->hasCluster == resource->ddf->hasCluster &&
           (!kept->hasCluster || kept->cluster == resource->ddf->cluster) &&
           DcStr_Equal(DC_TEXT_GET(kept->name), DcAtoms_Text(model->atoms, item->ddf->name));
}

/* The kept items' values, as legacy's DEV_InitDeviceDescriptionItem gives them back: each
   non-static item of a row set through the setter from its text, as heard at the row's
   time, and not due to be kept. config/group is the groups' to set (ModelInner_AllocateGroups). */
void ModelRestore_Items(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs)
{
    const ModelResource *resource;
    const ModelKeptItem *row;
    ModelItem *item;
    JsValue text;
    int64_t ageMs;
    uint32_t r;
    uint32_t i;
    uint32_t k;

    for (k = 0; kept && kept->items && k < kept->itemCount; k++)
    {
        row = &kept->items[k];

        for (r = 0; r < device->resourceCount; r++)
        {
            resource = &model->resources[device->firstResource + r];

            for (i = 0; i < resource->itemCount; i++)
            {
                item = &model->items[resource->firstItem + i];

                if (!modelIsKeptItem(model, row, resource, item) || item->ddf->isStatic ||
                    item->ddf->name == model->names.configGroup)
                    continue;

                text = Js_StaticString((const char *)DC_TEXT_GET(row->value).text, DC_TEXT_GET(row->value).length);

                if (ModelItem_Set(item, &text) == MODEL_ITEM_REFUSED)
                    continue;

                /* its age at most what the millisecond clock spans: an item older is read at once */
                ageMs = 0;

                if (model->wallMs != 0 && (int64_t)(model->wallMs / 1000u) > row->timestampS)
                    ageMs = ((int64_t)(model->wallMs / 1000u) - row->timestampS) * 1000;

                if (ageMs > 0x7fffffff)
                    ageMs = 0x7fffffff;

                item->isHeard = 1;
                item->heardAtMs = nowMs - (uint32_t)ageMs;
                item->isRestored = 1;
                item->hasStored = 1;
                item->storedAtS = row->timestampS;
                item->changedAtS = row->timestampS;
                item->isStoreDue = 0;
                item->isChangedSinceKept = 0;
                model->stats.itemsRestored++;
            }
        }
    }
}

/* A kept device's descriptors and names, as its interview would have left them. */

static void modelTakeKept(Model *model, ModelDevice *device, const ModelKeptDevice *kept)
{
    uint32_t i;

    device->networkAddress = kept->networkAddress;
    device->isKept = 1;
    device->hasNodeDesc = kept->hasNodeDesc;
    Dc_memcpy(device->nodeDesc, kept->nodeDesc, ZDP_CODEC_NODE_DESC_LEN);

    /* the node descriptor's MAC capability flags (Figure 2-34), as the announcement carries them */
    if (kept->hasNodeDesc)
        device->capability = kept->nodeDesc[2];

    device->simpleCount = kept->simpleCount;
    device->endpointCount = kept->simpleCount;

    for (i = 0; i < kept->simpleCount; i++)
    {
        device->simple[i] = kept->simple[i];
        device->endpoints[i] = kept->simple[i].endpoint;

        if (device->basicEndpoint == 0 && ModelInner_ServesBasic(&kept->simple[i]))
            device->basicEndpoint = kept->simple[i].endpoint;
    }

    /* trimmed as Basic's are: p4 kept names untrimmed before 2026-11-16, legacy never did */
    device->manufacturer = ModelInner_Name(model, ModelItem_Trimmed(DC_TEXT_GET(kept->manufacturer)));
    device->model = ModelInner_Name(model, ModelItem_Trimmed(DC_TEXT_GET(kept->model)));
    device->otaVersion = kept->otaVersion;
    device->zoneType = kept->zoneType;
    device->hasZoneType = kept->zoneType != 0;
}

void Model_Restore(Model *model, const ModelKeptDevice *kept, uint32_t count, uint32_t nowMs)
{
    ModelDevice *device;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (ModelInner_ByIeee(model, kept[i].ieee))
        {
            model->stats.devicesKeptHeard++;
            continue;
        }

        device = ModelInner_Add(model, kept[i].ieee);

        if (!device)
        {
            model->stats.tableRefused++;
            model->isNodeMissed = 1;
            ModelInner_Tell(model, MODEL_EVENT_TABLE_FULL, 0, kept[i].ieee);
            continue;
        }

        modelTakeKept(model, device, &kept[i]);
        model->stats.devicesRestored++;

        /* without them it is interviewed: a receiver-on one once the network is up, a sleeper when it is heard */
        if (!device->hasNodeDesc || device->simpleCount == 0 || device->manufacturer == 0 || device->model == 0)
        {
            model->stats.devicesRestoredPart++;
            ModelInner_Tell(model, MODEL_EVENT_RESTORED, device, device->ieee);
            continue;
        }

        Interview_Restore(&device->interview);
        ModelInner_Match(model, device);
        ModelInner_Tell(model, MODEL_EVENT_RESTORED, device, device->ieee);

        if (device->isMatched)
            ModelInner_MakeResources(model, device, &kept[i], nowMs);

        ModelInner_BindStart(model, device, nowMs);
    }
}

void Model_RestoreNodes(Model *model, const uint64_t *ieees, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (!ModelInner_ByIeee(model, ieees[i]))
            ModelInner_Learn(model, ieees[i]);
    }
}

void Model_KnowAllNodes(Model *model)
{
    model->isNodesListed = 1;
}

void Model_RestoreGroups(Model *model, const ModelGroup *groups, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
        (void)ModelGroups_Add(&model->groups, &groups[i]);
}

int Model_Keep(const Model *model, const ModelDevice *device, ModelKeptDevice *out)
{
    const ModelResource *resource;
    const ModelItem *item;
    uint32_t i;
    uint32_t j;

    if (!device->isUsed || device->interview.state != INTERVIEW_DONE || !device->hasNodeDesc)
        return 0;

    Dc_memset(out, 0, sizeof(*out));
    out->ieee = device->ieee;
    out->networkAddress = device->networkAddress;
    out->hasNodeDesc = 1;
    Dc_memcpy(out->nodeDesc, device->nodeDesc, ZDP_CODEC_NODE_DESC_LEN);
    out->simpleCount = device->simpleCount;

    for (i = 0; i < device->simpleCount; i++)
        out->simple[i] = device->simple[i];

    (void)DC_TEXT_SET(out->manufacturer, DcAtoms_Text(model->atoms, device->manufacturer));
    (void)DC_TEXT_SET(out->model, DcAtoms_Text(model->atoms, device->model));
    out->otaVersion = device->otaVersion;
    out->otaVersionEndpoint = device->otaVersionEndpoint;
    out->zoneType = device->zoneType;
    out->zoneTypeEndpoint = device->zoneTypeEndpoint;

    for (i = 0; i < device->resourceCount && i < MODEL_KEEP_SUB_MAX; i++)
    {
        resource = &model->resources[device->firstResource + i];
        out->subs[i].endpoint = resource->endpoint;
        out->subs[i].hasCluster = resource->ddf->hasCluster;
        out->subs[i].cluster = resource->ddf->cluster;
        out->subCount++;

        for (j = 0; j < resource->itemCount; j++)
        {
            item = &model->items[resource->firstItem + j];

            /* a text too long for the list was never allocated, and is not kept */
            if (item->ddf->name == model->names.configGroup && item->isSet && item->type == MODEL_ITEM_STRING)
                (void)DC_TEXT_SET(out->subs[i].configGroup, DC_TEXT_GET(item->text));
        }
    }

    out->groupCount = ModelGroups_OfDevice(&model->groups, device->ieee, out->groups, MODEL_KEEP_GROUPS_MAX);
    return 1;
}

uint32_t Model_StoreItems(Model *model, ModelDevice *device, int isFlush, ModelKeptItems *out)
{
    const ModelResource *resource;
    ModelKeptItem *kept;
    ModelItem *item;
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    uint32_t length;
    uint32_t r;
    uint32_t i;

    out->ieee = device->ieee;
    out->count = 0;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount; i++)
        {
            item = &model->items[resource->firstItem + i];

            if (!item->isStoreDue || !ModelRestore_IsKeptType(model, item))
                continue;

            /* its row holds the same: legacy would write its time again after the delay, p4 does not */
            if (item->hasStored && !item->isChangedSinceKept)
            {
                item->isStoreDue = 0;
                continue;
            }

            /* a changed state/ item waits until it changes after its delay, as legacy's does */
            if (!isFlush && item->hasStored && DcAtoms_Text(model->atoms, item->ddf->name).text[0] == 's' &&
                item->changedAtS - item->storedAtS < modelStoreDelayS(item))
                continue;

            if (out->count >= MODEL_KEEP_ITEMS_WRITE_MAX)
                return out->count;

            length = ModelItem_Text(item, value, sizeof(value));
            kept = &out->items[out->count];
            Dc_memset(kept, 0, sizeof(*kept));
            kept->endpoint = resource->endpoint;
            kept->hasCluster = resource->ddf->hasCluster;
            kept->cluster = resource->ddf->cluster;
            kept->timestampS = item->changedAtS;
            (void)DC_TEXT_SET(kept->name, DcAtoms_Text(model->atoms, item->ddf->name));
            (void)DC_TEXT_SET(kept->value, DcStr_Make(value, length));
            out->count++;
            item->isStoreDue = 0;
            item->isChangedSinceKept = 0;
            item->hasStored = 1;
            item->storedAtS = item->changedAtS;
            model->stats.itemsStored++;
        }
    }

    return out->count;
}
