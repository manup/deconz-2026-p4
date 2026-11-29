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
#include "json_write.h"
#include "pl.h"
#include "u_sstream_ex.h"
#include "api_write_inner.h"
#include "zcl_spec.h"

#define API_WRITE_SAT_MAX 254             /* a sat of a command at most, legacy's 255 lowered to it */
#define API_WRITE_XY_MAX 0.9961           /* legacy's highest x or y of a body taken */
#define API_WRITE_XY_SCALE 65535.0        /* x as the Color cluster's CurrentX, as legacy scales it */
#define API_WRITE_LOOP_SPEED 25           /* legacy's colour loop speed when none is given */
#define API_WRITE_BRI_FROM_OFF 2          /* a light that moves with on/off switched on at it, legacy's */
#define API_WRITE_SELECT_S 2              /* alert select's identify time: Hue lights take no 1 */
#define API_WRITE_LSELECT_S 15            /* lselect's, the Hue bridge's */
#define API_WRITE_XY_TEXT_MAX 48          /* [x,y], each of a few decimals */

/* legacy's RStateAlertValuesTriggerEffect, each an identify's time or a Trigger Effect's id */
static const struct
{
    const char *name;
    int isEffect;
    uint8_t value;
} s_alerts[] = {
    { "none", 0, 0 },        { "select", 0, API_WRITE_SELECT_S }, { "lselect", 0, API_WRITE_LSELECT_S },
    { "blink", 1, ZCL_IDENTIFY_EFFECT_BLINK },
    { "breathe", 1, ZCL_IDENTIFY_EFFECT_BREATHE },
    { "okay", 1, ZCL_IDENTIFY_EFFECT_OKAY },
    { "channelchange", 1, ZCL_IDENTIFY_EFFECT_CHANNEL_CHANGE },
    { "finish", 1, ZCL_IDENTIFY_EFFECT_FINISH },
    { "stop", 1, ZCL_IDENTIFY_EFFECT_STOP }
};

static const ModelItem *apiWriteLightItem(const ApiWrite *write, const char *name)
{
    return Model_Value(write->in->state.model, Model_ObjectItem(write->in->state.model, &write->object, name));
}

/* the light's command of name, as the device layer has it for its sub-device */
static int apiWriteLightOffers(const ApiWrite *write, const char *name, DdfCommand *out)
{
    return Device_CommandOf(write->in->state.devices, write->object.device, write->object.resource, name, out);
}

static int apiWriteLightHas(const ApiWrite *write, const char *name)
{
    DdfCommand command;

    return apiWriteLightOffers(write, name, &command);
}

static int64_t apiWriteLightNumber(const ApiWrite *write, const char *name, int64_t fallback)
{
    const ModelItem *item = apiWriteLightItem(write, name);

    if (!item || !item->isSet)
        return fallback;

    return item->number;
}

/* the item of name as it is to be, which a step's command runs from: the target of its newest
   open request, else what the light said */
static int64_t apiWriteLightToBe(const ApiWrite *write, const char *name)
{
    const ModelItem *item = Device_ItemToBe(write->in->state.devices, write->object.device, write->object.resource,
                                            apiWriteLightItem(write, name));

    if (!item || !item->isSet)
        return 0;

    return item->number;
}

/* The command's parameter of name: 1 and its range in *min, *max when it has one, 2 when it has
   none; 0 for no such parameter. */
static int apiWriteLightParam(const ApiWrite *write, const DdfCommand *command, const char *name, int64_t *min,
                                int64_t *max)
{
    uint32_t i;

    for (i = 0; i < command->paramCount; i++)
    {
        if (!Dc_streq(DcAtoms_Text(write->in->state.model->atoms, command->params[i].name).text, name))
            continue;

        *min = command->params[i].rangeMin;
        *max = command->params[i].rangeMax;

        if (command->params[i].hasRange)
            return 1;

        return 2;
    }

    return 0;
}

static DcStr apiWriteLightAddress(uint16_t id, const char *key, char *out, uint32_t cap)
{
    return ApiWriteInner_Address("/lights/", id, "/state", key, out, cap);
}

/* a key's error of legacy's description "parameter, <key>, is not modifiable. <why>" */
static void apiWriteLightNotModifiable(ApiWrite *write, uint16_t id, uint32_t type, const char *key, const char *why)
{
    char address[API_WRITE_ADDRESS_MAX];

    ApiWriteInner_Error(write, type, apiWriteLightAddress(id, key, address, sizeof(address)), "parameter, ", key,
                          ", is not modifiable. ", why);
}

