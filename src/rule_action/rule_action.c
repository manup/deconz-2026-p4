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
#include "u_sstream_ex.h"
#include "rule_action.h"

#define RULE_ACTION_UINT16_MAX 0xffff

/* legacy's errorToMap types this module answers with */
#define RULE_ACTION_ERR_MISSING_PARAMETER 5
#define RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE 6
#define RULE_ACTION_ERR_INVALID_VALUE 7
#define RULE_ACTION_ERR_PARAMETER_NOT_MODIFIABLE 8
#define RULE_ACTION_ERR_DEVICE_OFF 201
#define RULE_ACTION_ERR_DEVICE_NOT_REACHABLE 202
#define RULE_ACTION_ERR_INTERNAL 901

/* the digits of text from *at to its next '/' or end, an id, as REST's routes read one: no
   leading zero but 0 alone, legacy's ids being compared as text; 0 for none, or one too large */
static int ruleActionId(DcStr text, uint32_t *at, uint16_t *id)
{
    uint32_t value = 0;
    uint32_t start = *at;

    for (; *at < text.length && text.text[*at] >= '0' && text.text[*at] <= '9' && value <= 0xffff; (*at)++)
        value = value * 10 + (uint32_t)(text.text[*at] - '0');

    if (*at == start || value > 0xffff || (*at < text.length && text.text[*at] != '/') ||
        (text.text[start] == '0' && *at - start > 1))
        return 0;

    *id = (uint16_t)value;
    return 1;
}

RuleActionKind RuleAction_Kind(DcStr address, DcStr method, uint16_t *id)
{
    DcStr rest = address;
    DcStr part;
    uint32_t at = 0;

    *id = 0;

    if (!DcStr_EqualText(method, "PUT"))
        return RULE_ACTION_OTHER;

    /* legacy's /api/<key> before the resource, as a schedule's command and a rule's action carry it */
    if (DcStr_StartsWith(rest, DC_STR("/api/")))
    {
        rest = DcStr_Make(rest.text + 5, rest.length - 5);
        (void)DcStr_Split(&rest, '/', &part);

        if (rest.text == 0 || part.length == 0)
            return RULE_ACTION_OTHER;

        /* the resource's path again with its slash */
        rest = DcStr_Make(part.text + part.length, rest.length + 1);
    }

    if (DcStr_StartsWith(rest, DC_STR("/lights/")))
    {
        rest = DcStr_Make(rest.text + 8, rest.length - 8);

        if (ruleActionId(rest, &at, id) && *id != 0 &&
            DcStr_EqualText(DcStr_Make(rest.text + at, rest.length - at), "/state"))
            return RULE_ACTION_LIGHT_STATE;
    }
    else if (DcStr_StartsWith(rest, DC_STR("/groups/")))
    {
        rest = DcStr_Make(rest.text + 8, rest.length - 8);

        if (ruleActionId(rest, &at, id) && DcStr_EqualText(DcStr_Make(rest.text + at, rest.length - at), "/action"))
            return RULE_ACTION_GROUP;
    }

    *id = 0;
    return RULE_ACTION_OTHER;
}

static RuleActionAnswer *ruleActionAnswer(RuleActionWrite *write, int isError, const char *key)
{
    RuleActionAnswer *answer;

    if (write->answerCount == RULE_ACTION_ANSWERS_MAX)
        return 0;

    answer = &write->answers[write->answerCount];
    write->answerCount++;
    Dc_memset(answer, 0, sizeof(*answer));
    answer->isError = (uint8_t)(isError != 0);
    answer->key = key;
    return answer;
}

/* An error of a key's, or of the write's with key 0, its description from four parts. */
static void ruleActionError(RuleActionWrite *write, uint32_t type, const char *key, const char *a, const char *b,
                            const char *c, const char *d)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, 1, key);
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

/* A success of key's, its value. */
static void ruleActionSuccess(RuleActionWrite *write, const char *key, int isBool, int64_t value)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, 0, key);

    if (!answer)
        return;

    answer->isBool = (uint8_t)(isBool != 0);
    answer->value = value;
}

