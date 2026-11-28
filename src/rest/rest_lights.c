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
#include "u_sstream_ex.h"
#include "rest_lights.h"
#include "rest_groups.h"
#include "rest_resource_json.h"
#include "rule_action.h"

/* legacy's cap/color/capabilities bits (rest_lights.cpp) */
#define REST_LIGHTS_CC_HS 0x01
#define REST_LIGHTS_CC_ENHANCED_HS 0x02
#define REST_LIGHTS_CC_COLORLOOP 0x04
#define REST_LIGHTS_CC_XY 0x08
#define REST_LIGHTS_CC_CT 0x10

/* What a light's own member writes, beside rest_resource_json.h's. */
typedef enum RestLightKind
{
    REST_LIGHT_ALERT = REST_RESOURCE_FACE,  /* state.alert, always "none" */
    REST_LIGHT_ALERTS,              /* capabilities.alerts, the values it takes */
    REST_LIGHT_XY,                  /* a pair of items as [x, y] */
    REST_LIGHT_STARTUP_XY,          /* config.color.xy.startup: "previous" or [x, y] */
    REST_LIGHT_COLOR_CAPS,          /* colorcapabilities, the number */
    REST_LIGHT_MODES,               /* capabilities.color.modes */
    REST_LIGHT_EFFECTS,             /* capabilities.color.effects */
    REST_LIGHT_GROUPS,              /* config.groups */
    REST_LIGHT_HAS_COLOR,
    REST_LIGHT_CT_LIMIT             /* ctmin and ctmax, an item's value at the top, of no attr event */
} RestLightKind;

/* One light: its members, and what of its items legacy writes in forms of its own. */
typedef struct RestLight
{
    RestResource base;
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
        out->id = RestId_Parse(route->parts[3]);
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 5 && DcStr_EqualText(route->parts[4], "state"))
    {
        out->kind = REST_LIGHTS_STATE;
        out->id = RestId_Parse(route->parts[3]);
        out->isMethodKnown = method == HTTP_METHOD_PUT;
    }
}

static double restLightsRound(double value)
{
    return (double)(int64_t)(value + 0.5);
}

/* legacy's toXy: a colour point of 0 to 0xfeff as a fraction of 1, four decimals */
static void restLightsXy(const ModelItem *x, const ModelItem *y, JsonWrite *out)
{
    double vx = (double)x->number;
    double vy = (double)y->number;

    if (vx > 0xfeff)
        vx = 0xfeff;

    if (vy > 0xfeff)
        vy = 0xfeff;

    JsonWrite_ArrayBegin(out);
    JsonWrite_Double(out, restLightsRound(vx / 6.5535) / 10000.0);
    JsonWrite_Double(out, restLightsRound(vy / 6.5535) / 10000.0);
    JsonWrite_ArrayEnd(out);
}

/* An item's value as legacy's toVariant writes it, and its own forms of a few: the dim level
   in a hundredth, a startup value of all ones "previous". */
static void restLightsValue(const ModelItem *item, DcStr name, JsonWrite *out)
{
    int64_t n = item->number;

    if (!item->isSet)
        RestResource_Value(item, out);
    else if (DcStr_EqualText(name, "cap/bri/min_dim_level"))
        JsonWrite_Double(out, restLightsRound((double)n / 10.0) / 100.0);
    else if ((DcStr_EqualText(name, "config/bri/onlevel") || DcStr_EqualText(name, "config/bri/startup")) && n == 0xff)
        JsonWrite_String(out, DC_STR("previous"));
    else if (DcStr_EqualText(name, "config/color/ct/startup") && n == 0xffff)
        JsonWrite_String(out, DC_STR("previous"));
    else if (DcStr_EqualText(name, "config/on/startup") && n == 0xff)
        JsonWrite_String(out, DC_STR("previous"));
    else if (DcStr_EqualText(name, "config/on/startup"))
        JsonWrite_Bool(out, n != 0);
    else
        RestResource_Value(item, out);
}

/* An item of the light's: one legacy writes in a form of its own is held for it. */
static void restLightsAddItem(RestLight *light, const ModelItem *slot, int isDevice)
{
    const Model *model = light->base.model;
    DcStr name = DcAtoms_Text(model->atoms, slot->def->name);
    const ModelItem *item = Model_Value(model, slot);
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

    if (!RestResource_AddItem(&light->base, item, name, isDevice))
        return;

    /* legacy's ctmin and ctmax beside capabilities.color.ct */
    if (DcStr_EqualText(name, "cap/color/ct/min"))
        RestResource_AddAt(&light->base, REST_LIGHT_CT_LIMIT, item, 1, "ctmin", 0, 0, 0);
    else if (DcStr_EqualText(name, "cap/color/ct/max"))
        RestResource_AddAt(&light->base, REST_LIGHT_CT_LIMIT, item, 1, "ctmax", 0, 0, 0);
}

