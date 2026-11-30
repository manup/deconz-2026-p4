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
#include "model_uid.h"
#include "dc_mem.h"
#include "model_inner.h"
#include "u_sstream_ex.h"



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
        ModelInner_MakeDeviceItems(model, device);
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
        if (model->items[resource->firstItem + i].def->name == name)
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

        if (sub->endpoint == resource->endpoint && sub->hasCluster == resource->hasCluster &&
            (!sub->hasCluster || sub->cluster == resource->cluster) && DC_TEXT_GET(sub->configGroup).length > 0)
            return DC_TEXT_GET(sub->configGroup);
    }

    return DcStr_Make("", 0);
}

/* Each sub-device's config/group, kept or its default, allocated as legacy's
   DEV_AllocateGroup does; the groupcast bindings take the first sub-device's, as legacy's
   binding check takes them. The name a group gets is the device's model until the REST
   API names sub-devices. */
void ModelInner_AllocateGroups(Model *model, ModelDevice *device, const ModelResourceSpec *specs,
                               const ModelKeptDevice *kept, ModelGroupList *first)
{
    char value[MODEL_GROUP_TEXT_MAX];
    char defaultText[MODEL_GROUP_TEXT_MAX];
    const ModelResource *resource;
    const ModelValue *fallback;
    const char *defaultValue;
    DcStr from;
    ModelItem *item;
    ModelValue text;
    uint32_t i;

    for (i = 0; i < device->resourceCount; i++)
    {
        resource = &model->resources[device->firstResource + i];
        item = modelItemNamed(model, resource, model->names.configGroup);

        if (!item)
            continue;

        defaultValue = 0;
        fallback = &specs[i].items[item - &model->items[resource->firstItem]].defaultValue;

        if (fallback->kind == MODEL_VALUE_STRING && fallback->text.length < MODEL_GROUP_TEXT_MAX)
        {
            Dc_memcpy(defaultText, fallback->text.text, fallback->text.length);
            defaultText[fallback->text.length] = '\0';
            defaultValue = defaultText;
        }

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
        Dc_memset(&text, 0, sizeof(text));
        text.kind = MODEL_VALUE_STRING;
        text.text = DcStr_Bounded(value, MODEL_GROUP_TEXT_MAX);
        (void)ModelItem_Set(item, &text);

        if (!first->isNamed)
        {
            first->isNamed = 1;
            first->count = ModelGroups_Parse(value, first->groups);
        }
    }
}

/* The device's items its sub-devices read: the device's name, what
   a /lights sub-device calls it, what a /sensors one does, as legacy's DEV_CheckReachable
   writes reachable into a sensor's config/reachable. */
static const char *const s_cascades[MODEL_CASCADE_MAX][3] = {
    { "state/reachable", "state/reachable", "config/reachable" },
    { "attr/lastseen", "attr/lastseen", "attr/lastseen" },
    { "attr/lastannounced", "attr/lastannounced", "attr/lastannounced" },
    { "attr/swversion", "attr/swversion", "attr/swversion" },
};

/* A sub-device's item of a cascaded name, its device's item: a reference when its DDF gives
   it no source of its own, else its value written through to the device's (Model_SyncDevice). */
static void modelCascade(Model *model, const ModelDevice *device, const ModelResource *resource, ModelItem *item,
                         const ModelItemSpec *spec)
{
    uint32_t face = 1;
    uint32_t index;
    uint32_t i;
    uint32_t k;

    if (!resource->isLight)
        face = 2;

    index = Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX;

    for (k = 0; k < MODEL_CASCADE_MAX; k++)
    {
        if (model->names.cascade[k][face] != item->def->name)
            continue;

        for (i = 0; i < model->deviceItemCount; i++)
        {
            if (model->deviceItems[index + i].def && model->deviceItems[index + i].def->name == model->names.cascade[k][0])
            {
                item->cascadeFrom = (uint16_t)(index + i + 1);
                item->isReference = (uint8_t)!spec->hasSource;
                return;
            }
        }
    }
}