static const JsonKey *ruleActionKey(const RuleActionWrite *write, const char *name)
{
    uint32_t i;

    for (i = 0; i < write->keys.count; i++)
    {
        if (Dc_streq(write->keys.keys[i].name, name))
            return &write->keys.keys[i];
    }

    return 0;
}

/* The light's item of name, 0 when it has none. */
static const ModelItem *ruleActionItem(const RuleActionWrite *write, const char *name)
{
    return Model_Value(write->model, Model_ItemOf(write->model, write->device, write->resource, name));
}

static int64_t ruleActionNumber(const RuleActionWrite *write, const char *name, int64_t fallback)
{
    const ModelItem *item = ruleActionItem(write, name);

    if (!item || !item->isSet)
        return fallback;

    return item->number;
}

/* The range the command's parameter of name takes: 1 and its bounds, or 0 when it has none. */
static int ruleActionParamRange(const RuleActionWrite *write, const DdfCommand *command, const char *name,
                                int64_t *min, int64_t *max)
{
    uint32_t i;

    for (i = 0; i < command->paramCount; i++)
    {
        if (Dc_streq(DcAtoms_Text(write->model->atoms, command->params[i].name).text, name))
        {
            *min = command->params[i].rangeMin;
            *max = command->params[i].rangeMax;
            return command->params[i].hasRange;
        }
    }

    return 0;
}

static int ruleActionHasParam(const RuleActionWrite *write, const DdfCommand *command, const char *name)
{
    uint32_t i;

    for (i = 0; i < command->paramCount; i++)
    {
        if (Dc_streq(DcAtoms_Text(write->model->atoms, command->params[i].name).text, name))
            return 1;
    }

    return 0;
}

static int64_t ruleActionClamp(int64_t value, int64_t min, int64_t max)
{
    if (value < min)
        return min;

    if (value > max)
        return max;

    return value;
}

/* A command, with its parameter when it has one. */
static void ruleActionCommand(RuleActionWrite *write, const char *name, const char *param, int64_t value)
{
    DeviceCommandIn *command;

    if (write->commandCount == RULE_ACTION_COMMANDS_MAX)
        return;

    command = &write->commands[write->commandCount];
    command->name = name;
    command->paramCount = 0;
    command->params = &write->params[write->paramCount];

    if (param)
    {
        write->params[write->paramCount].name = param;
        write->params[write->paramCount].value = Js_Number((double)value);
        write->paramCount++;
        command->paramCount++;
    }

    write->commandCount++;
}

/* transitiontime, a parameter of the last command */
static void ruleActionTransition(RuleActionWrite *write, int64_t tt)
{
    if (write->commandCount == 0)
        return;

    write->params[write->paramCount].name = "transitiontime";
    write->params[write->paramCount].value = Js_Number((double)tt);
    write->paramCount++;
    write->commands[write->commandCount - 1].paramCount++;
}

/* A light's command and its key's success. */
static void ruleActionLightCommand(RuleActionWrite *write, const char *name, const char *key, int64_t value, int isBool,
                                   const char *param, int64_t paramValue)
{
    if (write->commandCount == RULE_ACTION_COMMANDS_MAX)
        return;

    ruleActionSuccess(write, key, isBool, value);
    ruleActionCommand(write, name, param, paramValue);
    write->successes[write->commandCount - 1] = write->answerCount - 1;
}

/* transitiontime, a parameter of the light's last command when it takes one */
static void ruleActionLightTransition(RuleActionWrite *write, const DdfCommand *command, int hasTt, int64_t tt)
{
    if (hasTt && ruleActionHasParam(write, command, "transitiontime"))
        ruleActionTransition(write, tt);
}

/* A key's verdict as legacy's parameter check gives it: 1 when it is good and does something,
   its errors in its place otherwise. */
