/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_digest.h"
#include "dc_mem.h"
#include "model_uid.h"
#include "u_sstream_ex.h"
#include "rest_resource_json.h"

const ModelDevice *RestResource_Find(const Model *model, int isLight, uint16_t id, uint32_t *resource)
{
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t i;
    uint32_t r;

    for (i = 0; id != 0 && i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        for (r = 0; device->isUsed && r < device->resourceCount; r++)
        {
            sub = &model->resources[device->firstResource + r];

            if ((sub->isLight != 0) == (isLight != 0) && sub->restId == id)
            {
                *resource = r;
                return device;
            }
        }
    }

    return 0;
}

uint16_t RestResource_Id(DcStr text)
{
    uint32_t id = 0;
    uint32_t i;

    if (text.length == 0 || text.length > 5 || text.text[0] == '0')
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9')
            return 0;

        id = id * 10 + (uint32_t)(text.text[i] - '0');
    }

    if (id > 0xffff)
        return 0;

    return (uint16_t)id;
}

int RestResource_Begin(RestResource *resource, const Model *model, int isLight, uint16_t id,
                       RestResourceMember member, void *face)
{
    uint32_t index;

    Dc_memset(resource, 0, sizeof(*resource));
    resource->model = model;
    resource->id = id;
    resource->member = member;
    resource->face = face;
    resource->device = RestResource_Find(model, isLight, id, &index);

    if (!resource->device)
        return 0;

    resource->resource = &model->resources[resource->device->firstResource + index];
    resource->items = &model->items[resource->resource->firstItem];
    resource->itemCount = resource->resource->itemCount;
    resource->type = resource->resource->type;
    ModelUid_SubDevice(resource->device->ieee, resource->resource->endpoint, resource->resource->hasCluster,
                       resource->resource->cluster, resource->uniqueId);
    return 1;
}

int RestResource_BeginVirtual(RestResource *resource, const Model *model, uint16_t id, RestResourceMember member,
                              void *face)
{
    const ModelVirtual *virtual = ModelVirtuals_ByIdConst(&model->virtuals, id);

    Dc_memset(resource, 0, sizeof(*resource));

    if (!virtual)
        return 0;

    resource->model = model;
    resource->id = id;
    resource->member = member;
    resource->face = face;
    resource->items = virtual->items;
    resource->itemCount = virtual->itemCount;
    resource->type = virtual->type;
    Dc_memcpy(resource->uniqueId, DC_TEXT_GET(virtual->uniqueId).text, DC_TEXT_GET(virtual->uniqueId).length);
    resource->uniqueId[DC_TEXT_GET(virtual->uniqueId).length] = '\0';
    return 1;
}

RestResourceEntry *RestResource_Add(RestResource *resource, uint8_t kind, const ModelItem *item)
{
    RestResourceEntry *entry;

    if (resource->count == REST_RESOURCE_ENTRY_MAX)
        return 0;

    entry = &resource->entries[resource->count];
    resource->count++;
    Dc_memset(entry, 0, sizeof(*entry));
    entry->kind = kind;
    entry->item = item;
    return entry;
}

void RestResource_AddAt(RestResource *resource, uint8_t kind, const ModelItem *item, uint32_t depth, const char *a,
                        const char *b, const char *c, const char *d)
{
    const char *parts[4];
    RestResourceEntry *entry = RestResource_Add(resource, kind, item);
    uint32_t i;

    parts[0] = a;
    parts[1] = b;
    parts[2] = c;
    parts[3] = d;

    for (i = 0; entry && i < depth && i < 4; i++)
        entry->parts[i] = DcStr_Bounded(parts[i], 40);

    if (entry)
        entry->depth = i;
}

/* An item's path as legacy's toApi makes it: attr/ dropped, cap/ capabilities. 0 when it
   has fewer than two parts or more than a path holds. */
static int restResourcePath(DcStr name, RestResourceEntry *entry)
{
    uint32_t start = 0;
    uint32_t i;

    entry->depth = 0;

    for (i = 0; i <= name.length; i++)
    {
        if (i < name.length && name.text[i] != '/')
            continue;

        if (entry->depth == REST_RESOURCE_DEPTH_MAX)
            return 0;

        entry->parts[entry->depth] = DcStr_Make(name.text + start, i - start);
        entry->depth++;
        start = i + 1;
    }

    if (entry->depth < 2)
        return 0;

    if (DcStr_EqualText(entry->parts[0], "attr"))
    {
        for (i = 1; i < entry->depth; i++)
            entry->parts[i - 1] = entry->parts[i];

        entry->depth--;
    }
    else if (DcStr_EqualText(entry->parts[0], "cap"))
    {
        entry->parts[0] = DC_STR("capabilities");
    }

    return 1;
}

