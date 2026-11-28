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
#include "model_uid.h"
#include "u_sstream_ex.h"
#include "rule_action_inner.h"

#define RULE_ACTION_SENSOR_NAME_MAX 32      /* legacy's longest name of a sensor */
#define RULE_ACTION_SENSOR_KEY_MAX (JSON_KEY_NAME_MAX + 8)

/* "/sensors/<id>/<a><b>" into out */
static DcStr ruleActionSensorAddress(const RuleActionWrite *write, const char *a, const char *b, char *out,
                                     uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/sensors/");
    U_sstream_put_ulonglong(&ss, write->id);
    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

/* One error: type at "/sensors/<id>/<prefix><key>", its description legacy's. */
static void ruleActionSensorError(RuleActionWrite *write, uint32_t type, const char *prefix, const JsonKey *key)
{
    char address[RULE_ACTION_ADDRESS_MAX];
    DcStr at = ruleActionSensorAddress(write, prefix, key->name, address, sizeof(address));

    if (type == RULE_ACTION_ERR_INVALID_VALUE)
        RuleActionInner_Error(write, type, at, "invalid value, ", key->text, ", for parameter, ", key->name);
    else if (type == RULE_ACTION_ERR_PARAMETER_NOT_MODIFIABLE)
        RuleActionInner_Error(write, type, at, "parameter, ", key->name, ", not modifiable", "");
    else if (type == RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE)
        RuleActionInner_Error(write, type, at, "parameter, ", key->name, ", not available", "");
    else if (type == RULE_ACTION_ERR_ACTION)
        RuleActionInner_Error(write, type, at, "Could not set attribute", "", "", "");
    else
        RuleActionInner_Error(write, type, at, "Internal error, 951", "", "", "");
}

/* One error alone, 400. */
static void ruleActionSensorFault(RuleActionWrite *write, uint32_t type, const char *prefix, const JsonKey *key)
{
    write->answerCount = 0;
    write->status = 400;
    ruleActionSensorError(write, type, prefix, key);
}

/* key's value as JSON, as the body wrote it in kind */
static DcStr ruleActionSensorValueJson(const JsonKey *key, char *out, uint32_t cap)
{
    JsonWrite json;
    DcStr written;

    JsonWrite_Init(&json, out, cap);

    if (key->value == JSON_KEY_BOOL)
        JsonWrite_Bool(&json, key->number != 0);
    else if (key->value == JSON_KEY_NUMBER && key->isInteger)
        JsonWrite_Int(&json, (int64_t)key->number);
    else if (key->value == JSON_KEY_NUMBER)
        JsonWrite_Double(&json, key->number);
    else
        JsonWrite_String(&json, DcStr_Bounded(key->text, sizeof(key->text)));

    if (JsonWrite_Finish(&json, &written) != DC_OK)
        written = DC_STR("null");

    return written;
}

/* One success: {"/sensors/<id>/<prefix><key>": its value as written}, joined into the one before. */
static void ruleActionSensorSuccess(RuleActionWrite *write, const char *prefix, const JsonKey *key, int isJoined)
{
    char address[RULE_ACTION_ADDRESS_MAX];
    char value[RULE_ACTION_TEXT_MAX];

    RuleActionInner_Success(write, ruleActionSensorAddress(write, prefix, key->name, address, sizeof(address)),
                            ruleActionSensorValueJson(key, value, sizeof(value)), isJoined);
}

/* The sensor's item of name; 0 when it has none. */
static const ModelItem *ruleActionSensorItem(const RuleActionWrite *write, const char *name)
{
    const ModelResource *sub;
    const ModelItem *item;
    uint32_t i;

    for (i = 0; write->virtual && i < write->virtual->itemCount; i++)
    {
        if (DcStr_EqualText(DcAtoms_Text(write->model->atoms, write->virtual->items[i].def->name), name))
            return &write->virtual->items[i];
    }

    if (!write->device)
        return 0;

    sub = &write->model->resources[write->device->firstResource + write->resource];

    for (i = 0; i < sub->itemCount; i++)
    {
        item = &write->model->items[sub->firstItem + i];

        if (DcStr_EqualText(DcAtoms_Text(write->model->atoms, item->def->name), name))
            return item;
    }

    return 0;
}

/* key's value as the model takes it: 0 for a list, an object or null. */
static int ruleActionSensorValue(const JsonKey *key, ModelValue *out)
{
    Dc_memset(out, 0, sizeof(*out));

    if (key->value == JSON_KEY_BOOL)
        out->kind = MODEL_VALUE_BOOL;
    else if (key->value == JSON_KEY_NUMBER)
        out->kind = MODEL_VALUE_NUMBER;
    else if (key->value == JSON_KEY_STRING)
        out->kind = MODEL_VALUE_STRING;
    else
        return 0;

    out->number = key->number;
    out->text = DcStr_Bounded(key->text, sizeof(key->text));
    return 1;
}

static DcStr ruleActionSensorName(const char *prefix, const JsonKey *key, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, prefix);
    U_sstream_put_str(&ss, key->name);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

/* One config key, its success or error. */
static void ruleActionSensorConfigKey(RuleActionWrite *write, const JsonKey *key)
{
    const RuleActionSink *sink = write->sink;
    char name[RULE_ACTION_SENSOR_KEY_MAX];
    const ModelItem *item;
    ModelValue value;
    DeviceTarget target;
    DeviceRefusal refusal = DEVICE_REFUSED_NONE;

    (void)ruleActionSensorName("config/", key, name, sizeof(name));
    item = ruleActionSensorItem(write, name);

    /* a virtual sensor's hidden one too, as the Daylight sensor's lat and long are set */
    if (!item || (!item->isPublic && !write->virtual))
    {
        ruleActionSensorError(write, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, "config/", key);
        return;
    }

    if (!ruleActionSensorValue(key, &value))
    {
        ruleActionSensorError(write, RULE_ACTION_ERR_INVALID_VALUE, "config/", key);
        return;
    }

    /* a virtual sensor's every config item the client's to set */
    if (write->virtual)
    {
        if (sink->setVirtual(sink->context, write->id, name, &value) == MODEL_ITEM_REFUSED)
            ruleActionSensorError(write, RULE_ACTION_ERR_INVALID_VALUE, "config/", key);
        else
            ruleActionSensorSuccess(write, "config/", key, 0);

        return;
    }

    if (sink->isWritten(sink->context, item))
    {
        target.name = name;

        if (key->value == JSON_KEY_BOOL)
            target.value = Js_Bool(key->number != 0);
        else if (key->value == JSON_KEY_NUMBER)
            target.value = Js_Number(key->number);
        else
            target.value = Js_StaticString(key->text, Dc_strnlen(key->text, sizeof(key->text)));

        if (sink->requestItems(sink->context, write->device->ieee, write->resource, &target, 1, &refusal) != 0)
            ruleActionSensorSuccess(write, "config/", key, 0);
        else if (refusal == DEVICE_REFUSED_INVALID_VALUE)
            ruleActionSensorError(write, RULE_ACTION_ERR_INVALID_VALUE, "config/", key);
        else if (refusal == DEVICE_REFUSED_FULL)
            ruleActionSensorError(write, RULE_ACTION_ERR_INTERNAL, "config/", key);
        else
            ruleActionSensorError(write, RULE_ACTION_ERR_ACTION, "config/", key);

        return;
    }

    if (item->def->access == 'R' || sink->isFromDevice(sink->context, item))
    {
        ruleActionSensorError(write, RULE_ACTION_ERR_PARAMETER_NOT_MODIFIABLE, "config/", key);
        return;
    }

    if (sink->setItem(sink->context, write->device->ieee, write->resource, name, &value) == MODEL_ITEM_REFUSED)
        ruleActionSensorError(write, RULE_ACTION_ERR_INVALID_VALUE, "config/", key);
    else
        ruleActionSensorSuccess(write, "config/", key, 0);
}

/* write begun for the sensor of id: 0 for no such sensor. */
static int ruleActionSensorBegin(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id)
{
    RuleActionInner_Begin(write, model, 0, sink);
    write->id = id;
    write->device = Model_ByRestId(model, 0, id, &write->resource);
    write->virtual = 0;

    if (!write->device)
        write->virtual = ModelVirtuals_ByIdConst(&model->virtuals, id);

    return write->device != 0 || write->virtual != 0;
}

/* legacy's invalid JSON (2) at the call's address, 400 */
static void ruleActionSensorInvalidJson(RuleActionWrite *write, const char *part)
{
    char address[RULE_ACTION_ADDRESS_MAX];

    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON,
                          RuleActionInner_Address("/sensors/", write->id, part, 0, address, sizeof(address)),
                          "body contains invalid JSON", "", "", "");
}

