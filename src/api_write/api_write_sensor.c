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
#include "api_write_inner.h"

#define API_WRITE_SENSOR_NAME_MAX 32      /* legacy's longest name of a sensor */
#define API_WRITE_SENSOR_KEY_MAX (JSON_KEY_NAME_MAX + 8)

/* "/sensors/<id>/<a><b>" into out, the id as the path writes it */
static DcStr apiWriteSensorAddress(const ApiWrite *write, const char *a, const char *b, char *out,
                                     uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/sensors/");

    if (write->pathId.length > 0)
        U_sstream_put_strn(&ss, write->pathId.text, write->pathId.length);
    else
        U_sstream_put_ulonglong(&ss, write->id);

    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

/* One error: type at "/sensors/<id>/<prefix><key>", its description legacy's. */
static void apiWriteSensorError(ApiWrite *write, uint32_t type, const char *prefix, const JsonKey *key)
{
    char address[API_WRITE_ADDRESS_MAX];
    DcStr at = apiWriteSensorAddress(write, prefix, key->name, address, sizeof(address));

    if (type == API_WRITE_ERR_INVALID_VALUE)
        ApiWriteInner_Error(write, type, at, "invalid value, ", key->text, ", for parameter, ", key->name);
    else if (type == API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE)
        ApiWriteInner_Error(write, type, at, "parameter, ", key->name, ", not modifiable", "");
    else if (type == API_WRITE_ERR_PARAMETER_NOT_AVAILABLE)
        ApiWriteInner_Error(write, type, at, "parameter, ", key->name, ", not available", "");
    else if (type == API_WRITE_ERR_ACTION)
        ApiWriteInner_Error(write, type, at, "Could not set attribute", "", "", "");
    else
        ApiWriteInner_Error(write, type, at, API_WRITE_BUSY_TEXT, "", "", "");
}

/* One error alone, 400. */
static void apiWriteSensorFault(ApiWrite *write, uint32_t type, const char *prefix, const JsonKey *key)
{
    write->answerCount = 0;
    write->status = 400;
    apiWriteSensorError(write, type, prefix, key);
}

/* key's value as JSON, as the body wrote it in kind */
static DcStr apiWriteSensorValueJson(const JsonKey *key, char *out, uint32_t cap)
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
        JsonWrite_String(&json, JsonKey_Text(key));

    if (JsonWrite_Finish(&json, &written) != DC_OK)
        written = DC_STR("null");

    return written;
}

/* One success: {"/sensors/<id>/<prefix><key>": its value as written}, joined into the one before. */
static void apiWriteSensorSuccess(ApiWrite *write, const char *prefix, const JsonKey *key, int isAlso)
{
    char address[API_WRITE_ADDRESS_MAX];
    char value[API_WRITE_TEXT_MAX];

    ApiWriteInner_Success(write, apiWriteSensorAddress(write, prefix, key->name, address, sizeof(address)),
                            apiWriteSensorValueJson(key, value, sizeof(value)), isAlso);
}

static const ModelItem *apiWriteSensorItem(const ApiWrite *write, const char *name)
{
    return Model_ObjectItem(write->in->state.model, &write->object, name);
}/* key's value as the model takes it: 0 for a list, an object or null. */
static int apiWriteSensorValue(const JsonKey *key, ModelValue *out)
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
    out->text = JsonKey_Text(key);
    return 1;
}

static DcStr apiWriteSensorName(const char *prefix, const JsonKey *key, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, prefix);
    U_sstream_put_str(&ss, key->name);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

/* A door lock's lock as deCONZ v2 sends it to any: true the command lock, false unlock, its
   success at once; a request refused as deCONZ v2 answers a task it did not queue. */
static void apiWriteSensorLock(ApiWrite *write, const JsonKey *key)
{
    DeviceCommandIn command;
    DeviceRefusal refusal = DEVICE_REFUSED_NONE;

    if (key->value != JSON_KEY_BOOL)
    {
        apiWriteSensorError(write, API_WRITE_ERR_INVALID_VALUE, "config/", key);
        return;
    }

    Dc_memset(&command, 0, sizeof(command));
    command.name = DC_STR("unlock");

    if (key->number != 0)
        command.name = DC_STR("lock");

    if (write->in->sink->requestCommands(write->object.device->ieee, write->object.resource, &command, 1,
                                         &refusal) != 0)
        apiWriteSensorSuccess(write, "config/", key, 0);
    else if (refusal == DEVICE_REFUSED_FULL)
        apiWriteSensorError(write, API_WRITE_ERR_INTERNAL, "config/", key);
    else
        apiWriteSensorError(write, API_WRITE_ERR_ACTION, "config/", key);
}