static int restResourceSamePath(const RestResourceEntry *a, const RestResourceEntry *b)
{
    uint32_t i;

    if (a->depth != b->depth)
        return 0;

    for (i = 0; i < a->depth; i++)
    {
        if (!DcStr_Equal(a->parts[i], b->parts[i]))
            return 0;
    }

    return 1;
}

static int restResourceHasPath(const RestResource *resource, const RestResourceEntry *entry)
{
    uint32_t i;

    for (i = 0; i < resource->count; i++)
    {
        if (&resource->entries[i] != entry && restResourceSamePath(&resource->entries[i], entry))
            return 1;
    }

    return 0;
}

RestResourceEntry *RestResource_AddItem(RestResource *resource, const ModelItem *item, DcStr name, int isDevice)
{
    RestResourceEntry *entry = RestResource_Add(resource, REST_RESOURCE_ITEM, item);

    if (!entry)
        return 0;

    if (!restResourcePath(name, entry) || (isDevice && restResourceHasPath(resource, entry)))
    {
        resource->count--;
        return 0;
    }

    return entry;
}

int RestResource_HasItem(const RestResource *resource, const char *name)
{
    const ModelItem *item;
    uint32_t i;

    for (i = 0; i < resource->itemCount; i++)
    {
        item = &resource->items[i];

        if (DcStr_EqualText(DcAtoms_Text(resource->model->atoms, item->def->name), name))
            return 1;
    }

    return 0;
}

void RestResource_Value(const ModelItem *item, JsonWrite *out)
{
    char time[32];

    if (!item->isSet && item->type == MODEL_ITEM_STRING)
        JsonWrite_String(out, DC_STR(""));
    else if (!item->isSet)
        JsonWrite_Null(out);
    else if (item->type == MODEL_ITEM_BOOL)
        JsonWrite_Bool(out, item->number != 0);
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        JsonWrite_Int(out, item->number);
    else if (item->type == MODEL_ITEM_REAL)
        JsonWrite_Double(out, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        JsonWrite_String(out, DC_TEXT_GET(item->text));
    else if (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)
        JsonWrite_String(out, DcStr_Make(time, ModelItem_Text(item, time, sizeof(time))));
    else
        JsonWrite_Null(out);
}

static int restResourceComparePaths(const RestResourceEntry *a, const RestResourceEntry *b)
{
    uint32_t i;
    int order;

    for (i = 0; i < a->depth && i < b->depth; i++)
    {
        order = JsonWrite_KeyCompare(a->parts[i], b->parts[i]);

        if (order != 0)
            return order;
    }

    return (int)a->depth - (int)b->depth;
}

static void restResourceSortPaths(RestResource *resource)
{
    RestResourceEntry entry;
    uint32_t i;
    uint32_t j;

    for (i = 1; i < resource->count; i++)
    {
        entry = resource->entries[i];

        for (j = i; j > 0 && restResourceComparePaths(&resource->entries[j - 1], &entry) > 0; j--)
            resource->entries[j] = resource->entries[j - 1];

        resource->entries[j] = entry;
    }
}

/* FNV-1a over the resource's JSON but its etag, so that the etag changes whenever anything
   it shows does; legacy's is an MD5 of the time of its last change. */
static void restResourceEtagText(RestResource *resource, DcStr json)
{
    U_SStream ss;

    U_sstream_init(&ss, resource->etag, sizeof(resource->etag));
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(DC_FNV1A_64_OFFSET, json.text, json.length), 16, 0);
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(0x84222325cbf29ce4u, json.text, json.length), 16, 0);
}

static void restResourceMember(const RestResource *resource, const RestResourceEntry *entry, JsonWrite *out)
{
    if (entry->kind == REST_RESOURCE_UNIQUEID)
    {
        JsonWrite_String(out, DcStr_Bounded(resource->uniqueId, sizeof(resource->uniqueId)));
    }
    else if (entry->kind == REST_RESOURCE_TYPE)
    {
        JsonWrite_String(out, DcAtoms_Text(resource->model->atoms, resource->type));
    }
    else if (entry->kind == REST_RESOURCE_ETAG)
    {
        JsonWrite_String(out, DcStr_Make(resource->etag, REST_RESOURCE_ETAG_LENGTH));
    }
    else
    {
        resource->member(resource, entry, out);
    }
}