int RuleAction_SensorConfig(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                            const char *body, uint32_t length)
{
    uint32_t i;

    if (!ruleActionSensorBegin(write, model, sink, id))
        return 0;

    if (JsonKeys_Parse(body, length, &write->inner) != DC_OK)
    {
        ruleActionSensorInvalidJson(write, "/config");
        return 1;
    }

    for (i = 0; i < write->inner.count; i++)
        ruleActionSensorConfigKey(write, &write->inner.keys[i]);

    return 1;
}

int RuleAction_Sensor(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                      const char *body, uint32_t length)
{
    char attr[RULE_ACTION_SENSOR_KEY_MAX];
    const JsonKey *key;
    const JsonKey *config = 0;
    ModelValue value;
    uint32_t i;

    if (!ruleActionSensorBegin(write, model, sink, id))
        return 0;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        ruleActionSensorInvalidJson(write, "");
        return 1;
    }

    /* every key checked first, the first fault answered alone */
    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];
        (void)ruleActionSensorName("attr/", key, attr, sizeof(attr));

        if (Dc_streq(key->name, "config"))
        {
            config = key;
            continue;
        }

        if (Dc_streq(key->name, "name") &&
            (key->value != JSON_KEY_STRING || key->text[0] == '\0' ||
             Dc_strnlen(key->text, sizeof(key->text)) > RULE_ACTION_SENSOR_NAME_MAX))
        {
            ruleActionSensorFault(write, RULE_ACTION_ERR_INVALID_VALUE, "", key);
            return 1;
        }

        if (Dc_streq(key->name, "name"))
            continue;

        if (Dc_streq(key->name, "mode") || ruleActionSensorItem(write, attr))
            ruleActionSensorFault(write, RULE_ACTION_ERR_PARAMETER_NOT_MODIFIABLE, "", key);
        else
            ruleActionSensorFault(write, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, "", key);

        return 1;
    }

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (!Dc_streq(key->name, "name"))
            continue;

        (void)ruleActionSensorValue(key, &value);

        if ((write->virtual && sink->nameVirtual(sink->context, id, value.text) == MODEL_ITEM_REFUSED) ||
            (!write->virtual && sink->setItem(sink->context, write->device->ieee, write->resource, "attr/name",
                                              &value) == MODEL_ITEM_REFUSED))
            ruleActionSensorError(write, RULE_ACTION_ERR_INVALID_VALUE, "", key);
        else
            ruleActionSensorSuccess(write, "", key, 0);
    }

    /* config's keys, as PUT …/config takes them */
    if (config && JsonKeys_Parse(config->raw.text, config->raw.length, &write->inner) == DC_OK)
    {
        for (i = 0; i < write->inner.count; i++)
            ruleActionSensorConfigKey(write, &write->inner.keys[i]);
    }

    return 1;
}