/* One config key, its success or error. */
static void apiWriteSensorConfigKey(ApiWrite *write, const JsonKey *key)
{
    const ApiWriteSink *sink = write->in->sink;
    char name[API_WRITE_SENSOR_KEY_MAX];
    char address[API_WRITE_ADDRESS_MAX];
    const ModelItem *item;
    ModelValue value;
    DeviceTarget target;
    ApiWriteItemVerdict verdict;

    (void)apiWriteSensorName("config/", key, name, sizeof(name));
    item = apiWriteSensorItem(write, name);

    /* a virtual sensor's hidden one too, as the Daylight sensor's lat and long are set */
    if (!item || (!item->isPublic && !write->object.virtual))
    {
        apiWriteSensorError(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, "config/", key);
        return;
    }

    if (!apiWriteSensorValue(key, &value))
    {
        apiWriteSensorError(write, API_WRITE_ERR_INVALID_VALUE, "config/", key);
        return;
    }

    /* a virtual sensor's every config item the client's to set */
    if (write->object.virtual)
    {
        if (sink->setVirtual(write->id, name, &value) == MODEL_ITEM_REFUSED)
            apiWriteSensorError(write, API_WRITE_ERR_INVALID_VALUE, "config/", key);
        else
            apiWriteSensorSuccess(write, "config/", key, 0);

        return;
    }

    /* lock by its name alone, where the DDF writes none of it: both lock DDFs parse it only */
    if (Dc_streq(key->name, "lock") && !Device_IsItemWritten(write->in->state.devices, item))
    {
        apiWriteSensorLock(write, key);
        return;
    }

    target.name = DcStr_Bounded(name, sizeof(name));

    if (key->value == JSON_KEY_BOOL)
        target.value = Js_Bool(key->number != 0);
    else if (key->value == JSON_KEY_NUMBER)
        target.value = Js_Number(key->number);
    else
        target.value = Js_StaticString(value.text.text, value.text.length);

    verdict = ApiWriteInner_SetObjectItems(write, &target, 1, 0);

    if (verdict == API_WRITE_ITEM_SET)
    {
        apiWriteSensorSuccess(write, "config/", key, 0);
        return;
    }

    ApiWriteInner_ItemError(write, verdict, apiWriteSensorAddress(write, "config/", key->name, address, sizeof(address)),
                            key->name, key->text, key->name);
}

/* a delete's success, its id as the path writes it, as legacy's req.path[3]: a sensor found by
   it, so its text is an id or a uniqueid, nothing JSON escapes */
static void apiWriteSensorSuccessId(ApiWrite *write, uint16_t id)
{
    char text[API_WRITE_ADDRESS_MAX];
    U_SStream ss;

    if (write->pathId.length == 0)
    {
        ApiWriteInner_SuccessId(write, id);
        return;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_char(&ss, '"');
    U_sstream_put_strn(&ss, write->pathId.text, write->pathId.length);
    U_sstream_put_char(&ss, '"');
    ApiWriteInner_Success(write, DC_STR("id"), DcStr_Make(text, U_sstream_pos(&ss)), 0);
}

/* the sensor of id, a device's or a virtual one, kept in write: 0 for no such sensor */
static int apiWriteSensorFind(ApiWrite *write, uint16_t id)
{
    write->id = id;
    return Model_SensorOf(write->in->state.model, id, &write->object);
}
/* legacy's invalid JSON (2) at the call's address, 400 */
static void apiWriteSensorInvalidJson(ApiWrite *write, const char *part)
{
    char address[API_WRITE_ADDRESS_MAX];

    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON,
                          ApiWriteInner_ObjectAddress(write, "/sensors/", write->id, part, 0, address, sizeof(address)),
                          "body contains invalid JSON", "", "", "");
}