/* Legacy's "<type> <id>", a sensor's type without its "ZHA" or "ZLL", as legacy's
   friendlyName drops it. */
static DcStr modelRestName(const Model *model, const ModelResource *resource, uint16_t id, char *text,
                           uint32_t size)
{
    DcStr type = DcAtoms_Text(model->atoms, resource->type);
    U_SStream ss;

    if (!resource->isLight && type.length > 3 &&
        (DcStr_StartsWith(type, DC_STR("ZHA")) || DcStr_StartsWith(type, DC_STR("ZLL"))))
        type = DcStr_Make(type.text + 3, type.length - 3);

    U_sstream_init(&ss, text, size);
    U_sstream_put_str(&ss, type.text);
    U_sstream_put_char(&ss, ' ');
    U_sstream_put_ulonglong(&ss, id);
    return DcStr_Make(text, U_sstream_pos(&ss));
}

/* Each light's and sensor's legacy id, its row's or drawn as legacy draws its kind
   (model_rest_id.h), and its attr/name, when no kept item gave it one: its row's, else
   legacy's "<type> <id>". */
static void modelAssignRestIds(Model *model, ModelDevice *device)
{
    char text[MODEL_REST_NAME_MAX + 1];
    ModelResource *resource;
    ModelRestId *entry;
    ModelRestIds *ids;
    ModelItem *item;
    DcStr name;
    uint32_t i;

    for (i = 0; i < device->resourceCount; i++)
    {
        resource = &model->resources[device->firstResource + i];
        ids = &model->sensors;

        if (resource->isLight)
            ids = &model->lights;

        if (resource->isRestHidden)
            continue;

        entry = ModelRestIds_Assign(ids, device->ieee, resource->endpoint, resource->hasCluster, resource->cluster);

        if (!entry)
            continue;

        resource->restId = entry->id;
        item = modelItemNamed(model, resource, model->names.name);

        if (!item || (item->isSet && item->type == MODEL_ITEM_STRING && DC_TEXT_GET(item->text).length > 0))
            continue;

        name = DC_TEXT_GET(entry->name);

        if (name.length == 0)
        {
            name = modelRestName(model, resource, entry->id, text, sizeof(text));
            (void)DC_TEXT_SET(entry->name, name);
        }

        (void)ModelItem_SetText(item, name);
    }
}

/* An item's default or static value: a text one of a number or a Bool read as a kept
   row's text is ("1"), as legacy's setter took a DDF's; one its type does not take leaves
   it unset, as legacy's. */
void ModelInner_SetDefault(ModelItem *item, const ModelValue *value)
{
    if (value->kind == MODEL_VALUE_STRING && item->type != MODEL_ITEM_STRING)
        (void)ModelItem_SetText(item, value->text);
    else
        (void)ModelItem_Set(item, value);
}

const ModelItemDef *Model_DefineItem(Model *model, const ModelItemDef *def)
{
    uint32_t i;

    for (i = 0; i < model->defCount && model->defs[i].name != def->name; i++)
    {
    }

    if (i == MODEL_ITEM_DEF_MAX)
    {
        model->stats.definitionsRefused++;
        return 0;
    }

    model->defs[i] = *def;

    if (i == model->defCount)
        model->defCount++;

    return &model->defs[i];
}

const ModelItemDef *Model_ItemDef(const Model *model, DcAtom name)
{
    uint32_t i;

    for (i = 0; name != 0 && i < model->defCount; i++)
    {
        if (model->defs[i].name == name)
            return &model->defs[i];
    }

    return 0;
}

