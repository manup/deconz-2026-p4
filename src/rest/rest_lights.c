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
#include "model_uid.h"
#include "u_sstream_ex.h"
#include "rest_lights.h"

#define REST_LIGHTS_DEPTH_MAX 5         /* a key's parts: cap/color/xy/blue_x is four */
#define REST_LIGHTS_ENTRY_MAX 160       /* a light's members: its items, the device's, legacy's own */
#define REST_LIGHTS_ID_TEXT_MAX 6       /* an id's decimal text, 65535 at most */

/* legacy's cap/color/capabilities bits (rest_lights.cpp) */
#define REST_LIGHTS_CC_HS 0x01
#define REST_LIGHTS_CC_ENHANCED_HS 0x02
#define REST_LIGHTS_CC_COLORLOOP 0x04
#define REST_LIGHTS_CC_XY 0x08
#define REST_LIGHTS_CC_CT 0x10

/* What a member writes: an item's value, or one of legacy's own forms. */
typedef enum RestLightKind
{
    REST_LIGHT_ITEM = 0,
    REST_LIGHT_UNIQUEID = 1,        /* the sub-device's, the model's */
    REST_LIGHT_TYPE = 2,            /* its DDF's */
    REST_LIGHT_ALERT = 3,           /* state.alert, always "none" */
    REST_LIGHT_ALERTS = 4,          /* capabilities.alerts, the values it takes */
    REST_LIGHT_XY = 5,              /* a pair of items as [x, y] */
    REST_LIGHT_STARTUP_XY = 6,      /* config.color.xy.startup: "previous" or [x, y] */
    REST_LIGHT_COLOR_CAPS = 7,      /* colorcapabilities, the number */
    REST_LIGHT_MODES = 8,           /* capabilities.color.modes */
    REST_LIGHT_EFFECTS = 9,         /* capabilities.color.effects */
    REST_LIGHT_GROUPS = 10,         /* config.groups */
    REST_LIGHT_HAS_COLOR = 11,
    REST_LIGHT_ETAG = 12
} RestLightKind;

typedef struct RestLightEntry
{
    DcStr parts[REST_LIGHTS_DEPTH_MAX];
    uint32_t depth;
    uint8_t kind;                   /* RestLightKind */
    const ModelItem *item;
    const ModelItem *second;        /* an XY's y */
} RestLightEntry;

/* One light's members, as legacy's QVariantMap orders them; the core thread's alone. */
typedef struct RestLight
{
    const Model *model;
    const ModelDevice *device;
    const ModelResource *resource;
    uint16_t id;
    uint32_t count;
    RestLightEntry entries[REST_LIGHTS_ENTRY_MAX];
    const ModelItem *colorCaps;
    const ModelItem *primaries[6];  /* cap/color/xy/blue_x, blue_y, green_x, green_y, red_x, red_y */
    const ModelItem *startup[2];    /* config/color/xy/startup_x, startup_y */
    const ModelItem *xy[2];         /* state/x, state/y */
    int hasTriggerEffect;
    int hasGroups;
    int hasAlert;
} RestLight;

static RestLight s_light;

static const char *const s_alerts[] = { "none", "select", "lselect" };
static const char *const s_alertsTriggerEffect[] = {
    "none", "select", "lselect", "blink", "breathe", "okay", "channelchange", "finish", "stop"
};
static const char *const s_primaries[] = {
    "cap/color/xy/blue_x", "cap/color/xy/blue_y", "cap/color/xy/green_x",
    "cap/color/xy/green_y", "cap/color/xy/red_x", "cap/color/xy/red_y"
};

static int restIs(DcStr text, const char *name)
{
    return DcStr_Equal(text, DcStr_Bounded(name, 40));
}

/* The decimal text of an id, 1 to 65535, with no leading zero, as legacy's ids are compared
   as text; 0 for any other. */
static uint16_t restLightId(DcStr text)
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

void RestLights_Route(const RestRoute *route, HttpMethod method, RestLightsRoute *out)
{
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    Dc_memset(out, 0, sizeof(*out));

    if (route->partCount == 3)
    {
        out->kind = REST_LIGHTS_LIST;
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 4 && !restIs(route->parts[3], "new"))
    {
        out->kind = REST_LIGHTS_LIGHT;
        out->id = restLightId(route->parts[3]);
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 5 && restIs(route->parts[4], "state"))
    {
        out->kind = REST_LIGHTS_STATE;
        out->id = restLightId(route->parts[3]);
        out->isMethodKnown = method == HTTP_METHOD_PUT;
    }
}

