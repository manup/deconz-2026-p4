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
#include "json_parse.h"
#include "pl.h"
#include "model_uid.h"
#include "u_sstream_ex.h"
#include "rest_lights.h"

#define REST_LIGHTS_DEPTH_MAX 5         /* a key's parts: cap/color/xy/blue_x is four */
#define REST_LIGHTS_ENTRY_MAX 160       /* a light's members: its items, the device's, legacy's own */
#define REST_LIGHTS_ID_TEXT_MAX 6       /* an id's decimal text, 65535 at most */
#define REST_LIGHTS_SCRATCH_MAX 8192    /* a light's JSON, its etag hashed from it */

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
    int isEtagLeftOut;              /* the pass the etag is hashed from */
    char etag[32];
    char scratch[REST_LIGHTS_SCRATCH_MAX];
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
    else if (route->partCount == 4 && !DcStr_EqualText(route->parts[3], "new"))
    {
        out->kind = REST_LIGHTS_LIGHT;
        out->id = restLightId(route->parts[3]);
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 5 && DcStr_EqualText(route->parts[4], "state"))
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
static void restXy(const ModelItem *x, const ModelItem *y, JsonWrite *out)
{
    double vx = (double)x->number;
    double vy = (double)y->number;

    if (vx > 0xfeff)
        vx = 0xfeff;

    if (vy > 0xfeff)
        vy = 0xfeff;

    JsonWrite_ArrayBegin(out);
    JsonWrite_Double(out, restRound(vx / 6.5535) / 10000.0);
    JsonWrite_Double(out, restRound(vy / 6.5535) / 10000.0);
    JsonWrite_ArrayEnd(out);
}

/* An item's value as legacy's toVariant writes it, "" for a string never set, and its own
   forms of a few: the dim level in a hundredth, a startup value of all ones "previous". */
