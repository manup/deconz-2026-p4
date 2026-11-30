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
#include "group.h"
#include "json_parse.h"
#include "json_write.h"
#include "u_sstream_ex.h"
#include "api_write_inner.h"

#define API_WRITE_GROUP_NAME_MAX 32       /* legacy's longest name of a group */
#define API_WRITE_GROUP_CT_INC_MAX 65534  /* deCONZ v2's widest ct_inc of a group */
#define API_WRITE_GROUP_CT_MIN 153        /* a group's ct after ct_inc, as deCONZ v2 clips it */
#define API_WRITE_GROUP_CT_MAX 500
#define API_WRITE_GROUP_HUE_MAX 65278     /* deCONZ v2's MAX_ENHANCED_HUE_Z, the enhanced hue every device takes */
#define API_WRITE_GROUP_HUE_DEGREE 182.04444   /* deCONZ v2's enhanced hue of a degree */
#define API_WRITE_GROUP_LOOP_SPEED 15     /* deCONZ v2's colour loop speed of a group when none is given */
#define API_WRITE_GROUP_LOOP_SPEED_MAX 255

static const char *const s_types[] = { "LightGroup", "Luminaire", "Lightsource", "Room" };

static DcStr apiWriteGroupAddress(uint16_t id, const char *key, char *out, uint32_t cap)
{
    return ApiWriteInner_Address("/groups/", id, "/action", key, out, cap);
}

/* a key's fault alone, 400, at its address */
static void apiWriteGroupFault(ApiWrite *write, uint16_t id, uint32_t type, const JsonKey *key, const char *a,
                                 const char *b, const char *c, const char *d)
{
    char address[API_WRITE_ADDRESS_MAX];

    ApiWriteInner_Fault(write, 400, type, apiWriteGroupAddress(id, key->name, address, sizeof(address)), a, b, c,
                          d);
}

static void apiWriteGroupInvalid(ApiWrite *write, uint16_t id, const JsonKey *key, const char *text)
{
    apiWriteGroupFault(write, id, API_WRITE_ERR_INVALID_VALUE, key, "invalid value, ", text, ", for parameter, ",
                         key->name);
}

/* a group action's keys, read and checked */
typedef struct ApiWriteGroupKeys
{
    int hasOn;
    int isOn;
    int hasBri;
    int64_t bri;
    int hasBriInc;
    int64_t briInc;
    int isWrap;
    int hasCt;
    int64_t ct;
    int hasCtInc;
    int64_t ctInc;
    int hasHue;
    int64_t hue;                    /* as asked, which its success echoes */
    int hasSat;
    int64_t sat;                    /* as asked */
    int hasXy;
    double x;                       /* as asked, which its success echoes */
    double y;
    const ApiWriteAlert *alert;     /* none given: 0 */
    const char *effect;             /* "none", "colorloop" or none given */
    int64_t speed;
    int hasTt;
    int64_t tt;
} ApiWriteGroupKeys;

/* key, on or toggle: 0 and its fault when it is no bool; toggle on when none of the group's lights
   is, as legacy's any_on decides */
static int apiWriteGroupOn(ApiWrite *write, const ModelGroup *group, uint16_t id, const JsonKey *key,
                             ApiWriteGroupKeys *out)
{
    int anyOn;
    int allOn;

    if (key->value != JSON_KEY_BOOL)
    {
        apiWriteGroupInvalid(write, id, key, key->text);
        return 0;
    }

    if (Dc_streq(key->name, "toggle") && key->number == 0)
        return 1;

    out->hasOn = 1;
    out->isOn = key->number != 0;

    if (Dc_streq(key->name, "toggle"))
    {
        Group_State(write->in->state.model, group->address, &anyOn, &allOn);
        out->isOn = !anyOn;
    }

    return 1;
}

/* a number key's bounds, deCONZ v2's */
typedef struct ApiWriteGroupNumber
{
    const char *name;
    int64_t min;
    int64_t max;
} ApiWriteGroupNumber;

static const ApiWriteGroupNumber s_numbers[] = {
    { "bri", 0, API_WRITE_BRI_MAX },
    { "bri_inc", -API_WRITE_BRI_LEVEL_MAX, API_WRITE_BRI_LEVEL_MAX },
    { "ct", 0, UINT16_MAX },
    { "ct_inc", -API_WRITE_GROUP_CT_INC_MAX, API_WRITE_GROUP_CT_INC_MAX },
    { "hue", 0, UINT16_MAX },
    { "sat", 0, API_WRITE_BRI_MAX },
    { "colorloopspeed", 1, API_WRITE_GROUP_LOOP_SPEED_MAX },
    { "transitiontime", 0, UINT16_MAX }
};