static void apiWriteLightBusy(ApiWrite *write, uint16_t id, const char *key)
{
    char address[API_WRITE_ADDRESS_MAX];

    ApiWriteInner_Error(write, API_WRITE_ERR_INTERNAL, apiWriteLightAddress(id, key, address, sizeof(address)),
                          API_WRITE_BUSY_TEXT, "", "", "");
}

/* transitiontime, a parameter of the light's last command when it takes one */
static void apiWriteLightTransition(ApiWrite *write, const char *name, int hasTt, int64_t tt)
{
    DdfCommand command;
    int64_t min;
    int64_t max;

    if (hasTt && apiWriteLightOffers(write, name, &command) &&
        apiWriteLightParam(write, &command, "transitiontime", &min, &max))
        ApiWriteInner_Transition(write, tt);
}

/* a light state's keys, each checked and its error told, the good ones kept */
typedef struct ApiWriteLightKeys
{
    int hasCommand;
    int hasOn;
    int isTargetOn;
    int hasBri;
    int hasBriInc;
    int64_t briInc;
    int hasWrap;
    int isWrap;
    int hasXy;
    double x;
    double y;
    int hasCt;
    int hasCtInc;
    int64_t ctInc;
    int hasHue;
    int64_t hue;
    int hasSat;
    int64_t sat;
    const char *effect;             /* "none", "colorloop" or none given */
    int hasSpeed;
    int64_t speed;
    int alert;                      /* its index in s_alerts, -1 none */
    int hasTt;
    int64_t tt;
} ApiWriteLightKeys;

/* the key's whole number in min to max, as legacy's toInt or toUInt of a JSON number takes it */
static int apiWriteLightWhole(const JsonKey *key, double min, double max)
{
    return key->value == JSON_KEY_NUMBER && key->isInteger && key->number >= min && key->number <= max;
}

/* xy: a list of two numbers; 1 with *out's in 0 to 1, legacy's own error when out of it, 0
   when no such list */
static int apiWriteLightXy(ApiWrite *write, uint16_t id, const JsonKey *key, ApiWriteLightKeys *out)
{
    char address[API_WRITE_ADDRESS_MAX];
    char text[JSON_KEY_TEXT_MAX];
    JsonParseToken tokens[8];
    JsonParse json;
    U_SStream ss;
    DcStr raw[2];
    double value[2];
    uint32_t used;
    uint32_t i;

    if (JsonParse_Document(&json, key->raw.text, key->raw.length, tokens, 8) != DC_OK ||
        !JsonParse_IsArray(&json, 0) || JsonParse_Count(&json, 0) < 2)
        return 0;

    for (i = 0; i < 2; i++)
    {
        raw[i] = JsonParse_Raw(&json, JsonParse_Element(&json, 0, i));

        if (!JsonParse_IsPrimitive(&json, JsonParse_Element(&json, 0, i)) ||
            Pl_ParseDecimal(raw[i].text, raw[i].length, &value[i], &used) != DC_OK || used != raw[i].length)
            return 0;
    }

    if (value[0] < 0.0 || value[0] > 1.0 || value[1] < 0.0 || value[1] > 1.0)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_char(&ss, '[');
        U_sstream_put_strn(&ss, raw[0].text, raw[0].length);
        U_sstream_put_char(&ss, ',');
        U_sstream_put_strn(&ss, raw[1].text, raw[1].length);
        U_sstream_put_char(&ss, ']');
        ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE, apiWriteLightAddress(id, "xy", address, sizeof(address)),
                              "invalid value, ", text, ", for parameter, xy", "");
        return 1;
    }

    for (i = 0; i < 2; i++)
    {
        if (value[i] > API_WRITE_XY_MAX)
            value[i] = API_WRITE_XY_MAX;
    }

    out->hasXy = 1;
    out->x = value[0];
    out->y = value[1];
    return 1;
}

static int apiWriteLightAlert(const char *text)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_alerts) / sizeof(s_alerts[0]); i++)
    {
        if (Dc_streq(s_alerts[i].name, text))
            return (int)i;
    }

    return -1;
}