static int ruleActionLightCheck(RuleActionWrite *write, const JsonKey *key, int *hasCommand)
{
    DdfCommand command;
    const char *name = key->name;
    int64_t max = RULE_ACTION_UINT16_MAX;
    int isCommand = Dc_streq(name, "on") || Dc_streq(name, "bri") || Dc_streq(name, "ct");
    int isOffered = 0;

    if (Dc_streq(name, "on"))
        isOffered = Device_CommandOf(write->devices, write->device, write->resource, "on", &command) &&
                    Device_CommandOf(write->devices, write->device, write->resource, "off", &command);
    else if (isCommand)
        isOffered = Device_CommandOf(write->devices, write->device, write->resource, name, &command);

    if (Dc_streq(name, "colormode") && ruleActionItem(write, "state/colormode"))
    {
        ruleActionError(write, RULE_ACTION_ERR_PARAMETER_NOT_MODIFIABLE, name,
                        "parameter, colormode, is not modifiable.", "", "", "");
        return 0;
    }

    /* a key of legacy's that p4 has no command for yet is not available */
    if (!Dc_streq(name, "transitiontime") && !isOffered)
    {
        ruleActionError(write, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, name, "parameter, ", name, ", not available",
                        "");
        return 0;
    }

    if (isCommand)
        *hasCommand = 1;

    /* legacy's bounds: bri at most 255, a colour temperature and a transition time 65535 */
    if (Dc_streq(name, "bri"))
        max = 0xff;

    if ((Dc_streq(name, "on") && key->value == JSON_KEY_BOOL) ||
        (!Dc_streq(name, "on") && key->value == JSON_KEY_NUMBER && key->isInteger && key->number >= 0 &&
         key->number <= (double)max))
        return 1;

    ruleActionError(write, RULE_ACTION_ERR_INVALID_VALUE, name, "invalid value, ", key->text, ", for parameter, ",
                    name);
    return 0;
}

static void ruleActionBegin(RuleActionWrite *write, const Model *model, const Devices *devices)
{
    Dc_memset(write, 0, sizeof(*write));
    write->model = model;
    write->devices = devices;
}

RuleActionResult RuleAction_LightState(RuleActionWrite *write, const Model *model, const Devices *devices, uint16_t id,
                                       const char *body, uint32_t length)
{
    char address[48];
    const JsonKey *key;
    const ModelItem *reachable;
    DdfCommand command;
    U_SStream ss;
    uint32_t i;
    int64_t min;
    int64_t max;
    int64_t value;
    int64_t tt = 0;
    int hasCommand = 0;
    int hasOn = 0;
    int isTargetOn = 0;
    int hasBri = 0;
    int hasCt = 0;
    int hasTt = 0;
    int isOn;

    ruleActionBegin(write, model, devices);
    write->device = Model_ByRestId(model, 1, id, &write->resource);

    if (!write->device)
        return RULE_ACTION_NOT_FOUND;

    reachable = ruleActionItem(write, "state/reachable");

    if (write->device->isUnreachable || (reachable && reachable->isSet && reachable->number == 0))
    {
        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/lights/");
        U_sstream_put_ulonglong(&ss, id);
        U_sstream_put_str(&ss, "/state");
        ruleActionError(write, RULE_ACTION_ERR_DEVICE_NOT_REACHABLE, 0, "resource, ", address,
                        ", is not modifiable. Device is not reachable.", "");
        return RULE_ACTION_REFUSED;
    }

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
        return RULE_ACTION_INVALID_JSON;

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (!ruleActionLightCheck(write, key, &hasCommand))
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
            tt = ruleActionClamp((int64_t)key->number, 0, 0xfffe);
        }
    }

    if (!hasCommand)
        ruleActionError(write, RULE_ACTION_ERR_MISSING_PARAMETER, 0, "missing parameter to set light state", "", "",
                        "");

    isOn = ruleActionNumber(write, "state/on", 0) != 0;

    if (hasOn && isTargetOn)
    {
        ruleActionLightCommand(write, "on", "on", 1, 1, 0, 0);
        isOn = 1;
    }

    if (hasBri && !isOn && ruleActionNumber(write, "config/bri/execute_if_off", 0) == 0)
    {
        ruleActionError(write, RULE_ACTION_ERR_DEVICE_OFF, "bri",
                        "parameter, bri, is not modifiable. Device is set to off.", "", "", "");
    }
    else if (hasBri && !(hasOn && !isTargetOn && hasTt) &&
             Device_CommandOf(devices, write->device, write->resource, "bri", &command))
    {
        /* legacy's 255 is 254; below the command's range its least */
        value = ruleActionClamp((int64_t)ruleActionKey(write, "bri")->number, 0, 0xfe);

        if (ruleActionParamRange(write, &command, "bri", &min, &max))
            value = ruleActionClamp(value, min, max);

        ruleActionLightCommand(write, "bri", "bri", value, 0, "bri", value);
        ruleActionLightTransition(write, &command, hasTt, tt);
    }

    if (hasCt && Device_CommandOf(devices, write->device, write->resource, "ct", &command))
    {
        /* legacy's clamp to the light's own range, then the command's */
        value = (int64_t)ruleActionKey(write, "ct")->number;
        min = ruleActionNumber(write, "cap/color/ct/min", 0);
        max = ruleActionNumber(write, "cap/color/ct/max", 0);

        if (min < 500 && value < min)
            value = min;
        else if (max > min && value > max)
            value = max;

        if (ruleActionParamRange(write, &command, "ct", &min, &max))
            value = ruleActionClamp(value, min, max);

        ruleActionLightCommand(write, "ct", "ct", value, 0, "ct", value);
        ruleActionLightTransition(write, &command, hasTt, tt);
    }

    if (hasOn && !isTargetOn)
        ruleActionLightCommand(write, "off", "on", 0, 1, 0, 0);

    return RULE_ACTION_MADE;
}