int RuleAction_SensorState(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length)
{
    char name[RULE_ACTION_SENSOR_KEY_MAX];
    const JsonKey *key;
    ModelValue value;
    DcAtom atom;
    DcStr text;
    uint32_t setCount = 0;
    uint32_t i;

    if (!ruleActionSensorBegin(write, model, sink, id))
        return 0;

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        ruleActionSensorInvalidJson(write, "/state");
        return 1;
    }

    /* every key checked first, the first fault answered alone */
    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];
        text = ruleActionSensorName("state/", key, name, sizeof(name));
        atom = 0;

        /* a virtual sensor's every state item the client's to set */
        if (write->virtual && !ruleActionSensorItem(write, name))
        {
            ruleActionSensorFault(write, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, "state/", key);
            return 1;
        }

        if (write->virtual)
            continue;

        if ((Dc_streq(key->name, "buttonevent") && !ruleActionSensorItem(write, name)) ||
            (!Dc_streq(key->name, "buttonevent") &&
             (DcAtoms_Find(model->atoms, text, &atom) != DC_OK || !Model_ItemDef(model, atom))))
        {
            ruleActionSensorFault(write, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, "state/", key);
            return 1;
        }

        if (Dc_streq(key->name, "buttonevent") && (key->value != JSON_KEY_NUMBER || !key->isInteger))
        {
            ruleActionSensorFault(write, RULE_ACTION_ERR_INVALID_VALUE, "state/", key);
            return 1;
        }
    }

    /* one success holding each key set, as legacy writes it */
    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (!write->virtual && !Dc_streq(key->name, "buttonevent"))
            continue;

        (void)ruleActionSensorName("state/", key, name, sizeof(name));

        if (!ruleActionSensorValue(key, &value) ||
            (write->virtual && sink->setVirtual(sink->context, id, name, &value) == MODEL_ITEM_REFUSED) ||
            (!write->virtual &&
             sink->setItem(sink->context, write->device->ieee, write->resource, name, &value) == MODEL_ITEM_REFUSED))
            continue;

        ruleActionSensorSuccess(write, "state/", key, setCount > 0);
        setCount++;
    }

    /* none set: legacy's empty object */
    if (setCount == 0)
        RuleActionInner_Raw(write, DC_STR("{}"));

    return 1;
}