int ApiWriteSensor_Config(ApiWrite *write, uint16_t id, DcStr body)
{
    uint32_t i;

    if (!apiWriteSensorFind(write, id))
        return 0;

    if (JsonKeys_Parse(body, &write->inner) != DC_OK)
    {
        apiWriteSensorInvalidJson(write, "/config");
        return 1;
    }

    for (i = 0; i < write->inner.count; i++)
        apiWriteSensorConfigKey(write, &write->inner.keys[i]);

    return 1;
}

/* PUT /sensors/<id>'s keys checked first, the first fault answered alone: a name of legacy's
   length and config; mode and an attribute the sensor has not modifiable, any other not
   available. 1, its config in *config, or 0 */
static int apiWriteSensorSetChecked(ApiWrite *write, const JsonKey **config)
{
    char attr[API_WRITE_SENSOR_KEY_MAX];
    const JsonKey *key;
    uint32_t i;

    *config = 0;

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];
        (void)apiWriteSensorName("attr/", key, attr, sizeof(attr));

        if (Dc_streq(key->name, "config"))
        {
            *config = key;
            continue;
        }

        if (Dc_streq(key->name, "name") &&
            (key->value != JSON_KEY_STRING || key->text[0] == '\0' ||
             Dc_strnlen(key->text, sizeof(key->text)) > API_WRITE_SENSOR_NAME_MAX))
        {
            apiWriteSensorFault(write, API_WRITE_ERR_INVALID_VALUE, "", key);
            return 0;
        }

        if (Dc_streq(key->name, "name"))
            continue;

        if (Dc_streq(key->name, "mode") || apiWriteSensorItem(write, attr))
            apiWriteSensorFault(write, API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE, "", key);
        else
            apiWriteSensorFault(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, "", key);

        return 0;
    }

    return 1;
}

/* the sensor of id named as the body says, its success or its error */
static void apiWriteSensorNamed(ApiWrite *write, uint16_t id)
{
    const ApiWriteSink *sink = write->in->sink;
    const JsonKey *key = JsonKeys_Find(&write->keys, "name");
    ModelValue value;

    if (!key)
        return;

    (void)apiWriteSensorValue(key, &value);

    if ((write->object.virtual && sink->nameVirtual(id, value.text) == MODEL_ITEM_REFUSED) ||
        (!write->object.virtual &&
         sink->setItem(write->object.device->ieee, write->object.resource, "attr/name", &value) == MODEL_ITEM_REFUSED))
        apiWriteSensorError(write, API_WRITE_ERR_INVALID_VALUE, "", key);
    else
        apiWriteSensorSuccess(write, "", key, 0);
}

int ApiWriteSensor_Set(ApiWrite *write, uint16_t id, DcStr body)
{
    const JsonKey *config;
    uint32_t i;

    if (!apiWriteSensorFind(write, id))
        return 0;

    if (JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        apiWriteSensorInvalidJson(write, "");
        return 1;
    }

    if (!apiWriteSensorSetChecked(write, &config))
        return 1;

    apiWriteSensorNamed(write, id);

    /* config's keys, as PUT …/config takes them */
    if (config && JsonKeys_Parse(config->raw, &write->inner) == DC_OK)
    {
        for (i = 0; i < write->inner.count; i++)
            apiWriteSensorConfigKey(write, &write->inner.keys[i]);
    }

    return 1;
}

/* PUT …/state's keys checked first, the first fault answered alone: of a virtual sensor its
   every state item, of a device's buttonevent an integer and any other an item there is. 1, or 0 */
static int apiWriteSensorStateChecked(ApiWrite *write)
{
    const Model *model = write->in->state.model;
    char name[API_WRITE_SENSOR_KEY_MAX];
    const JsonKey *key;
    DcAtom atom;
    DcStr text;
    uint32_t i;

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];
        text = apiWriteSensorName("state/", key, name, sizeof(name));
        atom = 0;

        if (write->object.virtual && !apiWriteSensorItem(write, name))
        {
            apiWriteSensorFault(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, "state/", key);
            return 0;
        }

        if (write->object.virtual)
            continue;

        if ((Dc_streq(key->name, "buttonevent") && !apiWriteSensorItem(write, name)) ||
            (!Dc_streq(key->name, "buttonevent") &&
             (DcAtoms_Find(model->atoms, text, &atom) != DC_OK || !Model_ItemDef(model, atom))))
        {
            apiWriteSensorFault(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, "state/", key);
            return 0;
        }

        if (Dc_streq(key->name, "buttonevent") && (key->value != JSON_KEY_NUMBER || !key->isInteger))
        {
            apiWriteSensorFault(write, API_WRITE_ERR_INVALID_VALUE, "state/", key);
            return 0;
        }
    }

    return 1;
}