/* legacy's own members beside the items */
static void restLightsAddOwn(RestLight *light)
{
    RestResource *base = &light->base;
    uint32_t i;
    int hasPrimaries = 1;

    RestResource_AddAt(base, REST_RESOURCE_UNIQUEID, 0, 1, "uniqueid", 0, 0, 0);
    RestResource_AddAt(base, REST_RESOURCE_TYPE, 0, 1, "type", 0, 0, 0);
    RestResource_AddAt(base, REST_RESOURCE_ETAG, 0, 1, "etag", 0, 0, 0);
    RestResource_AddAt(base, REST_LIGHT_HAS_COLOR, 0, 1, "hascolor", 0, 0, 0);

    if (light->hasGroups)
        RestResource_AddAt(base, REST_LIGHT_GROUPS, 0, 2, "config", "groups", 0, 0);

    if (light->hasAlert)
    {
        RestResource_AddAt(base, REST_LIGHT_ALERT, 0, 2, "state", "alert", 0, 0);
        RestResource_AddAt(base, REST_LIGHT_ALERTS, 0, 2, "capabilities", "alerts", 0, 0);
    }

    if (light->xy[0] && light->xy[1])
    {
        RestResource_AddAt(base, REST_LIGHT_XY, light->xy[0], 2, "state", "xy", 0, 0);
        base->entries[base->count - 1].second = light->xy[1];
    }

    if (light->startup[0] && light->startup[1])
    {
        RestResource_AddAt(base, REST_LIGHT_STARTUP_XY, light->startup[0], 4, "config", "color", "xy", "startup");
        base->entries[base->count - 1].second = light->startup[1];
    }

    for (i = 0; i < 6; i++)
    {
        if (!light->primaries[i])
            hasPrimaries = 0;
    }

    if (hasPrimaries)
    {
        RestResource_AddAt(base, REST_LIGHT_XY, light->primaries[0], 4, "capabilities", "color", "xy", "blue");
        base->entries[base->count - 1].second = light->primaries[1];
        RestResource_AddAt(base, REST_LIGHT_XY, light->primaries[2], 4, "capabilities", "color", "xy", "green");
        base->entries[base->count - 1].second = light->primaries[3];
        RestResource_AddAt(base, REST_LIGHT_XY, light->primaries[4], 4, "capabilities", "color", "xy", "red");
        base->entries[base->count - 1].second = light->primaries[5];
    }

    if (light->colorCaps)
    {
        RestResource_AddAt(base, REST_LIGHT_COLOR_CAPS, light->colorCaps, 1, "colorcapabilities", 0, 0, 0);
        RestResource_AddAt(base, REST_LIGHT_MODES, light->colorCaps, 3, "capabilities", "color", "modes", 0);

        if (light->colorCaps->isSet && (light->colorCaps->number & REST_LIGHTS_CC_COLORLOOP) != 0)
            RestResource_AddAt(base, REST_LIGHT_EFFECTS, light->colorCaps, 3, "capabilities", "color", "effects", 0);
    }
}

static void restLightsStrings(const char *const *values, uint32_t count, JsonWrite *out)
{
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; i < count; i++)
        JsonWrite_String(out, DcStr_Bounded(values[i], 40));

    JsonWrite_ArrayEnd(out);
}

static void restLightsModes(const ModelItem *caps, JsonWrite *out)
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

/* A light's item and its own members (RestResourceMember). */
static void restLightsMember(const RestResource *resource, const RestResourceEntry *entry, JsonWrite *out)
{
    const RestLight *light = (const RestLight *)resource->face;

    if (entry->kind == REST_RESOURCE_ITEM || entry->kind == REST_LIGHT_CT_LIMIT)
    {
        restLightsValue(entry->item, DcAtoms_Text(resource->model->atoms, entry->item->def->name), out);
    }
    else if (entry->kind == REST_LIGHT_ALERT)
    {
        JsonWrite_String(out, DC_STR("none"));
    }
    else if (entry->kind == REST_LIGHT_ALERTS && light->hasTriggerEffect)
    {
        restLightsStrings(s_alertsTriggerEffect, sizeof(s_alertsTriggerEffect) / sizeof(s_alertsTriggerEffect[0]), out);
    }
    else if (entry->kind == REST_LIGHT_ALERTS)
    {
        restLightsStrings(s_alerts, sizeof(s_alerts) / sizeof(s_alerts[0]), out);
    }
    else if (entry->kind == REST_LIGHT_XY)
    {
        restLightsXy(entry->item, entry->second, out);
    }
    else if (entry->kind == REST_LIGHT_STARTUP_XY && entry->item->number == 0xffff && entry->second->number == 0xffff)
    {
        JsonWrite_String(out, DC_STR("previous"));
    }
    else if (entry->kind == REST_LIGHT_STARTUP_XY)
    {
        restLightsXy(entry->item, entry->second, out);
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
        restLightsModes(entry->item, out);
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
        RestGroups_OfLight(resource->model, resource->id, out);
    }
    else
    {
        JsonWrite_Bool(out, RestResource_HasItem(resource, "state/colormode"));
    }
}

