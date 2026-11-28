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
#include "rule_action_inner.h"

#define RULE_ACTION_GROUP_NAME_MAX 32       /* legacy's longest name of a group */
#define RULE_ACTION_GROUP_LIST_TOKENS 160   /* a list of ids in a body */

/* legacy's group types */
static const char *const s_types[] = { "LightGroup", "Luminaire", "Lightsource", "Room" };

const ModelGroup *RuleActionInner_Group(const Model *model, uint16_t id)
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
    const ModelGroup *group = RuleActionInner_Group(model, id);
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

DcStr RuleActionInner_Trimmed(const JsonKey *key)
{
    uint32_t length = Dc_strnlen(key->text, sizeof(key->text));
    uint32_t start = 0;

    while (start < length && (key->text[start] == ' ' || key->text[start] == '\t' || key->text[start] == '\n' ||
                              key->text[start] == '\r'))
        start++;

    while (length > start && (key->text[length - 1] == ' ' || key->text[length - 1] == '\t' ||
                              key->text[length - 1] == '\n' || key->text[length - 1] == '\r'))
        length--;

    return DcStr_Make(key->text + start, length - start);
}

void RuleAction_GroupCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, const char *body,
                            uint32_t length)
{
    const JsonKey *name;
    const JsonKey *type;
    const JsonKey *className;
    const JsonKey *uniqueId;
    DcStr typeText = DC_STR("LightGroup");
    DcStr classText = DC_STR("Other");
    DcStr uniqueText = DC_STR("");
    uint16_t made;
    uint32_t i;
    int isType = 0;

    RuleActionInner_Begin(write, model, 0, sink);

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/groups"),
                              "body contains invalid JSON", "", "", "");
        return;
    }

    type = RuleActionInner_Key(&write->keys, "type");

    if (type)
    {
        for (i = 0; i < sizeof(s_types) / sizeof(s_types[0]); i++)
            isType = isType || (type->value == JSON_KEY_STRING && Dc_streq(type->text, s_types[i]));

        if (!isType)
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ",
                                  type->text, ", for parameter, type", "");
            return;
        }

        typeText = DcStr_Bounded(type->text, sizeof(type->text));
    }

    className = RuleActionInner_Key(&write->keys, "class");

    if (className && DcStr_EqualText(typeText, "Room"))
    {
        if (className->value != JSON_KEY_STRING || className->text[0] == '\0' ||
            Dc_strnlen(className->text, sizeof(className->text)) > MODEL_GROUP_TYPE_MAX)
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ",
                                  className->text, ", for parameter, class", "");
            return;
        }

        classText = DcStr_Bounded(className->text, sizeof(className->text));
    }

    uniqueId = RuleActionInner_Key(&write->keys, "uniqueid");

    if (uniqueId)
    {
        i = Dc_strnlen(uniqueId->text, sizeof(uniqueId->text));

        if (uniqueId->value != JSON_KEY_STRING || (i != 11 && i != 14))
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ",
                                  uniqueId->text, ", for parameter, uniqueid", "");
            return;
        }

        uniqueText = DcStr_Bounded(uniqueId->text, sizeof(uniqueId->text));
    }

    name = RuleActionInner_Key(&write->keys, "name");

    if (!name)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, DC_STR("/groups"),
                              "missing parameters in body", "", "", "");
        return;
    }

    if (name->value != JSON_KEY_STRING || RuleActionInner_Trimmed(name).length == 0 ||
        RuleActionInner_Trimmed(name).length > RULE_ACTION_GROUP_NAME_MAX)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ",
                              name->text, ", for parameter, name", "");
        return;
    }

    made = sink->makeGroup(sink->context, RuleActionInner_Trimmed(name), typeText, classText, uniqueText);

    if (made == 0)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_GROUP_TABLE_FULL, DC_STR("/groups"),
                              "group could not be created. Group table is full.", "", "", "");
        return;
    }

    RuleActionInner_SuccessId(write, made);
}

/* a JSON list of strings, as text "a,b"; 0 when it is no such list, or does not fit */
static int ruleActionGroupListText(DcStr raw, char *out, uint32_t cap)
{
    JsonParseToken tokens[RULE_ACTION_GROUP_LIST_TOKENS];
    char item[RULE_ACTION_ID_TEXT_MAX + 32];
    JsonParse parse;
    uint32_t used = 0;
    uint32_t length;
    uint32_t i;

    out[0] = '\0';

    if (JsonParse_Document(&parse, raw.text, raw.length, tokens, RULE_ACTION_GROUP_LIST_TOKENS) != DC_OK ||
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
            out[used++] = ',';

        Dc_memcpy(out + used, item, length);
        used += length;
        out[used] = '\0';
    }

    return 1;
}