/* the command a key of legacy's needs the light to be offered; 0 for a key every light takes */
static const char *apiWriteLightNeeds(const char *name)
{
    static const struct
    {
        const char *key;
        const char *command;
    } needs[] = {
        { "bri", "bri" },     { "bri_inc", "bri/step" }, { "xy", "xy" },       { "ct", "ct" },
        { "ct_inc", "ct/step" }, { "hue", "hue" },     { "sat", "sat" },     { "effect", "colorloop" },
        { "colorloopspeed", "colorloop" }, { "alert", "identify" }
    };
    uint32_t i;

    for (i = 0; i < sizeof(needs) / sizeof(needs[0]); i++)
    {
        if (Dc_streq(needs[i].key, name))
            return needs[i].command;
    }

    return 0;
}

/* A key's verdict as legacy's parameter check gives it: its value kept in *out when it is
   good, its error in its place otherwise. */
static void apiWriteLightCheck(ApiWrite *write, uint16_t id, const JsonKey *key, ApiWriteLightKeys *out)
{
    char address[API_WRITE_ADDRESS_MAX];
    const char *name = key->name;
    const char *needs = apiWriteLightNeeds(name);
    DcStr at = apiWriteLightAddress(id, name, address, sizeof(address));
    int isTaken = Dc_streq(name, "transitiontime") || Dc_streq(name, "wrap");
    int isGood = 0;

    if (Dc_streq(name, "on"))
        isTaken = apiWriteLightHas(write, "on") && apiWriteLightHas(write, "off");
    else if (needs)
        isTaken = apiWriteLightHas(write, needs);

    if (Dc_streq(name, "colormode") && apiWriteLightItem(write, "state/colormode"))
    {
        ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE, at,
                              "parameter, colormode, is not modifiable.", "", "", "");
        return;
    }

    /* a key of legacy's that p4 has no command for yet is not available */
    if (!isTaken)
    {
        ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, at, "parameter, ", name,
                              ", not available", "");
        return;
    }

    /* every key that is no parameter of another's asks for a command, good or not */
    if (!Dc_streq(name, "transitiontime") && !Dc_streq(name, "wrap") && !Dc_streq(name, "colorloopspeed"))
        out->hasCommand = 1;

    if (Dc_streq(name, "on") && key->value == JSON_KEY_BOOL)
    {
        isGood = 1;
        out->hasOn = 1;
        out->isTargetOn = key->number != 0;
    }
    else if (Dc_streq(name, "bri") && apiWriteLightWhole(key, 0, API_WRITE_BRI_MAX))
    {
        isGood = 1;
        out->hasBri = 1;
    }
    else if (Dc_streq(name, "bri_inc") && apiWriteLightWhole(key, -API_WRITE_BRI_MAX, API_WRITE_BRI_MAX))
    {
        isGood = 1;
        out->hasBriInc = 1;
        out->briInc = ApiWriteInner_Clamp((int64_t)key->number, -API_WRITE_BRI_LEVEL_MAX, API_WRITE_BRI_LEVEL_MAX);
    }
    else if (Dc_streq(name, "xy"))
    {
        isGood = apiWriteLightXy(write, id, key, out);
    }
    else if (Dc_streq(name, "ct") && apiWriteLightWhole(key, 0, UINT16_MAX))
    {
        isGood = 1;
        out->hasCt = 1;
    }
    else if (Dc_streq(name, "ct_inc") && apiWriteLightWhole(key, -UINT16_MAX, UINT16_MAX))
    {
        isGood = 1;
        out->hasCtInc = 1;
        out->ctInc = (int64_t)key->number;
    }
    else if (Dc_streq(name, "hue") && apiWriteLightWhole(key, 0, UINT16_MAX))
    {
        isGood = 1;
        out->hasHue = 1;
        out->hue = (int64_t)key->number;
    }
    else if (Dc_streq(name, "sat") && apiWriteLightWhole(key, 0, API_WRITE_BRI_MAX))
    {
        isGood = 1;
        out->hasSat = 1;
        out->sat = ApiWriteInner_Clamp((int64_t)key->number, 0, API_WRITE_SAT_MAX);
    }
    else if (Dc_streq(name, "effect") && key->value == JSON_KEY_STRING &&
             (Dc_streq(key->text, "none") || Dc_streq(key->text, "colorloop")))
    {
        isGood = 1;
        out->effect = "colorloop";

        if (Dc_streq(key->text, "none"))
            out->effect = "none";
    }
    else if (Dc_streq(name, "colorloopspeed") && apiWriteLightWhole(key, 0, UINT16_MAX))
    {
        isGood = 1;
        out->hasSpeed = 1;
        out->speed = ApiWriteInner_Clamp((int64_t)key->number, 1, UINT16_MAX);
    }
    else if (Dc_streq(name, "alert") && key->value == JSON_KEY_STRING && apiWriteLightAlert(key->text) >= 0)
    {
        isGood = 1;
        out->alert = apiWriteLightAlert(key->text);
    }
    else if (Dc_streq(name, "wrap") && key->value == JSON_KEY_BOOL)
    {
        isGood = 1;
        out->hasWrap = 1;
        out->isWrap = key->number != 0;
    }
    else if (Dc_streq(name, "transitiontime") && apiWriteLightWhole(key, 0, UINT16_MAX))
    {
        isGood = 1;
        out->hasTt = 1;
        out->tt = ApiWriteInner_Clamp((int64_t)key->number, 0, API_WRITE_TT_MAX);
    }

    if (!isGood)
        ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE, at, "invalid value, ", key->text,
                              ", for parameter, ", name);
}