void RuleAction_LightBusy(RuleActionWrite *write)
{
    RuleActionAnswer *busy;
    uint32_t i;

    for (i = 0; i < write->commandCount; i++)
    {
        busy = &write->answers[write->successes[i]];
        busy->isError = 1;
        busy->type = RULE_ACTION_ERR_INTERNAL;
        Dc_memset(busy->description, 0, sizeof(busy->description));
        Dc_memcpy(busy->description, "Internal error, 951", 19);
    }
}

/* the group of id, legacy's All group at 0; 0 for none, or a deleted one */
static const ModelGroup *ruleActionGroup(const Model *model, uint16_t id)
{
    const ModelGroup *group;
    uint16_t address = id;

    if (id == 0)
        address = model->groups.allAddress;

    group = ModelGroups_Of(&model->groups, address);

    if (group && group->isDeleted)
        return 0;

    return group;
}

/* a group's command, transitiontime a parameter of bri and ct */
static void ruleActionGroupCommand(RuleActionWrite *write, const char *name, const char *param, int64_t value,
                                   int hasTt, int64_t tt)
{
    ruleActionCommand(write, name, param, value);

    if (param && hasTt)
        ruleActionTransition(write, tt);
}

RuleActionResult RuleAction_GroupAction(RuleActionWrite *write, const Model *model, uint16_t id, const char *body,
                                        uint32_t length)
{
    const ModelGroup *group = ruleActionGroup(model, id);
    const JsonKey *key;
    int64_t bri = 0;
    int64_t ct = 0;
    int64_t tt = 0;
    uint32_t i;
    int hasOn = 0;
    int isOn = 0;
    int hasBri = 0;
    int hasCt = 0;
    int hasTt = 0;
    int anyOn;
    int allOn;

    ruleActionBegin(write, model, 0);

    /* legacy's All group switched only when it is kept (--all-group) */
    if (!group || (id == 0 && !model->groups.isAllKept))
        return RULE_ACTION_NOT_FOUND;

    write->address = group->address;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
        return RULE_ACTION_INVALID_JSON;

    /* every key checked first, the first fault alone, as /lights */
    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (Dc_streq(key->name, "on") || Dc_streq(key->name, "toggle"))
        {
            if (key->value != JSON_KEY_BOOL)
            {
                ruleActionError(write, RULE_ACTION_ERR_INVALID_VALUE, key->name, "invalid value, ", key->text,
                                ", for parameter, ", key->name);
                return RULE_ACTION_REFUSED;
            }

            /* toggle: on when none of its lights is, as legacy's any_on decides */
            if (Dc_streq(key->name, "toggle") && key->number == 0)
                continue;

            hasOn = 1;
            isOn = key->number != 0;

            if (Dc_streq(key->name, "toggle"))
            {
                Group_State(model, group->address, &anyOn, &allOn);
                isOn = !anyOn;
            }
        }
        else if (Dc_streq(key->name, "bri") || Dc_streq(key->name, "ct") || Dc_streq(key->name, "transitiontime"))
        {
            /* legacy's bounds: bri below 256, a colour temperature and a transition time 65535 */
            double max = 65535.0;

            if (Dc_streq(key->name, "bri"))
                max = 255.0;

            if (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 || key->number > max)
            {
                ruleActionError(write, RULE_ACTION_ERR_INVALID_VALUE, key->name, "invalid value, ", key->text,
                                ", for parameter, ", key->name);
                return RULE_ACTION_REFUSED;
            }

            if (Dc_streq(key->name, "bri"))
            {
                hasBri = 1;
                bri = ruleActionClamp((int64_t)key->number, 1, 254);
            }
            else if (Dc_streq(key->name, "ct"))
            {
                hasCt = 1;
                ct = (int64_t)key->number;
            }
            else
            {
                hasTt = 1;
                tt = ruleActionClamp((int64_t)key->number, 0, 0xfffe);
            }
        }
        else
        {
            ruleActionError(write, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, key->name, "parameter, ", key->name,
                            ", not available", "");
            return RULE_ACTION_REFUSED;
        }
    }

    if (!hasOn && !hasBri && !hasCt)
    {
        ruleActionError(write, RULE_ACTION_ERR_MISSING_PARAMETER, 0, "missing parameter to set group action", "", "",
                        "");
        return RULE_ACTION_REFUSED;
    }

    /* the commands in /lights' order: on, bri, ct, off */
    if (hasOn && isOn && !hasBri)
        ruleActionGroupCommand(write, "on", 0, 0, 0, 0);

    if (hasBri && !(hasOn && !isOn))
        ruleActionGroupCommand(write, "bri", "bri", bri, hasTt, tt);

    if (hasCt)
        ruleActionGroupCommand(write, "ct", "ct", ct, hasTt, tt);

    if (hasOn && !isOn)
        ruleActionGroupCommand(write, "off", 0, 0, 0, 0);

    write->action = group->action;
    write->action.isSet = 1;

    if (hasOn)
        write->action.on = (uint8_t)isOn;

    if (hasBri && !(hasOn && !isOn))
    {
        write->action.on = 1;
        write->action.bri = (uint8_t)bri;
    }

    if (hasCt)
    {
        write->action.ct = (uint16_t)ct;
        Dc_memcpy(write->action.colormode, "ct", 3);
    }

    /* its lights read back once its transition, and the time a groupcast takes, have passed */
    write->transitionMs = (uint32_t)tt * 100u + 4u * 100u;

    if (hasOn)
        ruleActionSuccess(write, "on", 1, isOn);

    if (hasBri && !(hasOn && !isOn))
        ruleActionSuccess(write, "bri", 0, bri);

    if (hasCt)
        ruleActionSuccess(write, "ct", 0, ct);

    if (hasTt)
        ruleActionSuccess(write, "transitiontime", 0, tt);

    return RULE_ACTION_MADE;
}