/* What a PUT's lights did, as legacy's setGroupAttributes tells it. */
typedef enum RuleActionLights
{
    RULE_ACTION_LIGHTS_DONE = 0,            /* its success told */
    RULE_ACTION_LIGHTS_UNKNOWN = 1,         /* a light not known: its error, no success, none removed */
    RULE_ACTION_LIGHTS_BAD = 2              /* no list of texts: 400, no success, none removed */
} RuleActionLights;

/* lights: the group's lights after the call; each listed added (one at its groups' limit an error
   302, the success told all the same), each other removed once every one is known. */
static RuleActionLights ruleActionGroupLights(RuleActionWrite *write, const ModelGroup *group, uint16_t id, DcStr raw)
{
    const RuleActionSink *sink = write->sink;
    const Model *model = write->model;
    const ModelRestId *light;
    JsonParseToken tokens[RULE_ACTION_GROUP_LIST_TOKENS];
    char item[RULE_ACTION_ID_TEXT_MAX + 32];
    char address[RULE_ACTION_ADDRESS_MAX];
    char rest[64];
    uint16_t listed[MODEL_REST_ID_MAX];
    uint32_t count = 0;
    JsonParse parse;
    U_SStream ss;
    uint16_t lightId;
    uint32_t i;
    uint32_t j;
    int isListed;
    int isAll = 1;

    if (JsonParse_Document(&parse, raw.text, raw.length, tokens, RULE_ACTION_GROUP_LIST_TOKENS) != DC_OK ||
        !JsonParse_IsArray(&parse, 0))
        return RULE_ACTION_LIGHTS_BAD;

    for (i = 0; i < JsonParse_Count(&parse, 0); i++)
    {
        if (!JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item)))
            return RULE_ACTION_LIGHTS_BAD;
    }

    for (i = 0; i < JsonParse_Count(&parse, 0) && count < MODEL_REST_ID_MAX; i++)
    {
        (void)JsonParse_String(&parse, JsonParse_Element(&parse, 0, i), item, sizeof(item));
        lightId = 0;
        light = 0;

        if (RuleActionInner_Id(DcStr_Bounded(item, sizeof(item)), &lightId) && lightId != 0)
            light = ModelRestIds_ById(&model->lights, lightId);

        if (!light)
        {
            RuleActionInner_Error(write, RULE_ACTION_ERR_INVALID_VALUE,
                                  RuleActionInner_Address("/groups/", id, "/lights", 0, address, sizeof(address)),
                                  " device, ", item, ", could not be added to group. Device does not exist.", "");
            isAll = 0;
            continue;
        }

        listed[count++] = lightId;

        if (!sink->addLight(sink->context, lightId, group->address))
        {
            U_sstream_init(&ss, rest, sizeof(rest));
            U_sstream_put_str(&ss, "/lights/");
            U_sstream_put_str(&ss, item);
            RuleActionInner_Error(write, RULE_ACTION_ERR_DEVICE_GROUP_TABLE_FULL,
                                  RuleActionInner_Address("/groups/", id, rest, 0, address, sizeof(address)),
                                  " Could not add ", DC_TEXT_GET(light->name).text,
                                  " to group. Group capacity of the device is reached.", "");
        }
    }

    if (!isAll)
        return RULE_ACTION_LIGHTS_UNKNOWN;

    /* the lights it had and the list does not name */
    for (i = 0; i < model->lights.count; i++)
    {
        isListed = 0;

        for (j = 0; j < count; j++)
            isListed = isListed || listed[j] == model->lights.entries[i].id;

        if (!isListed && ModelRestId_HasGroup(&model->lights.entries[i], group->address))
            (void)sink->removeLight(sink->context, model->lights.entries[i].id, group->address);
    }

    return RULE_ACTION_LIGHTS_DONE;
}

/* one key's success at /groups/<id>/<key>, its value as the body wrote it */
static void ruleActionGroupSuccess(RuleActionWrite *write, uint16_t id, const char *key, DcStr value)
{
    char address[RULE_ACTION_ADDRESS_MAX];
    char rest[32];
    U_SStream ss;

    U_sstream_init(&ss, rest, sizeof(rest));
    U_sstream_put_char(&ss, '/');
    U_sstream_put_str(&ss, key);
    RuleActionInner_Success(write, RuleActionInner_Address("/groups/", id, rest, 0, address, sizeof(address)), value,
                            0);
}