static void apiWriteLightKeys(ApiWrite *write, uint16_t id, ApiWriteLightKeys *out)
{
    char address[API_WRITE_ADDRESS_MAX];
    DcStr state = apiWriteLightAddress(id, 0, address, sizeof(address));
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));
    out->alert = -1;
    out->speed = API_WRITE_LOOP_SPEED;

    for (i = 0; i < write->keys.count; i++)
        apiWriteLightCheck(write, id, &write->keys.keys[i], out);

    if (out->hasWrap && !out->hasBriInc)
        ApiWriteInner_Error(write, API_WRITE_ERR_MISSING_PARAMETER, state, "missing parameter, bri_inc, for parameter, wrap",
                              "", "", "");

    if (out->hasSpeed && (!out->effect || !Dc_streq(out->effect, "colorloop")))
        ApiWriteInner_Error(write, API_WRITE_ERR_MISSING_PARAMETER, state,
                              "missing parameter, effect, for parameter, colorloopspeed", "", "", "");

    if (!out->hasCommand)
        ApiWriteInner_Error(write, API_WRITE_ERR_MISSING_PARAMETER, state, "missing parameter to set light state", "",
                              "", "");
}

/* bri's command, legacy's 255 as 254 and below the command's range its least; refused while the
   light is off unless its config/bri/execute_if_off says */
static void apiWriteLightBri(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys, int isOn)
{
    char address[API_WRITE_ADDRESS_MAX];
    DdfCommand command;
    int64_t value;
    int64_t min;
    int64_t max;

    if (!isOn && apiWriteLightNumber(write, "config/bri/execute_if_off", 0) == 0)
    {
        apiWriteLightNotModifiable(write, id, API_WRITE_ERR_DEVICE_OFF, "bri", "Device is set to off.");
        return;
    }

    if ((keys->hasOn && !keys->isTargetOn && keys->hasTt) || !apiWriteLightOffers(write, "bri", &command))
        return;

    value = ApiWriteInner_Clamp((int64_t)JsonKeys_Find(&write->keys, "bri")->number, 0, API_WRITE_BRI_LEVEL_MAX);

    if (apiWriteLightParam(write, &command, "bri", &min, &max) == 1)
        value = ApiWriteInner_Clamp(value, min, max);

    ApiWriteInner_SuccessInt(write, apiWriteLightAddress(id, "bri", address, sizeof(address)), value);
    ApiWriteInner_Command(write, "bri", "bri", value);
    apiWriteLightTransition(write, "bri", keys->hasTt, keys->tt);
}

/* bri_inc's step from the brightness as it is to be, wrapped round when asked; its success the
   brightness it gives, at state/bri as legacy's; a step of 0 stops a move */