/* the state keys set, of a virtual sensor each, of a device's buttonevent: one success holding each
   set, as legacy writes it; the count set */
static uint32_t apiWriteSensorStateSet(ApiWrite *write, uint16_t id)
{
    const ApiWriteSink *sink = write->in->sink;
    char name[API_WRITE_SENSOR_KEY_MAX];
    const JsonKey *key;
    ModelValue value;
    uint32_t setCount = 0;
    uint32_t i;

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (!write->object.virtual && !Dc_streq(key->name, "buttonevent"))
            continue;

        (void)apiWriteSensorName("state/", key, name, sizeof(name));

        if (!apiWriteSensorValue(key, &value) ||
            (write->object.virtual && sink->setVirtual(id, name, &value) == MODEL_ITEM_REFUSED) ||
            (!write->object.virtual &&
             sink->setItem(write->object.device->ieee, write->object.resource, name, &value) == MODEL_ITEM_REFUSED))
            continue;

        apiWriteSensorSuccess(write, "state/", key, setCount > 0);
        setCount++;
    }

    return setCount;
}

int ApiWriteSensor_State(ApiWrite *write, uint16_t id, DcStr body)
{
    if (!apiWriteSensorFind(write, id))
        return 0;

    if (JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        apiWriteSensorInvalidJson(write, "/state");
        return 1;
    }

    if (!apiWriteSensorStateChecked(write))
        return 1;

    /* none set: legacy's empty object */
    if (apiWriteSensorStateSet(write, id) == 0)
        ApiWriteInner_NoneTaken(write);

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

static int apiWriteSensorIsOneOf(const char *name, const char *const *names, uint32_t count)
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
static int apiWriteSensorCheckKeys(ApiWrite *write, const ModelVirtualSpec *spec, const char *prefix,
                                     const char *const *allowed, uint32_t allowedCount)
{
    char name[API_WRITE_SENSOR_KEY_MAX];
    char address[API_WRITE_SENSOR_KEY_MAX + 12];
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

        if (!apiWriteSensorIsOneOf(body->keys[i].name, allowed, allowedCount))
        {
            ApiWriteInner_Fault(write, 400, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE,
                                  DcStr_Make(address, U_sstream_pos(&ss)),
                                  "parameter, ", body->keys[i].name, ", not available", "");
            return 0;
        }

        atom = 0;
        isItem = 0;
        (void)DcAtoms_Find(write->in->state.model->atoms,
                           apiWriteSensorName(prefix, &body->keys[i], name, sizeof(name)), &atom);

        for (k = 0; atom != 0 && k < spec->itemCount; k++)
            isItem = isItem || spec->items[k].def->name == atom;

        if (!isItem)
        {
            ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/sensors"), "parameter, ",
                                  body->keys[i].name, ", not available", "");
            return 0;
        }
    }

    return 1;
}

/* A new sensor's state or config keys set, section "state" or "config"; 0 and the fault for a
   value not taken, at /sensors/<section>. */
static int apiWriteSensorSetKeys(ApiWrite *write, uint16_t id, const char *section)
{
    char address[24];
    char prefix[8];
    char name[API_WRITE_SENSOR_KEY_MAX];
    const JsonKeys *body = &write->inner;
    ModelValue value;
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, prefix, sizeof(prefix));
    U_sstream_put_str(&ss, section);
    U_sstream_put_str(&ss, "/");

    for (i = 0; i < body->count; i++)
    {
        (void)apiWriteSensorName(prefix, &body->keys[i], name, sizeof(name));

        if (!apiWriteSensorValue(&body->keys[i], &value) ||
            write->in->sink->setVirtual(id, name, &value) == MODEL_ITEM_REFUSED)
        {
            U_sstream_init(&ss, address, sizeof(address));
            U_sstream_put_str(&ss, "/sensors/");
            U_sstream_put_str(&ss, section);
            ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DcStr_Make(address, U_sstream_pos(&ss)),
                                  "invalid value, ", body->keys[i].text, "", "");
            return 0;
        }
    }

    return 1;
}