const ModelDevice *RestLights_Find(const Model *model, uint16_t id, uint32_t *resource)
{
    const ModelDevice *device;
    uint32_t i;
    uint32_t r;

    for (i = 0; id != 0 && i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        for (r = 0; device->isUsed && r < device->resourceCount; r++)
        {
            if (model->resources[device->firstResource + r].isLight &&
                model->resources[device->firstResource + r].lightId == id)
            {
                *resource = r;
                return device;
            }
        }
    }

    return 0;
}

static double restRound(double value)
{
    return (double)(int64_t)(value + 0.5);
}

/* legacy's toXy: a colour point of 0 to 0xfeff as a fraction of 1, four decimals */
static void restXy(const ModelItem *x, const ModelItem *y, JsonOut *out)
{
    double vx = (double)x->number;
    double vy = (double)y->number;

    if (vx > 0xfeff)
        vx = 0xfeff;

    if (vy > 0xfeff)
        vy = 0xfeff;

    JsonOut_ArrayBegin(out);
    JsonOut_Double(out, restRound(vx / 6.5535) / 10000.0);
    JsonOut_Double(out, restRound(vy / 6.5535) / 10000.0);
    JsonOut_ArrayEnd(out);
}

/* An item's value as legacy's toVariant writes it, "" for a string never set, and its own
   forms of a few: the dim level in a hundredth, a startup value of all ones "previous". */