static void apiWriteLightBriInc(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys, int isOn)
{
    char address[API_WRITE_ADDRESS_MAX];
    int64_t bri = apiWriteLightToBe(write, "state/bri");
    int64_t step = keys->briInc;

    if (keys->isWrap && bri + step < 1)
        step += API_WRITE_BRI_LEVEL_MAX;
    else if (keys->isWrap && bri + step > API_WRITE_BRI_LEVEL_MAX)
        step -= API_WRITE_BRI_LEVEL_MAX;

    if (!isOn && apiWriteLightNumber(write, "config/bri/execute_if_off", 0) == 0)
    {
        apiWriteLightNotModifiable(write, id, API_WRITE_ERR_DEVICE_OFF, "bri_inc", "Device is set to off.");
        return;
    }

    if (step == 0 && !apiWriteLightHas(write, "bri/stop"))
    {
        apiWriteLightBusy(write, id, "bri_inc");
        return;
    }

    ApiWriteInner_SuccessInt(write, apiWriteLightAddress(id, "bri", address, sizeof(address)),
                             ApiWriteInner_Clamp(bri + step, 0, API_WRITE_BRI_LEVEL_MAX));

    if (step == 0)
    {
        ApiWriteInner_Command(write, "bri/stop", 0, 0);
        return;
    }

    ApiWriteInner_Command(write, "bri/step", "step", step);
    apiWriteLightTransition(write, "bri/step", keys->hasTt, keys->tt);
}

/* a colour's key refused while the light is off, unless its config/color/execute_if_off says,
   or while its colour loop runs: legacy's two errors */
static int apiWriteLightColorRefused(ApiWrite *write, uint16_t id, const char *key, int isOn, int isLoop)
{
    if (!isOn && apiWriteLightNumber(write, "config/color/execute_if_off", 0) == 0)
    {
        apiWriteLightNotModifiable(write, id, API_WRITE_ERR_DEVICE_OFF, key, "Device is set to off.");
        return 1;
    }

    if (isLoop)
    {
        apiWriteLightNotModifiable(write, id, API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE, key, "Colorloop is active.");
        return 1;
    }

    return 0;
}

/* x or y as CurrentX, as legacy's addTaskSetXyColor: scaled, cut, within 1 to 65279 */
static int64_t apiWriteLightXyLevel(double value)
{
    return ApiWriteInner_Clamp((int64_t)(value * API_WRITE_XY_SCALE), 1, ZCL_COLOR_XY_MAX);
}

static void apiWriteLightXyCommand(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
    char address[API_WRITE_ADDRESS_MAX];
    char text[API_WRITE_XY_TEXT_MAX];
    U_SStream ss;
    uint32_t length;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_char(&ss, '[');
    length = JsonWrite_DoubleText(keys->x, &text[U_sstream_pos(&ss)], sizeof(text) - U_sstream_pos(&ss));
    ss.pos += length;
    U_sstream_put_char(&ss, ',');
    length = JsonWrite_DoubleText(keys->y, &text[U_sstream_pos(&ss)], sizeof(text) - U_sstream_pos(&ss));
    ss.pos += length;
    U_sstream_put_char(&ss, ']');
    ApiWriteInner_Success(write, apiWriteLightAddress(id, "xy", address, sizeof(address)),
                          DcStr_Make(text, U_sstream_pos(&ss)), 0);
    ApiWriteInner_Command(write, "xy", "x", apiWriteLightXyLevel(keys->x));
    ApiWriteInner_Param(write, "y", Js_Number((double)apiWriteLightXyLevel(keys->y)));
    apiWriteLightTransition(write, "xy", keys->hasTt, keys->tt);
}

/* ct's command, clamped to the light's own range as legacy's, then to the command's */
static void apiWriteLightCt(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
    char address[API_WRITE_ADDRESS_MAX];
    DdfCommand command;
    int64_t value;
    int64_t min;
    int64_t max;

    if (!apiWriteLightOffers(write, "ct", &command))
        return;

    value = (int64_t)JsonKeys_Find(&write->keys, "ct")->number;
    min = apiWriteLightNumber(write, "cap/color/ct/min", 0);
    max = apiWriteLightNumber(write, "cap/color/ct/max", 0);

    if (min < API_WRITE_CT_MIN_CREDIBLE && value < min)
        value = min;
    else if (max > min && value > max)
        value = max;

    if (apiWriteLightParam(write, &command, "ct", &min, &max) == 1)
        value = ApiWriteInner_Clamp(value, min, max);

    ApiWriteInner_SuccessInt(write, apiWriteLightAddress(id, "ct", address, sizeof(address)), value);
    ApiWriteInner_Command(write, "ct", "ct", value);
    apiWriteLightTransition(write, "ct", keys->hasTt, keys->tt);
}