static const ApiWriteGroupNumber *apiWriteGroupNumberOf(const char *name)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_numbers) / sizeof(s_numbers[0]); i++)
    {
        if (Dc_streq(s_numbers[i].name, name))
            return &s_numbers[i];
    }

    return 0;
}

/* a key deCONZ v2's group reads only beside another: bri_inc not beside bri, colorloopspeed beside
   the colour loop */
static int apiWriteGroupIsRead(const ApiWrite *write, const char *name)
{
    const JsonKey *effect = JsonKeys_Find(&write->keys, "effect");

    if (Dc_streq(name, "bri_inc"))
        return !JsonKeys_Find(&write->keys, "bri");

    if (Dc_streq(name, "colorloopspeed"))
        return effect && Dc_streq(effect->text, "colorloop");

    return 1;
}

/* a number key in deCONZ v2's bounds; 0 and its fault outside them */
static int apiWriteGroupNumber(ApiWrite *write, uint16_t id, const JsonKey *key, const ApiWriteGroupNumber *number,
                                 ApiWriteGroupKeys *out)
{
    int64_t value = 0;

    if (!apiWriteGroupIsRead(write, key->name))
        return 1;

    /* a fraction rounded, as legacy's toUInt rounds a double */
    if (!ApiWriteInner_Whole(key, number->min, number->max, &value))
    {
        apiWriteGroupInvalid(write, id, key, key->text);
        return 0;
    }

    if (Dc_streq(key->name, "bri"))
    {
        out->hasBri = 1;
        out->bri = ApiWriteInner_Clamp(value, API_WRITE_GROUP_BRI_MIN, API_WRITE_BRI_LEVEL_MAX);
    }
    else if (Dc_streq(key->name, "bri_inc"))
    {
        out->hasBriInc = 1;
        out->briInc = value;
    }
    else if (Dc_streq(key->name, "ct"))
    {
        out->hasCt = 1;
        out->ct = value;
    }
    else if (Dc_streq(key->name, "ct_inc"))
    {
        out->hasCtInc = 1;
        out->ctInc = value;
    }
    else if (Dc_streq(key->name, "hue"))
    {
        out->hasHue = 1;
        out->hue = value;
    }
    else if (Dc_streq(key->name, "sat"))
    {
        out->hasSat = 1;
        out->sat = value;
    }
    else if (Dc_streq(key->name, "colorloopspeed"))
    {
        out->speed = value;
    }
    else
    {
        out->hasTt = 1;
        out->tt = ApiWriteInner_Clamp(value, 0, API_WRITE_TT_MAX);
    }

    return 1;
}

typedef enum ApiWriteGroupValue
{
    API_WRITE_GROUP_VALUE_FAULT = 0,
    API_WRITE_GROUP_VALUE_GOOD = 1,
    API_WRITE_GROUP_VALUE_NO_KEY = 2       /* no key of xy, wrap, alert, effect */
} ApiWriteGroupValue;

/* xy, wrap, alert or effect, as deCONZ v2's group reads them: a wrap of no bool none */
static ApiWriteGroupValue apiWriteGroupValue(ApiWrite *write, uint16_t id, const JsonKey *key,
                                             ApiWriteGroupKeys *out)
{
    char text[JSON_KEY_TEXT_MAX];
    ApiWriteXy xy;

    if (Dc_streq(key->name, "xy"))
    {
        xy = ApiWriteInner_Xy(key, 1, &out->x, &out->y, text, sizeof(text));

        if (xy == API_WRITE_XY_GOOD)
        {
            out->hasXy = 1;
            return API_WRITE_GROUP_VALUE_GOOD;
        }

        if (xy == API_WRITE_XY_NONE)
            Dc_memcpy(text, key->text, sizeof(text));

        apiWriteGroupInvalid(write, id, key, text);
        return API_WRITE_GROUP_VALUE_FAULT;
    }

    if (Dc_streq(key->name, "wrap"))
    {
        out->isWrap = key->value == JSON_KEY_BOOL && key->number != 0;
        return API_WRITE_GROUP_VALUE_GOOD;
    }

    if (Dc_streq(key->name, "alert"))
        out->alert = ApiWriteInner_Alert(key);
    else if (Dc_streq(key->name, "effect"))
        out->effect = ApiWriteInner_Effect(key);
    else
        return API_WRITE_GROUP_VALUE_NO_KEY;

    if ((Dc_streq(key->name, "alert") && out->alert) || (Dc_streq(key->name, "effect") && out->effect))
        return API_WRITE_GROUP_VALUE_GOOD;

    apiWriteGroupInvalid(write, id, key, key->text);
    return API_WRITE_GROUP_VALUE_FAULT;
}