int Model_MakeResources(Model *model, ModelDevice *device, const ModelResourceSpec *specs, uint32_t count,
                        const ModelKeptDevice *kept, uint32_t nowMs, ModelGroupList *first)
{
    const ModelResourceSpec *spec;
    ModelResource *resource;
    ModelItem *item;
    uint32_t items = 0;
    uint32_t i;
    uint32_t j;

    Dc_memset(first, 0, sizeof(*first));

    if (count == 0 || device->resourceCount > 0)
        return 0;

    for (i = 0; i < count; i++)
        items += specs[i].itemCount;

    if (model->resourceCount + count > MODEL_RESOURCE_MAX || model->itemCount + items > MODEL_ITEM_MAX)
    {
        model->stats.resourcesRefused++;
        return 0;
    }

    device->firstResource = model->resourceCount;
    device->resourceCount = count;

    for (i = 0; i < count; i++)
    {
        spec = &specs[i];
        resource = &model->resources[model->resourceCount];
        model->resourceCount++;
        resource->type = spec->type;
        resource->isLight = spec->isLight;
        resource->endpoint = spec->endpoint;
        resource->hasCluster = spec->hasCluster;
        resource->cluster = spec->cluster;
        resource->firstItem = model->itemCount;
        resource->itemCount = spec->itemCount;

        for (j = 0; j < spec->itemCount; j++)
        {
            item = &model->items[model->itemCount];
            ModelItem_Init(item, spec->items[j].def);
            item->isPublic = spec->items[j].isPublic;
            item->isStatic = spec->items[j].isStatic;
            item->refreshS = spec->items[j].refreshS;
            item->hasRange = spec->items[j].hasRange;
            item->rangeMin = spec->items[j].rangeMin;
            item->rangeMax = spec->items[j].rangeMax;
            ModelInner_SetDefault(item, &spec->items[j].defaultValue);
            modelCascade(model, device, resource, item, &spec->items[j]);

            /* a reference holds no value, its default neither */
            if (item->isReference)
                item->isSet = 0;

            model->itemCount++;
        }
    }

    ModelRestore_Items(model, device, kept, nowMs);
    ModelInner_AllocateGroups(model, device, specs, kept, first);
    modelAssignRestIds(model, device);
    return 1;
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
    uint32_t i;
    uint32_t j;

    Dc_memset(model, 0, sizeof(*model));
    model->sink = *sink;
    model->atoms = atoms;
    (void)DcAtoms_Add(atoms, DC_STR("config/group"), &model->names.configGroup);
    (void)DcAtoms_Add(atoms, DC_STR("attr/zonetype"), &model->names.zoneType);
    (void)DcAtoms_Add(atoms, DC_STR("attr/otaversion"), &model->names.otaVersion);
    (void)DcAtoms_Add(atoms, DC_STR("attr/name"), &model->names.name);
    ModelRestIds_Init(&model->lights, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Init(&model->sensors, MODEL_REST_ID_AFTER_LARGEST);
    ModelResourceLinks_Init(&model->resourceLinks);

    for (i = 0; i < MODEL_CASCADE_MAX; i++)
    {
        for (j = 0; j < 3; j++)
            (void)DcAtoms_Add(atoms, DcStr_Bounded(s_cascades[i][j], DC_ATOM_LENGTH_MAX), &model->names.cascade[i][j]);
    }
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

const ModelDevice *Model_ByRestId(const Model *model, ModelRestKind kind, uint16_t id, uint32_t *resource)
{
    const ModelDevice *device;
    const ModelResource *sub;
    uint32_t i;
    uint32_t r;

    if (kind != MODEL_REST_KIND_LIGHTS && kind != MODEL_REST_KIND_SENSORS)
        return 0;

    for (i = 0; id != 0 && i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        for (r = 0; device->isUsed && r < device->resourceCount; r++)
        {
            sub = &model->resources[device->firstResource + r];

            if ((sub->isLight != 0) == (kind == MODEL_REST_KIND_LIGHTS) && sub->restId == id && !sub->isRestHidden)
            {
                *resource = r;
                return device;
            }
        }
    }

    return 0;
}

/* which sub-devices a uniqueid is looked up among */
typedef enum ModelUidScope
{
    MODEL_UID_SENSOR,               /* a sensor's, its REST id given or not */
    MODEL_UID_REST_SENSOR,          /* a sensor's of a REST id */
    MODEL_UID_REST_LIGHT            /* a light's of a REST id */
} ModelUidScope;

/* the sub-device of uniqueId among scope, in either case; 0 for none */
static const ModelResource *modelResourceOfUid(const Model *model, ModelUidScope scope, DcStr uniqueId)
{
    char text[MODEL_UID_MAX];
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t i;
    uint32_t r;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        for (r = 0; device->isUsed && r < device->resourceCount; r++)
        {
            sub = &model->resources[device->firstResource + r];

            if ((sub->isLight != 0) != (scope == MODEL_UID_REST_LIGHT) ||
                (scope != MODEL_UID_SENSOR && sub->restId == 0))
                continue;

            ModelUid_SubDevice(device->ieee, sub->endpoint, sub->hasCluster, sub->cluster, text);

            if (DcStr_EqualCaseless(uniqueId, DcStr_Bounded(text, sizeof(text))))
                return sub;
        }
    }

    return 0;
}

uint16_t Model_RestIdOf(const Model *model, ModelRestKind kind, DcStr uniqueId)
{
    const ModelResource *sub;

    if (kind != MODEL_REST_KIND_LIGHTS && kind != MODEL_REST_KIND_SENSORS)
        return 0;

    if (kind == MODEL_REST_KIND_SENSORS && ModelVirtuals_ByUniqueId(&model->virtuals, uniqueId))
        return ModelVirtuals_ByUniqueId(&model->virtuals, uniqueId)->id;

    if (kind == MODEL_REST_KIND_LIGHTS)
        sub = modelResourceOfUid(model, MODEL_UID_REST_LIGHT, uniqueId);
    else
        sub = modelResourceOfUid(model, MODEL_UID_REST_SENSOR, uniqueId);

    if (!sub)
        return 0;

    return sub->restId;
}

int Model_HasSensorUid(const Model *model, DcStr uniqueId)
{
    return ModelVirtuals_ByUniqueId(&model->virtuals, uniqueId) != 0 ||
           modelResourceOfUid(model, MODEL_UID_SENSOR, uniqueId) != 0;
}

uint16_t Model_PathRestId(const Model *model, ModelRestKind kind, DcStr text)
{
    uint16_t id = 0;

    if (text.length >= MODEL_REST_UNIQUEID_MIN)
        return Model_RestIdOf(model, kind, text);

    if (!ModelRestId_Parse(text, &id))
        return 0;

    return id;
}

const ModelItem *Model_Value(const Model *model, const ModelItem *item)
{
    if (item && item->isReference && item->cascadeFrom != 0)
        return &model->deviceItems[item->cascadeFrom - 1];

    return item;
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
        if (model->items[r->firstItem + i].def->name == atom)
            return &model->items[r->firstItem + i];
    }

    return 0;
}