/* the body's object of key read into write->inner: 1, or 1 when it has none; 0 for one of no JSON */
static int apiWriteSensorInner(ApiWrite *write, const char *key, int *has)
{
    const JsonKey *inner = JsonKeys_Find(&write->keys, key);

    *has = inner != 0;
    return !inner || JsonKeys_Parse(inner->raw, &write->inner) == DC_OK;
}


/* the search of legacy's searchNewSensors: joining opened, its answer */
static void apiWriteSensorSearch(ApiWrite *write)
{
    char duration[16];
    U_SStream ss;

    if (write->in->sink->search(API_WRITE_SEARCH_S) != DC_OK)
    {
        ApiWriteInner_Fault(write, 503, API_WRITE_ERR_NOT_CONNECTED, DC_STR("/sensors"), "Not connected", "", "",
                              "");
        return;
    }

    U_sstream_init(&ss, duration, sizeof(duration));
    U_sstream_put_ulonglong(&ss, API_WRITE_SEARCH_S);
    ApiWriteInner_Success(write, DC_STR("/sensors"), DC_STR("\"Searching for new devices\""), 0);
    ApiWriteInner_Success(write, DC_STR("/sensors/duration"), DcStr_Make(duration, U_sstream_pos(&ss)), 1);
}

/* a new sensor's keys: those required, none legacy's createSensor has not, a CLIP type the model
   knows and a uniqueid no sensor has; its type's spec, or 0 and the fault */
static const ModelVirtualSpec *apiWriteSensorNewSpec(ApiWrite *write)
{
    const Model *model = write->in->state.model;
    const ModelVirtualSpec *spec;
    const JsonKey *key;
    DcAtom type = 0;
    uint32_t i;

    for (i = 0; i < sizeof(s_createRequired) / sizeof(s_createRequired[0]); i++)
    {
        key = JsonKeys_Find(&write->keys, s_createRequired[i]);

        if (!key || key->value != JSON_KEY_STRING)
        {
            ApiWriteInner_Fault(write, 400, API_WRITE_ERR_MISSING_PARAMETER, DC_STR("/sensors"),
                                  "invalid/missing parameters in body", "", "", "");
            return 0;
        }
    }

    for (i = 0; i < write->keys.count; i++)
    {
        if (!apiWriteSensorIsOneOf(write->keys.keys[i].name, s_createKeys,
                                     sizeof(s_createKeys) / sizeof(s_createKeys[0])))
        {
            ApiWriteInner_Fault(write, 400, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, DC_STR("/sensors"),
                                  "parameter, ", write->keys.keys[i].name, ", not available", "");
            return 0;
        }
    }

    key = JsonKeys_Find(&write->keys, "type");

    if (!DcStr_StartsWith(JsonKey_Text(key), DC_STR("CLIP")))
    {
        ApiWriteInner_Fault(write, 501, API_WRITE_ERR_NOT_ALLOWED_SENSOR_TYPE, DC_STR("/sensors"),
                              "Not allowed to create sensor type", "", "", "");
        return 0;
    }

    (void)DcAtoms_Find(model->atoms, JsonKey_Text(key), &type);
    spec = ModelVirtuals_Spec(&model->virtuals, type);

    if (!spec)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/sensors"), "invalid value, ",
                              key->text, ", for parameter, type", "");
        return 0;
    }

    key = JsonKeys_Find(&write->keys, "uniqueid");

    /* by uniqueid alone: a short one is no id */
    if (Model_HasSensorUid(model, JsonKey_Text(key)))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_DUPLICATE, DC_STR("/sensors"), "sensor with uniqueid, ",
                              key->text, ", already exists", "");
        return 0;
    }

    return spec;
}

