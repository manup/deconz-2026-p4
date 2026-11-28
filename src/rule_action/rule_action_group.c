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

static const char *const s_types[] = { "LightGroup", "Luminaire", "Lightsource", "Room" };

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
static void ruleActionGroupFault(RuleActionWrite *write, uint16_t id, uint32_t type, const JsonKey *key, const char *a,
                                 const char *b, const char *c, const char *d)
{
    char address[RULE_ACTION_ADDRESS_MAX];

    RuleActionInner_Fault(write, 400, type, ruleActionGroupAddress(id, key->name, address, sizeof(address)), a, b, c,
                          d);
}

/* a group action's keys, read and checked */
typedef struct RuleActionGroupKeys
{
    int hasOn;
    int isOn;
    int hasBri;
    int hasCt;
    int hasTt;
    int64_t bri;
    int64_t ct;
    int64_t tt;
} RuleActionGroupKeys;

/* key, on or toggle: 0 and its fault when it is no bool; toggle on when none of the group's lights
   is, as legacy's any_on decides */
static int ruleActionGroupOn(RuleActionWrite *write, const ModelGroup *group, uint16_t id, const JsonKey *key,
                             RuleActionGroupKeys *out)
{
    int anyOn;
    int allOn;

    if (key->value != JSON_KEY_BOOL)
    {
        ruleActionGroupFault(write, id, RULE_ACTION_ERR_INVALID_VALUE, key, "invalid value, ", key->text,
                             ", for parameter, ", key->name);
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

/* key, bri, ct or transitiontime, in legacy's bounds; 0 and its fault outside them */
static int ruleActionGroupNumber(RuleActionWrite *write, uint16_t id, const JsonKey *key, RuleActionGroupKeys *out)
{
    double max = UINT16_MAX;

    if (Dc_streq(key->name, "bri"))
        max = RULE_ACTION_BRI_MAX;

    if (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 || key->number > max)
    {
        ruleActionGroupFault(write, id, RULE_ACTION_ERR_INVALID_VALUE, key, "invalid value, ", key->text,
                             ", for parameter, ", key->name);
        return 0;
    }

    if (Dc_streq(key->name, "bri"))
    {
        out->hasBri = 1;
        out->bri = RuleActionInner_Clamp((int64_t)key->number, RULE_ACTION_GROUP_BRI_MIN, RULE_ACTION_BRI_LEVEL_MAX);
    }
    else if (Dc_streq(key->name, "ct"))
    {
        out->hasCt = 1;
        out->ct = (int64_t)key->number;
    }
    else
    {
        out->hasTt = 1;
        out->tt = RuleActionInner_Clamp((int64_t)key->number, 0, RULE_ACTION_TT_MAX);
    }

    return 1;
}

/* every key checked first, the first fault alone, as /lights: 1 when all are good */
static int ruleActionGroupKeys(RuleActionWrite *write, const ModelGroup *group, uint16_t id, DcStr at,
                               RuleActionGroupKeys *out)
{
    const JsonKey *key;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (Dc_streq(key->name, "on") || Dc_streq(key->name, "toggle"))
        {
            if (!ruleActionGroupOn(write, group, id, key, out))
                return 0;
        }
        else if (Dc_streq(key->name, "bri") || Dc_streq(key->name, "ct") || Dc_streq(key->name, "transitiontime"))
        {
            if (!ruleActionGroupNumber(write, id, key, out))
                return 0;
        }
        else
        {
            ruleActionGroupFault(write, id, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, key, "parameter, ", key->name,
                                 ", not available", "");
            return 0;
        }
    }

    if (!out->hasOn && !out->hasBri && !out->hasCt)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, at,
                              "missing parameter to set group action", "", "", "");
        return 0;
    }

    return 1;
}

/* the commands in /lights' order, on, bri, ct, off, and the group's action they leave */
static void ruleActionGroupCommands(RuleActionWrite *write, const ModelGroup *group, const RuleActionGroupKeys *keys,
                                    ModelGroupAction *set)
{
    int isOff = keys->hasOn && !keys->isOn;

    if (keys->hasOn && keys->isOn && !keys->hasBri)
        ruleActionGroupCommand(write, "on", 0, 0, 0, 0);

    if (keys->hasBri && !isOff)
        ruleActionGroupCommand(write, "bri", "bri", keys->bri, keys->hasTt, keys->tt);

    if (keys->hasCt)
        ruleActionGroupCommand(write, "ct", "ct", keys->ct, keys->hasTt, keys->tt);

    if (isOff)
        ruleActionGroupCommand(write, "off", 0, 0, 0, 0);

    *set = group->action;
    set->isSet = 1;

    if (keys->hasOn)
        set->on = (uint8_t)keys->isOn;

    if (keys->hasBri && !isOff)
    {
        set->on = 1;
        set->bri = (uint8_t)keys->bri;
    }

    if (keys->hasCt)
    {
        set->ct = (uint16_t)keys->ct;
        Dc_memcpy(set->colormode, "ct", 3);
    }
}