/* The light of id built, its members sorted and its etag hashed: 0 for no such light. */
static int restLightsBuild(RestLight *light, const Model *model, uint16_t id)
{
    const ModelItem *items;
    uint32_t index;
    uint32_t i;

    Dc_memset(light, 0, sizeof(*light));
    light->hasGroups = 1;

    if (!RestResource_Begin(&light->base, model, 1, id, restLightsMember, light))
        return 0;

    for (i = 0; i < light->base.itemCount; i++)
        restLightsAddItem(light, &light->base.items[i], 0);

    index = Model_IndexOf(model, light->base.device);
    items = &model->deviceItems[index * MODEL_DEVICE_ITEM_MAX];

    for (i = 0; i < model->deviceItemCount; i++)
        restLightsAddItem(light, &items[i], 1);

    restLightsAddOwn(light);
    RestResource_Finish(&light->base);
    return 1;
}

int RestLights_Light(const Model *model, uint16_t id, JsonWrite *out)
{
    if (!restLightsBuild(&s_light, model, id))
        return 0;

    RestResource_Write(&s_light.base, 0, 0, out);
    return 1;
}

int RestLights_Event(const Model *model, uint16_t id, const char *part, JsonWrite *out)
{
    if (!restLightsBuild(&s_light, model, id))
        return 0;

    RestResource_Event(&s_light.base, "lights", part, out);
    return 1;
}

int RestLights_Added(const Model *model, uint16_t id, JsonWrite *out)
{
    if (!restLightsBuild(&s_light, model, id))
        return 0;

    RestResource_Added(&s_light.base, "lights", "light", out);
    return 1;
}

/* a light of the list (RestResourceWriter) */
static int restLightsListOne(const Model *model, uint16_t id, void *context, JsonWrite *out)
{
    (void)context;
    return RestLights_Light(model, id, out);
}

void RestLights_List(const Model *model, JsonWrite *out)
{
    RestResource_List(model, 1, 0, restLightsListOne, 0, out);
}


#define REST_LIGHTS_TEXT_MAX 160            /* an address */

/* What one call of PUT …/state takes and answers; the REST thread's alone. */
static RuleActionWrite s_write;

static void restLightsAddress(char *out, uint32_t cap, uint16_t id, const char *key)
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

static void restLightsWriteAnswers(const RuleActionWrite *call, uint16_t id, JsonWrite *out)
{
    char address[REST_LIGHTS_TEXT_MAX];
    const RuleActionAnswer *answer;
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; i < call->answerCount; i++)
    {
        answer = &call->answers[i];
        restLightsAddress(address, sizeof(address), id, answer->key);

        if (answer->isError)
        {
            RestApi_ErrorEntry(out, answer->type, DcStr_Bounded(address, sizeof(address)),
                               DcStr_Bounded(answer->description, sizeof(answer->description)));
            continue;
        }

        RestApi_SuccessBegin(out, DcStr_Bounded(address, sizeof(address)));

        if (answer->isBool)
            JsonWrite_Bool(out, answer->value != 0);
        else
            JsonWrite_Int(out, answer->value);

        RestApi_SuccessEnd(out);
    }

    JsonWrite_ArrayEnd(out);
}

void RestLights_SetState(const Model *model, const Devices *devices, uint16_t id, const RestRoute *route,
                         const char *body, uint32_t length, RestLightsRequest request, void *context,
                         RestAnswer *answer)
{
    RuleActionWrite *write = &s_write;
    RuleActionResult result = RuleAction_LightState(write, model, devices, id, body, length);
    char address[REST_LIGHTS_TEXT_MAX];
    uint32_t requestId = 0;

    if (result == RULE_ACTION_NOT_FOUND)
    {
        RestApi_NotAvailableResource(answer, route);
        return;
    }

    if (result == RULE_ACTION_INVALID_JSON)
    {
        restLightsAddress(address, sizeof(address), id, 0);
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DcStr_Bounded(address, sizeof(address)),
                      DC_STR("body contains invalid JSON"));
        return;
    }

    /* every good key's command in one request; refused, each is legacy's bridge busy */
    if (result == RULE_ACTION_MADE && write->commandCount > 0)
    {
        request(context, write->device->ieee, write->resource, write->commands, write->commandCount, &requestId);

        if (requestId == 0)
            RuleAction_LightBusy(write);
    }

    answer->status = 200;
    restLightsWriteAnswers(write, id, &answer->json);
}