/* ct_inc beside ct, which deCONZ v2 refuses, and a body that asks for no command; 1 when neither */
static int apiWriteGroupTogether(ApiWrite *write, uint16_t id, DcStr at, const ApiWriteGroupKeys *keys)
{
    char address[API_WRITE_ADDRESS_MAX];

    if (keys->hasCt && keys->hasCtInc)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE,
                              apiWriteGroupAddress(id, "ct_inc", address, sizeof(address)),
                              "parameter, ct_inc, is not modifiable. ct was specified.", "", "", "");
        return 0;
    }

    if (!keys->hasOn && !keys->hasBri && !keys->hasBriInc && !keys->hasCt && !keys->hasCtInc && !keys->hasHue &&
        !keys->hasSat && !keys->hasXy && !keys->alert && !keys->effect)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_MISSING_PARAMETER, at,
                              "missing parameter to set group action", "", "", "");
        return 0;
    }

    return 1;
}

/* every key checked first, the first fault alone, as p4's groups do: 1 when all are good */
static int apiWriteGroupKeys(ApiWrite *write, const ModelGroup *group, uint16_t id, DcStr at,
                               ApiWriteGroupKeys *out)
{
    const ApiWriteGroupNumber *number;
    const JsonKey *key;
    ApiWriteGroupValue value;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    out->speed = API_WRITE_GROUP_LOOP_SPEED;

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];
        number = apiWriteGroupNumberOf(key->name);

        if (Dc_streq(key->name, "on") || Dc_streq(key->name, "toggle"))
        {
            if (!apiWriteGroupOn(write, group, id, key, out))
                return 0;

            continue;
        }

        if (number)
        {
            if (!apiWriteGroupNumber(write, id, key, number, out))
                return 0;

            continue;
        }

        value = apiWriteGroupValue(write, id, key, out);

        if (value == API_WRITE_GROUP_VALUE_FAULT)
            return 0;

        if (value == API_WRITE_GROUP_VALUE_NO_KEY)
        {
            apiWriteGroupFault(write, id, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, key, "parameter, ", key->name,
                                 ", not available", "");
            return 0;
        }
    }

    return apiWriteGroupTogether(write, id, at, out);
}

/* bri_inc as deCONZ v2 sends it: with wrap, a step past either end of the group's lights turned
   into a whole step the other way */
static int64_t apiWriteGroupBriInc(const Model *model, const ModelGroup *group, const ApiWriteGroupKeys *keys)
{
    int64_t lowest = 0;
    int64_t highest = 0;

    if (!keys->isWrap || !Group_BriRange(model, group->address, &lowest, &highest))
        return keys->briInc;

    if (keys->briInc < 0 && lowest + keys->briInc <= -keys->briInc)
        return API_WRITE_BRI_LEVEL_MAX;

    if (keys->briInc > 0 && highest + keys->briInc >= API_WRITE_BRI_LEVEL_MAX)
        return -API_WRITE_BRI_LEVEL_MAX;

    return keys->briInc;
}

/* A command that changes a level or a colour, transitiontime its parameter when the action has one. */
static void apiWriteGroupLevel(ApiWrite *write, const ApiWriteGroupKeys *keys, const char *name,
                                 const char *param, int64_t value)
{
    ApiWriteInner_Command(write, name, param, value);

    if (keys->hasTt)
        ApiWriteInner_Transition(write, keys->tt);
}

/* hue as deCONZ v2's group sends it, within the enhanced hue every device takes */
static int64_t apiWriteGroupHue(const ApiWriteGroupKeys *keys)
{
    return ApiWriteInner_Clamp(keys->hue, 0, API_WRITE_GROUP_HUE_MAX);
}

/* hue alone Enhanced Move to Hue, sat alone Move to Saturation, both Move to Hue and Saturation of
   the hue in degrees scaled to 254, as deCONZ v2's group; none beside xy or ct, as its */