/* legacy's createSensor's: the keys a body may have, which of them are required, and the state
   and config keys a new sensor takes */
static const char *const s_createKeys[] = { "config", "manufacturername", "modelid", "name", "recycle", "state",
                                            "swversion", "type", "uniqueid" };
static const char *const s_createRequired[] = { "manufacturername", "modelid", "name", "swversion", "type",
                                                "uniqueid" };
static const char *const s_createState[] = { "alarm", "battery", "buttonevent", "carbonmonoxide", "consumption",
                                             "current", "fire", "flag", "humidity", "lightlevel", "localtime",
                                             "lowbattery", "open", "presence", "pressure", "power", "status",
                                             "tampered", "temperature", "vibration", "voltage", "water" };
static const char *const s_createConfig[] = { "battery", "duration", "delay", "mode", "offset", "on", "reachable",
                                              "url" };

static int ruleActionSensorIsOneOf(const char *name, const char *const *names, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (Dc_streq(name, names[i]))
            return 1;
    }

    return 0;
}

/* A new sensor's state or config keys checked against legacy's and the type's items: 0 and the
   fault when one is refused. */
static int ruleActionSensorCheckKeys(RuleActionWrite *write, const ModelVirtualSpec *spec, const char *prefix,
                                     const char *const *allowed, uint32_t allowedCount)
{
    char name[RULE_ACTION_SENSOR_KEY_MAX];
    char address[RULE_ACTION_SENSOR_KEY_MAX + 12];
    const JsonKeys *body = &write->inner;
    DcAtom atom;
    U_SStream ss;
    uint32_t i;
    uint32_t k;
    int isItem;

    for (i = 0; i < body->count; i++)
    {
        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/sensors/");
        U_sstream_put_str(&ss, body->keys[i].name);

        if (!ruleActionSensorIsOneOf(body->keys[i].name, allowed, allowedCount))
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, DcStr_Bounded(address, 64),
                                  "parameter, ", body->keys[i].name, ", not available", "");
            return 0;
        }

        atom = 0;
        isItem = 0;
        (void)DcAtoms_Find(write->model->atoms, ruleActionSensorName(prefix, &body->keys[i], name, sizeof(name)),
                           &atom);

        for (k = 0; atom != 0 && k < spec->itemCount; k++)
            isItem = isItem || spec->items[k].def->name == atom;

        if (!isItem)
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/sensors"), "parameter, ",
                                  body->keys[i].name, ", not available", "");
            return 0;
        }
    }

    return 1;
}

/* A new sensor's state or config keys set; 0 and the fault for a value not taken. */
static int ruleActionSensorSetKeys(RuleActionWrite *write, uint16_t id, const char *prefix)
{
    char address[24];
    char name[RULE_ACTION_SENSOR_KEY_MAX];
    const JsonKeys *body = &write->inner;
    ModelValue value;
    U_SStream ss;
    uint32_t i;

    for (i = 0; i < body->count; i++)
    {
        (void)ruleActionSensorName(prefix, &body->keys[i], name, sizeof(name));

        if (!ruleActionSensorValue(&body->keys[i], &value) ||
            write->sink->setVirtual(write->sink->context, id, name, &value) == MODEL_ITEM_REFUSED)
        {
            U_sstream_init(&ss, address, sizeof(address));
            U_sstream_put_str(&ss, "/sensors/");
            U_sstream_put_str(&ss, prefix);
            address[U_sstream_pos(&ss) - 1] = '\0';
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DcStr_Bounded(address, 64),
                                  "invalid value, ", body->keys[i].text, "", "");
            return 0;
        }
    }

    return 1;
}

