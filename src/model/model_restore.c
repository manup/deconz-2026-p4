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
#include "json_parse.h"
#include "json_write.h"

#define MODEL_RESTORE_VIRTUAL_TOKENS 96  /* a virtual sensor's state or config: 16 members and their values */


/* Legacy's storeDelay for a changed state/ item: 30 minutes on Linux on ARM (its
   ARCH_ARM), else 10; three quarters of the item's refresh interval when that is longer. */
static int64_t modelStoreDelayS(const ModelItem *item)
{
#if defined(__linux__) && !defined(__x86_64__) && !defined(__i386__)
    int64_t delayS = 1800;
#else
    int64_t delayS = 600;
#endif

    if (item->refreshS > 0 && item->refreshS > delayS)
        delayS = (int64_t)item->refreshS * 3 / 4;

    return delayS;
}

/* 1 when the item is one legacy keeps: of a type it writes as text, a time served among
   them, and not one its file says is not kept, or not at its value (state/presence; attr/mode
   in scenes mode, as legacy's DB_StoreSubDeviceItem skips them); config/group is the
   device save's. */
int Model_IsKeptType(const Model *model, const ModelItem *item)
{
    uint32_t i;

    if (item->type != MODEL_ITEM_BOOL && item->type != MODEL_ITEM_INTEGER && item->type != MODEL_ITEM_INTEGER64 &&
        item->type != MODEL_ITEM_REAL && item->type != MODEL_ITEM_STRING &&
        !(item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE))
        return 0;

    if (item->def->name == model->names.configGroup || item->def->isNotKept)
        return 0;

    for (i = 0; i < item->def->keepExceptCount; i++)
    {
        if (item->type != MODEL_ITEM_STRING && item->number == item->def->keepExcept[i])
            return 0;
    }

    return 1;
}

/* A kept item's sub-device and name are the resource's and the item's. */
static int modelIsKeptItem(const Model *model, const ModelKeptItem *kept, const ModelResource *resource,
                           const ModelItem *item)
{
    return kept->endpoint == resource->endpoint && kept->hasCluster == resource->hasCluster &&
           (!kept->hasCluster || kept->cluster == resource->cluster) &&
           DcStr_Equal(DC_TEXT_GET(kept->name), DcAtoms_Text(model->atoms, item->def->name));
}

/* The kept items' values, as legacy's DEV_InitDeviceDescriptionItem gives them back: each
   non-static item of a row set through the setter from its text, as heard at the row's
   time, and not due to be kept. config/group is the groups' to set (ModelInner_AllocateGroups). */
void ModelRestore_Items(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs)
{
    const ModelResource *resource;
    const ModelKeptItem *row;
    ModelItem *item;
    int isSeed;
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

                /* one not kept is not read back: legacy's kept presence of true was set false on load */
                if (!modelIsKeptItem(model, row, resource, item) || item->isStatic ||
                    item->def->name == model->names.configGroup || item->def->isNotKept)
                    continue;

                /* a reference's row seeds its device's item, while that has none, which then
                   keeps it in its own row (item-definitions.md §7) */
                isSeed = item->isReference;

                if (isSeed)
                {
                    item = &model->deviceItems[item->cascadeFrom - 1];

                    if (item->isSet)
                        continue;
                }

                if (ModelItem_SetText(item, DC_TEXT_GET(row->value)) == MODEL_ITEM_REFUSED)
                {
                    model->stats.keptRefused++;
                    continue;
                }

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
                item->isStoreDue = (uint8_t)isSeed;
                item->isChangedSinceKept = (uint8_t)isSeed;
                model->stats.itemsRestored++;
            }
        }
    }
}

void Model_RestoreGroups(Model *model, const ModelGroup *groups, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
        (void)ModelGroups_Add(&model->groups, &groups[i]);
}

/* A virtual sensor's items of prefix ("state/", "config/") from a row's JSON object, as
   legacy's jsonToState and jsonToConfig read it: a key of an item the type has, an optional
   one made, its value set; null, a key of no item, or a value the item does not take left. */