static void restLightValue(const ModelItem *item, DcStr name, JsonWrite *out)
{
    char time[32];
    int64_t n = item->number;

    if (!item->isSet && item->type == MODEL_ITEM_STRING)
        JsonWrite_String(out, DC_STR(""));
    else if (!item->isSet)
        JsonWrite_Null(out);
    else if (DcStr_EqualText(name, "cap/bri/min_dim_level"))
        JsonWrite_Double(out, restRound((double)n / 10.0) / 100.0);
    else if ((DcStr_EqualText(name, "config/bri/onlevel") || DcStr_EqualText(name, "config/bri/startup")) && n == 0xff)
        JsonWrite_String(out, DC_STR("previous"));
    else if (DcStr_EqualText(name, "config/color/ct/startup") && n == 0xffff)
        JsonWrite_String(out, DC_STR("previous"));
    else if (DcStr_EqualText(name, "config/on/startup") && n == 0xff)
        JsonWrite_String(out, DC_STR("previous"));
    else if (DcStr_EqualText(name, "config/on/startup"))
        JsonWrite_Bool(out, n != 0);
    else if (item->type == MODEL_ITEM_BOOL)
        JsonWrite_Bool(out, n != 0);
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        JsonWrite_Int(out, n);
    else if (item->type == MODEL_ITEM_REAL)
        JsonWrite_Double(out, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        JsonWrite_String(out, DC_TEXT_GET(item->text));
    else if (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)
        JsonWrite_String(out, DcStr_Make(time, ModelItem_Text(item, time, sizeof(time))));
    else
        JsonWrite_Null(out);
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
static void restAddItem(RestLight *light, const ModelItem *slot, int isDevice)
{
    DcStr name = DcAtoms_Text(light->model->atoms, slot->def->name);
    const ModelItem *item = Model_Value(light->model, slot);
    RestLightEntry *entry;
    uint32_t i;

    if (!slot->isPublic || DcStr_EqualText(name, "attr/id") || DcStr_EqualText(name, "attr/uniqueid") || DcStr_EqualText(name, "attr/type") ||
        DcStr_EqualText(name, "attr/ddf_hash") || DcStr_EqualText(name, "attr/ddf_policy") || DcStr_EqualText(name, "state/gradient") ||
        DcStr_EqualText(name, "cap/color/effects"))
        return;

    /* the device's own: only one set, and only where the light has none */
    if (isDevice && !item->isSet)
        return;

    for (i = 0; i < 6; i++)
    {
        if (DcStr_EqualText(name, s_primaries[i]))
        {
            light->primaries[i] = item;
            return;
        }
    }

    if (DcStr_EqualText(name, "cap/alert/trigger_effect"))
        light->hasTriggerEffect = 1;
    else if (DcStr_EqualText(name, "cap/groups/not_supported"))
        light->hasGroups = 0;
    else if (DcStr_EqualText(name, "config/color/xy/startup_x"))
        light->startup[0] = item;
    else if (DcStr_EqualText(name, "config/color/xy/startup_y"))
        light->startup[1] = item;
    else if (DcStr_EqualText(name, "state/x"))
        light->xy[0] = item;
    else if (DcStr_EqualText(name, "state/y"))
        light->xy[1] = item;
    else if (DcStr_EqualText(name, "state/alert"))
        light->hasAlert = 1;
    else if (DcStr_EqualText(name, "cap/color/capabilities"))
        light->colorCaps = item;

    if (DcStr_EqualText(name, "cap/alert/trigger_effect") || DcStr_EqualText(name, "cap/groups/not_supported") ||
        DcStr_EqualText(name, "config/color/xy/startup_x") || DcStr_EqualText(name, "config/color/xy/startup_y") ||
        DcStr_EqualText(name, "state/x") || DcStr_EqualText(name, "state/y") || DcStr_EqualText(name, "state/alert") ||
        DcStr_EqualText(name, "cap/color/capabilities"))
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
    if (DcStr_EqualText(name, "cap/color/ct/min"))
        restAddAt(light, REST_LIGHT_ITEM, item, 1, "ctmin", 0, 0, 0);
    else if (DcStr_EqualText(name, "cap/color/ct/max"))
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
        order = JsonWrite_KeyCompare(a->parts[i], b->parts[i]);

        if (order != 0)
            return order;
    }

    return (int)a->depth - (int)b->depth;
}

static void restSortPaths(RestLight *light)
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

/* FNV-1a over the light's JSON but its etag, so that the etag changes whenever anything the
   light shows does; legacy's is an MD5 of the time of its last change. */
static uint64_t restHash(uint64_t hash, const char *text, uint32_t length)
{
    uint32_t i;

    for (i = 0; i < length; i++)
    {
        hash ^= (uint8_t)text[i];
        hash *= 0x100000001b3u;
    }

    return hash;
}

static void restEtagText(RestLight *light, DcStr json)
{
    static const char hex[] = "0123456789abcdef";
    uint64_t hashes[2];
    uint32_t h;
    uint32_t i;
    uint32_t k = 0;

    hashes[0] = restHash(0xcbf29ce484222325u, json.text, json.length);
    hashes[1] = restHash(0x84222325cbf29ce4u, json.text, json.length);

    for (h = 0; h < 2; h++)
    {
        for (i = 0; i < 16; i++, k++)
            light->etag[k] = hex[(hashes[h] >> (60 - 4 * i)) & 0x0f];
    }
}

static void restStrings(const char *const *values, uint32_t count, JsonWrite *out)
{
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; i < count; i++)
        JsonWrite_String(out, DcStr_Bounded(values[i], 40));

    JsonWrite_ArrayEnd(out);
}

static void restModes(const ModelItem *caps, JsonWrite *out)
{
    int64_t cc = caps->number;

    if (!caps->isSet)
        cc = 0;

    JsonWrite_ArrayBegin(out);

    if ((cc & REST_LIGHTS_CC_CT) != 0)
        JsonWrite_String(out, DC_STR("ct"));

    if ((cc & (REST_LIGHTS_CC_HS | REST_LIGHTS_CC_ENHANCED_HS)) != 0)
        JsonWrite_String(out, DC_STR("hs"));

    if ((cc & REST_LIGHTS_CC_XY) != 0)
        JsonWrite_String(out, DC_STR("xy"));

    JsonWrite_ArrayEnd(out);
}