int RuleAction_Run(RuleActionWrite *write, const Model *model, const Devices *devices, const RuleActionSink *sink,
                   DcStr address, DcStr method, DcStr body)
{
    RuleActionKind kind;
    RuleActionResult result;
    uint16_t id;

    kind = RuleAction_Kind(address, method, &id);

    if (kind == RULE_ACTION_LIGHT_STATE)
    {
        result = RuleAction_LightState(write, model, devices, id, body.text, body.length);

        /* a light not reachable, or its request refused, is answered 200 all the same, as legacy's */
        if (result == RULE_ACTION_MADE && write->commandCount > 0 && sink->requestLight)
            (void)sink->requestLight(sink->context, write->device->ieee, write->resource, write->commands,
                                     write->commandCount);

        return result == RULE_ACTION_MADE || result == RULE_ACTION_REFUSED;
    }

    if (kind == RULE_ACTION_GROUP)
    {
        result = RuleAction_GroupAction(write, model, id, body.text, body.length);

        return result == RULE_ACTION_MADE && sink->actGroup &&
               sink->actGroup(sink->context, write->address, write->commands, write->commandCount, write->transitionMs,
                              &write->action) == DEVICE_REFUSED_NONE;
    }

    return sink->run && sink->run(sink->context, address, method, body);
}
