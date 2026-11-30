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
#include "json_write.h"
#include "u_sstream_ex.h"
#include "api_write_inner.h"

#define API_WRITE_CONFIG_TOKENS 96          /* a body of every leaf deCONZ v2 takes, and room */
#define API_WRITE_CONFIG_PATH_MAX 48        /* a leaf's path below config, "color/gradient/pixel_count" */
#define API_WRITE_CONFIG_NAME_MAX 64        /* its item's name, "config/" before it */
#define API_WRITE_CONFIG_DEPTH_MAX 3        /* color/gradient/reversed */
#define API_WRITE_CONFIG_PREVIOUS_U8 0xff   /* "previous" of a one-octet startup, as deCONZ v2 writes it */
#define API_WRITE_CONFIG_PREVIOUS_U16 0xffff
#define API_WRITE_CONFIG_XY_MAX 0xfeff      /* a startup x or y at most, as deCONZ v2 scales it */
#define API_WRITE_CONFIG_XY_SCALE 65535.0
#define API_WRITE_CONFIG_VALUE_MAX 48       /* a leaf's echoed value */

/* What a leaf of deCONZ v2's setLightConfig takes. */
typedef enum ApiWriteConfigKind
{
    API_WRITE_CONFIG_BOOL = 0,
    API_WRITE_CONFIG_U8 = 1,
    API_WRITE_CONFIG_U16 = 2,
    API_WRITE_CONFIG_LEVEL = 3,             /* 0 to 255, set as 254 at most */
    API_WRITE_CONFIG_LEVEL_STARTUP = 4,     /* a level, or "previous" */
    API_WRITE_CONFIG_ON_STARTUP = 5,        /* a bool as 1 or 0, or "previous" */
    API_WRITE_CONFIG_CT_STARTUP = 6,        /* a ct within the light's range, or "previous" */
    API_WRITE_CONFIG_XY_STARTUP = 7         /* [x, y] as two items, or "previous" */
} ApiWriteConfigKind;

typedef struct ApiWriteConfigLeaf
{
    const char *path;
    uint8_t kind;                           /* ApiWriteConfigKind */
} ApiWriteConfigLeaf;

static const ApiWriteConfigLeaf s_leaves[] = {
    { "bri/couple_ct", API_WRITE_CONFIG_BOOL },
    { "bri/execute_if_off", API_WRITE_CONFIG_BOOL },
    { "bri/max", API_WRITE_CONFIG_LEVEL },
    { "bri/min", API_WRITE_CONFIG_LEVEL },
    { "bri/on_level", API_WRITE_CONFIG_LEVEL_STARTUP },
    { "bri/onoff_transitiontime", API_WRITE_CONFIG_U16 },
    { "bri/startup", API_WRITE_CONFIG_LEVEL_STARTUP },
    { "color/ct/startup", API_WRITE_CONFIG_CT_STARTUP },
    { "color/execute_if_off", API_WRITE_CONFIG_BOOL },
    { "color/gradient/pixel_count", API_WRITE_CONFIG_U8 },
    { "color/gradient/reversed", API_WRITE_CONFIG_BOOL },
    { "color/xy/startup", API_WRITE_CONFIG_XY_STARTUP },
    { "locked", API_WRITE_CONFIG_BOOL },
    { "on/startup", API_WRITE_CONFIG_ON_STARTUP },
    { "reversed", API_WRITE_CONFIG_BOOL },
    { "speed", API_WRITE_CONFIG_U8 }
};

/* a leaf's value as its items take it, and as its success echoes it */
typedef struct ApiWriteConfigValue
{
    DeviceTarget targets[API_WRITE_ITEMS_MAX];
    char names[API_WRITE_ITEMS_MAX][API_WRITE_CONFIG_NAME_MAX];
    uint32_t count;
    char echo[API_WRITE_CONFIG_VALUE_MAX];
    DcStr echoed;                           /* JSON: the body's own text, or echo */
} ApiWriteConfigValue;

/* each verdict of the items' but their set as deCONZ v2 answers a leaf */
static const uint32_t s_verdictErrors[] = {
    0,
    API_WRITE_ERR_PARAMETER_NOT_AVAILABLE,
    API_WRITE_ERR_INVALID_VALUE,
    API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE,
    API_WRITE_ERR_INTERNAL,
    API_WRITE_ERR_ACTION
};

static const ApiWriteConfigLeaf *apiWriteConfigLeaf(const char *path)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_leaves) / sizeof(s_leaves[0]); i++)
    {
        if (Dc_streq(s_leaves[i].path, path))
            return &s_leaves[i];
    }

    return 0;
}