static void apiWriteGroupHs(ApiWrite *write, const ApiWriteGroupKeys *keys)
{
    double hue = (double)apiWriteGroupHue(keys) / API_WRITE_GROUP_HUE_DEGREE / 360.0;
    int64_t sat = ApiWriteInner_Clamp(keys->sat, 0, API_WRITE_SAT_MAX);

    if (keys->hasXy || keys->hasCt)
        return;

    if (!keys->hasSat)
    {
        apiWriteGroupLevel(write, keys, "hue", "hue", apiWriteGroupHue(keys));
        return;
    }

    if (!keys->hasHue)
    {
        apiWriteGroupLevel(write, keys, "sat", "sat", sat);
        return;
    }

    if (hue > 1.0)
        hue = 1.0;

    ApiWriteInner_Command(write, "hs", "hue", (int64_t)(hue * API_WRITE_SAT_MAX));
    ApiWriteInner_Param(write, "sat", Js_Number((double)sat));

    if (keys->hasTt)
        ApiWriteInner_Transition(write, keys->tt);
}

static void apiWriteGroupXy(ApiWrite *write, const ApiWriteGroupKeys *keys)
{
    ApiWriteInner_Command(write, "xy", "x", ApiWriteInner_XyLevel(keys->x));
    ApiWriteInner_Param(write, "y", Js_Number((double)ApiWriteInner_XyLevel(keys->y)));

    if (keys->hasTt)
        ApiWriteInner_Transition(write, keys->tt);
}

/* a step, or a step of 0 that stops a move, as deCONZ v2's addTaskInc… of 0 */
static void apiWriteGroupStep(ApiWrite *write, const ApiWriteGroupKeys *keys, const char *step, const char *stop,
                                int64_t value)
{
    if (value == 0)
        ApiWriteInner_Command(write, stop, 0, 0);
    else
        apiWriteGroupLevel(write, keys, step, "step", value);
}

static void apiWriteGroupAlert(ApiWrite *write, const ApiWriteAlert *alert)
{
    if (alert->isEffect)
        ApiWriteInner_Command(write, "identify/effect", "effect", alert->value);
    else
        ApiWriteInner_Command(write, "identify", "time", alert->value);
}

static void apiWriteGroupLoop(ApiWrite *write, const ApiWriteGroupKeys *keys)
{
    ApiWriteInner_Command(write, "colorloop", "speed", keys->speed);
    ApiWriteInner_Param(write, "active", Js_Bool(Dc_streq(keys->effect, "colorloop")));
}

/* the group's action as the keys leave it, as deCONZ v2's group keeps it: a bri_inc leaves its
   brightness, ct_inc moves its colour temperature within 153 to 500 */
static void apiWriteGroupSet(const ModelGroup *group, const ApiWriteGroupKeys *keys, ModelGroupAction *set)
{
    int isOff = keys->hasOn && !keys->isOn;

    *set = group->action;
    set->isSet = 1;

    if (keys->hasOn)
        set->on = (uint8_t)keys->isOn;

    if (keys->hasBri && !isOff)
    {
        set->on = 1;
        set->bri = (uint8_t)keys->bri;
    }

    if (keys->hasHue)
        set->hue = (uint16_t)apiWriteGroupHue(keys);

    if (keys->hasSat)
        set->sat = (uint8_t)ApiWriteInner_Clamp(keys->sat, 0, API_WRITE_SAT_MAX);

    if (keys->hasHue || keys->hasSat)
        Dc_memcpy(set->colormode, "hs", 3);

    if (keys->hasXy)
    {
        set->x = (uint16_t)ApiWriteInner_XyLevel(keys->x);
        set->y = (uint16_t)ApiWriteInner_XyLevel(keys->y);
        Dc_memcpy(set->colormode, "xy", 3);
    }

    if (keys->hasCtInc)
    {
        set->ct = (uint16_t)ApiWriteInner_Clamp(set->ct + keys->ctInc, API_WRITE_GROUP_CT_MIN, API_WRITE_GROUP_CT_MAX);
        Dc_memcpy(set->colormode, "ct", 3);
    }

    if (keys->hasCt)
    {
        set->ct = (uint16_t)keys->ct;
        Dc_memcpy(set->colormode, "ct", 3);
    }

    if (keys->effect)
        set->isColorLoop = (uint8_t)Dc_streq(keys->effect, "colorloop");
}

/* The commands in deCONZ v2's order, on, bri, hue and sat, xy, ct_inc, bri_inc, ct, alert, effect,
   with off last, as /lights sends it. */