ModelItemResult Model_SetVirtualItem(Model *model, uint16_t id, DcAtom name, const ModelValue *value)
{
    ModelVirtual *virtual = ModelVirtuals_ById(&model->virtuals, id);
    ModelItem *item = 0;
    ModelItemResult result;
    ModelEvent event;
    int64_t previous;
    uint32_t i;

    if (virtual)
        item = ModelVirtuals_Item(&model->virtuals, virtual, name, 1);

    if (!item)
        return MODEL_ITEM_REFUSED;

    previous = item->number;
    result = ModelItem_Set(item, value);

    if (result == MODEL_ITEM_REFUSED)
        return result;

    if (result == MODEL_ITEM_CHANGED || item->changedAtS == 0)
        item->changedAtS = (int64_t)(model->wallMs / 1000u);

    item->setAtS = (int64_t)(model->wallMs / 1000u);
    virtual->isSaveDue = 1;

    /* a state item set stamps its sensor's state stamp, as legacy's updateStateTimestamp */
    for (i = 0; DcStr_StartsWith(DcAtoms_Text(model->atoms, name), DC_STR("state/")) && i < virtual->itemCount; i++)
    {
        if (virtual->items[i].def->stamp == MODEL_STAMP_STATE && model->wallMs > 0)
        {
            virtual->items[i].number = (int64_t)model->wallMs;
            virtual->items[i].isSet = 1;
        }
    }

    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_EVENT_ITEM_SET;
    event.item = item;
    event.virtualId = id;
    event.previous = previous;

    if (result == MODEL_ITEM_CHANGED)
        event.type = MODEL_EVENT_ITEM_CHANGED;

    if (model->sink.event)
        model->sink.event(model->sink.context, &event);

    return result;
}