static void modelRestoreVirtualItems(Model *model, ModelVirtual *virtual, const char *json, const char *prefix)
{
    char name[MODEL_ITEM_TEXT_MAX];
    char text[MODEL_ITEM_TEXT_MAX];
    JsonParseToken tokens[MODEL_RESTORE_VIRTUAL_TOKENS];
    JsonParseRef key = JSON_PARSE_NONE;
    JsonParseRef value;
    JsonParse parse;
    ModelItem *item;
    DcAtom atom;
    DcStr raw;
    DcStr keyText;
    uint32_t prefixLength;
    uint32_t length = Dc_strnlen(json, MODEL_KEEP_VIRTUAL_JSON_MAX);

    if (length == 0 || JsonParse_Document(&parse, json, length, tokens, MODEL_RESTORE_VIRTUAL_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&parse, 0))
        return;

    while ((key = JsonParse_NextMember(&parse, 0, key, &value)) != JSON_PARSE_NONE)
    {
        raw = JsonParse_Raw(&parse, value);
        keyText = JsonParse_Raw(&parse, key);
        prefixLength = Dc_strnlen(prefix, sizeof(name));
        atom = 0;

        if (prefixLength + keyText.length >= sizeof(name))
            continue;

        Dc_memcpy(name, prefix, prefixLength);
        Dc_memcpy(name + prefixLength, keyText.text, keyText.length);
        length = prefixLength + keyText.length;

        if (raw.length == 0 || (JsonParse_IsPrimitive(&parse, value) && raw.text[0] == 'n') ||
            DcAtoms_Find(model->atoms, DcStr_Make(name, length), &atom) != DC_OK)
            continue;

        item = ModelVirtuals_Item(&model->virtuals, virtual, atom, 1);

        if (!item)
            continue;

        if (JsonParse_IsString(&parse, value) && JsonParse_String(&parse, value, text, sizeof(text)))
            (void)ModelItem_SetText(item, DcStr_Bounded(text, sizeof(text)));
        else if (JsonParse_IsPrimitive(&parse, value))
            (void)ModelItem_SetText(item, raw);
    }
}

void Model_RestoreVirtuals(Model *model, const ModelKeptVirtual *kept, uint32_t count)
{
    ModelVirtual *virtual;
    DcAtom type;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        type = 0;

        if (DcAtoms_Find(model->atoms, DC_TEXT_GET(kept[i].type), &type) != DC_OK)
        {
            model->virtuals.dropped++;
            continue;
        }

        virtual = ModelVirtuals_Add(&model->virtuals, type, kept[i].id);

        if (!virtual)
            continue;

        (void)DC_TEXT_SET(virtual->uniqueId, DC_TEXT_GET(kept[i].uniqueId));
        (void)DC_TEXT_SET(virtual->name, DC_TEXT_GET(kept[i].name));
        (void)DC_TEXT_SET(virtual->modelId, DC_TEXT_GET(kept[i].modelId));
        (void)DC_TEXT_SET(virtual->manufacturer, DC_TEXT_GET(kept[i].manufacturer));
        (void)DC_TEXT_SET(virtual->swVersion, DC_TEXT_GET(kept[i].swVersion));
        modelRestoreVirtualItems(model, virtual, kept[i].state, "state/");
        modelRestoreVirtualItems(model, virtual, kept[i].config, "config/");
        ModelRestIds_Use(&model->sensors, kept[i].id);
    }
}

void Model_KeepVirtual(const Model *model, const ModelVirtual *virtual, ModelKeptVirtualWrite *out)
{
    char text[MODEL_ITEM_TEXT_MAX];
    const ModelItem *item;
    ModelKeptVirtualItem *kept;
    JsonWrite write;
    DcStr name;
    DcStr done;
    uint32_t length;
    uint32_t skip;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    out->id = virtual->id;
    (void)DC_TEXT_SET(out->type, DcAtoms_Text(model->atoms, virtual->type));
    (void)DC_TEXT_SET(out->name, DC_TEXT_GET(virtual->name));
    (void)DC_TEXT_SET(out->modelId, DC_TEXT_GET(virtual->modelId));
    (void)DC_TEXT_SET(out->manufacturer, DC_TEXT_GET(virtual->manufacturer));
    (void)DC_TEXT_SET(out->swVersion, DC_TEXT_GET(virtual->swVersion));
    (void)DC_TEXT_SET(out->uniqueId, DC_TEXT_GET(virtual->uniqueId));

    for (i = 0; i < virtual->itemCount; i++)
    {
        item = &virtual->items[i];
        name = DcAtoms_Text(model->atoms, item->def->name);
        skip = 0;

        if (DcStr_StartsWith(name, DC_STR("state/")))
            skip = 6;
        else if (DcStr_StartsWith(name, DC_STR("config/")))
            skip = 7;

        if (skip == 0 || name.length - skip >= MODEL_KEEP_VIRTUAL_KEY_MAX)
            continue;

        kept = &out->items[out->count];
        kept->isConfig = (uint8_t)(skip == 7);
        Dc_memcpy(kept->key, name.text + skip, name.length - skip);
        kept->key[name.length - skip] = '\0';
        JsonWrite_Init(&write, kept->json, sizeof(kept->json));

        if (!item->isSet)
            JsonWrite_Null(&write);
        else if (item->type == MODEL_ITEM_BOOL)
            JsonWrite_Bool(&write, item->number != 0);
        else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
            JsonWrite_Int(&write, item->number);
        else if (item->type == MODEL_ITEM_REAL)
            JsonWrite_Double(&write, item->real);
        else
        {
            /* a text, or a time as legacy writes it, without its zone's Z */
            length = ModelItem_Text(item, text, sizeof(text));

            if (item->type == MODEL_ITEM_TIME && length > 0 && text[length - 1] == 'Z')
                length--;

            JsonWrite_String(&write, DcStr_Make(text, length));
        }

        if (JsonWrite_Finish(&write, &done) == DC_OK)
            out->count++;
    }
}