static void apiWriteGroupCommands(ApiWrite *write, const ApiWriteGroupKeys *keys, int64_t briInc)
{
    int isOff = keys->hasOn && !keys->isOn;

    if (keys->hasOn && keys->isOn && !keys->hasBri)
        ApiWriteInner_Command(write, "on", 0, 0);

    /* with on, Move to Level with On/Off, else Move to Level, as legacy's */
    if (keys->hasBri && !isOff && keys->hasOn)
        apiWriteGroupLevel(write, keys, "bri/on", "bri", keys->bri);
    else if (keys->hasBri && !isOff)
        apiWriteGroupLevel(write, keys, "bri", "bri", keys->bri);

    if (keys->hasHue || keys->hasSat)
        apiWriteGroupHs(write, keys);

    if (keys->hasXy)
        apiWriteGroupXy(write, keys);

    if (keys->hasCtInc)
        apiWriteGroupStep(write, keys, "ct/step", "ct/stop", keys->ctInc);

    if (keys->hasBriInc)
        apiWriteGroupStep(write, keys, "bri/step", "bri/stop", briInc);

    if (keys->hasCt)
        apiWriteGroupLevel(write, keys, "ct", "ct", keys->ct);

    if (keys->alert)
        apiWriteGroupAlert(write, keys->alert);

    if (keys->effect)
        apiWriteGroupLoop(write, keys);

    if (isOff)
        ApiWriteInner_Command(write, "off", 0, 0);
}

/* each key's success, in deCONZ v2's order, with the values asked; ct_inc's at ct, with the group's
   colour temperature it leaves */
static void apiWriteGroupActed(ApiWrite *write, uint16_t id, const ApiWriteGroupKeys *keys, int64_t briInc,
                                 const ModelGroupAction *set)
{
    char address[API_WRITE_ADDRESS_MAX];
    char text[API_WRITE_XY_TEXT_MAX];

    if (keys->hasOn)
        ApiWriteInner_SuccessBool(write, apiWriteGroupAddress(id, "on", address, sizeof(address)), keys->isOn);

    if (keys->hasBri && !(keys->hasOn && !keys->isOn))
        ApiWriteInner_SuccessInt(write, apiWriteGroupAddress(id, "bri", address, sizeof(address)), keys->bri);

    if (keys->hasHue)
        ApiWriteInner_SuccessInt(write, apiWriteGroupAddress(id, "hue", address, sizeof(address)), keys->hue);

    if (keys->hasSat)
        ApiWriteInner_SuccessInt(write, apiWriteGroupAddress(id, "sat", address, sizeof(address)), keys->sat);

    if (keys->hasXy)
        ApiWriteInner_Success(write, apiWriteGroupAddress(id, "xy", address, sizeof(address)),
                              ApiWriteInner_XyText(keys->x, keys->y, text, sizeof(text)), 0);

    if (keys->hasCtInc)
        ApiWriteInner_SuccessInt(write, apiWriteGroupAddress(id, "ct", address, sizeof(address)), set->ct);

    if (keys->hasBriInc)
        ApiWriteInner_SuccessInt(write, apiWriteGroupAddress(id, "bri_inc", address, sizeof(address)), briInc);

    if (keys->hasCt)
        ApiWriteInner_SuccessInt(write, apiWriteGroupAddress(id, "ct", address, sizeof(address)), keys->ct);

    if (keys->alert)
        ApiWriteInner_SuccessText(write, apiWriteGroupAddress(id, "alert", address, sizeof(address)),
                                  DcStr_Bounded(keys->alert->name, 16));

    if (keys->effect)
        ApiWriteInner_SuccessText(write, apiWriteGroupAddress(id, "effect", address, sizeof(address)),
                                  DcStr_Bounded(keys->effect, 16));

    if (keys->hasTt)
        ApiWriteInner_SuccessInt(write, apiWriteGroupAddress(id, "transitiontime", address, sizeof(address)),
                                   keys->tt);
}