static int restHasItem(const RestLight *light, const char *name)
{
    const ModelItem *item;
    uint32_t i;

    for (i = 0; i < light->resource->itemCount; i++)
    {
        item = &light->model->items[light->resource->firstItem + i];

        if (DcStr_EqualText(DcAtoms_Text(light->model->atoms, item->def->name), name))
            return 1;
    }

    return 0;
}

static void restMember(const RestLight *light, const RestLightEntry *entry, JsonWrite *out)
{
    char uniqueId[MODEL_UID_MAX];
    const ModelResource *resource = light->resource;

    if (entry->kind == REST_LIGHT_ITEM)
    {
        restLightValue(entry->item, DcAtoms_Text(light->model->atoms, entry->item->def->name), out);
    }
    else if (entry->kind == REST_LIGHT_UNIQUEID)
    {
        ModelUid_SubDevice(light->device->ieee, resource->endpoint, resource->hasCluster, resource->cluster, uniqueId);
        JsonWrite_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
    }
    else if (entry->kind == REST_LIGHT_TYPE)
    {
        JsonWrite_String(out, DcAtoms_Text(light->model->atoms, resource->type));
    }
    else if (entry->kind == REST_LIGHT_ALERT)
    {
        JsonWrite_String(out, DC_STR("none"));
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
        JsonWrite_String(out, DC_STR("previous"));
    }
    else if (entry->kind == REST_LIGHT_STARTUP_XY)
    {
        restXy(entry->item, entry->second, out);
    }
    else if (entry->kind == REST_LIGHT_COLOR_CAPS && entry->item->isSet)
    {
        JsonWrite_Int(out, entry->item->number);
    }
    else if (entry->kind == REST_LIGHT_COLOR_CAPS)
    {
        JsonWrite_Int(out, 0);
    }
    else if (entry->kind == REST_LIGHT_MODES)
    {
        restModes(entry->item, out);
    }
    else if (entry->kind == REST_LIGHT_EFFECTS)
    {
        JsonWrite_ArrayBegin(out);
        JsonWrite_String(out, DC_STR("none"));
        JsonWrite_String(out, DC_STR("colorloop"));
        JsonWrite_ArrayEnd(out);
    }
    else if (entry->kind == REST_LIGHT_GROUPS)
    {
        /* its groups are not known before /groups is served */
        JsonWrite_ArrayBegin(out);
        JsonWrite_ArrayEnd(out);
    }
    else if (entry->kind == REST_LIGHT_HAS_COLOR)
    {
        JsonWrite_Bool(out, restHasItem(light, "state/colormode"));
    }
    else
    {
        JsonWrite_String(out, DcStr_Make(light->etag, sizeof(light->etag)));
    }
}

/* The members, sorted, as nested objects: each path's parts below its last an object. */
/* 1 when entry is of part: every one for none; under its prefix for state and config;
   for attr, legacy's attr event, an item at the top, its type and uniqueid. */
static int restIsOf(const RestLight *light, const RestLightEntry *entry, const char *part)
{
    if (entry->kind == REST_LIGHT_ETAG && light->isEtagLeftOut)
        return 0;

    if (!part)
        return 1;

    if (Dc_streq(part, "attr"))
        return entry->depth == 1 && (entry->kind == REST_LIGHT_ITEM || entry->kind == REST_LIGHT_TYPE ||
                                     entry->kind == REST_LIGHT_UNIQUEID) &&
               !DcStr_EqualText(entry->parts[0], "ctmin") && !DcStr_EqualText(entry->parts[0], "ctmax");

    return entry->depth >= 2 && DcStr_EqualText(entry->parts[0], part);
}

/* The members of part, sorted, as nested objects: each path's parts below its last an
   object, the part's own prefix left out (offset). */