/* each key's success, in legacy's order */
static void ruleActionGroupActed(RuleActionWrite *write, uint16_t id, const RuleActionGroupKeys *keys)
{
    char address[RULE_ACTION_ADDRESS_MAX];

    if (keys->hasOn)
        RuleActionInner_SuccessBool(write, ruleActionGroupAddress(id, "on", address, sizeof(address)), keys->isOn);

    if (keys->hasBri && !(keys->hasOn && !keys->isOn))
        RuleActionInner_SuccessInt(write, ruleActionGroupAddress(id, "bri", address, sizeof(address)), keys->bri);

    if (keys->hasCt)
        RuleActionInner_SuccessInt(write, ruleActionGroupAddress(id, "ct", address, sizeof(address)), keys->ct);

    if (keys->hasTt)
        RuleActionInner_SuccessInt(write, ruleActionGroupAddress(id, "transitiontime", address, sizeof(address)),
                                   keys->tt);
}

int RuleActionGroup_Action(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length)
{
    const RuleActionInputs *in = write->in;
    const Model *model = in->state.model;
    const ModelGroup *group = ModelGroups_ById(&model->groups, id);
    char action[RULE_ACTION_ADDRESS_MAX];
    DcStr at = ruleActionGroupAddress(id, 0, action, sizeof(action));
    RuleActionGroupKeys keys;
    ModelGroupAction set;

    /* legacy's All group switched only when it is kept (--all-group) */
    if (!group || (id == 0 && !model->groups.isAllKept))
        return 0;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, at, "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (!ruleActionGroupKeys(write, group, id, at, &keys))
        return 1;

    ruleActionGroupCommands(write, group, &keys, &set);

    /* its lights read back once its transition, and the time a groupcast takes, have passed */
    if (in->sink->actGroup(group->address, write->commands, write->commandCount,
                           (uint32_t)keys.tt * 100u + 4u * 100u, &set) != DEVICE_REFUSED_NONE)
    {
        RuleActionInner_Busy(write, at);
        return 1;
    }

    ruleActionGroupActed(write, id, &keys);
    return 1;
}

/* a new group's keys, checked */
typedef struct RuleActionNewGroup
{
    DcStr name;
    DcStr type;
    DcStr className;
    DcStr uniqueId;
} RuleActionNewGroup;

/* a new group's key of a value legacy's createGroup takes not */
static int ruleActionNewGroupRefused(RuleActionWrite *write, const JsonKey *key)
{
    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ", key->text,
                          ", for parameter, ", key->name);
    return 0;
}

/* type, a Room's class, uniqueid and the name required, each checked in legacy's order: 1, or 0
   and the first fault */
static int ruleActionNewGroupKeys(RuleActionWrite *write, RuleActionNewGroup *out)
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
        return ruleActionNewGroupRefused(write, key);

    if (key)
        out->type = JsonKey_Text(key);

    key = JsonKeys_Find(&write->keys, "class");

    if (key && DcStr_EqualText(out->type, "Room"))
    {
        if (key->value != JSON_KEY_STRING || key->text[0] == '\0' ||
            Dc_strnlen(key->text, sizeof(key->text)) > MODEL_GROUP_TYPE_MAX)
            return ruleActionNewGroupRefused(write, key);

        out->className = JsonKey_Text(key);
    }

    key = JsonKeys_Find(&write->keys, "uniqueid");
    length = 0;

    if (key)
        length = Dc_strnlen(key->text, sizeof(key->text));

    if (key && (key->value != JSON_KEY_STRING ||
                (length != RULE_ACTION_GROUP_UID_SHORT && length != RULE_ACTION_GROUP_UID_LONG)))
        return ruleActionNewGroupRefused(write, key);

    if (key)
        out->uniqueId = JsonKey_Text(key);

    key = JsonKeys_Find(&write->keys, "name");

    if (!key)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, DC_STR("/groups"),
                              "missing parameters in body", "", "", "");
        return 0;
    }

    out->name = DcStr_Trimmed(JsonKey_Text(key));

    if (key->value != JSON_KEY_STRING || out->name.length == 0 || out->name.length > RULE_ACTION_GROUP_NAME_MAX)
        return ruleActionNewGroupRefused(write, key);

    return 1;
}