int ApiWriteGroup_Action(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    const Model *model = in->state.model;
    const ModelGroup *group = ModelGroups_ById(&model->groups, id);
    char action[API_WRITE_ADDRESS_MAX];
    DcStr at = apiWriteGroupAddress(id, 0, action, sizeof(action));
    ApiWriteGroupKeys keys;
    ModelGroupAction set;
    int64_t briInc;

    if (!group || group->address == model->groups.allAddress)
        return 0;

    if (JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, at, "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (!apiWriteGroupKeys(write, group, id, at, &keys))
        return 1;

    briInc = apiWriteGroupBriInc(model, group, &keys);
    apiWriteGroupCommands(write, &keys, briInc);
    apiWriteGroupSet(group, &keys, &set);

    /* its lights read back once its transition, and the time a groupcast takes, have passed */
    if (write->isFull || in->sink->actGroup(group->address, write->commands, write->commandCount,
                                            (uint32_t)keys.tt * 100u + 4u * 100u, &set) != DEVICE_REFUSED_NONE)
    {
        ApiWriteInner_Busy(write, at);
        return 1;
    }

    apiWriteGroupActed(write, id, &keys, briInc, &set);
    return 1;
}

/* a new group's keys, checked */
typedef struct ApiWriteNewGroup
{
    DcStr name;
    DcStr type;
    DcStr className;
    DcStr uniqueId;
} ApiWriteNewGroup;

/* a new group's key of a value legacy's createGroup takes not */
static int apiWriteNewGroupRefused(ApiWrite *write, const JsonKey *key)
{
    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ", key->text,
                          ", for parameter, ", key->name);
    return 0;
}

/* type, a Room's class, uniqueid and the name required, each checked in legacy's order: 1, or 0
   and the first fault */
static int apiWriteNewGroupKeys(ApiWrite *write, ApiWriteNewGroup *out)
{
    const JsonKey *key = JsonKeys_Find(&write->keys, "type");
    uint32_t length;
    uint32_t i;
    int isType = 0;

    out->type = DC_STR("LightGroup");
    out->className = DC_STR("Other");
    out->uniqueId = DC_STR("");

    for (i = 0; key && i < sizeof(s_types) / sizeof(s_types[0]); i++)
        isType = isType || (key->value == JSON_KEY_STRING && Dc_streq(key->text, s_types[i]));

    if (key && !isType)
        return apiWriteNewGroupRefused(write, key);

    if (key)
        out->type = JsonKey_Text(key);

    key = JsonKeys_Find(&write->keys, "class");

    if (key && DcStr_EqualText(out->type, "Room"))
    {
        if (key->value != JSON_KEY_STRING || key->text[0] == '\0' ||
            Dc_strnlen(key->text, sizeof(key->text)) > MODEL_GROUP_TYPE_MAX)
            return apiWriteNewGroupRefused(write, key);

        out->className = JsonKey_Text(key);
    }

    key = JsonKeys_Find(&write->keys, "uniqueid");
    length = 0;

    if (key)
        length = Dc_strnlen(key->text, sizeof(key->text));

    if (key && (key->value != JSON_KEY_STRING ||
                (length != API_WRITE_GROUP_UID_SHORT && length != API_WRITE_GROUP_UID_LONG)))
        return apiWriteNewGroupRefused(write, key);

    if (key)
        out->uniqueId = JsonKey_Text(key);

    key = JsonKeys_Find(&write->keys, "name");

    if (!key)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_MISSING_PARAMETER, DC_STR("/groups"),
                              "missing parameters in body", "", "", "");
        return 0;
    }

    out->name = DcStr_Trimmed(JsonKey_Text(key));

    if (key->value != JSON_KEY_STRING || out->name.length == 0 || out->name.length > API_WRITE_GROUP_NAME_MAX)
        return apiWriteNewGroupRefused(write, key);

    return 1;
}

void ApiWriteGroup_Create(ApiWrite *write, DcStr body)
{
    ApiWriteNewGroup group;
    uint16_t made;

    if (JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/groups"),
                              "body contains invalid JSON", "", "", "");
        return;
    }

    if (!apiWriteNewGroupKeys(write, &group))
        return;

    made = write->in->sink->makeGroup(group.name, group.type, group.className, group.uniqueId);

    if (made == 0)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_GROUP_TABLE_FULL, DC_STR("/groups"),
                              "group could not be created. Group table is full.", "", "", "");
        return;
    }

    ApiWriteInner_SuccessId(write, made);
}

/* a JSON list of strings, as text "a,b"; 0 when it is no such list, or does not fit */
static int apiWriteGroupListText(ApiWrite *write, DcStr raw, char *out, uint32_t cap)
{
    char item[API_WRITE_ID_TEXT_MAX + 32];
    JsonParse parse;
    uint32_t used = 0;
    uint32_t length;
    uint32_t i;

    out[0] = '\0';

    if (JsonParse_Document(&parse, raw.text, raw.length, write->tokens, API_WRITE_TOKENS) != DC_OK ||
        !JsonParse_IsArray(&parse, 0))
        return 0;

    for (i = 0; i < JsonParse_Count(&parse, 0); i++)
    {
        if (!JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item)))
            return 0;

        length = Dc_strnlen(item, sizeof(item));

        if (used + length + 2 > cap)
            return 0;

        if (used > 0)
        {
            out[used] = ',';
            used++;
        }

        Dc_memcpy(out + used, item, length);
        used += length;
        out[used] = '\0';
    }

    return 1;
}