void Model_RestoreRestIds(Model *model, const ModelRestIds *lights, const ModelRestIds *sensors)
{
    model->lights = *lights;
    model->lights.draw = MODEL_REST_ID_LOWEST_FREE;
    model->sensors = *sensors;
    model->sensors.draw = MODEL_REST_ID_AFTER_LARGEST;
}

int Model_Keep(const Model *model, const ModelDevice *device, ModelKeptDevice *out)
{
    const ModelResource *resource;
    const ModelRestIds *ids;
    const ModelRestId *entry;
    ModelKeptRestId *kept;
    const ModelItem *item;
    uint32_t i;
    uint32_t j;

    if (!device->isUsed || !device->hasNodeDesc)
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
    out->isPinned = device->isPinned;
    out->pinX = device->pinX;
    out->pinY = device->pinY;

    for (i = 0; i < device->resourceCount && i < MODEL_KEEP_SUB_MAX; i++)
    {
        resource = &model->resources[device->firstResource + i];
        out->subs[i].endpoint = resource->endpoint;
        out->subs[i].hasCluster = resource->hasCluster;
        out->subs[i].cluster = resource->cluster;
        out->subCount++;

        for (j = 0; j < resource->itemCount; j++)
        {
            item = &model->items[resource->firstItem + j];

            /* a text too long for the list was never allocated, and is not kept */
            if (item->def->name == model->names.configGroup && item->isSet && item->type == MODEL_ITEM_STRING)
                (void)DC_TEXT_SET(out->subs[i].configGroup, DC_TEXT_GET(item->text));
        }
    }

    out->groupCount = ModelGroups_OfDevice(&model->groups, device->ieee, out->groups, MODEL_KEEP_GROUPS_MAX);

    /* each light's nodes row and each sensor's sensors row, its name its attr/name now */
    for (i = 0; i < device->resourceCount && out->restIdCount < MODEL_KEEP_SUB_MAX; i++)
    {
        resource = &model->resources[device->firstResource + i];
        ids = &model->sensors;

        if (resource->isLight)
            ids = &model->lights;

        entry = ModelRestIds_ById(ids, resource->restId);

        if (resource->restId == 0 || !entry)
            continue;

        kept = &out->restIds[out->restIdCount];
        kept->entry = *entry;
        kept->isLight = resource->isLight;
        (void)DC_TEXT_SET(kept->type, DcAtoms_Text(model->atoms, resource->type));

        for (j = 0; j < resource->itemCount; j++)
        {
            item = &model->items[resource->firstItem + j];

            if (item->def->name == model->names.name && item->isSet && item->type == MODEL_ITEM_STRING &&
                DC_TEXT_GET(item->text).length <= MODEL_REST_NAME_MAX)
                (void)DC_TEXT_SET(kept->entry.name, DC_TEXT_GET(item->text));
        }

        out->restIdCount++;
    }

    return 1;
}

/* The item's row into out; 0 when out is full. */
static int modelStoreItem(Model *model, const ModelResource *resource, ModelItem *item, ModelKeptItems *out)
{
    ModelKeptItem *kept;
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    uint32_t length;

    if (out->count >= MODEL_KEEP_ITEMS_WRITE_MAX)
        return 0;

    length = ModelItem_Text(item, value, sizeof(value));
    kept = &out->items[out->count];
    Dc_memset(kept, 0, sizeof(*kept));
    kept->endpoint = resource->endpoint;
    kept->hasCluster = resource->hasCluster;
    kept->cluster = resource->cluster;
    kept->timestampS = item->changedAtS;
    (void)DC_TEXT_SET(kept->name, DcAtoms_Text(model->atoms, item->def->name));
    (void)DC_TEXT_SET(kept->value, DcStr_Make(value, length));
    out->count++;
    item->isStoreDue = 0;
    item->isChangedSinceKept = 0;
    item->hasStored = 1;
    item->storedAtS = item->changedAtS;
    model->stats.itemsStored++;
    return 1;
}