int RuleAction_GroupSet(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                        const char *body, uint32_t length)
{
    const ModelGroup *group = RuleActionInner_Group(model, id);
    const JsonKey *key;
    RuleActionLights lights;
    char address[RULE_ACTION_ADDRESS_MAX];
    char parameter[RULE_ACTION_ADDRESS_MAX];
    char list[MODEL_GROUP_LIST_TEXT_MAX];
    char name[RULE_ACTION_TEXT_MAX];
    JsonWrite json;
    DcStr written;

    RuleActionInner_Begin(write, model, 0, sink);

    if (!group)
        return 0;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON,
                              RuleActionInner_Address("/groups/", id, "", 0, address, sizeof(address)),
                              "body contains invalid JSON", "", "", "");
        return 1;
    }

    /* every value checked first, the first fault alone */
    key = RuleActionInner_Key(&write->keys, "class");

    if (key && (!DcStr_EqualText(DC_TEXT_GET(group->type), "Room") || key->value != JSON_KEY_STRING ||
                key->text[0] == '\0'))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ",
                              key->text, ", for parameter, class", "");
        return 1;
    }

    key = RuleActionInner_Key(&write->keys, "name");

    if (key && (key->value != JSON_KEY_STRING || RuleActionInner_Trimmed(key).length > RULE_ACTION_GROUP_NAME_MAX))
    {
        (void)RuleActionInner_Address("/groups/", id, "/name", 0, parameter, sizeof(parameter));
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE,
                              RuleActionInner_Address("/groups/", id, "", 0, address, sizeof(address)),
                              "invalid value, ", key->text, ", for parameter, ", parameter);
        return 1;
    }

    key = RuleActionInner_Key(&write->keys, "hidden");

    if (key && key->value != JSON_KEY_BOOL)
    {
        (void)RuleActionInner_Address("/groups/", id, "/hidden", 0, parameter, sizeof(parameter));
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE,
                              RuleActionInner_Address("/groups/", id, "", 0, address, sizeof(address)),
                              "invalid value for parameter, ", parameter, "", "");
        return 1;
    }

    key = RuleActionInner_Key(&write->keys, "class");

    if (key && sink->setGroupText(sink->context, group->address, MODEL_GROUP_FIELD_CLASS,
                                  DcStr_Bounded(key->text, sizeof(key->text))))
        ruleActionGroupSuccess(write, id, "class", key->raw);

    key = RuleActionInner_Key(&write->keys, "name");

    /* legacy's success tells the name trimmed, as it is set */
    if (key && sink->setGroupText(sink->context, group->address, MODEL_GROUP_FIELD_NAME, RuleActionInner_Trimmed(key)))
    {
        JsonWrite_Init(&json, name, sizeof(name));
        JsonWrite_String(&json, RuleActionInner_Trimmed(key));

        if (JsonWrite_Finish(&json, &written) == DC_OK)
            ruleActionGroupSuccess(write, id, "name", written);
    }

    key = RuleActionInner_Key(&write->keys, "hidden");

    if (key && sink->setGroupHidden(sink->context, group->address, key->number != 0))
        ruleActionGroupSuccess(write, id, "hidden", key->raw);

    key = RuleActionInner_Key(&write->keys, "lights");

    if (key)
    {
        lights = ruleActionGroupLights(write, group, id, key->raw);

        if (lights == RULE_ACTION_LIGHTS_BAD)
            write->status = 400;

        if (lights == RULE_ACTION_LIGHTS_DONE)
            ruleActionGroupSuccess(write, id, "lights", key->raw);
    }

    key = RuleActionInner_Key(&write->keys, "multideviceids");

    if (key && ruleActionGroupListText(key->raw, list, sizeof(list)) &&
        sink->setGroupText(sink->context, group->address, MODEL_GROUP_FIELD_MULTI_DEVICE_IDS,
                           DcStr_Bounded(list, sizeof(list))))
        ruleActionGroupSuccess(write, id, "multideviceids", key->raw);

    key = RuleActionInner_Key(&write->keys, "lightsequence");

    if (key && ruleActionGroupListText(key->raw, list, sizeof(list)) &&
        sink->setGroupText(sink->context, group->address, MODEL_GROUP_FIELD_LIGHT_SEQUENCE,
                           DcStr_Bounded(list, sizeof(list))))
        ruleActionGroupSuccess(write, id, "lightsequence", key->raw);

    return 1;
}

int RuleAction_GroupDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id)
{
    const ModelGroup *group = RuleActionInner_Group(model, id);

    RuleActionInner_Begin(write, model, 0, sink);

    if (!group || id == 0 || group->address == model->groups.allAddress)
        return 0;

    if (sink->removeGroup(sink->context, group->address) != DC_OK)
    {
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_BRIDGE_BUSY, DC_STR("/groups"), "Internal error, 951", "",
                              "", "");
        return 1;
    }

    RuleActionInner_SuccessId(write, id);
    return 1;
}