/* ct_inc's step; its success the colour temperature it gives, at state/ct as legacy's, within
   0 to 0xfeff and then the light's range; a step of 0 stops a move */
static void apiWriteLightCtInc(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
    char address[API_WRITE_ADDRESS_MAX];
    int64_t min = apiWriteLightNumber(write, "cap/color/ct/min", 0);
    int64_t max = apiWriteLightNumber(write, "cap/color/ct/max", 0);
    int64_t ct = ApiWriteInner_Clamp(apiWriteLightToBe(write, "state/ct") + keys->ctInc, 0, ZCL_COLOR_TEMPERATURE_MAX);

    if (min < API_WRITE_CT_MIN_CREDIBLE && ct < min)
        ct = min;
    else if (max > min && ct > max)
        ct = max;

    if (keys->ctInc == 0 && !apiWriteLightHas(write, "ct/stop"))
    {
        apiWriteLightBusy(write, id, "ct_inc");
        return;
    }

    ApiWriteInner_SuccessInt(write, apiWriteLightAddress(id, "ct", address, sizeof(address)), ct);

    if (keys->ctInc == 0)
    {
        ApiWriteInner_Command(write, "ct/stop", 0, 0);
        return;
    }

    ApiWriteInner_Command(write, "ct/step", "step", keys->ctInc);
    apiWriteLightTransition(write, "ct/step", keys->hasTt, keys->tt);
}

/* hue alone Enhanced Move to Hue, sat alone Move to Saturation, both Move to Hue and Saturation of
   the hue's upper eight bits, as legacy's; a success each */
static void apiWriteLightHs(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
    char address[API_WRITE_ADDRESS_MAX];
    const char *name = "hs";

    if (!keys->hasSat)
        name = "hue";
    else if (!keys->hasHue)
        name = "sat";

    if (!apiWriteLightHas(write, name))
    {
        if (keys->hasHue)
            apiWriteLightBusy(write, id, "hue");

        if (keys->hasSat)
            apiWriteLightBusy(write, id, "sat");

        return;
    }

    if (keys->hasHue)
        ApiWriteInner_SuccessInt(write, apiWriteLightAddress(id, "hue", address, sizeof(address)), keys->hue);

    if (keys->hasSat)
        ApiWriteInner_SuccessInt(write, apiWriteLightAddress(id, "sat", address, sizeof(address)), keys->sat);

    if (!keys->hasSat)
    {
        ApiWriteInner_Command(write, "hue", "hue", keys->hue);
    }
    else if (!keys->hasHue)
    {
        ApiWriteInner_Command(write, "sat", "sat", keys->sat);
    }
    else
    {
        ApiWriteInner_Command(write, "hs", "hue", keys->hue / 256);
        ApiWriteInner_Param(write, "sat", Js_Number((double)keys->sat));
    }

    apiWriteLightTransition(write, name, keys->hasTt, keys->tt);
}

/* the colour loop started or stopped; legacy's speed is of eight bits */
static void apiWriteLightLoop(ApiWrite *write, int isActive, int64_t speed)
{
    ApiWriteInner_Command(write, "colorloop", "speed", speed & 0xff);
    ApiWriteInner_Param(write, "active", Js_Bool(isActive));
}

/* one colour, xy before ct before ct_inc before hue and sat, as legacy's */
static void apiWriteLightColor(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys, int isOn, int isLoop)
{
    if (keys->hasXy)
    {
        if (!apiWriteLightColorRefused(write, id, "xy", isOn, isLoop))
            apiWriteLightXyCommand(write, id, keys);
    }
    else if (keys->hasCt)
    {
        if (!apiWriteLightColorRefused(write, id, "ct", isOn, isLoop))
            apiWriteLightCt(write, id, keys);
    }
    else if (keys->hasCtInc)
    {
        if (!apiWriteLightColorRefused(write, id, "ct_inc", isOn, isLoop))
            apiWriteLightCtInc(write, id, keys);
    }
    else if (keys->hasHue || keys->hasSat)
    {
        if (!keys->hasHue || !apiWriteLightColorRefused(write, id, "hue", isOn, isLoop))
        {
            if (!keys->hasSat || !apiWriteLightColorRefused(write, id, "sat", isOn, isLoop))
                apiWriteLightHs(write, id, keys);
        }
        else if (keys->hasSat)
        {
            (void)apiWriteLightColorRefused(write, id, "sat", isOn, isLoop);
        }
    }
}