/* 1 when path is an object of leaves below it, as "color" and "color/xy" are */
static int apiWriteConfigIsMap(const char *path)
{
    uint32_t length = Dc_strnlen(path, API_WRITE_CONFIG_PATH_MAX);
    uint32_t i;

    for (i = 0; i < sizeof(s_leaves) / sizeof(s_leaves[0]); i++)
    {
        if (Dc_memcmp(s_leaves[i].path, path, length) == 0 && s_leaves[i].path[length] == '/')
            return 1;
    }

    return 0;
}

static DcStr apiWriteConfigAddress(const ApiWrite *write, uint16_t id, const char *path, char *out, uint32_t cap)
{
    return ApiWriteInner_ObjectAddress(write, "/lights/", id, "/config", path, out, cap);
}

/* a key's error, deCONZ v2's: of a key just below color, its parameter color/<key> */
static void apiWriteConfigError(ApiWrite *write, uint16_t id, uint32_t type, const char *path, const JsonKey *key)
{
    char address[API_WRITE_ADDRESS_MAX];
    char parameter[API_WRITE_CONFIG_PATH_MAX];
    DcStr at = apiWriteConfigAddress(write, id, path, address, sizeof(address));
    U_SStream ss;

    if (type == API_WRITE_ERR_PARAMETER_NOT_AVAILABLE)
    {
        ApiWriteInner_Error(write, type, at, "parameter, ", key->name, ", not available", "");
        return;
    }

    if (type == API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE)
    {
        ApiWriteInner_Error(write, type, at, "parameter, ", key->name, ", is not modifiable.", "");
        return;
    }

    U_sstream_init(&ss, parameter, sizeof(parameter));

    if (Dc_memcmp(path, "color/", 6) == 0 && Dc_streq(path + 6, key->name))
        U_sstream_put_str(&ss, "color/");

    U_sstream_put_str(&ss, key->name);
    ApiWriteInner_Error(write, type, at, "invalid value, ", key->text, ", for parameter, ", parameter);
}

/* the leaf's item name of its first item, "config/<path>", "_x" after a startup xy's */
static void apiWriteConfigItemName(const ApiWriteConfigLeaf *leaf, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "config/");
    U_sstream_put_str(&ss, leaf->path);

    if (leaf->kind == API_WRITE_CONFIG_XY_STARTUP)
        U_sstream_put_str(&ss, "_x");
}

/* the leaf's one item, "config/<path>" and suffix, set to value */
static void apiWriteConfigTarget(ApiWriteConfigValue *out, const char *path, const char *suffix, JsValue value)
{
    U_SStream ss;

    U_sstream_init(&ss, out->names[out->count], API_WRITE_CONFIG_NAME_MAX);
    U_sstream_put_str(&ss, "config/");
    U_sstream_put_str(&ss, path);
    U_sstream_put_str(&ss, suffix);
    out->targets[out->count].name = DcStr_Make(out->names[out->count], U_sstream_pos(&ss));
    out->targets[out->count].value = value;
    out->count++;
}

/* a number set to value, echoed as it, as deCONZ v2 echoes a level it took */
static void apiWriteConfigNumber(ApiWriteConfigValue *out, const char *path, int64_t value)
{
    U_SStream ss;

    apiWriteConfigTarget(out, path, "", Js_Number((double)value));
    U_sstream_init(&ss, out->echo, sizeof(out->echo));
    U_sstream_put_longlong(&ss, value);
    out->echoed = DcStr_Make(out->echo, U_sstream_pos(&ss));
}

static int apiWriteConfigIsPrevious(const JsonKey *key)
{
    return key->value == JSON_KEY_STRING && Dc_streq(key->text, "previous");
}

/* a ct within the light's range, as deCONZ v2 clamps a startup ct */
static int64_t apiWriteConfigCt(const ApiWrite *write, int64_t ct)
{
    const Model *model = write->in->state.model;
    const ModelItem *min = Model_Value(model, Model_ObjectItem(model, &write->object, "cap/color/ct/min"));
    const ModelItem *max = Model_Value(model, Model_ObjectItem(model, &write->object, "cap/color/ct/max"));
    int64_t lowest = 0;
    int64_t highest = 0;

    if (min && min->isSet)
        lowest = min->number;

    if (max && max->isSet)
        highest = max->number;

    if (lowest < API_WRITE_CT_MIN_CREDIBLE && ct < lowest)
        return lowest;

    if (highest > lowest && ct > highest)
        return highest;

    return ct;
}

/* x or y of a startup colour, as deCONZ v2 scales it: 1 to 0xfeff */
static int64_t apiWriteConfigXyLevel(double value)
{
    return ApiWriteInner_Clamp((int64_t)(value * API_WRITE_CONFIG_XY_SCALE), 1, API_WRITE_CONFIG_XY_MAX);
}

/* a startup x or y's level as deCONZ v2's toXy writes it back: four decimals */
static double apiWriteConfigXyEcho(int64_t level)
{
    return (double)(int64_t)((double)level / API_WRITE_CONFIG_XY_SCALE * 10000.0 + 0.5) / 10000.0;
}