void RuleActionGroup_Create(RuleActionWrite *write, const char *body, uint32_t length)
{
    RuleActionNewGroup group;
    uint16_t made;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/groups"),
                              "body contains invalid JSON", "", "", "");
        return;
    }

    if (!ruleActionNewGroupKeys(write, &group))
        return;

    made = write->in->sink->makeGroup(group.name, group.type, group.className, group.uniqueId);

    if (made == 0)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_GROUP_TABLE_FULL, DC_STR("/groups"),
                              "group could not be created. Group table is full.", "", "", "");
        return;
    }

    RuleActionInner_SuccessId(write, made);
}

/* a JSON list of strings, as text "a,b"; 0 when it is no such list, or does not fit */
static int ruleActionGroupListText(RuleActionWrite *write, DcStr raw, char *out, uint32_t cap)
{
    char item[RULE_ACTION_ID_TEXT_MAX + 32];
    JsonParse parse;
    uint32_t used = 0;
    uint32_t length;
    uint32_t i;

    out[0] = '\0';

    if (JsonParse_Document(&parse, raw.text, raw.length, write->tokens, RULE_ACTION_TOKENS) != DC_OK ||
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
    const RuleActionSink *sink = write->in->sink;
    const Model *model = write->in->state.model;
    const ModelRestId *light;
    char item[RULE_ACTION_ID_TEXT_MAX + 32];
    char address[RULE_ACTION_ADDRESS_MAX];
    uint16_t listed[MODEL_REST_ID_MAX];
    uint32_t count = 0;
    JsonParse parse;
    uint16_t lightId;
    uint32_t i;
    uint32_t j;
    int isListed;
    int isAll = 1;

    if (JsonParse_Document(&parse, raw.text, raw.length, write->tokens, RULE_ACTION_TOKENS) != DC_OK ||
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

        if (ModelRestId_Parse(DcStr_Bounded(item, sizeof(item)), &lightId) && lightId != 0)
            light = ModelRestIds_ById(&model->lights, lightId);

        if (!light)
        {
            RuleActionInner_Error(write, RULE_ACTION_ERR_INVALID_VALUE,
                                  RuleActionInner_Address("/groups/", id, "/lights", 0, address, sizeof(address)),
                                  " device, ", item, ", could not be added to group. Device does not exist.", "");
            isAll = 0;
            continue;
        }

        listed[count] = lightId;
        count++;

        if (!sink->addLight(lightId, group->address))
        {
            RuleActionInner_Error(write, RULE_ACTION_ERR_DEVICE_GROUP_TABLE_FULL,
                                  RuleActionInner_Address("/groups/", id, "/lights", item, address, sizeof(address)),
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
            (void)sink->removeLight(model->lights.entries[i].id, group->address);
    }

    return RULE_ACTION_LIGHTS_DONE;
}

/* one key's success at /groups/<id>/<key>, its value as the body wrote it, of any length */
static void ruleActionGroupSuccess(RuleActionWrite *write, uint16_t id, const char *key, DcStr value)
{
    char address[RULE_ACTION_ADDRESS_MAX];

    RuleActionInner_SuccessOf(write, RuleActionInner_Address("/groups/", id, "", key, address, sizeof(address)), value,
                              0);
}

/* class (a Room's), name and hidden, every value checked first: 1, or 0 and the first fault alone */
static int ruleActionGroupSetChecked(RuleActionWrite *write, const ModelGroup *group, uint16_t id)
{
    char address[RULE_ACTION_ADDRESS_MAX];
    char parameter[RULE_ACTION_ADDRESS_MAX];
    DcStr at = RuleActionInner_Address("/groups/", id, "", 0, address, sizeof(address));
    const JsonKey *key = JsonKeys_Find(&write->keys, "class");

    if (key && (!DcStr_EqualText(DC_TEXT_GET(group->type), "Room") || key->value != JSON_KEY_STRING ||
                key->text[0] == '\0'))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/groups"), "invalid value, ",
                              key->text, ", for parameter, class", "");
        return 0;
    }

    key = JsonKeys_Find(&write->keys, "name");

    if (key && (key->value != JSON_KEY_STRING || DcStr_Trimmed(JsonKey_Text(key)).length > RULE_ACTION_GROUP_NAME_MAX))
    {
        (void)RuleActionInner_Address("/groups/", id, "/name", 0, parameter, sizeof(parameter));
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, at, "invalid value, ", key->text,
                              ", for parameter, ", parameter);
        return 0;
    }

    key = JsonKeys_Find(&write->keys, "hidden");

    if (key && key->value != JSON_KEY_BOOL)
    {
        (void)RuleActionInner_Address("/groups/", id, "/hidden", 0, parameter, sizeof(parameter));
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, at, "invalid value for parameter, ",
                              parameter, "", "");
        return 0;
    }

    return 1;
}

