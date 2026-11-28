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
#include "api_write_inner.h"


static const ModelItem *apiWriteLightItem(const ApiWrite *write, const char *name)
{
    return Model_Value(write->in->state.model, Model_ObjectItem(write->in->state.model, &write->object, name));
}

/* the light's command of name, as the device layer has it for its sub-device */
static int apiWriteLightOffers(const ApiWrite *write, const char *name, DdfCommand *out)
{
    return Device_CommandOf(write->in->state.devices, write->object.device, write->object.resource, name, out);
}

static int64_t apiWriteLightNumber(const ApiWrite *write, const char *name, int64_t fallback)
{
    const ModelItem *item = apiWriteLightItem(write, name);

    if (!item || !item->isSet)
        return fallback;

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

/* the command after its key's success, which it remembers */
static void apiWriteLightCommand(ApiWrite *write, const char *name, const char *param, int64_t value)
{
    ApiWriteInner_Command(write, name, param, value);
    write->successes[write->commandCount - 1] = write->answerCount - 1;
}

/* bri's or ct's command of value, its parameter of the key's name, and the key's success */
static void apiWriteLightLevel(ApiWrite *write, uint16_t id, const char *key, int64_t value)
{
    char address[API_WRITE_ADDRESS_MAX];

    if (write->commandCount == API_WRITE_COMMANDS_MAX)
        return;

    ApiWriteInner_SuccessInt(write, apiWriteLightAddress(id, key, address, sizeof(address)), value);
    apiWriteLightCommand(write, key, key, value);
}

/* the on or the off command, and the success of on */
static void apiWriteLightSwitch(ApiWrite *write, uint16_t id, int isOn)
{
    char address[API_WRITE_ADDRESS_MAX];
    const char *name = "off";

    if (write->commandCount == API_WRITE_COMMANDS_MAX)
        return;

    if (isOn)
        name = "on";

    ApiWriteInner_SuccessBool(write, apiWriteLightAddress(id, "on", address, sizeof(address)), isOn);
    apiWriteLightCommand(write, name, 0, isOn);
}

/* transitiontime, a parameter of the light's last command when it takes one */
static void apiWriteLightTransition(ApiWrite *write, const DdfCommand *command, int hasTt, int64_t tt)
{
    int64_t min;
    int64_t max;

    if (hasTt && apiWriteLightParam(write, command, "transitiontime", &min, &max))
        ApiWriteInner_Transition(write, tt);
}

/* A key's verdict as legacy's parameter check gives it: 1 when it is good and does something,
   its errors in its place otherwise. */
static int apiWriteLightCheck(ApiWrite *write, uint16_t id, const JsonKey *key, int *hasCommand)
{
    char address[API_WRITE_ADDRESS_MAX];
    DdfCommand command;
    const char *name = key->name;
    DcStr at = apiWriteLightAddress(id, name, address, sizeof(address));
    int64_t max = UINT16_MAX;
    int isCommand = Dc_streq(name, "on") || Dc_streq(name, "bri") || Dc_streq(name, "ct");
    int isOffered = 0;

    if (Dc_streq(name, "on"))
        isOffered = apiWriteLightOffers(write, "on", &command) && apiWriteLightOffers(write, "off", &command);
    else if (isCommand)
        isOffered = apiWriteLightOffers(write, name, &command);

    if (Dc_streq(name, "colormode") && apiWriteLightItem(write, "state/colormode"))
    {
        ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE, at,
                              "parameter, colormode, is not modifiable.", "", "", "");
        return 0;
    }

    /* a key of legacy's that p4 has no command for yet is not available */
    if (!Dc_streq(name, "transitiontime") && !isOffered)
    {
        ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, at, "parameter, ", name,
                              ", not available", "");
        return 0;
    }

    if (isCommand)
        *hasCommand = 1;

    if (Dc_streq(name, "bri"))
        max = API_WRITE_BRI_MAX;

    if ((Dc_streq(name, "on") && key->value == JSON_KEY_BOOL) ||
        (!Dc_streq(name, "on") && key->value == JSON_KEY_NUMBER && key->isInteger && key->number >= 0 &&
         key->number <= (double)max))
        return 1;

    ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE, at, "invalid value, ", key->text, ", for parameter, ",
                          name);
    return 0;
}