/* What a PUT's lights did, as legacy's setGroupAttributes tells it. */
typedef enum ApiWriteLights
{
    API_WRITE_LIGHTS_DONE = 0,            /* its success told */
    API_WRITE_LIGHTS_UNKNOWN = 1,         /* a light not known: its error, no success, none removed */
    API_WRITE_LIGHTS_BAD = 2              /* no list of texts: 400, no success, none removed */
} ApiWriteLights;

/* lights: the group's lights after the call; each listed added (one at its groups' limit an error
   302, the success told all the same), each other removed once every one is known. */
static ApiWriteLights apiWriteGroupLights(ApiWrite *write, const ModelGroup *group, uint16_t id, DcStr raw)
{
    const ApiWriteSink *sink = write->in->sink;
    const Model *model = write->in->state.model;
    const ModelRestId *light;
    char item[API_WRITE_ID_TEXT_MAX + 32];
    char address[API_WRITE_ADDRESS_MAX];
    uint16_t listed[MODEL_REST_ID_MAX];
    uint32_t count = 0;
    JsonParse parse;
    uint16_t lightId;
    uint32_t i;
    uint32_t j;
    int isListed;
    int isAll = 1;

    if (JsonParse_Document(&parse, raw.text, raw.length, write->tokens, API_WRITE_TOKENS) != DC_OK ||
        !JsonParse_IsArray(&parse, 0))
        return API_WRITE_LIGHTS_BAD;

    for (i = 0; i < JsonParse_Count(&parse, 0); i++)
    {
        if (!JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item)))
            return API_WRITE_LIGHTS_BAD;
    }

    for (i = 0; i < JsonParse_Count(&parse, 0) && count < MODEL_REST_ID_MAX; i++)
    {
        (void)JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item));
        lightId = 0;
        light = 0;

        if (ModelRestId_Parse(DcStr_Bounded(item, sizeof(item)), &lightId) && lightId != 0)
            light = ModelRestIds_ById(&model->lights, lightId);

        if (!light)
        {
            ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE,
                                  ApiWriteInner_Address("/groups/", id, "/lights", 0, address, sizeof(address)),
                                  " device, ", item, ", could not be added to group. Device does not exist.", "");
            isAll = 0;
            continue;
        }

        listed[count] = lightId;
        count++;

        if (!sink->addLight(lightId, group->address))
        {
            ApiWriteInner_Error(write, API_WRITE_ERR_DEVICE_GROUP_TABLE_FULL,
                                  ApiWriteInner_Address("/groups/", id, "/lights", item, address, sizeof(address)),
                                  " Could not add ", DC_TEXT_GET(light->name).text,
                                  " to group. Group capacity of the device is reached.", "");
        }
    }

    if (!isAll)
        return API_WRITE_LIGHTS_UNKNOWN;

    /* the lights it had and the list does not name */
    for (i = 0; i < model->lights.count; i++)
    {
        isListed = 0;

        for (j = 0; j < count; j++)
            isListed = isListed || listed[j] == model->lights.entries[i].id;

        if (!isListed && ModelRestId_HasGroup(&model->lights.entries[i], group->address))
            (void)sink->removeLight(model->lights.entries[i].id, group->address);
    }

    return API_WRITE_LIGHTS_DONE;
}

/* one key's success at /groups/<id>/<key>, its value as the body wrote it, of any length */
static void apiWriteGroupSuccess(ApiWrite *write, uint16_t id, const char *key, DcStr value)
{
    char address[API_WRITE_ADDRESS_MAX];

    ApiWriteInner_SuccessOf(write, ApiWriteInner_Address("/groups/", id, "", key, address, sizeof(address)), value,
                              0);
}