/* a new sensor's state and config checked before anything is made: 1, or 0 and the fault */
static int apiWriteSensorNewItems(ApiWrite *write, const ModelVirtualSpec *spec)
{
    int hasState;
    int hasConfig;

    if ((apiWriteSensorInner(write, "state", &hasState) &&
         (!hasState || apiWriteSensorCheckKeys(write, spec, "state/", s_createState,
                                                 sizeof(s_createState) / sizeof(s_createState[0])))) &&
        (apiWriteSensorInner(write, "config", &hasConfig) &&
         (!hasConfig || apiWriteSensorCheckKeys(write, spec, "config/", s_createConfig,
                                                  sizeof(s_createConfig) / sizeof(s_createConfig[0])))))
        return 1;

    if (write->answerCount == 0)
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/sensors"),
                              "body contains invalid JSON", "", "", "");

    return 0;
}

/* the new sensor of id's state and config set: 1, or 0 and the fault of a value not taken */
static int apiWriteSensorNewSet(ApiWrite *write, uint16_t id)
{
    int hasState;
    int hasConfig;

    return !((apiWriteSensorInner(write, "state", &hasState) && hasState &&
              !apiWriteSensorSetKeys(write, id, "state")) ||
             (apiWriteSensorInner(write, "config", &hasConfig) && hasConfig &&
              !apiWriteSensorSetKeys(write, id, "config")));
}

void ApiWriteSensor_Create(ApiWrite *write, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    const ApiWriteSink *sink = in->sink;
    const ModelVirtualSpec *spec;
    uint16_t made;
    DcStatus status;

    status = JsonKeys_Parse(body, &write->keys);

    /* legacy searches when the body is no object of a key, whatever it is; a sensor of one */
    if (status == DC_ERR_INVALID)
    {
        apiWriteSensorSearch(write);
        return;
    }

    if (status != DC_OK)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/sensors"),
                              "body contains invalid JSON", "", "", "");
        return;
    }

    spec = apiWriteSensorNewSpec(write);

    if (!spec || !apiWriteSensorNewItems(write, spec))
        return;

    made = sink->addVirtual(JsonKey_Text(JsonKeys_Find(&write->keys, "type")),
                            JsonKey_Text(JsonKeys_Find(&write->keys, "uniqueid")),
                            JsonKey_Text(JsonKeys_Find(&write->keys, "name")),
                            JsonKey_Text(JsonKeys_Find(&write->keys, "modelid")),
                            JsonKey_Text(JsonKeys_Find(&write->keys, "manufacturername")),
                            JsonKey_Text(JsonKeys_Find(&write->keys, "swversion")));

    if (made == 0)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_SENSOR_LIST_FULL, DC_STR("/sensors/"),
                              "The Sensor List has reached its maximum capacity of 1000 sensors", "", "", "");
        return;
    }

    if (!apiWriteSensorNewSet(write, made))
    {
        (void)sink->deleteVirtual(made);
        return;
    }

    ApiWriteInner_SuccessId(write, made);
}

int ApiWriteSensor_Delete(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteInputs *in = write->in;
    const ApiWriteSink *sink = in->sink;
    char address[32];
    const JsonKey *reset = 0;
    DcStatus status;

    if (!apiWriteSensorFind(write, id))
        return 0;

    /* the body checked before anything is deleted, where legacy deletes first */
    if (DcStr_Trimmed(body).length > 0 && JsonKeys_Parse(body, &write->keys) == DC_OK)
        reset = JsonKeys_Find(&write->keys, "reset");

    if (reset && reset->value != JSON_KEY_BOOL)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DC_STR("/sensors"), "invalid value, ",
                              reset->text, ", for parameter, reset", "");
        return 1;
    }

    if (!write->object.device)
        status = sink->deleteVirtual(id);
    else if (reset && reset->number != 0)
        status = sink->deleteDevice(write->object.device->ieee);
    else
        status = sink->hideSensor(write->object.device->ieee, write->object.resource);

    if (status != DC_OK)
    {
        ApiWriteInner_Busy(write, DC_STR("/sensors"));
        return 1;
    }

    /* its whole device's reset tells the reset, else the sensor's id */
    if (write->object.device && reset && reset->number != 0)
        ApiWriteInner_SuccessBool(write, ApiWriteInner_ObjectAddress(write, "/sensors/", id, "/reset", 0, address,
                                                                         sizeof(address)),
                                    1);
    else
        apiWriteSensorSuccessId(write, id);

    return 1;
}