/* 1 when entry is of part: every one for none; under its prefix for state and config;
   for attr, legacy's attr event, an item at the top, its type and uniqueid. */
static int restResourceIsOf(const RestResource *resource, const RestResourceEntry *entry, const char *part)
{
    if (entry->kind == REST_RESOURCE_ETAG && resource->isEtagLeftOut)
        return 0;

    if (!part)
        return 1;

    if (Dc_streq(part, "attr"))
        return entry->depth == 1 && (entry->kind == REST_RESOURCE_ITEM || entry->kind == REST_RESOURCE_TYPE ||
                                     entry->kind == REST_RESOURCE_UNIQUEID);

    return entry->depth >= 2 && DcStr_EqualText(entry->parts[0], part);
}

void RestResource_Write(const RestResource *resource, const char *part, uint32_t offset, JsonWrite *out)
{
    const RestResourceEntry *entry;
    DcStr open[REST_RESOURCE_DEPTH_MAX];
    uint32_t depth = offset;
    uint32_t common;
    uint32_t i;

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < resource->count; i++)
    {
        entry = &resource->entries[i];

        if (!restResourceIsOf(resource, entry, part))
            continue;

        common = offset;

        while (common < depth && common + 1 < entry->depth && DcStr_Equal(open[common], entry->parts[common]))
            common++;

        for (; depth > common; depth--)
            JsonWrite_ObjectEnd(out);

        for (; depth + 1 < entry->depth; depth++)
        {
            JsonWrite_Key(out, entry->parts[depth]);
            JsonWrite_ObjectBegin(out);
            open[depth] = entry->parts[depth];
        }

        JsonWrite_Key(out, entry->parts[entry->depth - 1]);
        restResourceMember(resource, entry, out);
    }

    for (; depth > offset; depth--)
        JsonWrite_ObjectEnd(out);

    JsonWrite_ObjectEnd(out);
}

void RestResource_Finish(RestResource *resource)
{
    JsonWrite scratch;
    DcStr text;

    restResourceSortPaths(resource);

    /* the etag first, from what the resource shows but it */
    JsonWrite_Init(&scratch, resource->scratch, sizeof(resource->scratch));
    resource->isEtagLeftOut = 1;
    RestResource_Write(resource, 0, 0, &scratch);
    resource->isEtagLeftOut = 0;

    if (JsonWrite_Finish(&scratch, &text) != DC_OK)
        text = DcStr_Make("", 0);

    restResourceEtagText(resource, text);
}

void RestResource_Event(const RestResource *resource, const char *r, const char *part, JsonWrite *out)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    U_SStream ss;
    int isAttr = Dc_streq(part, "attr");

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, resource->id);

    /* legacy's keys in a QMap's order: attr, config, e, id, r, state, t, uniqueid */
    JsonWrite_ObjectBegin(out);

    if (isAttr || Dc_streq(part, "config"))
    {
        JsonWrite_Key(out, DcStr_Bounded(part, 8));
        RestResource_Write(resource, part, (uint32_t)!isAttr, out);
    }

    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("changed"));
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DcStr_Bounded(r, 16));

    if (Dc_streq(part, "state"))
    {
        JsonWrite_Key(out, DC_STR("state"));
        RestResource_Write(resource, part, 1, out);
    }

    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_Key(out, DC_STR("uniqueid"));
    JsonWrite_String(out, DcStr_Bounded(resource->uniqueId, sizeof(resource->uniqueId)));
    JsonWrite_ObjectEnd(out);
}

/* "id" and its text, of id */
static void restResourceIdKey(uint16_t id, JsonWrite *out)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* "t" and "uniqueid" ending an event */
static void restResourceEventEnd(DcStr uniqueId, JsonWrite *out)
{
    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_Key(out, DC_STR("uniqueid"));
    JsonWrite_String(out, uniqueId);
    JsonWrite_ObjectEnd(out);
}