/* the body's object of key read into write->inner: 1, or 1 when it has none; 0 for one of no JSON */
static int ruleActionSensorInner(RuleActionWrite *write, const char *key, int *has)
{
    const JsonKey *inner = RuleActionInner_Key(&write->keys, key);

    *has = inner != 0;
    return !inner || JsonKeys_Parse(inner->raw.text, inner->raw.length, &write->inner) == DC_OK;
}

/* 1 when a sensor, a device's or a virtual one, has uniqueId, in either case, a hidden one's too */
static int ruleActionSensorHasUniqueId(const Model *model, DcStr uniqueId)
{
    char text[MODEL_UID_MAX];
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t i;
    uint32_t r;

    if (ModelVirtuals_ByUniqueId(&model->virtuals, uniqueId))
        return 1;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        for (r = 0; device->isUsed && r < device->resourceCount; r++)
        {
            sub = &model->resources[device->firstResource + r];
            ModelUid_SubDevice(device->ieee, sub->endpoint, sub->hasCluster, sub->cluster, text);

            if (!sub->isLight && DcStr_EqualCaseless(uniqueId, DcStr_Bounded(text, sizeof(text))))
                return 1;
        }
    }

    return 0;
}

/* the search of legacy's searchNewSensors: joining opened, its answer */
static void ruleActionSensorSearch(RuleActionWrite *write)
{
    char duration[16];
    U_SStream ss;

    if (write->sink->search(write->sink->context, RULE_ACTION_SEARCH_S) != DC_OK)
    {
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_NOT_CONNECTED, DC_STR("/sensors"), "Not connected", "", "",
                              "");
        return;
    }

    U_sstream_init(&ss, duration, sizeof(duration));
    U_sstream_put_ulonglong(&ss, RULE_ACTION_SEARCH_S);
    RuleActionInner_Success(write, DC_STR("/sensors"), DC_STR("\"Searching for new devices\""), 0);
    RuleActionInner_Success(write, DC_STR("/sensors/duration"), DcStr_Make(duration, U_sstream_pos(&ss)), 1);
}

/* 1 when body is none, or an empty object: legacy's search, not a virtual sensor */
static int ruleActionSensorIsEmptyBody(const char *body, uint32_t length)
{
    uint32_t i;
    uint32_t braces = 0;

    for (i = 0; i < length; i++)
    {
        if (body[i] == '{' || body[i] == '}')
            braces++;
        else if (body[i] != ' ' && body[i] != '\t' && body[i] != '\r' && body[i] != '\n')
            return 0;
    }

    return braces == 0 || braces == 2;
}

