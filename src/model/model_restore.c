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

#define MODEL_RESTORE_VIRTUAL_TOKENS 96  /* a virtual sensor's state or config */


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

int Model_HasOwnRow(const Model *model, const ModelItem *item)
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

static int modelIsRowOf(const Model *model, const ModelDbItem *kept, const ModelResource *resource,
                        const ModelItem *item)
{
    return kept->endpoint == resource->endpoint && kept->hasCluster == resource->hasCluster &&
           (!kept->hasCluster || kept->cluster == resource->cluster) &&
           DcStr_Equal(DC_TEXT_GET(kept->name), DcAtoms_Text(model->atoms, item->def->name));
}

void ModelRestore_Items(Model *model, ModelDevice *device, const ModelDbDevice *kept, uint32_t nowMs)
{
    const ModelResource *resource;
    const ModelDbItem *row;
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

                if (!modelIsRowOf(model, row, resource, item) || item->isStatic ||
                    item->def->name == model->names.configGroup || item->def->isNotKept)
                    continue;

                /* a reference's row seeds its device's item, while that has none, which then
                   writes its own row */
                isSeed = item->isReference;

                if (isSeed)
                {
                    item = &model->deviceItems[item->cascadeFrom - 1];

                    if (item->isSet)
                        continue;
                }

                if (ModelItem_SetText(item, DC_TEXT_GET(row->value)) == MODEL_ITEM_REFUSED)
                {
                    model->stats.loadedRefused++;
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
                item->isChangedSinceSaved = (uint8_t)isSeed;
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

static void modelRestoreResourceLinks(Model *model, const ModelDbResourceLinks *loaded)
{
    uint32_t i;

    ModelResourceLinks_HoldIds(&model->resourceLinks, &loaded->held);

    for (i = 0; i < loaded->count; i++)
        (void)ModelResourceLinks_Restore(&model->resourceLinks, loaded->ids[i],
                                         DcStr_Make(loaded->pool + loaded->at[i], loaded->length[i]));
}

static void modelRestoreCoordinatorPin(Model *model, const ModelDbLoaded *loaded)
{
    ModelCoordinatorPin *pin = &model->coordinatorPin;

    Dc_memset(pin, 0, sizeof(*pin));
    pin->ieee = loaded->pinnedCoordinator;
    pin->isPinned = loaded->pinnedCoordinator != 0;
    pin->x = loaded->coordinatorPinX;
    pin->y = loaded->coordinatorPinY;
}

void Model_RestoreDb(Model *model, const ModelDbLoaded *loaded)
{
    Model_RestoreGroups(model, loaded->groups, loaded->groupCount);
    model->scenes = loaded->scenes;
    Model_RestoreRestIds(model, &loaded->lights, &loaded->sensors);
    Model_RestoreVirtuals(model, loaded->virtuals, loaded->virtualCount);
    modelRestoreResourceLinks(model, &loaded->resourceLinks);
    model->groups.allAddress = loaded->allGroup;
    model->dbBridgeId = loaded->bridgeId;
    modelRestoreCoordinatorPin(model, loaded);
    Dc_memcpy(model->dbUuid, loaded->uuid, sizeof(model->dbUuid));
}

/* A virtual sensor's items of prefix ("state/", "config/") from a row's JSON object, an
   optional one made; null, a key of no item, or a value the item does not take skipped. */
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
    uint32_t length = Dc_strnlen(json, MODEL_DB_VIRTUAL_JSON_MAX);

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

void Model_RestoreVirtuals(Model *model, const ModelDbVirtual *kept, uint32_t count)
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

void Model_ToDbVirtualWrite(const Model *model, const ModelVirtual *virtual, ModelDbVirtualWrite *out)
{
    char text[MODEL_ITEM_TEXT_MAX];
    const ModelItem *item;
    ModelDbVirtualItem *kept;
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

        if (skip == 0 || name.length - skip >= MODEL_DB_VIRTUAL_KEY_MAX)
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
            /* a time without its zone's Z, as deCONZ v2 writes it */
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

int Model_ToDbDevice(const Model *model, const ModelDevice *device, ModelDbDevice *out)
{
    const ModelResource *resource;
    const ModelRestIds *ids;
    const ModelRestId *entry;
    ModelDbRestId *kept;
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

    for (i = 0; i < device->resourceCount && i < MODEL_DB_SUB_MAX; i++)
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

    out->groupCount = ModelGroups_OfDevice(&model->groups, device->ieee, out->groups, MODEL_DB_GROUPS_MAX);

    /* each light's nodes row and each sensor's sensors row, named by its attr/name */
    for (i = 0; i < device->resourceCount && out->restIdCount < MODEL_DB_SUB_MAX; i++)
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

static int modelCopyItemDue(Model *model, const ModelResource *resource, const ModelItem *item, ModelDbItems *out,
                            ModelItemsDue *due)
{
    ModelDbItem *kept;
    char value[MODEL_DB_ITEM_VALUE_MAX];
    uint32_t length;

    if (out->count >= MODEL_DB_ITEMS_WRITE_MAX)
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
    due->items[out->count] = (uint32_t)(item - model->items);
    out->count++;
    return 1;
}

static void modelMarkStored(ModelItem *item)
{
    item->isStoreDue = 0;
    item->isChangedSinceSaved = 0;
    item->hasStored = 1;
    item->storedAtS = item->changedAtS;
}

/* The device's own cascaded items due, into out's own rows: one due on its own, or one
   changed when its sub-devices' rows are written or at the stop, as a heard stamp is kept. */
static void modelCopyOwnDue(Model *model, const ModelDevice *device, int isFlush, ModelDbItems *out,
                            ModelItemsDue *due)
{
    uint32_t first = Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX;
    const ModelItem *own = &model->deviceItems[first];
    ModelDbItem *kept;
    char value[MODEL_DB_ITEM_VALUE_MAX];
    uint32_t i;
    uint32_t k;

    for (i = 0; i < model->deviceItemCount && out->ownCount < MODEL_DB_OWN_MAX; i++)
    {
        k = 1;

        while (k < MODEL_CASCADE_MAX && (!own[i].def || own[i].def->name != model->names.cascade[k][0]))
            k++;

        /* state/reachable, the first, is the device's field, never kept */
        if (k == MODEL_CASCADE_MAX || !own[i].isSet ||
            !(own[i].isStoreDue || (own[i].isChangedSinceSaved && (isFlush || out->count > 0))))
            continue;

        kept = &out->own[out->ownCount];
        Dc_memset(kept, 0, sizeof(*kept));
        kept->timestampS = own[i].changedAtS;
        (void)DC_TEXT_SET(kept->name, DcAtoms_Text(model->atoms, own[i].def->name));
        (void)DC_TEXT_SET(kept->value, DcStr_Make(value, ModelItem_Text(&own[i], value, sizeof(value))));
        due->own[out->ownCount] = first + i;
        out->ownCount++;
    }
}

uint32_t Model_CopyItemsDue(Model *model, const ModelDevice *device, int isFlush, ModelDbItems *out, ModelItemsDue *due)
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

            if (!item->isStoreDue || !Model_HasOwnRow(model, item))
                continue;

            if (item->hasStored && !item->isChangedSinceSaved)
            {
                item->isStoreDue = 0;
                continue;
            }

            /* a changed state/ item waits until it changes after its delay */
            if (!isFlush && item->hasStored && DcAtoms_Text(model->atoms, item->def->name).text[0] == 's' &&
                item->changedAtS - item->storedAtS < modelStoreDelayS(item))
                continue;

            if (!modelCopyItemDue(model, resource, item, out, due))
                return out->count;
        }

        /* a heard stamp is never due on its own: kept with its resource's other rows, or at
           the stop */
        if (!isFlush && out->count == written)
            continue;

        for (i = 0; i < resource->itemCount; i++)
        {
            item = &model->items[resource->firstItem + i];

            if (item->def->stamp == MODEL_STAMP_HEARD && item->isChangedSinceSaved && !item->isStoreDue &&
                Model_HasOwnRow(model, item) && !modelCopyItemDue(model, resource, item, out, due))
                return out->count;
        }
    }

    modelCopyOwnDue(model, device, isFlush, out, due);
    return out->count;
}

void Model_ItemsStored(Model *model, const ModelDbItems *rows, const ModelItemsDue *due)
{
    uint32_t i;

    for (i = 0; i < rows->count; i++)
    {
        modelMarkStored(&model->items[due->items[i]]);
        model->stats.itemsStored++;
    }

    for (i = 0; i < rows->ownCount; i++)
        modelMarkStored(&model->deviceItems[due->own[i]]);
}

static void modelMarkStoreFailed(ModelItem *item)
{
    item->isStoreDue = 1;
    item->isChangedSinceSaved = 1;
    item->hasStored = 0;
}

void Model_ItemsStoreFailed(Model *model, const ModelDbItems *rows, const ModelItemsDue *due)
{
    uint32_t i;

    for (i = 0; i < rows->count; i++)
        modelMarkStoreFailed(&model->items[due->items[i]]);

    for (i = 0; i < rows->ownCount; i++)
        modelMarkStoreFailed(&model->deviceItems[due->own[i]]);
}

void Model_RestoreOwn(Model *model, ModelDevice *device, const ModelDbDevice *kept)
{
    ModelItem *own = &model->deviceItems[Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX];
    const ModelDbItem *row;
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
            own[i].isChangedSinceSaved = 0;
            model->stats.itemsRestored++;
        }
    }
}