void RestResource_Added(const RestResource *resource, const char *r, const char *key, JsonWrite *out)
{
    DcStr name = DcStr_Bounded(key, 16);
    int isBeforeR = JsonWrite_KeyCompare(name, DC_STR("r")) < 0;

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("added"));
    restResourceIdKey(resource->id, out);

    if (isBeforeR)
    {
        JsonWrite_Key(out, name);
        RestResource_Write(resource, 0, 0, out);
    }

    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DcStr_Bounded(r, 16));

    if (!isBeforeR)
    {
        JsonWrite_Key(out, name);
        RestResource_Write(resource, 0, 0, out);
    }

    restResourceEventEnd(DcStr_Bounded(resource->uniqueId, sizeof(resource->uniqueId)), out);
}

int RestResource_Deleted(const Model *model, int isLight, uint16_t id, const char *r, JsonWrite *out)
{
    char uniqueId[REST_RESOURCE_UNIQUEID_MAX];
    DcStr text;
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t index;

    device = RestResource_Find(model, isLight, id, &index);

    if (device)
    {
        sub = &model->resources[device->firstResource + index];
        ModelUid_SubDevice(device->ieee, sub->endpoint, sub->hasCluster, sub->cluster, uniqueId);
    }
    else if (!isLight && ModelVirtuals_ByIdConst(&model->virtuals, id))
    {
        text = DC_TEXT_GET(ModelVirtuals_ByIdConst(&model->virtuals, id)->uniqueId);
        Dc_memcpy(uniqueId, text.text, text.length);
        uniqueId[text.length] = '\0';
    }
    else
    {
        return 0;
    }

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("deleted"));
    restResourceIdKey(id, out);
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DcStr_Bounded(r, 16));
    restResourceEventEnd(DcStr_Bounded(uniqueId, sizeof(uniqueId)), out);
    return 1;
}

void RestResource_List(const Model *model, int isLight, RestResourceKeep keep, RestResourceWriter write,
                       void *context, JsonWrite *out)
{
    uint16_t ids[MODEL_RESOURCE_MAX];
    char texts[MODEL_RESOURCE_MAX][REST_RESOURCE_ID_TEXT_MAX];
    uint32_t lengths[MODEL_RESOURCE_MAX];
    const ModelResource *sub;
    const ModelDevice *device;
    U_SStream ss;
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;
    uint32_t r;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        for (r = 0; device->isUsed && r < device->resourceCount && count < MODEL_RESOURCE_MAX; r++)
        {
            sub = &model->resources[device->firstResource + r];

            if ((sub->isLight != 0) != (isLight != 0) || sub->restId == 0 ||
                (keep && !keep(model, device, sub->restId, context)))
                continue;

            ids[count] = sub->restId;
            count++;
        }
    }

    for (i = 0; !isLight && i < MODEL_VIRTUAL_MAX && count < MODEL_RESOURCE_MAX; i++)
    {
        if (!model->virtuals.entries[i].isUsed ||
            (keep && !keep(model, 0, model->virtuals.entries[i].id, context)))
            continue;

        ids[count] = model->virtuals.entries[i].id;
        count++;
    }

    /* by the id's text, as a QMap orders legacy's keys: 10 before 2 */
    for (i = 0; i < count; i++)
    {
        U_sstream_init(&ss, texts[i], REST_RESOURCE_ID_TEXT_MAX);
        U_sstream_put_ulonglong(&ss, ids[i]);
        lengths[i] = U_sstream_pos(&ss);
    }

    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && JsonWrite_KeyCompare(DcStr_Make(texts[j - 1], lengths[j - 1]),
                                                  DcStr_Make(texts[j], lengths[j])) > 0; j--)
        {
            char text[REST_RESOURCE_ID_TEXT_MAX];
            uint32_t length = lengths[j];
            uint16_t id = ids[j];

            Dc_memcpy(text, texts[j], REST_RESOURCE_ID_TEXT_MAX);
            Dc_memcpy(texts[j], texts[j - 1], REST_RESOURCE_ID_TEXT_MAX);
            Dc_memcpy(texts[j - 1], text, REST_RESOURCE_ID_TEXT_MAX);
            lengths[j] = lengths[j - 1];
            lengths[j - 1] = length;
            ids[j] = ids[j - 1];
            ids[j - 1] = id;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, DcStr_Make(texts[i], lengths[i]));
        (void)write(model, ids[i], context, out);
    }

    JsonWrite_ObjectEnd(out);
}