static void restWritePart(const RestLight *light, const char *part, uint32_t offset, JsonWrite *out)
{
    const RestLightEntry *entry;
    DcStr open[REST_LIGHTS_DEPTH_MAX];
    uint32_t depth = offset;
    uint32_t common;
    uint32_t i;

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < light->count; i++)
    {
        entry = &light->entries[i];

        if (!restIsOf(light, entry, part))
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
        restMember(light, entry, out);
    }

    for (; depth > offset; depth--)
        JsonWrite_ObjectEnd(out);

    JsonWrite_ObjectEnd(out);
}

static void restWrite(const RestLight *light, JsonWrite *out)
{
    restWritePart(light, 0, 0, out);
}

/* The light of id built, its members sorted and its etag hashed: 0 for no such light. */
static int restBuild(RestLight *light, const Model *model, uint16_t id)
{
    JsonWrite scratch;
    DcStr text;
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
    restSortPaths(light);

    /* the etag first, from what the light shows but it */
    JsonWrite_Init(&scratch, light->scratch, sizeof(light->scratch));
    light->isEtagLeftOut = 1;
    restWrite(light, &scratch);
    light->isEtagLeftOut = 0;

    if (JsonWrite_Finish(&scratch, &text) != DC_OK)
        text = DcStr_Make("", 0);

    restEtagText(light, text);
    return 1;
}

int RestLights_Light(const Model *model, uint16_t id, JsonWrite *out)
{
    if (!restBuild(&s_light, model, id))
        return 0;

    restWrite(&s_light, out);
    return 1;
}

int RestLights_Event(const Model *model, uint16_t id, const char *part, JsonWrite *out)
{
    char uniqueId[MODEL_UID_MAX];
    char text[REST_LIGHTS_ID_TEXT_MAX];
    const ModelResource *resource;
    U_SStream ss;
    int isAttr = Dc_streq(part, "attr");

    if (!restBuild(&s_light, model, id))
        return 0;

    resource = s_light.resource;
    ModelUid_SubDevice(s_light.device->ieee, resource->endpoint, resource->hasCluster, resource->cluster, uniqueId);
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);

    /* legacy's keys in a QMap's order: attr, config, e, id, r, state, t, uniqueid */
    JsonWrite_ObjectBegin(out);

    if (isAttr || Dc_streq(part, "config"))
    {
        JsonWrite_Key(out, DcStr_Bounded(part, 8));
        restWritePart(&s_light, part, (uint32_t)!isAttr, out);
    }

    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("changed"));
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DC_STR("lights"));

    if (Dc_streq(part, "state"))
    {
        JsonWrite_Key(out, DC_STR("state"));
        restWritePart(&s_light, part, 1, out);
    }

    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_Key(out, DC_STR("uniqueid"));
    JsonWrite_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
    JsonWrite_ObjectEnd(out);
    return 1;
}

void RestLights_List(const Model *model, JsonWrite *out)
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
        for (j = i; j > 0 && JsonWrite_KeyCompare(DcStr_Make(texts[j - 1], lengths[j - 1]),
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

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, DcStr_Make(texts[i], lengths[i]));
        (void)RestLights_Light(model, ids[i], out);
    }

    JsonWrite_ObjectEnd(out);
}

/* A key's value, and its text as legacy's QVariant::toString gives it: a bool's and a
   number's as written, a string's its text, "" for any other. */
static int restStateValue(JsonParse *json, JsonParseRef ref, RestLightsKey *key)
{
    DcStr written = JsonParse_Raw(json, ref);
    uint32_t used = 0;
    double parsed;
    uint32_t length = written.length;

    key->value = REST_LIGHTS_VALUE_OTHER;
    key->text[0] = '\0';

    if (JsonParse_IsString(json, ref))
    {
        if (!JsonParse_String(json, ref, key->text, sizeof(key->text)))
            key->text[0] = '\0';

        return 1;
    }

    if (!JsonParse_IsPrimitive(json, ref) || length == 0)
        return 1;

    if (length >= sizeof(key->text))
        length = sizeof(key->text) - 1;

    Dc_memcpy(key->text, written.text, length);
    key->text[length] = '\0';

    if (key->text[0] == 't' || key->text[0] == 'f')
    {
        key->value = REST_LIGHTS_VALUE_BOOL;
        key->number = (double)(key->text[0] == 't');
        return 1;
    }

    if (key->text[0] == 'n')
    {
        key->text[0] = '\0';
        return 1;
    }

    if (Pl_ParseDecimal(key->text, length, &parsed, &used) != DC_OK || used != length || length != written.length)
        return 1;

    key->value = REST_LIGHTS_VALUE_NUMBER;
    key->number = parsed;
    key->isInteger = parsed == (double)(int64_t)parsed;
    return 1;
}