/* [x, y] of two numbers in 0 to 1, each its item, echoed as the levels give it */
static int apiWriteConfigXy(ApiWriteConfigValue *out, const JsonKey *key, const char *path)
{
    char text[JSON_KEY_TEXT_MAX];
    double x;
    double y;

    if (ApiWriteInner_Xy(key, 0, &x, &y, text, sizeof(text)) != API_WRITE_XY_GOOD)
        return 0;

    apiWriteConfigTarget(out, path, "_x", Js_Number((double)apiWriteConfigXyLevel(x)));
    apiWriteConfigTarget(out, path, "_y", Js_Number((double)apiWriteConfigXyLevel(y)));
    out->echoed = ApiWriteInner_XyText(apiWriteConfigXyEcho(apiWriteConfigXyLevel(x)),
                                       apiWriteConfigXyEcho(apiWriteConfigXyLevel(y)), out->echo, sizeof(out->echo));
    return 1;
}

/* a startup that is "previous": all ones in each of its items */
static void apiWriteConfigPrevious(ApiWriteConfigValue *out, const ApiWriteConfigLeaf *leaf)
{
    if (leaf->kind == API_WRITE_CONFIG_XY_STARTUP)
    {
        apiWriteConfigTarget(out, leaf->path, "_x", Js_Number(API_WRITE_CONFIG_PREVIOUS_U16));
        apiWriteConfigTarget(out, leaf->path, "_y", Js_Number(API_WRITE_CONFIG_PREVIOUS_U16));
    }
    else if (leaf->kind == API_WRITE_CONFIG_CT_STARTUP)
    {
        apiWriteConfigTarget(out, leaf->path, "", Js_Number(API_WRITE_CONFIG_PREVIOUS_U16));
    }
    else
    {
        apiWriteConfigTarget(out, leaf->path, "", Js_Number(API_WRITE_CONFIG_PREVIOUS_U8));
    }
}

/* 1 for a startup's kind, which "previous" sets to all ones */
static int apiWriteConfigTakesPrevious(uint8_t kind)
{
    return kind == API_WRITE_CONFIG_LEVEL_STARTUP || kind == API_WRITE_CONFIG_ON_STARTUP ||
           kind == API_WRITE_CONFIG_CT_STARTUP || kind == API_WRITE_CONFIG_XY_STARTUP;
}

/* the leaf's value of key as its items take it; 0 when it is none of its kind */
static int apiWriteConfigValue(const ApiWrite *write, const JsonKey *key, const ApiWriteConfigLeaf *leaf,
                                 ApiWriteConfigValue *out)
{
    int64_t max = UINT8_MAX;
    int64_t value = 0;
    uint8_t kind = leaf->kind;

    Dc_memset(out, 0, sizeof(*out));
    out->echoed = key->raw;

    if (apiWriteConfigIsPrevious(key) && apiWriteConfigTakesPrevious(kind))
    {
        apiWriteConfigPrevious(out, leaf);
        return 1;
    }

    if (kind == API_WRITE_CONFIG_BOOL || kind == API_WRITE_CONFIG_ON_STARTUP)
    {
        if (key->value != JSON_KEY_BOOL)
            return 0;

        if (kind == API_WRITE_CONFIG_BOOL)
            apiWriteConfigTarget(out, leaf->path, "", Js_Bool(key->number != 0));
        else
            apiWriteConfigTarget(out, leaf->path, "", Js_Number(key->number));

        return 1;
    }

    if (kind == API_WRITE_CONFIG_XY_STARTUP)
        return apiWriteConfigXy(out, key, leaf->path);

    if (kind == API_WRITE_CONFIG_U16 || kind == API_WRITE_CONFIG_CT_STARTUP)
        max = UINT16_MAX;

    if (!ApiWriteInner_Whole(key, 0, max, &value))
        return 0;

    if (kind == API_WRITE_CONFIG_U8 || kind == API_WRITE_CONFIG_U16)
        apiWriteConfigTarget(out, leaf->path, "", Js_Number((double)value));
    else if (kind == API_WRITE_CONFIG_CT_STARTUP)
        apiWriteConfigNumber(out, leaf->path, apiWriteConfigCt(write, value));
    else
        apiWriteConfigNumber(out, leaf->path, ApiWriteInner_Clamp(value, 0, API_WRITE_BRI_LEVEL_MAX));

    return 1;
}