/* The device's own cascaded items due, into out's own rows: one due on its own, or one
   changed when its sub-devices' rows are written or at the stop, as a heard stamp is kept. */
static void modelStoreOwn(Model *model, ModelDevice *device, int isFlush, ModelKeptItems *out)
{
    ModelItem *own = &model->deviceItems[Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX];
    ModelKeptItem *kept;
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    uint32_t i;
    uint32_t k;

    for (i = 0; i < model->deviceItemCount && out->ownCount < MODEL_KEEP_OWN_MAX; i++)
    {
        k = 1;

        while (k < MODEL_CASCADE_MAX && (!own[i].def || own[i].def->name != model->names.cascade[k][0]))
            k++;

        /* state/reachable, the first, is the device's field, never kept */
        if (k == MODEL_CASCADE_MAX || !own[i].isSet ||
            !(own[i].isStoreDue || (own[i].isChangedSinceKept && (isFlush || out->count > 0))))
            continue;

        kept = &out->own[out->ownCount];
        Dc_memset(kept, 0, sizeof(*kept));
        kept->timestampS = own[i].changedAtS;
        (void)DC_TEXT_SET(kept->name, DcAtoms_Text(model->atoms, own[i].def->name));
        (void)DC_TEXT_SET(kept->value, DcStr_Make(value, ModelItem_Text(&own[i], value, sizeof(value))));
        out->ownCount++;
        own[i].isStoreDue = 0;
        own[i].isChangedSinceKept = 0;
        own[i].hasStored = 1;
        own[i].storedAtS = own[i].changedAtS;
    }
}

uint32_t Model_StoreItems(Model *model, ModelDevice *device, int isFlush, ModelKeptItems *out)
{
    const ModelResource *resource;
    ModelItem *item;
    uint32_t written;
    uint32_t r;
    uint32_t i;

    out->ieee = device->ieee;
    out->count = 0;
    out->ownCount = 0;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];
        written = out->count;

        for (i = 0; i < resource->itemCount; i++)
        {
            item = &model->items[resource->firstItem + i];

            if (!item->isStoreDue || !Model_IsKeptType(model, item))
                continue;

            /* its row holds the same: legacy would write its time again after the delay, p4 does not */
            if (item->hasStored && !item->isChangedSinceKept)
            {
                item->isStoreDue = 0;
                continue;
            }

            /* a changed state/ item waits until it changes after its delay, as legacy's does */
            if (!isFlush && item->hasStored && DcAtoms_Text(model->atoms, item->def->name).text[0] == 's' &&
                item->changedAtS - item->storedAtS < modelStoreDelayS(item))
                continue;

            if (!modelStoreItem(model, resource, item, out))
                return out->count;
        }

        /* a heard stamp is never due on its own, as legacy's lastseen: kept with its
           resource's other rows, or at the stop */
        if (!isFlush && out->count == written)
            continue;

        for (i = 0; i < resource->itemCount; i++)
        {
            item = &model->items[resource->firstItem + i];

            if (item->def->stamp == MODEL_STAMP_HEARD && item->isChangedSinceKept && !item->isStoreDue &&
                Model_IsKeptType(model, item) && !modelStoreItem(model, resource, item, out))
                return out->count;
        }
    }

    modelStoreOwn(model, device, isFlush, out);
    return out->count;
}

void Model_RestoreOwn(Model *model, ModelDevice *device, const ModelKeptDevice *kept)
{
    ModelItem *own = &model->deviceItems[Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX];
    const ModelKeptItem *row;
    uint32_t i;
    uint32_t k;

    for (k = 0; k < kept->ownCount; k++)
    {
        row = &kept->own[k];

        for (i = 0; i < model->deviceItemCount; i++)
        {
            if (!own[i].def || !DcStr_Equal(DcAtoms_Text(model->atoms, own[i].def->name), DC_TEXT_GET(row->name)) ||
                ModelItem_SetText(&own[i], DC_TEXT_GET(row->value)) == MODEL_ITEM_REFUSED)
                continue;

            own[i].isRestored = 1;
            own[i].hasStored = 1;
            own[i].storedAtS = row->timestampS;
            own[i].changedAtS = row->timestampS;
            own[i].isStoreDue = 0;
            own[i].isChangedSinceKept = 0;
            model->stats.itemsRestored++;
        }
    }
}