/* a light state's keys, each checked and its error told, the good ones kept */
typedef struct ApiWriteLightKeys
{
    int hasCommand;
    int hasOn;
    int isTargetOn;
    int hasBri;
    int hasCt;
    int hasTt;
    int64_t tt;
} ApiWriteLightKeys;

static void apiWriteLightKeys(ApiWrite *write, uint16_t id, ApiWriteLightKeys *out)
{
    const JsonKey *key;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (!apiWriteLightCheck(write, id, key, &out->hasCommand))
            continue;

        if (Dc_streq(key->name, "on"))
        {
            out->hasOn = 1;
            out->isTargetOn = key->number != 0;
        }
        else if (Dc_streq(key->name, "bri"))
        {
            out->hasBri = 1;
        }
        else if (Dc_streq(key->name, "ct"))
        {
            out->hasCt = 1;
        }
        else
        {
            out->hasTt = 1;
            out->tt = ApiWriteInner_Clamp((int64_t)key->number, 0, API_WRITE_TT_MAX);
        }
    }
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
        ApiWriteInner_Error(write, API_WRITE_ERR_DEVICE_OFF,
                              apiWriteLightAddress(id, "bri", address, sizeof(address)),
                              "parameter, bri, is not modifiable. Device is set to off.", "", "", "");
        return;
    }

    if ((keys->hasOn && !keys->isTargetOn && keys->hasTt) ||
        !apiWriteLightOffers(write, "bri", &command))
        return;

    value = ApiWriteInner_Clamp((int64_t)JsonKeys_Find(&write->keys, "bri")->number, 0, API_WRITE_BRI_LEVEL_MAX);

    if (apiWriteLightParam(write, &command, "bri", &min, &max) == 1)
        value = ApiWriteInner_Clamp(value, min, max);

    apiWriteLightLevel(write, id, "bri", value);
    apiWriteLightTransition(write, &command, keys->hasTt, keys->tt);
}

/* ct's command, clamped to the light's own range as legacy's, then to the command's */
static void apiWriteLightCt(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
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

    apiWriteLightLevel(write, id, "ct", value);
    apiWriteLightTransition(write, &command, keys->hasTt, keys->tt);
}

/* the good keys' commands in /lights' order: on, bri, ct, off */
static void apiWriteLightCommands(ApiWrite *write, uint16_t id, const ApiWriteLightKeys *keys)
{
    int isOn = apiWriteLightNumber(write, "state/on", 0) != 0;

    if (keys->hasOn && keys->isTargetOn)
    {
        apiWriteLightSwitch(write, id, 1);
        isOn = 1;
    }

    if (keys->hasBri)
        apiWriteLightBri(write, id, keys, isOn);

    if (keys->hasCt)
        apiWriteLightCt(write, id, keys);

    if (keys->hasOn && !keys->isTargetOn)
        apiWriteLightSwitch(write, id, 0);
}

int ApiWriteLight_State(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    char stateText[API_WRITE_ADDRESS_MAX];
    DcStr state = apiWriteLightAddress(id, 0, stateText, sizeof(stateText));
    const ModelItem *reachable;
    ApiWriteLightKeys keys;
    uint32_t requestId = 0;
    uint32_t i;

    write->object.device = Model_ByRestId(in->state.model, MODEL_REST_KIND_LIGHTS, id, &write->object.resource);

    if (!write->object.device)
        return 0;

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

    if (!keys.hasCommand)
        ApiWriteInner_Error(write, API_WRITE_ERR_MISSING_PARAMETER, state, "missing parameter to set light state",
                              "", "", "");

    apiWriteLightCommands(write, id, &keys);

    /* every good key's command in one request; refused, each is legacy's bridge busy */
    if (write->commandCount > 0)
        requestId = in->sink->requestLight(write->object.device->ieee, write->object.resource, write->commands,
                                           write->commandCount);

    for (i = 0; write->commandCount > 0 && requestId == 0 && i < write->commandCount; i++)
        ApiWriteInner_BusyAt(write, write->successes[i]);

    return 1;
}