uint16_t Model_AddVirtual(Model *model, DcAtom type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                          DcStr swVersion)
{
    uint16_t id;
    ModelVirtual *virtual;

    if (!ModelVirtuals_Spec(&model->virtuals, type))
        return 0;

    id = ModelRestIds_Draw(&model->sensors);

    if (id == 0)
        return 0;

    virtual = ModelVirtuals_Add(&model->virtuals, type, id);

    if (!virtual)
        return 0;

    (void)DC_TEXT_SET(virtual->uniqueId, uniqueId);
    (void)DC_TEXT_SET(virtual->name, name);
    (void)DC_TEXT_SET(virtual->modelId, modelId);
    (void)DC_TEXT_SET(virtual->manufacturer, manufacturer);
    (void)DC_TEXT_SET(virtual->swVersion, swVersion);
    virtual->isSaveDue = 1;
    return id;
}

void Model_DeleteVirtual(Model *model, uint16_t id)
{
    ModelEvent event;

    if (!ModelVirtuals_ById(&model->virtuals, id))
        return;

    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_EVENT_DELETED;
    event.virtualId = id;

    if (model->sink.event)
        model->sink.event(model->sink.context, &event);

    ModelVirtuals_Remove(&model->virtuals, id);
}

uint16_t Model_HideSensor(Model *model, ModelDevice *device, uint32_t resource)
{
    ModelResource *sub;
    ModelEvent event;
    uint16_t id;

    if (resource >= device->resourceCount)
        return 0;

    sub = &model->resources[device->firstResource + resource];
    id = sub->restId;

    if (sub->isLight || id == 0)
        return 0;

    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_EVENT_HIDDEN;
    event.device = device;
    event.ieee = device->ieee;
    event.resource = sub;

    if (model->sink.event)
        model->sink.event(model->sink.context, &event);

    ModelRestIds_Forget(&model->sensors, id);
    sub->restId = 0;
    sub->isRestHidden = 1;
    return id;
}

uint32_t Model_UnhideSensors(Model *model, ModelDevice *device)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < device->resourceCount; i++)
    {
        if (model->resources[device->firstResource + i].isRestHidden)
        {
            model->resources[device->firstResource + i].isRestHidden = 0;
            count++;
        }
    }

    if (count > 0)
        modelAssignRestIds(model, device);

    return count;
}

int Model_SensorOf(const Model *model, uint16_t id, ModelRestObject *out)
{
    out->device = Model_ByRestId(model, MODEL_REST_KIND_SENSORS, id, &out->resource);
    out->virtual = 0;

    if (!out->device)
        out->virtual = ModelVirtuals_ByIdConst(&model->virtuals, id);

    return out->device != 0 || out->virtual != 0;
}

const ModelItem *Model_ObjectItem(const Model *model, const ModelRestObject *object, const char *name)
{
    DcAtom atom;

    if (object->device)
        return Model_ItemOf(model, object->device, object->resource, name);

    if (!object->virtual ||
        DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK || atom == 0)
        return 0;

    return ModelVirtuals_ItemOf(object->virtual, atom);
}
