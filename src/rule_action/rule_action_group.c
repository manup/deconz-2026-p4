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
#include "rule_action_inner.h"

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

static DcStr ruleActionGroupAddress(uint16_t id, const char *key, char *out, uint32_t cap)
{
    return RuleActionInner_Address("/groups/", id, "/action", key, out, cap);
}

/* a group's command, transitiontime a parameter of bri and ct */
static void ruleActionGroupCommand(RuleActionWrite *write, const char *name, const char *param, int64_t value,
                                   int hasTt, int64_t tt)
{
    RuleActionInner_Command(write, name, param, value);

    if (param && hasTt)
        RuleActionInner_Transition(write, tt);
}

/* a key's fault alone, 400, at its address */
static void ruleActionGroupFault(RuleActionWrite *write, uint16_t id, uint32_t type, const JsonKey *key,
                                 const char *a, const char *b, const char *c, const char *d)
{
    char address[RULE_ACTION_ADDRESS_MAX];

    RuleActionInner_Fault(write, 400, type, ruleActionGroupAddress(id, key->name, address, sizeof(address)), a, b, c,
                          d);
}

int RuleAction_GroupAction(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length)
{
    const ModelGroup *group = ruleActionGroup(model, id);
    char action[RULE_ACTION_ADDRESS_MAX];
    char address[RULE_ACTION_ADDRESS_MAX];
    DcStr at = ruleActionGroupAddress(id, 0, action, sizeof(action));
    ModelGroupAction set;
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

    RuleActionInner_Begin(write, model, 0, sink);

    /* legacy's All group switched only when it is kept (--all-group) */
    if (!group || (id == 0 && !model->groups.isAllKept))
        return 0;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, at, "body contains invalid JSON", "", "", "");
        return 1;
    }

    /* every key checked first, the first fault alone, as /lights */
    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (Dc_streq(key->name, "on") || Dc_streq(key->name, "toggle"))
        {
            if (key->value != JSON_KEY_BOOL)
            {
                ruleActionGroupFault(write, id, RULE_ACTION_ERR_INVALID_VALUE, key, "invalid value, ", key->text,
                                     ", for parameter, ", key->name);
                return 1;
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
                ruleActionGroupFault(write, id, RULE_ACTION_ERR_INVALID_VALUE, key, "invalid value, ", key->text,
                                     ", for parameter, ", key->name);
                return 1;
            }

            if (Dc_streq(key->name, "bri"))
            {
                hasBri = 1;
                bri = RuleActionInner_Clamp((int64_t)key->number, 1, 254);
            }
            else if (Dc_streq(key->name, "ct"))
            {
                hasCt = 1;
                ct = (int64_t)key->number;
            }
            else
            {
                hasTt = 1;
                tt = RuleActionInner_Clamp((int64_t)key->number, 0, 0xfffe);
            }
        }
        else
        {
            ruleActionGroupFault(write, id, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, key, "parameter, ", key->name,
                                 ", not available", "");
            return 1;
        }
    }

    if (!hasOn && !hasBri && !hasCt)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, at,
                              "missing parameter to set group action", "", "", "");
        return 1;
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

    set = group->action;
    set.isSet = 1;

    if (hasOn)
        set.on = (uint8_t)isOn;

    if (hasBri && !(hasOn && !isOn))
    {
        set.on = 1;
        set.bri = (uint8_t)bri;
    }

    if (hasCt)
    {
        set.ct = (uint16_t)ct;
        Dc_memcpy(set.colormode, "ct", 3);
    }

    /* its lights read back once its transition, and the time a groupcast takes, have passed */
    if (!sink->actGroup || sink->actGroup(sink->context, group->address, write->commands, write->commandCount,
                                          (uint32_t)tt * 100u + 4u * 100u, &set) != DEVICE_REFUSED_NONE)
    {
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_INTERNAL, at, "Internal error, 951", "", "", "");
        return 1;
    }

    if (hasOn)
        RuleActionInner_SuccessBool(write, ruleActionGroupAddress(id, "on", address, sizeof(address)), isOn);

    if (hasBri && !(hasOn && !isOn))
        RuleActionInner_SuccessInt(write, ruleActionGroupAddress(id, "bri", address, sizeof(address)), bri);

    if (hasCt)
        RuleActionInner_SuccessInt(write, ruleActionGroupAddress(id, "ct", address, sizeof(address)), ct);

    if (hasTt)
        RuleActionInner_SuccessInt(write, ruleActionGroupAddress(id, "transitiontime", address, sizeof(address)), tt);

    return 1;
}