/* effect none or colorloop: the loop stopped or started where the light can loop, legacy's
   enhanced hue and colour loop capabilities; 1 when its command is asked, which alone changes
   whether the loop runs, as legacy's setColorLoopActive */
static int apiWriteLightEffect(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys, int isOn, int isLoopOn)
{
    char address[API_WRITE_ADDRESS_MAX];
    int64_t caps = apiWriteLightNumber(write, "cap/color/capabilities", 0);
    int canLoop = (caps & (ZCL_COLOR_CAPABILITY_ENHANCED_HUE | ZCL_COLOR_CAPABILITY_COLOR_LOOP)) ==
                  (ZCL_COLOR_CAPABILITY_ENHANCED_HUE | ZCL_COLOR_CAPABILITY_COLOR_LOOP);

    if (!isOn && apiWriteLightNumber(write, "config/color/execute_if_off", 0) == 0)
    {
        apiWriteLightNotModifiable(write, id, API_WRITE_ERR_DEVICE_OFF, "effect", "Device is set to off.");
        return 0;
    }

    /* none of a light without the loop capability is a success with nothing sent */
    if ((isLoopOn || (caps & ZCL_COLOR_CAPABILITY_COLOR_LOOP)) && !canLoop)
    {
        apiWriteLightBusy(write, id, "effect");
        return 0;
    }

    ApiWriteInner_SuccessText(write, apiWriteLightAddress(id, "effect", address, sizeof(address)),
                              DcStr_Bounded(keys->effect, 16));

    if (!canLoop)
        return 0;

    apiWriteLightLoop(write, isLoopOn, keys->speed);
    return 1;
}

/* alert: an identify for a time, or a Trigger Effect; nothing to verify, as legacy's state.alert
   is written only */
static void apiWriteLightAlertCommand(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
    char address[API_WRITE_ADDRESS_MAX];
    const char *name = "identify";

    if (s_alerts[keys->alert].isEffect)
        name = "identify/effect";

    if (!apiWriteLightHas(write, name))
    {
        apiWriteLightBusy(write, id, "alert");
        return;
    }

    ApiWriteInner_SuccessText(write, apiWriteLightAddress(id, "alert", address, sizeof(address)),
                              DcStr_Bounded(s_alerts[keys->alert].name, 16));

    if (s_alerts[keys->alert].isEffect)
        ApiWriteInner_Command(write, name, "effect", s_alerts[keys->alert].value);
    else
        ApiWriteInner_Command(write, name, "time", s_alerts[keys->alert].value);
}

/* the on or the off command, and its success, as legacy's: a light off that moves with on/off
   and is given a brightness is switched on at its least, 2 at once, for bri to rise from;
   one that switches off with an effect is given Off with Effect */
static void apiWriteLightSwitch(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys, int isOn, int wasOn)
{
    char address[API_WRITE_ADDRESS_MAX];

    ApiWriteInner_SuccessBool(write, apiWriteLightAddress(id, "on", address, sizeof(address)), isOn);

    if (isOn && keys->hasBri && !wasOn && apiWriteLightNumber(write, "cap/bri/move_with_onoff", 0) != 0 &&
        apiWriteLightHas(write, "bri/on"))
    {
        ApiWriteInner_Command(write, "bri/on", "bri", API_WRITE_BRI_FROM_OFF);
        ApiWriteInner_Transition(write, 0);
    }
    else if (isOn)
    {
        ApiWriteInner_Command(write, "on", 0, 0);
    }
    else if (apiWriteLightNumber(write, "cap/on/off_with_effect", 0) != 0 && apiWriteLightHas(write, "off/effect"))
    {
        ApiWriteInner_Command(write, "off/effect", 0, 0);
    }
    else
    {
        ApiWriteInner_Command(write, "off", 0, 0);
    }
}

/* a success made busy at its key's address: bri_inc's and ct_inc's are at state/bri and
   state/ct, their busy at their own, as legacy's */