/* class (a Room's), name and hidden, every value checked first: 1, or 0 and the first fault alone */
static int apiWriteGroupSetChecked(ApiWrite *write, const ModelGroup *group, uint16_t id)
{
    char address[API_WRITE_ADDRESS_MAX];
    char parameter[API_WRITE_ADDRESS_MAX];
    DcStr at = ApiWriteInner_Address("/groups/", id, "", 0, address, sizeof(address));
    const JsonKey *key = JsonKeys_Find(&write->keys, "class");

    if (key && (!DcStr_EqualText(DC_TEXT_GET(group->type), "Room") || key->value != JSON_KEY_STRING ||
                key->text[0] == '\0'))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ",
                              key->text, ", for parameter, class", "");
        return 0;
    }

    key = JsonKeys_Find(&write->keys, "name");

    if (key && (key->value != JSON_KEY_STRING || DcStr_Trimmed(JsonKey_Text(key)).length > API_WRITE_GROUP_NAME_MAX))
    {
        (void)ApiWriteInner_Address("/groups/", id, "/name", 0, parameter, sizeof(parameter));
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, at, "invalid value, ", key->text,
                              ", for parameter, ", parameter);
        return 0;
    }

    key = JsonKeys_Find(&write->keys, "hidden");

    if (key && key->value != JSON_KEY_BOOL)
    {
        (void)ApiWriteInner_Address("/groups/", id, "/hidden", 0, parameter, sizeof(parameter));
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, at, "invalid value for parameter, ",
                              parameter, "", "");
        return 0;
    }

    return 1;
}

/* a list key of Phoscon's, multideviceids or lightsequence, set as text "a,b" and its success */
static void apiWriteGroupSetList(ApiWrite *write, const ModelGroup *group, uint16_t id, const char *name,
                                   ModelGroupField field)
{
    const JsonKey *key = JsonKeys_Find(&write->keys, name);
    char list[MODEL_GROUP_LIST_TEXT_MAX];

    if (key && apiWriteGroupListText(write, key->raw, list, sizeof(list)) &&
        write->in->sink->setGroupText(group->address, field, DcStr_Bounded(list, sizeof(list))))
        apiWriteGroupSuccess(write, id, name, key->raw);
}

int ApiWriteGroup_Set(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteSink *sink = write->in->sink;
    const ModelGroup *group = ModelGroups_ById(&write->in->state.model->groups, id);
    char address[API_WRITE_ADDRESS_MAX];
    ApiWriteLights lights;
    const JsonKey *key;

    if (!group)
        return 0;

    if (JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON,
                              ApiWriteInner_Address("/groups/", id, "", 0, address, sizeof(address)),
                              "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (!apiWriteGroupSetChecked(write, group, id))
        return 1;

    key = JsonKeys_Find(&write->keys, "class");

    if (key && sink->setGroupText(group->address, MODEL_GROUP_FIELD_CLASS, JsonKey_Text(key)))
        apiWriteGroupSuccess(write, id, "class", key->raw);

    key = JsonKeys_Find(&write->keys, "name");

    /* legacy's success tells the name trimmed, as it is set */
    if (key && sink->setGroupText(group->address, MODEL_GROUP_FIELD_NAME, DcStr_Trimmed(JsonKey_Text(key))))
        ApiWriteInner_SuccessText(write,
                                    ApiWriteInner_Address("/groups/", id, "/name", 0, address, sizeof(address)),
                                    DcStr_Trimmed(JsonKey_Text(key)));

    key = JsonKeys_Find(&write->keys, "hidden");

    if (key && sink->setGroupHidden(group->address, key->number != 0))
        apiWriteGroupSuccess(write, id, "hidden", key->raw);

    key = JsonKeys_Find(&write->keys, "lights");
    lights = API_WRITE_LIGHTS_DONE;

    if (key)
        lights = apiWriteGroupLights(write, group, id, key->raw);

    if (lights == API_WRITE_LIGHTS_BAD)
        write->status = 400;

    if (key && lights == API_WRITE_LIGHTS_DONE)
        apiWriteGroupSuccess(write, id, "lights", key->raw);

    apiWriteGroupSetList(write, group, id, "multideviceids", MODEL_GROUP_FIELD_MULTI_DEVICE_IDS);
    apiWriteGroupSetList(write, group, id, "lightsequence", MODEL_GROUP_FIELD_LIGHT_SEQUENCE);
    return 1;
}

int ApiWriteGroup_Delete(ApiWrite *write, uint16_t id)
{
    const ApiWriteInputs *in = write->in;
    const Model *model = in->state.model;
    const ApiWriteSink *sink = in->sink;
    const ModelGroup *group = ModelGroups_ById(&model->groups, id);

    if (!group || id == 0 || group->address == model->groups.allAddress)
        return 0;

    if (sink->deleteGroup(group->address) != DC_OK)
    {
        ApiWriteInner_Busy(write, DC_STR("/groups"));
        return 1;
    }

    ApiWriteInner_SuccessId(write, id);
    return 1;
}