static void restValue(const ModelItem *item, DcStr name, JsonOut *out)
{
    char time[32];
    int64_t n = item->number;

    if (!item->isSet && item->type == MODEL_ITEM_STRING)
        JsonOut_String(out, DC_STR(""));
    else if (!item->isSet)
        JsonOut_Null(out);
    else if (restIs(name, "cap/bri/min_dim_level"))
        JsonOut_Double(out, restRound((double)n / 10.0) / 100.0);
    else if ((restIs(name, "config/bri/onlevel") || restIs(name, "config/bri/startup")) && n == 0xff)
        JsonOut_String(out, DC_STR("previous"));
    else if (restIs(name, "config/color/ct/startup") && n == 0xffff)
        JsonOut_String(out, DC_STR("previous"));
    else if (restIs(name, "config/on/startup") && n == 0xff)
        JsonOut_String(out, DC_STR("previous"));
    else if (restIs(name, "config/on/startup"))
        JsonOut_Bool(out, n != 0);
    else if (item->type == MODEL_ITEM_BOOL)
        JsonOut_Bool(out, n != 0);
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        JsonOut_Int(out, n);
    else if (item->type == MODEL_ITEM_REAL)
        JsonOut_Double(out, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        JsonOut_String(out, DC_TEXT_GET(item->text));
    else if (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)
        JsonOut_String(out, DcStr_Make(time, ModelItem_Text(item, time, sizeof(time))));
    else
        JsonOut_Null(out);
}

static RestLightEntry *restAdd(RestLight *light, uint8_t kind, const ModelItem *item)
{
    RestLightEntry *entry;

    if (light->count == REST_LIGHTS_ENTRY_MAX)
        return 0;

    entry = &light->entries[light->count];
    light->count++;
    Dc_memset(entry, 0, sizeof(*entry));
    entry->kind = kind;
    entry->item = item;
    return entry;
}

/* A member at a path of depth literal parts. */
static void restAddAt(RestLight *light, uint8_t kind, const ModelItem *item, uint32_t depth, const char *a,
                      const char *b, const char *c, const char *d)
{
    const char *parts[4];
    RestLightEntry *entry = restAdd(light, kind, item);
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
static int restPath(DcStr name, RestLightEntry *entry)
{
    uint32_t start = 0;
    uint32_t i;

    entry->depth = 0;

    for (i = 0; i <= name.length; i++)
    {
        if (i < name.length && name.text[i] != '/')
            continue;

        if (entry->depth == REST_LIGHTS_DEPTH_MAX)
            return 0;

        entry->parts[entry->depth] = DcStr_Make(name.text + start, i - start);
        entry->depth++;
        start = i + 1;
    }

    if (entry->depth < 2)
        return 0;

    if (restIs(entry->parts[0], "attr"))
    {
        for (i = 1; i < entry->depth; i++)
            entry->parts[i - 1] = entry->parts[i];

        entry->depth--;
    }
    else if (restIs(entry->parts[0], "cap"))
    {
        entry->parts[0] = DC_STR("capabilities");
    }

    return 1;
}

static int restSamePath(const RestLightEntry *a, const RestLightEntry *b)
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

static int restHasPath(const RestLight *light, const RestLightEntry *entry)
{
    uint32_t i;

    for (i = 0; i < light->count; i++)
    {
        if (&light->entries[i] != entry && restSamePath(&light->entries[i], entry))
            return 1;
    }

    return 0;
}

/* An item of the light's: one legacy writes in a form of its own is held for it. */
static void restAddItem(RestLight *light, const ModelItem *item, int isDevice)
{
    DcStr name = DcAtoms_Text(light->model->atoms, item->def->name);
    RestLightEntry *entry;
    uint32_t i;

    if (!item->isPublic || restIs(name, "attr/id") || restIs(name, "attr/uniqueid") || restIs(name, "attr/type") ||
        restIs(name, "attr/ddf_hash") || restIs(name, "attr/ddf_policy") || restIs(name, "state/gradient") ||
        restIs(name, "cap/color/effects"))
        return;

    /* the device's own: only one set, and only where the light has none */
    if (isDevice && !item->isSet)
        return;

    for (i = 0; i < 6; i++)
    {
        if (restIs(name, s_primaries[i]))
        {
            light->primaries[i] = item;
            return;
        }
    }

    if (restIs(name, "cap/alert/trigger_effect"))
        light->hasTriggerEffect = 1;
    else if (restIs(name, "cap/groups/not_supported"))
        light->hasGroups = 0;
    else if (restIs(name, "config/color/xy/startup_x"))
        light->startup[0] = item;
    else if (restIs(name, "config/color/xy/startup_y"))
        light->startup[1] = item;
    else if (restIs(name, "state/x"))
        light->xy[0] = item;
    else if (restIs(name, "state/y"))
        light->xy[1] = item;
    else if (restIs(name, "state/alert"))
        light->hasAlert = 1;
    else if (restIs(name, "cap/color/capabilities"))
        light->colorCaps = item;

    if (restIs(name, "cap/alert/trigger_effect") || restIs(name, "cap/groups/not_supported") ||
        restIs(name, "config/color/xy/startup_x") || restIs(name, "config/color/xy/startup_y") ||
        restIs(name, "state/x") || restIs(name, "state/y") || restIs(name, "state/alert") ||
        restIs(name, "cap/color/capabilities"))
        return;

    entry = restAdd(light, REST_LIGHT_ITEM, item);

    if (!entry)
        return;

    if (!restPath(name, entry) || (isDevice && restHasPath(light, entry)))
    {
        light->count--;
        return;
    }

    /* legacy's ctmin and ctmax beside capabilities.color.ct */
    if (restIs(name, "cap/color/ct/min"))
        restAddAt(light, REST_LIGHT_ITEM, item, 1, "ctmin", 0, 0, 0);
    else if (restIs(name, "cap/color/ct/max"))
        restAddAt(light, REST_LIGHT_ITEM, item, 1, "ctmax", 0, 0, 0);
}

/* legacy's own members beside the items */
static void restAddOwn(RestLight *light)
{
    RestLightEntry *entry;
    uint32_t i;
    int hasPrimaries = 1;

    restAddAt(light, REST_LIGHT_UNIQUEID, 0, 1, "uniqueid", 0, 0, 0);
    restAddAt(light, REST_LIGHT_TYPE, 0, 1, "type", 0, 0, 0);
    restAddAt(light, REST_LIGHT_ETAG, 0, 1, "etag", 0, 0, 0);
    restAddAt(light, REST_LIGHT_HAS_COLOR, 0, 1, "hascolor", 0, 0, 0);

    if (light->hasGroups)
        restAddAt(light, REST_LIGHT_GROUPS, 0, 2, "config", "groups", 0, 0);

    if (light->hasAlert)
    {
        restAddAt(light, REST_LIGHT_ALERT, 0, 2, "state", "alert", 0, 0);
        restAddAt(light, REST_LIGHT_ALERTS, 0, 2, "capabilities", "alerts", 0, 0);
    }

    if (light->xy[0] && light->xy[1])
    {
        restAddAt(light, REST_LIGHT_XY, light->xy[0], 2, "state", "xy", 0, 0);
        entry = &light->entries[light->count - 1];
        entry->second = light->xy[1];
    }

    if (light->startup[0] && light->startup[1])
    {
        restAddAt(light, REST_LIGHT_STARTUP_XY, light->startup[0], 4, "config", "color", "xy", "startup");
        light->entries[light->count - 1].second = light->startup[1];
    }

    for (i = 0; i < 6; i++)
    {
        if (!light->primaries[i])
            hasPrimaries = 0;
    }

    if (hasPrimaries)
    {
        restAddAt(light, REST_LIGHT_XY, light->primaries[0], 4, "capabilities", "color", "xy", "blue");
        light->entries[light->count - 1].second = light->primaries[1];
        restAddAt(light, REST_LIGHT_XY, light->primaries[2], 4, "capabilities", "color", "xy", "green");
        light->entries[light->count - 1].second = light->primaries[3];
        restAddAt(light, REST_LIGHT_XY, light->primaries[4], 4, "capabilities", "color", "xy", "red");
        light->entries[light->count - 1].second = light->primaries[5];
    }

    if (light->colorCaps)
    {
        restAddAt(light, REST_LIGHT_COLOR_CAPS, light->colorCaps, 1, "colorcapabilities", 0, 0, 0);
        restAddAt(light, REST_LIGHT_MODES, light->colorCaps, 3, "capabilities", "color", "modes", 0);

        if (light->colorCaps->isSet && (light->colorCaps->number & REST_LIGHTS_CC_COLORLOOP) != 0)
            restAddAt(light, REST_LIGHT_EFFECTS, light->colorCaps, 3, "capabilities", "color", "effects", 0);
    }
}

static int restComparePaths(const RestLightEntry *a, const RestLightEntry *b)
{
    uint32_t i;
    int order;

    for (i = 0; i < a->depth && i < b->depth; i++)
    {
        order = JsonOut_KeyCompare(a->parts[i], b->parts[i]);

        if (order != 0)
            return order;
    }

    return (int)a->depth - (int)b->depth;
}

static void restSort(RestLight *light)
{
    RestLightEntry entry;
    uint32_t i;
    uint32_t j;

    for (i = 1; i < light->count; i++)
    {
        entry = light->entries[i];

        for (j = i; j > 0 && restComparePaths(&light->entries[j - 1], &entry) > 0; j--)
            light->entries[j] = light->entries[j - 1];

        light->entries[j] = entry;
    }
}

/* FNV-1a over what the light shows, so that its etag changes as it does; legacy's is an
   MD5 of the time of its last change. */
static uint64_t restHash(uint64_t hash, const void *data, uint32_t length)
{
    const uint8_t *octets = (const uint8_t *)data;
    uint32_t i;

    for (i = 0; i < length; i++)
    {
        hash ^= octets[i];
        hash *= 0x100000001b3u;
    }

    return hash;
}

static void restEtag(const RestLight *light, JsonOut *out)
{
    static const char hex[] = "0123456789abcdef";
    uint64_t hashes[2] = { 0xcbf29ce484222325u, 0x84222325cbf29ce4u };
    char text[32];
    const ModelItem *item;
    DcStr value;
    uint32_t h;
    uint32_t i;
    uint32_t k;

    for (h = 0; h < 2; h++)
    {
        hashes[h] = restHash(hashes[h], &light->id, sizeof(light->id));

        for (i = 0; i < light->resource->itemCount; i++)
        {
            item = &light->model->items[light->resource->firstItem + i];
            hashes[h] = restHash(hashes[h], &item->isSet, sizeof(item->isSet));
            hashes[h] = restHash(hashes[h], &item->number, sizeof(item->number));

            if (item->type == MODEL_ITEM_STRING)
            {
                value = DC_TEXT_GET(item->text);
                hashes[h] = restHash(hashes[h], value.text, value.length);
            }
        }
    }

    for (h = 0, k = 0; h < 2; h++)
    {
        for (i = 0; i < 16; i++, k++)
            text[k] = hex[(hashes[h] >> (60 - 4 * i)) & 0x0f];
    }

    JsonOut_String(out, DcStr_Make(text, sizeof(text)));
}

static void restStrings(const char *const *values, uint32_t count, JsonOut *out)
{
    uint32_t i;

    JsonOut_ArrayBegin(out);

    for (i = 0; i < count; i++)
        JsonOut_String(out, DcStr_Bounded(values[i], 40));

    JsonOut_ArrayEnd(out);
}

static void restModes(const ModelItem *caps, JsonOut *out)
{
    int64_t cc = caps->number;

    if (!caps->isSet)
        cc = 0;

    JsonOut_ArrayBegin(out);

    if ((cc & REST_LIGHTS_CC_CT) != 0)
        JsonOut_String(out, DC_STR("ct"));

    if ((cc & (REST_LIGHTS_CC_HS | REST_LIGHTS_CC_ENHANCED_HS)) != 0)
        JsonOut_String(out, DC_STR("hs"));

    if ((cc & REST_LIGHTS_CC_XY) != 0)
        JsonOut_String(out, DC_STR("xy"));

    JsonOut_ArrayEnd(out);
}

static int restHasItem(const RestLight *light, const char *name)
{
    const ModelItem *item;
    uint32_t i;

    for (i = 0; i < light->resource->itemCount; i++)
    {
        item = &light->model->items[light->resource->firstItem + i];

        if (restIs(DcAtoms_Text(light->model->atoms, item->def->name), name))
            return 1;
    }

    return 0;
}

static void restMember(const RestLight *light, const RestLightEntry *entry, JsonOut *out)
{
    char uniqueId[MODEL_UID_MAX];
    const ModelResource *resource = light->resource;

    if (entry->kind == REST_LIGHT_ITEM)
    {
        restValue(entry->item, DcAtoms_Text(light->model->atoms, entry->item->def->name), out);
    }
    else if (entry->kind == REST_LIGHT_UNIQUEID)
    {
        ModelUid_SubDevice(light->device->ieee, resource->endpoint, resource->hasCluster, resource->cluster, uniqueId);
        JsonOut_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
    }
    else if (entry->kind == REST_LIGHT_TYPE)
    {
        JsonOut_String(out, DcAtoms_Text(light->model->atoms, resource->type));
    }
    else if (entry->kind == REST_LIGHT_ALERT)
    {
        JsonOut_String(out, DC_STR("none"));
    }
    else if (entry->kind == REST_LIGHT_ALERTS && light->hasTriggerEffect)
    {
        restStrings(s_alertsTriggerEffect, sizeof(s_alertsTriggerEffect) / sizeof(s_alertsTriggerEffect[0]), out);
    }
    else if (entry->kind == REST_LIGHT_ALERTS)
    {
        restStrings(s_alerts, sizeof(s_alerts) / sizeof(s_alerts[0]), out);
    }
    else if (entry->kind == REST_LIGHT_XY)
    {
        restXy(entry->item, entry->second, out);
    }
    else if (entry->kind == REST_LIGHT_STARTUP_XY && entry->item->number == 0xffff && entry->second->number == 0xffff)
    {
        JsonOut_String(out, DC_STR("previous"));
    }
    else if (entry->kind == REST_LIGHT_STARTUP_XY)
    {
        restXy(entry->item, entry->second, out);
    }
    else if (entry->kind == REST_LIGHT_COLOR_CAPS && entry->item->isSet)
    {
        JsonOut_Int(out, entry->item->number);
    }
    else if (entry->kind == REST_LIGHT_COLOR_CAPS)
    {
        JsonOut_Int(out, 0);
    }
    else if (entry->kind == REST_LIGHT_MODES)
    {
        restModes(entry->item, out);
    }
    else if (entry->kind == REST_LIGHT_EFFECTS)
    {
        JsonOut_ArrayBegin(out);
        JsonOut_String(out, DC_STR("none"));
        JsonOut_String(out, DC_STR("colorloop"));
        JsonOut_ArrayEnd(out);
    }
    else if (entry->kind == REST_LIGHT_GROUPS)
    {
        /* its groups are not known before /groups is served */
        JsonOut_ArrayBegin(out);
        JsonOut_ArrayEnd(out);
    }
    else if (entry->kind == REST_LIGHT_HAS_COLOR)
    {
        JsonOut_Bool(out, restHasItem(light, "state/colormode"));
    }
    else
    {
        restEtag(light, out);
    }
}

/* The members, sorted, as nested objects: each path's parts below its last an object. */
static void restWrite(const RestLight *light, JsonOut *out)
{
    const RestLightEntry *entry;
    DcStr open[REST_LIGHTS_DEPTH_MAX];
    uint32_t depth = 0;
    uint32_t common;
    uint32_t i;

    JsonOut_ObjectBegin(out);

    for (i = 0; i < light->count; i++)
    {
        entry = &light->entries[i];

        common = 0;

        while (common < depth && common + 1 < entry->depth && DcStr_Equal(open[common], entry->parts[common]))
            common++;

        for (; depth > common; depth--)
            JsonOut_ObjectEnd(out);

        for (; depth + 1 < entry->depth; depth++)
        {
            JsonOut_Key(out, entry->parts[depth]);
            JsonOut_ObjectBegin(out);
            open[depth] = entry->parts[depth];
        }

        JsonOut_Key(out, entry->parts[entry->depth - 1]);
        restMember(light, entry, out);
    }

    for (; depth > 0; depth--)
        JsonOut_ObjectEnd(out);

    JsonOut_ObjectEnd(out);
}

int RestLights_Light(const Model *model, uint16_t id, JsonOut *out)
{
    RestLight *light = &s_light;
    const ModelItem *items;
    uint32_t resource;
    uint32_t index;
    uint32_t i;

    Dc_memset(light, 0, sizeof(*light));
    light->model = model;
    light->id = id;
    light->hasGroups = 1;
    light->device = RestLights_Find(model, id, &resource);

    if (!light->device)
        return 0;

    light->resource = &model->resources[light->device->firstResource + resource];

    for (i = 0; i < light->resource->itemCount; i++)
        restAddItem(light, &model->items[light->resource->firstItem + i], 0);

    index = Model_IndexOf(model, light->device);
    items = &model->deviceItems[index * MODEL_DEVICE_ITEM_MAX];

    for (i = 0; i < model->deviceItemCount; i++)
        restAddItem(light, &items[i], 1);

    restAddOwn(light);
    restSort(light);
    restWrite(light, out);
    return 1;
}

void RestLights_List(const Model *model, JsonOut *out)
{
    uint16_t ids[MODEL_RESOURCE_MAX];
    char texts[MODEL_RESOURCE_MAX][REST_LIGHTS_ID_TEXT_MAX];
    uint32_t lengths[MODEL_RESOURCE_MAX];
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
            if (!model->resources[device->firstResource + r].isLight ||
                model->resources[device->firstResource + r].lightId == 0)
                continue;

            ids[count] = model->resources[device->firstResource + r].lightId;
            count++;
        }
    }

    /* by the id's text, as a QMap orders legacy's keys: 10 before 2 */
    for (i = 0; i < count; i++)
    {
        U_sstream_init(&ss, texts[i], REST_LIGHTS_ID_TEXT_MAX);
        U_sstream_put_ulonglong(&ss, ids[i]);
        lengths[i] = U_sstream_pos(&ss);
    }

    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && JsonOut_KeyCompare(DcStr_Make(texts[j - 1], lengths[j - 1]),
                                                DcStr_Make(texts[j], lengths[j])) > 0; j--)
        {
            char text[REST_LIGHTS_ID_TEXT_MAX];
            uint32_t length = lengths[j];
            uint16_t id = ids[j];

            Dc_memcpy(text, texts[j], REST_LIGHTS_ID_TEXT_MAX);
            Dc_memcpy(texts[j], texts[j - 1], REST_LIGHTS_ID_TEXT_MAX);
            Dc_memcpy(texts[j - 1], text, REST_LIGHTS_ID_TEXT_MAX);
            lengths[j] = lengths[j - 1];
            lengths[j - 1] = length;
            ids[j] = ids[j - 1];
            ids[j - 1] = id;
        }
    }

    JsonOut_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonOut_Key(out, DcStr_Make(texts[i], lengths[i]));
        (void)RestLights_Light(model, ids[i], out);
    }

    JsonOut_ObjectEnd(out);
}