static void apiWriteLightBusyAt(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys, uint32_t index)
{
    ApiWriteAnswer *answer = &write->answers[index];
    char address[API_WRITE_ADDRESS_MAX];
    const char *key = 0;

    if (keys->hasBriInc && !keys->hasBri &&
        Dc_streq(answer->address, apiWriteLightAddress(id, "bri", address, sizeof(address)).text))
        key = "bri_inc";
    else if (keys->hasCtInc && !keys->hasXy && !keys->hasCt &&
             Dc_streq(answer->address, apiWriteLightAddress(id, "ct", address, sizeof(address)).text))
        key = "ct_inc";

    ApiWriteInner_BusyAt(write, index);

    if (key)
        (void)apiWriteLightAddress(id, key, answer->address, sizeof(answer->address));
}

/* The good keys' commands in legacy's order: on, bri or bri_inc, effect none, a colour, effect
   colorloop, alert, off. */
static void apiWriteLightCommands(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
    const ModelItem *effect = apiWriteLightItem(write, "state/effect");
    char text[MODEL_ITEM_TEXT_MAX];
    int isOn = apiWriteLightNumber(write, "state/on", 0) != 0;
    int isLoop = effect && effect->isSet && ModelItem_Text(effect, text, sizeof(text)) > 0 &&
                 Dc_streq(text, "colorloop");

    if (keys->hasOn && keys->isTargetOn)
    {
        apiWriteLightSwitch(write, id, keys, 1, isOn);
        isOn = 1;
    }

    if (keys->hasBri)
        apiWriteLightBri(write, id, keys, isOn);
    else if (keys->hasBriInc)
        apiWriteLightBriInc(write, id, keys, isOn);

    if (keys->effect && Dc_streq(keys->effect, "none") && apiWriteLightEffect(write, id, keys, isOn, 0))
        isLoop = 0;

    apiWriteLightColor(write, id, keys, isOn, isLoop);

    if (keys->effect && Dc_streq(keys->effect, "colorloop") && apiWriteLightEffect(write, id, keys, isOn, 1))
        isLoop = 1;

    if (keys->alert >= 0)
        apiWriteLightAlertCommand(write, id, keys);

    if (keys->hasOn && !keys->isTargetOn)
    {
        /* a running loop stopped before the off, as legacy's */
        if (isLoop && apiWriteLightHas(write, "colorloop"))
            apiWriteLightLoop(write, 0, keys->speed);

        apiWriteLightSwitch(write, id, keys, 0, isOn);
    }
}

int ApiWriteLight_State(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    char stateText[API_WRITE_ADDRESS_MAX];
    char lightText[API_WRITE_ADDRESS_MAX];
    DcStr state = apiWriteLightAddress(id, 0, stateText, sizeof(stateText));
    DcStr light = ApiWriteInner_Address("/lights/", id, "", 0, lightText, sizeof(lightText));
    const ModelItem *reachable;
    ApiWriteLightKeys keys;
    uint32_t requestId = 0;
    uint32_t i;

    write->object.device = Model_ByRestId(in->state.model, MODEL_REST_KIND_LIGHTS, id, &write->object.resource);

    /* no such light: legacy's not available, of the light's address */
    if (!write->object.device)
    {
        ApiWriteInner_Fault(write, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, light, "resource, ", lightText,
                            ", not available", "");
        return 1;
    }

    reachable = apiWriteLightItem(write, "state/reachable");

    if (write->object.device->isUnreachable || (reachable && reachable->isSet && reachable->number == 0))
    {
        ApiWriteInner_Error(write, API_WRITE_ERR_DEVICE_NOT_REACHABLE, state, "resource, ", stateText,
                              ", is not modifiable. Device is not reachable.", "");
        return 1;
    }

    if (JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, state, "body contains invalid JSON", "", "",
                              "");
        return 1;
    }

    apiWriteLightKeys(write, id, &keys);
    apiWriteLightCommands(write, id, &keys);

    /* every good key's command in one request; refused, or a pool full, each success is legacy's
       bridge busy */
    if (write->commandCount > 0 && !write->isFull)
        requestId = in->sink->requestLight(write->object.device->ieee, write->object.resource, write->commands,
                                           write->commandCount);

    for (i = 0; write->commandCount > 0 && requestId == 0 && i < write->answerCount; i++)
    {
        if (write->answers[i].kind == API_WRITE_ANSWER_SUCCESS)
            apiWriteLightBusyAt(write, id, &keys, i);
    }

    return 1;
}