void RuleAction_SensorCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                             const char *body, uint32_t length)
{
    const ModelVirtualSpec *spec;
    const JsonKey *key;
    DcAtom type = 0;
    uint16_t made;
    uint32_t i;
    int hasState;
    int hasConfig;

    RuleActionInner_Begin(write, model, 0, sink);

    if (ruleActionSensorIsEmptyBody(body, length))
    {
        ruleActionSensorSearch(write);
        return;
    }

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/sensors"),
                              "body contains invalid JSON", "", "", "");
        return;
    }

    for (i = 0; i < sizeof(s_createRequired) / sizeof(s_createRequired[0]); i++)
    {
        key = RuleActionInner_Key(&write->keys, s_createRequired[i]);

        if (!key || key->value != JSON_KEY_STRING)
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_MISSING_PARAMETER, DC_STR("/sensors"),
                                  "invalid/missing parameters in body", "", "", "");
            return;
        }
    }

    for (i = 0; i < write->keys.count; i++)
    {
        if (!ruleActionSensorIsOneOf(write->keys.keys[i].name, s_createKeys,
                                     sizeof(s_createKeys) / sizeof(s_createKeys[0])))
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_PARAMETER_NOT_AVAILABLE, DC_STR("/sensors"),
                                  "parameter, ", write->keys.keys[i].name, ", not available", "");
            return;
        }
    }

    key = RuleActionInner_Key(&write->keys, "type");

    if (!DcStr_StartsWith(DcStr_Bounded(key->text, sizeof(key->text)), DC_STR("CLIP")))
    {
        RuleActionInner_Fault(write, 501, RULE_ACTION_ERR_NOT_ALLOWED_SENSOR_TYPE, DC_STR("/sensors"),
                              "Not allowed to create sensor type", "", "", "");
        return;
    }

    (void)DcAtoms_Find(model->atoms, DcStr_Bounded(key->text, sizeof(key->text)), &type);
    spec = ModelVirtuals_Spec(&model->virtuals, type);

    if (!spec)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/sensors"), "invalid value, ",
                              key->text, ", for parameter, type", "");
        return;
    }

    key = RuleActionInner_Key(&write->keys, "uniqueid");

    /* by uniqueid alone: a short one is no id */
    if (ruleActionSensorHasUniqueId(model, DcStr_Bounded(key->text, sizeof(key->text))))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_DUPLICATE, DC_STR("/sensors"), "sensor with uniqueid, ",
                              key->text, ", already exists", "");
        return;
    }

    /* state and config checked before anything is made */
    if ((!ruleActionSensorInner(write, "state", &hasState) ||
         (hasState && !ruleActionSensorCheckKeys(write, spec, "state/", s_createState,
                                                 sizeof(s_createState) / sizeof(s_createState[0])))) ||
        (!ruleActionSensorInner(write, "config", &hasConfig) ||
         (hasConfig && !ruleActionSensorCheckKeys(write, spec, "config/", s_createConfig,
                                                  sizeof(s_createConfig) / sizeof(s_createConfig[0])))))
    {
        if (write->answerCount == 0)
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, DC_STR("/sensors"),
                                  "body contains invalid JSON", "", "", "");

        return;
    }

    made = sink->addVirtual(sink->context,
                            DcStr_Bounded(RuleActionInner_Key(&write->keys, "type")->text, JSON_KEY_TEXT_MAX),
                            DcStr_Bounded(RuleActionInner_Key(&write->keys, "uniqueid")->text, JSON_KEY_TEXT_MAX),
                            DcStr_Bounded(RuleActionInner_Key(&write->keys, "name")->text, JSON_KEY_TEXT_MAX),
                            DcStr_Bounded(RuleActionInner_Key(&write->keys, "modelid")->text, JSON_KEY_TEXT_MAX),
                            DcStr_Bounded(RuleActionInner_Key(&write->keys, "manufacturername")->text,
                                          JSON_KEY_TEXT_MAX),
                            DcStr_Bounded(RuleActionInner_Key(&write->keys, "swversion")->text, JSON_KEY_TEXT_MAX));

    if (made == 0)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_SENSOR_LIST_FULL, DC_STR("/sensors/"),
                              "The Sensor List has reached its maximum capacity of 1000 sensors", "", "", "");
        return;
    }

    if ((ruleActionSensorInner(write, "state", &hasState) && hasState &&
         !ruleActionSensorSetKeys(write, made, "state/")) ||
        (ruleActionSensorInner(write, "config", &hasConfig) && hasConfig &&
         !ruleActionSensorSetKeys(write, made, "config/")))
    {
        (void)sink->deleteVirtual(sink->context, made);
        return;
    }

    RuleActionInner_SuccessId(write, made);
}

int RuleAction_SensorDelete(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                            const char *body, uint32_t length)
{
    char address[32];
    const JsonKey *reset = 0;
    DcStatus status;
    uint32_t i;
    int isEmpty = 1;

    if (!ruleActionSensorBegin(write, model, sink, id))
        return 0;

    for (i = 0; i < length; i++)
        isEmpty = isEmpty && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n');

    /* the body checked before anything is deleted, where legacy deletes first */
    if (!isEmpty && JsonKeys_Parse(body, length, &write->keys) == DC_OK)
        reset = RuleActionInner_Key(&write->keys, "reset");

    if (reset && reset->value != JSON_KEY_BOOL)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DC_STR("/sensors"), "invalid value, ",
                              reset->text, ", for parameter, reset", "");
        return 1;
    }

    if (!write->device)
        status = sink->deleteVirtual(sink->context, id);
    else if (reset && reset->number != 0)
        status = sink->deleteDevice(sink->context, write->device->ieee);
    else
        status = sink->hideSensor(sink->context, write->device->ieee, write->resource);

    if (status != DC_OK)
    {
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_BRIDGE_BUSY, DC_STR("/sensors"), "Internal error, 951", "",
                              "", "");
        return 1;
    }

    /* its whole device's reset tells the reset, else the sensor's id */
    if (write->device && reset && reset->number != 0)
        RuleActionInner_SuccessBool(write, RuleActionInner_Address("/sensors/", id, "/reset", 0, address,
                                                                   sizeof(address)),
                                    1);
    else
        RuleActionInner_SuccessId(write, id);

    return 1;
}