DcStatus RestLights_ParseState(const char *body, uint32_t length, RestLightsState *out)
{
    RestLightsKey key;
    JsonParse json;
    JsonParseRef name = JSON_PARSE_NONE;
    JsonParseRef value;
    uint32_t i;
    uint32_t j;

    out->count = 0;

    if (JsonParse_Document(&json, body, length, out->tokens, REST_LIGHTS_STATE_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
        return DC_ERR_INVALID;

    /* each member: its name, then its value */
    while ((name = JsonParse_NextMember(&json, 0, name, &value)) != JSON_PARSE_NONE)
    {
        if (out->count == REST_LIGHTS_KEYS_MAX)
            return DC_ERR_NO_SPACE;

        Dc_memset(&key, 0, sizeof(key));

        if (!JsonParse_String(&json, name, key.name, sizeof(key.name)))
            return DC_ERR_NO_SPACE;

        (void)restStateValue(&json, value, &key);

        /* in a QMap's order of the names; a name twice, the last */
        i = 0;

        while (i < out->count && JsonWrite_KeyCompare(DcStr_Bounded(out->keys[i].name, sizeof(key.name)),
                                                      DcStr_Bounded(key.name, sizeof(key.name))) < 0)
            i++;

        if (i < out->count && Dc_streq(out->keys[i].name, key.name))
        {
            out->keys[i] = key;
        }
        else
        {
            for (j = out->count; j > i; j--)
                out->keys[j] = out->keys[j - 1];

            out->keys[i] = key;
            out->count++;
        }
    }

    if (out->count == 0)
        return DC_ERR_INVALID;

    return DC_OK;
}

#define REST_LIGHTS_ANSWER_MAX (REST_LIGHTS_KEYS_MAX + 4)  /* a state's answers: its keys' and one more */
#define REST_LIGHTS_TEXT_MAX 160                            /* an address or a description */
#define REST_LIGHTS_COMMANDS_MAX 4                          /* on, bri, ct, off */
#define REST_LIGHTS_UINT16_MAX 0xffff

/* A PUT …/state answer, in legacy's order: a key's error, or the success of what it set. */
typedef struct RestLightAnswer
{
    uint8_t isError;
    uint8_t isBool;                 /* a success's value a bool, else a number */
    uint32_t type;                  /* an error's */
    const char *key;
    int64_t value;
    char description[REST_LIGHTS_TEXT_MAX];
} RestLightAnswer;

/* What one call of PUT …/state takes and answers; the core thread's alone. */
typedef struct RestLightCall
{
    RestLightsState state;
    uint32_t answerCount;
    RestLightAnswer answers[REST_LIGHTS_ANSWER_MAX];
    uint32_t commandCount;
    DeviceCommandIn commands[REST_LIGHTS_COMMANDS_MAX];
    DeviceTarget params[REST_LIGHTS_COMMANDS_MAX * 2];
    uint32_t paramCount;
    uint32_t successes[REST_LIGHTS_COMMANDS_MAX];  /* each command's answer */
} RestLightCall;

static RestLightCall s_call;
static const Model *s_stateModel;       /* the call's, while it runs */
static const Devices *s_stateDevices;

static RestLightAnswer *restAddAnswer(RestLightCall *call, int isError, const char *key)
{
    RestLightAnswer *answer;

    if (call->answerCount == REST_LIGHTS_ANSWER_MAX)
        return 0;

    answer = &call->answers[call->answerCount];
    call->answerCount++;
    Dc_memset(answer, 0, sizeof(*answer));
    answer->isError = (uint8_t)(isError != 0);
    answer->key = key;
    return answer;
}

/* An error of a key's, or of the state's with key 0, its description from four parts. */
static void restError(RestLightCall *call, uint32_t type, const char *key, const char *a, const char *b, const char *c,
                      const char *d)
{
    RestLightAnswer *answer = restAddAnswer(call, 1, key);
    U_SStream ss;

    if (!answer)
        return;

    answer->type = type;
    U_sstream_init(&ss, answer->description, sizeof(answer->description));
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    U_sstream_put_str(&ss, c);
    U_sstream_put_str(&ss, d);
}

static const RestLightsKey *restKey(const RestLightCall *call, const char *name)
{
    uint32_t i;

    for (i = 0; i < call->state.count; i++)
    {
        if (Dc_streq(call->state.keys[i].name, name))
            return &call->state.keys[i];
    }

    return 0;
}

/* The light's item of name, 0 when it has none. */
static const ModelItem *restItem(const ModelDevice *device, uint32_t resource, const char *name)
{
    return Model_Value(s_stateModel, Model_ItemOf(s_stateModel, device, resource, name));
}

static int64_t restNumber(const ModelDevice *device, uint32_t resource, const char *name, int64_t fallback)
{
    const ModelItem *item = restItem(device, resource, name);

    if (!item || !item->isSet)
        return fallback;

    return item->number;
}

/* The range the command's parameter of name takes: 1 and its bounds, or 0 when it has none. */
static int restParamRange(const DdfCommand *command, const char *name, int64_t *min, int64_t *max)
{
    uint32_t i;

    for (i = 0; i < command->paramCount; i++)
    {
        if (Dc_streq(DcAtoms_Text(s_stateModel->atoms, command->params[i].name).text, name))
        {
            *min = command->params[i].rangeMin;
            *max = command->params[i].rangeMax;
            return command->params[i].hasRange;
        }
    }

    return 0;
}

static int restHasParam(const DdfCommand *command, const char *name)
{
    uint32_t i;

    for (i = 0; i < command->paramCount; i++)
    {
        if (Dc_streq(DcAtoms_Text(s_stateModel->atoms, command->params[i].name).text, name))
            return 1;
    }

    return 0;
}

static int64_t restClamp(int64_t value, int64_t min, int64_t max)
{
    if (value < min)
        return min;

    if (value > max)
        return max;

    return value;
}

/* A command of the request, with its parameter when it has one, and its key's success. */
static void restAddCommand(RestLightCall *call, const char *name, const char *key, int64_t value, int isBool,
                           const char *param, int64_t paramValue)
{
    DeviceCommandIn *command = &call->commands[call->commandCount];
    RestLightAnswer *answer = restAddAnswer(call, 0, key);

    if (!answer || call->commandCount == REST_LIGHTS_COMMANDS_MAX)
        return;

    answer->value = value;
    answer->isBool = (uint8_t)(isBool != 0);
    command->name = name;
    command->paramCount = 0;
    command->params = &call->params[call->paramCount];

    if (param)
    {
        call->params[call->paramCount].name = param;
        call->params[call->paramCount].value = Js_Number((double)paramValue);
        call->paramCount++;
        command->paramCount++;
    }

    call->successes[call->commandCount] = call->answerCount - 1;
    call->commandCount++;
}

/* transitiontime, a parameter of the last command when it takes one */
static void restTransition(RestLightCall *call, const DdfCommand *command, int hasTt, int64_t tt)
{
    if (!hasTt || call->commandCount == 0 || !restHasParam(command, "transitiontime"))
        return;

    call->params[call->paramCount].name = "transitiontime";
    call->params[call->paramCount].value = Js_Number((double)tt);
    call->paramCount++;
    call->commands[call->commandCount - 1].paramCount++;
}

/* A key's verdict as legacy's parameter check gives it: 1 when it is good and does
   something, its errors in its place otherwise. */
static int restCheck(RestLightCall *call, const ModelDevice *device, uint32_t resource, const RestLightsKey *key,
                     int *hasCommand)
{
    DdfCommand command;
    const char *name = key->name;
    int64_t max = REST_LIGHTS_UINT16_MAX;
    int isCommand = Dc_streq(name, "on") || Dc_streq(name, "bri") || Dc_streq(name, "ct");
    int isOffered = 0;

    if (Dc_streq(name, "on"))
        isOffered = Device_CommandOf(s_stateDevices, device, resource, "on", &command) &&
                    Device_CommandOf(s_stateDevices, device, resource, "off", &command);
    else if (isCommand)
        isOffered = Device_CommandOf(s_stateDevices, device, resource, name, &command);

    if (Dc_streq(name, "colormode") && restItem(device, resource, "state/colormode"))
    {
        restError(call, REST_ERR_PARAMETER_NOT_MODIFIABLE, name, "parameter, colormode, is not modifiable.", "", "", "");
        return 0;
    }

    /* a key of legacy's that p4 has no command for yet is not available */
    if (!Dc_streq(name, "transitiontime") && !isOffered)
    {
        restError(call, REST_ERR_PARAMETER_NOT_AVAILABLE, name, "parameter, ", name, ", not available", "");
        return 0;
    }

    if (isCommand)
        *hasCommand = 1;

    /* legacy's bounds: bri at most 255, a colour temperature and a transition time 65535 */
    if (Dc_streq(name, "bri"))
        max = 0xff;

    if ((Dc_streq(name, "on") && key->value == REST_LIGHTS_VALUE_BOOL) ||
        (!Dc_streq(name, "on") && key->value == REST_LIGHTS_VALUE_NUMBER && key->isInteger && key->number >= 0 &&
         key->number <= (double)max))
        return 1;

    restError(call, REST_ERR_INVALID_VALUE, name, "invalid value, ", key->text, ", for parameter, ", name);
    return 0;
}

static void restAddress(char *out, uint32_t cap, uint16_t id, const char *key)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/lights/");
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, "/state");

    if (key)
    {
        U_sstream_put_char(&ss, '/');
        U_sstream_put_str(&ss, key);
    }
}