/* a list key of Phoscon's, multideviceids or lightsequence, set as text "a,b" and its success */
static void ruleActionGroupSetList(RuleActionWrite *write, const ModelGroup *group, uint16_t id, const char *name,
                                   ModelGroupField field)
{
    const JsonKey *key = JsonKeys_Find(&write->keys, name);
    char list[MODEL_GROUP_LIST_TEXT_MAX];

    if (key && ruleActionGroupListText(write, key->raw, list, sizeof(list)) &&
        write->in->sink->setGroupText(group->address, field, DcStr_Bounded(list, sizeof(list))))
        ruleActionGroupSuccess(write, id, name, key->raw);
}

int RuleActionGroup_Set(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length)
{
    const RuleActionSink *sink = write->in->sink;
    const ModelGroup *group = ModelGroups_ById(&write->in->state.model->groups, id);
    char address[RULE_ACTION_ADDRESS_MAX];
    RuleActionLights lights;
    const JsonKey *key;

    if (!group)
        return 0;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON,
                              RuleActionInner_Address("/groups/", id, "", 0, address, sizeof(address)),
                              "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (!ruleActionGroupSetChecked(write, group, id))
        return 1;

    key = JsonKeys_Find(&write->keys, "class");

    if (key && sink->setGroupText(group->address, MODEL_GROUP_FIELD_CLASS, JsonKey_Text(key)))
        ruleActionGroupSuccess(write, id, "class", key->raw);

    key = JsonKeys_Find(&write->keys, "name");

    /* legacy's success tells the name trimmed, as it is set */
    if (key && sink->setGroupText(group->address, MODEL_GROUP_FIELD_NAME, DcStr_Trimmed(JsonKey_Text(key))))
        RuleActionInner_SuccessText(write,
                                    RuleActionInner_Address("/groups/", id, "/name", 0, address, sizeof(address)),
                                    DcStr_Trimmed(JsonKey_Text(key)));

    key = JsonKeys_Find(&write->keys, "hidden");

    if (key && sink->setGroupHidden(group->address, key->number != 0))
        ruleActionGroupSuccess(write, id, "hidden", key->raw);

    key = JsonKeys_Find(&write->keys, "lights");
    lights = RULE_ACTION_LIGHTS_DONE;

    if (key)
        lights = ruleActionGroupLights(write, group, id, key->raw);

    if (lights == RULE_ACTION_LIGHTS_BAD)
        write->status = 400;

    if (key && lights == RULE_ACTION_LIGHTS_DONE)
        ruleActionGroupSuccess(write, id, "lights", key->raw);

    ruleActionGroupSetList(write, group, id, "multideviceids", MODEL_GROUP_FIELD_MULTI_DEVICE_IDS);
    ruleActionGroupSetList(write, group, id, "lightsequence", MODEL_GROUP_FIELD_LIGHT_SEQUENCE);
    return 1;
}

int RuleActionGroup_Delete(RuleActionWrite *write, uint16_t id)
{
    const RuleActionInputs *in = write->in;
    const Model *model = in->state.model;
    const RuleActionSink *sink = in->sink;
    const ModelGroup *group = ModelGroups_ById(&model->groups, id);

    if (!group || id == 0 || group->address == model->groups.allAddress)
        return 0;

    if (sink->deleteGroup(group->address) != DC_OK)
    {
        RuleActionInner_Busy(write, DC_STR("/groups"));
        return 1;
    }

    RuleActionInner_SuccessId(write, id);
    return 1;
}