/* one leaf: its success, or deCONZ v2's error of it, the item asked of first as deCONZ v2's paramOk */
static void apiWriteConfigSetLeaf(ApiWrite *write, uint16_t id, const JsonKey *key, const char *path,
                                    const ApiWriteConfigLeaf *leaf)
{
    char address[API_WRITE_ADDRESS_MAX];
    char name[API_WRITE_CONFIG_NAME_MAX];
    const ModelItem *item;
    ApiWriteConfigValue value;
    ApiWriteItemVerdict verdict;

    apiWriteConfigItemName(leaf, name, sizeof(name));
    item = Model_ObjectItem(write->in->state.model, &write->object, name);

    if (!item || !item->isPublic)
    {
        apiWriteConfigError(write, id, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, path, key);
        return;
    }

    if (!apiWriteConfigValue(write, key, leaf, &value))
    {
        apiWriteConfigError(write, id, API_WRITE_ERR_INVALID_VALUE, path, key);
        return;
    }

    verdict = ApiWriteInner_SetObjectItems(write, value.targets, value.count, 0);

    if (verdict != API_WRITE_ITEM_SET)
    {
        apiWriteConfigError(write, id, s_verdictErrors[verdict], path, key);
        return;
    }

    ApiWriteInner_Success(write, apiWriteConfigAddress(write, id, path, address, sizeof(address)), value.echoed, 0);
}

/* the keys of an object below prefix, in a QMap's order: each a leaf, an object of leaves, or
   deCONZ v2's error; inner, the next depth's keys, of which depth more are free */
static void apiWriteConfigKeys(ApiWrite *write, uint16_t id, JsonParse *json, const JsonKeys *keys,
                                 const char *prefix, JsonKeys *inner, uint32_t depth)
{
    const ApiWriteConfigLeaf *leaf;
    const JsonKey *key;
    char path[API_WRITE_CONFIG_PATH_MAX];
    JsonKeys deeper;
    U_SStream ss;
    uint32_t i;

    for (i = 0; i < keys->count; i++)
    {
        key = &keys->keys[i];
        U_sstream_init(&ss, path, sizeof(path));
        U_sstream_put_str(&ss, prefix);
        U_sstream_put_str(&ss, key->name);
        leaf = apiWriteConfigLeaf(path);

        if (Dc_streq(path, "groups"))
            apiWriteConfigError(write, id, API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE, path, key);
        else if (leaf)
            apiWriteConfigSetLeaf(write, id, key, path, leaf);
        else if (!apiWriteConfigIsMap(path) || depth == 0)
            apiWriteConfigError(write, id, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, path, key);
        else if (!JsonParse_IsObject(json, key->ref) || JsonKeys_Read(json, key->ref, inner) != DC_OK)
            apiWriteConfigError(write, id, API_WRITE_ERR_INVALID_VALUE, path, key);
        else
        {
            U_sstream_put_char(&ss, '/');
            apiWriteConfigKeys(write, id, json, inner, path, &deeper, depth - 1);
        }
    }
}

int ApiWriteLight_Config(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    const DeviceState *state;
    JsonParseToken tokens[API_WRITE_CONFIG_TOKENS];
    char configText[API_WRITE_ADDRESS_MAX];
    char lightText[API_WRITE_ADDRESS_MAX];
    DcStr config = ApiWriteInner_ObjectAddress(write, "/lights/", id, "/config", 0, configText, sizeof(configText));
    DcStr light = ApiWriteInner_ObjectAddress(write, "/lights/", id, "", 0, lightText, sizeof(lightText));
    const ModelItem *reachable;
    JsonParse json;

    write->keys.count = 0;

    if (JsonParse_Document(&json, body.text, body.length, tokens, API_WRITE_CONFIG_TOKENS) != DC_OK ||
        !JsonParse_IsObject(&json, 0) || JsonKeys_Read(&json, 0, &write->keys) != DC_OK || write->keys.count == 0)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, config, "body contains invalid JSON", "", "", "");
        return 1;
    }

    write->object.device = Model_ByRestId(in->state.model, MODEL_REST_KIND_LIGHTS, id, &write->object.resource);

    if (!write->object.device)
    {
        ApiWriteInner_Fault(write, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, light, "resource, ", lightText,
                            ", not available", "");
        return 1;
    }

    state = Device_StateOfConst(in->state.devices, write->object.device);

    if (!state || !state->ddfDevice)
    {
        ApiWriteInner_Fault(write, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, config, "resource, ", configText,
                            ", is not modifyable. Device is not managed through DDF.", "");
        return 1;
    }

    reachable = Model_Value(in->state.model, Model_ObjectItem(in->state.model, &write->object, "state/reachable"));

    if (write->object.device->isUnreachable || (reachable && reachable->isSet && reachable->number == 0))
    {
        ApiWriteInner_Error(write, API_WRITE_ERR_DEVICE_NOT_REACHABLE, config, "resource, ", configText,
                              ", is not modifiable. Device is not reachable.", "");
        return 1;
    }

    apiWriteConfigKeys(write, id, &json, &write->keys, "", &write->inner, API_WRITE_CONFIG_DEPTH_MAX - 1);
    return 1;
}