static void restWriteAnswers(const RestLightCall *call, uint16_t id, JsonWrite *out)
{
    char address[REST_LIGHTS_TEXT_MAX];
    const RestLightAnswer *answer;
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; i < call->answerCount; i++)
    {
        answer = &call->answers[i];
        restAddress(address, sizeof(address), id, answer->key);

        if (answer->isError)
        {
            RestApi_ErrorEntry(out, answer->type, DcStr_Bounded(address, sizeof(address)),
                               DcStr_Bounded(answer->description, sizeof(answer->description)));
            continue;
        }

        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("success"));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DcStr_Bounded(address, sizeof(address)));

        if (answer->isBool)
            JsonWrite_Bool(out, answer->value != 0);
        else
            JsonWrite_Int(out, answer->value);

        JsonWrite_ObjectEnd(out);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ArrayEnd(out);
}

void RestLights_SetState(const Model *model, const Devices *devices, uint16_t id, const RestRoute *route,
                         const char *body, uint32_t length, RestLightsRequest request, void *context,
                         RestAnswer *answer)
{
    RestLightCall *light = &s_call;
    char address[REST_LIGHTS_TEXT_MAX];
    const RestLightsKey *key;
    const ModelDevice *device;
    const ModelItem *reachable;
    DdfCommand command;
    uint32_t resource;
    uint32_t i;
    int64_t min;
    int64_t max;
    int64_t value;
    int64_t tt = 0;
    uint32_t requestId = 0;
    int hasCommand = 0;
    int hasOn = 0;
    int isTargetOn = 0;
    int hasBri = 0;
    int hasCt = 0;
    int hasTt = 0;
    int isOn;

    s_stateModel = model;
    s_stateDevices = devices;
    device = RestLights_Find(model, id, &resource);

    if (!device)
    {
        RestApi_NotAvailableResource(answer, route);
        return;
    }

    Dc_memset(light, 0, sizeof(*light));
    restAddress(address, sizeof(address), id, 0);
    reachable = restItem(device, resource, "state/reachable");

    if (device->isUnreachable || (reachable && reachable->isSet && reachable->number == 0))
    {
        answer->status = 200;
        restError(light, REST_ERR_DEVICE_NOT_REACHABLE, 0, "resource, ", address,
                  ", is not modifiable. Device is not reachable.", "");
        restWriteAnswers(light, id, &answer->json);
        return;
    }

    if (RestLights_ParseState(body, length, &light->state) != DC_OK)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DcStr_Bounded(address, sizeof(address)),
                      DC_STR("body contains invalid JSON"));
        return;
    }

    for (i = 0; i < light->state.count; i++)
    {
        key = &light->state.keys[i];

        if (!restCheck(light, device, resource, key, &hasCommand))
            continue;

        if (Dc_streq(key->name, "on"))
        {
            hasOn = 1;
            isTargetOn = key->number != 0;
        }
        else if (Dc_streq(key->name, "bri"))
        {
            hasBri = 1;
        }
        else if (Dc_streq(key->name, "ct"))
        {
            hasCt = 1;
        }
        else
        {
            hasTt = 1;
            tt = restClamp((int64_t)key->number, 0, 0xfffe);
        }
    }

    if (!hasCommand)
        restError(light, REST_ERR_MISSING_PARAMETER, 0, "missing parameter to set light state", "", "", "");

    isOn = restNumber(device, resource, "state/on", 0) != 0;

    if (hasOn && isTargetOn)
    {
        restAddCommand(light, "on", "on", 1, 1, 0, 0);
        isOn = 1;
    }

    if (hasBri && !isOn && restNumber(device, resource, "config/bri/execute_if_off", 0) == 0)
    {
        restError(light, REST_ERR_DEVICE_OFF, "bri", "parameter, bri, is not modifiable. Device is set to off.", "", "",
                  "");
    }
    else if (hasBri && !(hasOn && !isTargetOn && hasTt) &&
             Device_CommandOf(s_stateDevices, device, resource, "bri", &command))
    {
        /* legacy's 255 is 254; below the command's range its least */
        value = restClamp((int64_t)restKey(light, "bri")->number, 0, 0xfe);

        if (restParamRange(&command, "bri", &min, &max))
            value = restClamp(value, min, max);

        restAddCommand(light, "bri", "bri", value, 0, "bri", value);
        restTransition(light, &command, hasTt, tt);
    }

    if (hasCt && Device_CommandOf(s_stateDevices, device, resource, "ct", &command))
    {
        /* legacy's clamp to the light's own range, then the command's */
        value = (int64_t)restKey(light, "ct")->number;
        min = restNumber(device, resource, "cap/color/ct/min", 0);
        max = restNumber(device, resource, "cap/color/ct/max", 0);

        if (min < 500 && value < min)
            value = min;
        else if (max > min && value > max)
            value = max;

        if (restParamRange(&command, "ct", &min, &max))
            value = restClamp(value, min, max);

        restAddCommand(light, "ct", "ct", value, 0, "ct", value);
        restTransition(light, &command, hasTt, tt);
    }

    if (hasOn && !isTargetOn)
        restAddCommand(light, "off", "on", 0, 1, 0, 0);

    /* every good key's command in one request; refused, each is legacy's bridge busy */
    if (light->commandCount > 0)
        request(context, device->ieee, resource, light->commands, light->commandCount, &requestId);

    if (light->commandCount > 0 && requestId == 0)
    {
        for (i = 0; i < light->commandCount; i++)
        {
            RestLightAnswer *busy = &light->answers[light->successes[i]];

            busy->isError = 1;
            busy->type = REST_ERR_INTERNAL;
            Dc_memset(busy->description, 0, sizeof(busy->description));
            Dc_memcpy(busy->description, "Internal error, 951", 19);
        }
    }

    answer->status = 200;
    restWriteAnswers(light, id, &answer->json);
}
