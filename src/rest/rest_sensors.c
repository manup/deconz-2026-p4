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
#include "dc_time.h"
#include "model_uid.h"
#include "rest_body.h"
#include "rest_resource_json.h"
#include "rest_sensors.h"

/* What a sensor's own member writes, beside rest_resource_json.h's. */
typedef enum RestSensorKind
{
    REST_SENSOR_EP = REST_RESOURCE_FACE,    /* its endpoint */
    REST_SENSOR_MODE,               /* a switch's mode, legacy's default 1 (scenes) */
    REST_SENSOR_LASTUPDATED,        /* state.lastupdated: its state items' last heard */
    REST_SENSOR_ON,                 /* config.on, legacy's default true */
    REST_SENSOR_REACHABLE,          /* config.reachable, its device's state/reachable */
    REST_SENSOR_TEXT                /* a virtual sensor's name, model id, manufacturer or software version */
} RestSensorKind;

/* One sensor: its members, and the clocks its lastupdated is told by. */
typedef struct RestSensor
{
    RestResource base;
    const ModelVirtual *virtual;    /* of a virtual sensor, else 0 */
    uint32_t nowMs;
    uint64_t wallMs;
    int hasMode;
    int hasOn;
    int hasReachable;
    int isSwitch;
} RestSensor;

static RestSensor s_sensor;

/* the last search: when it began, and the sensors it found */
static struct
{
    int isStarted;
    char startText[DC_TIME_TEXT_LENGTH + 1];
    uint32_t count;
    uint16_t ids[REST_SENSORS_FOUND_MAX];
} s_search;

void RestSensors_Route(const RestRoute *route, HttpMethod method, RestSensorsRoute *out)
{
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    Dc_memset(out, 0, sizeof(*out));

    if (route->partCount == 3)
    {
        out->kind = REST_SENSORS_LIST;
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;
    }
    else if (route->partCount == 4 && DcStr_EqualText(route->parts[3], "new"))
    {
        out->kind = REST_SENSORS_NEW;
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 4 && !DcStr_EqualText(route->parts[3], "new"))
    {
        out->kind = REST_SENSORS_SENSOR;
        out->id = route->parts[3];
        out->isMethodKnown = isGet || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH ||
                             method == HTTP_METHOD_DELETE;
    }
    else if (route->partCount == 5 && DcStr_EqualText(route->parts[4], "state"))
    {
        out->kind = REST_SENSORS_STATE;
        out->id = route->parts[3];
        out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
    }
    else if (route->partCount == 5 && DcStr_EqualText(route->parts[4], "config"))
    {
        out->kind = REST_SENSORS_CONFIG;
        out->id = route->parts[3];
        out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
    }
}

uint16_t RestSensors_Id(const Model *model, DcStr text)
{
    char uniqueId[MODEL_UID_MAX];
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t i;
    uint32_t r;

    if (text.length < REST_SENSORS_UNIQUEID_MIN)
        return RestResource_Id(text);

    if (ModelVirtuals_ByUniqueId(&model->virtuals, text))
        return ModelVirtuals_ByUniqueId(&model->virtuals, text)->id;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        for (r = 0; device->isUsed && r < device->resourceCount; r++)
        {
            sub = &model->resources[device->firstResource + r];

            if (sub->isLight || sub->restId == 0)
                continue;

            ModelUid_SubDevice(device->ieee, sub->endpoint, sub->hasCluster, sub->cluster, uniqueId);

            if (DcStr_EqualCaseless(text, DcStr_Bounded(uniqueId, sizeof(uniqueId))))
                return sub->restId;
        }
    }

    return 0;
}

/* When item was last heard, by the wall clock, as /devices tells it; 0 when never. */
static uint64_t restSensorHeardMs(const ModelItem *item, uint32_t nowMs, uint64_t wallMs)
{
    uint32_t ago = nowMs - item->heardAtMs;

    if (item->isRestored && item->storedAtS > 0)
        return (uint64_t)item->storedAtS * 1000u;

    if (!item->isHeard || wallMs == 0 || ago > wallMs)
        return 0;

    return wallMs - ago;
}

/* state.lastupdated as legacy writes it: the last of its state items heard, in UTC to the
   millisecond, yyyy-MM-ddTHH:mm:ss.zzz; "none" when none was. */
static void restSensorLastUpdated(const RestSensor *sensor, JsonWrite *out)
{
    char text[DC_TIME_TEXT_LENGTH + 5];
    const RestResource *base = &sensor->base;
    const ModelItem *item;
    uint64_t lastMs = 0;
    uint64_t atMs;
    uint32_t ms;
    uint32_t i;

    /* a virtual sensor's is its own item, as legacy's row keeps it */
    for (i = 0; sensor->virtual && i < base->itemCount; i++)
    {
        item = &base->items[i];

        if (item->isSet && item->type == MODEL_ITEM_TIME &&
            DcStr_EqualText(DcAtoms_Text(base->model->atoms, item->def->name), "state/lastupdated"))
            lastMs = (uint64_t)item->number;
    }

    for (i = 0; !sensor->virtual && i < base->itemCount; i++)
    {
        item = &base->items[i];

        if (item->isReference ||
            !DcStr_StartsWith(DcAtoms_Text(base->model->atoms, item->def->name), DC_STR("state/")))
            continue;

        atMs = restSensorHeardMs(item, sensor->nowMs, sensor->wallMs);

        if (atMs > lastMs)
            lastMs = atMs;
    }

    if (lastMs == 0)
    {
        JsonWrite_String(out, DC_STR("none"));
        return;
    }

    DcTime_UtcText(lastMs, text);
    ms = (uint32_t)(lastMs % 1000u);
    text[DC_TIME_TEXT_LENGTH] = '.';
    text[DC_TIME_TEXT_LENGTH + 1] = (char)('0' + ms / 100u);
    text[DC_TIME_TEXT_LENGTH + 2] = (char)('0' + ms / 10u % 10u);
    text[DC_TIME_TEXT_LENGTH + 3] = (char)('0' + ms % 10u);
    JsonWrite_String(out, DcStr_Make(text, DC_TIME_TEXT_LENGTH + 4));
}

/* An item of the sensor's, or of its device's (isDevice); the ones legacy writes in forms
   of its own held for them. */
static void restSensorAddItem(RestSensor *sensor, const ModelItem *slot, int isDevice)
{
    const Model *model = sensor->base.model;
    DcStr name = DcAtoms_Text(model->atoms, slot->def->name);
    const ModelItem *item = Model_Value(model, slot);
    RestResourceEntry *entry;

    if (!slot->isPublic || DcStr_EqualText(name, "attr/id") || DcStr_EqualText(name, "attr/uniqueid") ||
        DcStr_EqualText(name, "attr/type") || DcStr_EqualText(name, "attr/ddf_hash") ||
        DcStr_EqualText(name, "attr/ddf_policy") || DcStr_EqualText(name, "state/lastupdated"))
        return;

    /* the device's own: only one set, and never its reachable, which is the sensor's config's */
    if (isDevice && (!item->isSet || DcStr_EqualText(name, "state/reachable")))
        return;

    /* legacy's mode is a switch's alone */
    if (DcStr_EqualText(name, "attr/mode") && !sensor->isSwitch)
        return;

    entry = RestResource_AddItem(&sensor->base, item, name, isDevice);

    if (!entry)
        return;

    if (DcStr_EqualText(name, "attr/mode"))
        sensor->hasMode = 1;
    else if (DcStr_EqualText(name, "config/on"))
        sensor->hasOn = 1;
    else if (DcStr_EqualText(name, "config/reachable"))
        sensor->hasReachable = 1;
}

/* The device's own item of name, its value's; 0 when it has none. */
static const ModelItem *restSensorDeviceItem(const RestSensor *sensor, const char *name)
{
    const Model *model = sensor->base.model;

    if (!sensor->base.device)
        return 0;

    const ModelItem *items = &model->deviceItems[Model_IndexOf(model, sensor->base.device) * MODEL_DEVICE_ITEM_MAX];
    uint32_t i;

    for (i = 0; i < model->deviceItemCount; i++)
    {
        if (items[i].def && DcStr_EqualText(DcAtoms_Text(model->atoms, items[i].def->name), name))
            return Model_Value(model, &items[i]);
    }

    return 0;
}

/* legacy's own members beside the items */
static void restSensorAddOwn(RestSensor *sensor)
{
    RestResource *base = &sensor->base;
    const ModelItem *reachable;
    uint8_t endpoint = 0;

    if (base->resource)
        endpoint = base->resource->endpoint;

    RestResource_AddAt(base, REST_RESOURCE_UNIQUEID, 0, 1, "uniqueid", 0, 0, 0);
    RestResource_AddAt(base, REST_RESOURCE_TYPE, 0, 1, "type", 0, 0, 0);
    RestResource_AddAt(base, REST_RESOURCE_ETAG, 0, 1, "etag", 0, 0, 0);
    RestResource_AddAt(base, REST_SENSOR_LASTUPDATED, 0, 2, "state", "lastupdated", 0, 0);

    /* a virtual sensor's names are its own, not its device's items */
    if (sensor->virtual)
    {
        RestResource_AddAt(base, REST_SENSOR_TEXT, 0, 1, "manufacturername", 0, 0, 0);
        RestResource_AddAt(base, REST_SENSOR_TEXT, 0, 1, "modelid", 0, 0, 0);
        RestResource_AddAt(base, REST_SENSOR_TEXT, 0, 1, "name", 0, 0, 0);
        RestResource_AddAt(base, REST_SENSOR_TEXT, 0, 1, "swversion", 0, 0, 0);
    }

    if (endpoint != 0 && endpoint != 0xff)
        RestResource_AddAt(base, REST_SENSOR_EP, 0, 1, "ep", 0, 0, 0);

    if (sensor->isSwitch && !sensor->hasMode)
        RestResource_AddAt(base, REST_SENSOR_MODE, 0, 1, "mode", 0, 0, 0);

    /* so config is never empty, as Home Assistant reads it */
    if (!sensor->hasOn)
        RestResource_AddAt(base, REST_SENSOR_ON, 0, 2, "config", "on", 0, 0);

    reachable = restSensorDeviceItem(sensor, "state/reachable");

    if (!sensor->hasReachable && reachable)
        RestResource_AddAt(base, REST_SENSOR_REACHABLE, reachable, 2, "config", "reachable", 0, 0);
}

/* A sensor's item and its own members (RestResourceMember). */
static void restSensorMember(const RestResource *resource, const RestResourceEntry *entry, JsonWrite *out)
{
    const RestSensor *sensor = (const RestSensor *)resource->face;

    if (entry->kind == REST_RESOURCE_ITEM || entry->kind == REST_SENSOR_REACHABLE)
    {
        RestResource_Value(entry->item, out);
    }
    else if (entry->kind == REST_SENSOR_EP)
    {
        JsonWrite_Int(out, resource->resource->endpoint);
    }
    else if (entry->kind == REST_SENSOR_MODE)
    {
        JsonWrite_Int(out, 1);
    }
    else if (entry->kind == REST_SENSOR_LASTUPDATED)
    {
        restSensorLastUpdated(sensor, out);
    }
    else if (entry->kind == REST_SENSOR_TEXT && DcStr_EqualText(entry->parts[0], "name"))
    {
        JsonWrite_String(out, DC_TEXT_GET(sensor->virtual->name));
    }
    else if (entry->kind == REST_SENSOR_TEXT && DcStr_EqualText(entry->parts[0], "modelid"))
    {
        JsonWrite_String(out, DC_TEXT_GET(sensor->virtual->modelId));
    }
    else if (entry->kind == REST_SENSOR_TEXT && DcStr_EqualText(entry->parts[0], "manufacturername"))
    {
        JsonWrite_String(out, DC_TEXT_GET(sensor->virtual->manufacturer));
    }
    else if (entry->kind == REST_SENSOR_TEXT)
    {
        JsonWrite_String(out, DC_TEXT_GET(sensor->virtual->swVersion));
    }
    else
    {
        JsonWrite_Bool(out, 1);
    }
}

/* The sensor of id built, its members sorted and its etag hashed: 0 for no such sensor. */
static int restSensorBuild(RestSensor *sensor, const Model *model, uint16_t id, uint32_t nowMs, uint64_t wallMs)
{
    const ModelItem *items;
    DcStr type;
    uint32_t i;

    Dc_memset(sensor, 0, sizeof(*sensor));
    sensor->nowMs = nowMs;
    sensor->wallMs = wallMs;

    if (!RestResource_Begin(&sensor->base, model, 0, id, restSensorMember, sensor) &&
        !RestResource_BeginVirtual(&sensor->base, model, id, restSensorMember, sensor))
        return 0;

    if (!sensor->base.device)
        sensor->virtual = ModelVirtuals_ByIdConst(&model->virtuals, id);

    type = DcAtoms_Text(model->atoms, sensor->base.type);
    sensor->isSwitch = DcStr_EndsWith(type, DC_STR("Switch"));

    for (i = 0; i < sensor->base.itemCount; i++)
        restSensorAddItem(sensor, &sensor->base.items[i], 0);

    for (i = 0; sensor->base.device && i < model->deviceItemCount; i++)
    {
        items = &model->deviceItems[Model_IndexOf(model, sensor->base.device) * MODEL_DEVICE_ITEM_MAX];
        restSensorAddItem(sensor, &items[i], 1);
    }

    restSensorAddOwn(sensor);
    RestResource_Finish(&sensor->base);
    return 1;
}

int RestSensors_Sensor(const Model *model, uint16_t id, uint32_t nowMs, uint64_t wallMs, JsonWrite *out)
{
    if (!restSensorBuild(&s_sensor, model, id, nowMs, wallMs))
        return 0;

    RestResource_Write(&s_sensor.base, 0, 0, out);
    return 1;
}

int RestSensors_Event(const Model *model, uint16_t id, const char *part, uint32_t nowMs, uint64_t wallMs,
                      JsonWrite *out)
{
    if (!restSensorBuild(&s_sensor, model, id, nowMs, wallMs))
        return 0;

    RestResource_Event(&s_sensor.base, "sensors", part, out);
    return 1;
}

int RestSensors_Added(const Model *model, uint16_t id, uint32_t nowMs, uint64_t wallMs, JsonWrite *out)
{
    if (!restSensorBuild(&s_sensor, model, id, nowMs, wallMs))
        return 0;

    RestResource_Added(&s_sensor.base, "sensors", "sensor", out);
    return 1;
}

/* A write's call: the sensor, its device and the answer's list being written. */
typedef struct RestSensorWrite
{
    const Model *model;
    const ModelDevice *device;      /* a device's sensor, or 0 */
    const ModelVirtual *virtual;    /* a virtual sensor, or 0 */
    uint32_t resource;
    uint16_t id;
    const RestSensorsWriter *writer;
    JsonWrite *out;
} RestSensorWrite;

static RestBody s_body;
static RestBody s_configBody;

/* "/sensors/<id>/<a><b>" into out */
static DcStr restSensorAddress(const RestSensorWrite *write, const char *a, const char *b, char *out, uint32_t cap)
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

/* One error of the list: type at "/sensors/<id>/<prefix><key>", its description legacy's. */
static void restSensorError(const RestSensorWrite *write, uint32_t type, const char *prefix, const RestBodyKey *key)
{
    char address[96];
    char description[160];
    U_SStream ss;

    U_sstream_init(&ss, description, sizeof(description));

    if (type == REST_ERR_INVALID_VALUE)
    {
        U_sstream_put_str(&ss, "invalid value, ");
        U_sstream_put_str(&ss, key->text);
        U_sstream_put_str(&ss, ", for parameter, ");
        U_sstream_put_str(&ss, key->name);
    }
    else if (type == REST_ERR_PARAMETER_NOT_MODIFIABLE)
    {
        U_sstream_put_str(&ss, "parameter, ");
        U_sstream_put_str(&ss, key->name);
        U_sstream_put_str(&ss, ", not modifiable");
    }
    else if (type == REST_ERR_PARAMETER_NOT_AVAILABLE)
    {
        U_sstream_put_str(&ss, "parameter, ");
        U_sstream_put_str(&ss, key->name);
        U_sstream_put_str(&ss, ", not available");
    }
    else if (type == REST_ERR_ACTION)
    {
        U_sstream_put_str(&ss, "Could not set attribute");
    }
    else
    {
        U_sstream_put_str(&ss, "Internal error, 951");
    }

    RestApi_ErrorEntry(write->out, type, restSensorAddress(write, prefix, key->name, address, sizeof(address)),
                       DcStr_Make(description, U_sstream_pos(&ss)));
}

/* One success of the list: {"/sensors/<id>/<prefix><key>": its value as written}. */
static void restSensorSuccess(const RestSensorWrite *write, const char *prefix, const RestBodyKey *key)
{
    char address[96];

    JsonWrite_ObjectBegin(write->out);
    JsonWrite_Key(write->out, DC_STR("success"));
    JsonWrite_ObjectBegin(write->out);
    JsonWrite_Key(write->out, restSensorAddress(write, prefix, key->name, address, sizeof(address)));

    if (key->value == REST_BODY_BOOL)
        JsonWrite_Bool(write->out, key->number != 0);
    else if (key->value == REST_BODY_NUMBER && key->isInteger)
        JsonWrite_Int(write->out, (int64_t)key->number);
    else if (key->value == REST_BODY_NUMBER)
        JsonWrite_Double(write->out, key->number);
    else
        JsonWrite_String(write->out, DcStr_Bounded(key->text, sizeof(key->text)));

    JsonWrite_ObjectEnd(write->out);
    JsonWrite_ObjectEnd(write->out);
}

/* The sensor's item of name; 0 when it has none. */
static const ModelItem *restSensorItem(const RestSensorWrite *write, const char *name)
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
static int restSensorValue(const RestBodyKey *key, ModelValue *out)
{
    Dc_memset(out, 0, sizeof(*out));

    if (key->value == REST_BODY_BOOL)
        out->kind = MODEL_VALUE_BOOL;
    else if (key->value == REST_BODY_NUMBER)
        out->kind = MODEL_VALUE_NUMBER;
    else if (key->value == REST_BODY_STRING)
        out->kind = MODEL_VALUE_STRING;
    else
        return 0;

    out->number = key->number;
    out->text = DcStr_Bounded(key->text, sizeof(key->text));
    return 1;
}

/* One config key, its success or error in the list. */
static void restSensorConfigKey(const RestSensorWrite *write, const RestBodyKey *key)
{
    char name[REST_BODY_KEY_TEXT_MAX + 8];
    const ModelItem *item;
    ModelValue value;
    DeviceTarget target;
    DeviceRefusal refusal = DEVICE_REFUSED_NONE;
    U_SStream ss;

    U_sstream_init(&ss, name, sizeof(name));
    U_sstream_put_str(&ss, "config/");
    U_sstream_put_str(&ss, key->name);
    item = restSensorItem(write, name);

    /* a virtual sensor's hidden one too, as the Daylight sensor's lat and long are set */
    if (!item || (!item->isPublic && !write->virtual))
    {
        restSensorError(write, REST_ERR_PARAMETER_NOT_AVAILABLE, "config/", key);
        return;
    }

    if (!restSensorValue(key, &value))
    {
        restSensorError(write, REST_ERR_INVALID_VALUE, "config/", key);
        return;
    }

    /* a virtual sensor's every config item the client's to set */
    if (write->virtual)
    {
        if (write->writer->setVirtual(write->writer->context, write->id, name, &value) == MODEL_ITEM_REFUSED)
            restSensorError(write, REST_ERR_INVALID_VALUE, "config/", key);
        else
            restSensorSuccess(write, "config/", key);

        return;
    }

    if (write->writer->isWritten(write->writer->context, item))
    {
        target.name = name;

        if (key->value == REST_BODY_BOOL)
            target.value = Js_Bool(key->number != 0);
        else if (key->value == REST_BODY_NUMBER)
            target.value = Js_Number(key->number);
        else
            target.value = Js_StaticString(key->text, Dc_strnlen(key->text, sizeof(key->text)));

        if (write->writer->request(write->writer->context, write->device->ieee, write->resource, &target, 1,
                                   &refusal) != 0)
            restSensorSuccess(write, "config/", key);
        else if (refusal == DEVICE_REFUSED_INVALID_VALUE)
            restSensorError(write, REST_ERR_INVALID_VALUE, "config/", key);
        else if (refusal == DEVICE_REFUSED_FULL)
            restSensorError(write, REST_ERR_INTERNAL, "config/", key);
        else
            restSensorError(write, REST_ERR_ACTION, "config/", key);

        return;
    }

    if (item->def->access == 'R' || write->writer->isFromDevice(write->writer->context, item))
    {
        restSensorError(write, REST_ERR_PARAMETER_NOT_MODIFIABLE, "config/", key);
        return;
    }

    if (write->writer->set(write->writer->context, write->device->ieee, write->resource, name, &value) ==
        MODEL_ITEM_REFUSED)
        restSensorError(write, REST_ERR_INVALID_VALUE, "config/", key);
    else
        restSensorSuccess(write, "config/", key);
}

/* write begun for the sensor of id: 0 for no such sensor. */
static int restSensorWriteBegin(RestSensorWrite *write, const Model *model, uint16_t id,
                                const RestSensorsWriter *writer, RestAnswer *answer)
{
    Dc_memset(write, 0, sizeof(*write));
    write->model = model;
    write->id = id;
    write->writer = writer;
    write->out = &answer->json;
    write->device = RestResource_Find(model, 0, id, &write->resource);

    if (!write->device)
        write->virtual = ModelVirtuals_ByIdConst(&model->virtuals, id);

    return write->device != 0 || write->virtual != 0;
}

/* legacy's invalid JSON (2) at the call's address */
static void restSensorInvalidJson(const RestSensorWrite *write, const char *part, RestAnswer *answer)
{
    char address[96];
    U_SStream ss;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/sensors/");
    U_sstream_put_ulonglong(&ss, write->id);
    U_sstream_put_str(&ss, part);
    RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DcStr_Make(address, U_sstream_pos(&ss)),
                  DC_STR("body contains invalid JSON"));
}

int RestSensors_SetConfig(const Model *model, uint16_t id, const char *body, uint32_t length,
                          const RestSensorsWriter *writer, RestAnswer *answer)
{
    RestSensorWrite write;
    uint32_t i;

    if (!restSensorWriteBegin(&write, model, id, writer, answer))
        return 0;

    if (RestBody_Parse(body, length, &s_configBody) != DC_OK)
    {
        restSensorInvalidJson(&write, "/config", answer);
        return 1;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(write.out);

    for (i = 0; i < s_configBody.count; i++)
        restSensorConfigKey(&write, &s_configBody.keys[i]);

    JsonWrite_ArrayEnd(write.out);
    return 1;
}

int RestSensors_SetSensor(const Model *model, uint16_t id, const char *body, uint32_t length,
                          const RestSensorsWriter *writer, RestAnswer *answer)
{
    char attr[REST_BODY_KEY_TEXT_MAX + 8];
    const RestBodyKey *key;
    const RestBodyKey *config = 0;
    RestSensorWrite write;
    ModelValue value;
    U_SStream ss;
    uint32_t i;

    if (!restSensorWriteBegin(&write, model, id, writer, answer))
        return 0;

    if (RestBody_Parse(body, length, &s_body) != DC_OK)
    {
        restSensorInvalidJson(&write, "", answer);
        return 1;
    }

    /* every key checked first, the first fault answered alone */
    for (i = 0; i < s_body.count; i++)
    {
        key = &s_body.keys[i];
        U_sstream_init(&ss, attr, sizeof(attr));
        U_sstream_put_str(&ss, "attr/");
        U_sstream_put_str(&ss, key->name);

        if (Dc_streq(key->name, "config"))
        {
            config = key;
            continue;
        }

        if (Dc_streq(key->name, "name") &&
            (key->value != REST_BODY_STRING || key->text[0] == '\0' ||
             Dc_strnlen(key->text, sizeof(key->text)) > REST_SENSORS_NAME_MAX))
        {
            answer->status = 400;
            JsonWrite_ArrayBegin(write.out);
            restSensorError(&write, REST_ERR_INVALID_VALUE, "", key);
            JsonWrite_ArrayEnd(write.out);
            return 1;
        }

        if (Dc_streq(key->name, "name"))
            continue;

        answer->status = 400;
        JsonWrite_ArrayBegin(write.out);

        if (Dc_streq(key->name, "mode") || restSensorItem(&write, attr))
            restSensorError(&write, REST_ERR_PARAMETER_NOT_MODIFIABLE, "", key);
        else
            restSensorError(&write, REST_ERR_PARAMETER_NOT_AVAILABLE, "", key);

        JsonWrite_ArrayEnd(write.out);
        return 1;
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(write.out);

    for (i = 0; i < s_body.count; i++)
    {
        key = &s_body.keys[i];

        if (!Dc_streq(key->name, "name"))
            continue;

        (void)restSensorValue(key, &value);

        if ((write.virtual && writer->nameVirtual(writer->context, id, value.text) == MODEL_ITEM_REFUSED) ||
            (!write.virtual &&
             writer->set(writer->context, write.device->ieee, write.resource, "attr/name", &value) == MODEL_ITEM_REFUSED))
            restSensorError(&write, REST_ERR_INVALID_VALUE, "", key);
        else
            restSensorSuccess(&write, "", key);
    }

    /* config's keys, as PUT …/config takes them */
    if (config && RestBody_Parse(config->raw.text, config->raw.length, &s_configBody) == DC_OK)
    {
        for (i = 0; i < s_configBody.count; i++)
            restSensorConfigKey(&write, &s_configBody.keys[i]);
    }

    JsonWrite_ArrayEnd(write.out);
    return 1;
}

int RestSensors_SetState(const Model *model, uint16_t id, const char *body, uint32_t length,
                         const RestSensorsWriter *writer, RestAnswer *answer)
{
    char name[REST_BODY_KEY_TEXT_MAX + 8];
    char address[96];
    const RestBodyKey *key;
    RestSensorWrite write;
    ModelValue value;
    DcAtom atom;
    U_SStream ss;
    uint32_t setCount = 0;
    uint32_t i;

    if (!restSensorWriteBegin(&write, model, id, writer, answer))
        return 0;

    if (RestBody_Parse(body, length, &s_body) != DC_OK)
    {
        restSensorInvalidJson(&write, "/state", answer);
        return 1;
    }

    /* every key checked first, the first fault answered alone */
    for (i = 0; i < s_body.count; i++)
    {
        key = &s_body.keys[i];
        U_sstream_init(&ss, name, sizeof(name));
        U_sstream_put_str(&ss, "state/");
        U_sstream_put_str(&ss, key->name);
        atom = 0;

        /* a virtual sensor's every state item the client's to set */
        if (write.virtual && !restSensorItem(&write, name))
        {
            answer->status = 400;
            JsonWrite_ArrayBegin(write.out);
            restSensorError(&write, REST_ERR_PARAMETER_NOT_AVAILABLE, "state/", key);
            JsonWrite_ArrayEnd(write.out);
            return 1;
        }

        if (write.virtual)
            continue;

        if ((Dc_streq(key->name, "buttonevent") && !restSensorItem(&write, name)) ||
            (!Dc_streq(key->name, "buttonevent") &&
             (DcAtoms_Find(model->atoms, DcStr_Make(name, U_sstream_pos(&ss)), &atom) != DC_OK ||
              !Model_ItemDef(model, atom))))
        {
            answer->status = 400;
            JsonWrite_ArrayBegin(write.out);
            restSensorError(&write, REST_ERR_PARAMETER_NOT_AVAILABLE, "state/", key);
            JsonWrite_ArrayEnd(write.out);
            return 1;
        }

        if (Dc_streq(key->name, "buttonevent") && !write.virtual && (key->value != REST_BODY_NUMBER || !key->isInteger))
        {
            answer->status = 400;
            JsonWrite_ArrayBegin(write.out);
            restSensorError(&write, REST_ERR_INVALID_VALUE, "state/", key);
            JsonWrite_ArrayEnd(write.out);
            return 1;
        }
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(write.out);
    JsonWrite_ObjectBegin(write.out);

    for (i = 0; i < s_body.count; i++)
    {
        key = &s_body.keys[i];

        if (!write.virtual && !Dc_streq(key->name, "buttonevent"))
            continue;

        U_sstream_init(&ss, name, sizeof(name));
        U_sstream_put_str(&ss, "state/");
        U_sstream_put_str(&ss, key->name);

        if (!restSensorValue(key, &value) ||
            (write.virtual && writer->setVirtual(writer->context, id, name, &value) == MODEL_ITEM_REFUSED) ||
            (!write.virtual &&
             writer->set(writer->context, write.device->ieee, write.resource, name, &value) == MODEL_ITEM_REFUSED))
            continue;

        if (setCount == 0)
        {
            JsonWrite_Key(write.out, DC_STR("success"));
            JsonWrite_ObjectBegin(write.out);
        }

        JsonWrite_Key(write.out, restSensorAddress(&write, "state/", key->name, address, sizeof(address)));

        if (key->value == REST_BODY_BOOL)
            JsonWrite_Bool(write.out, key->number != 0);
        else if (key->value == REST_BODY_NUMBER && key->isInteger)
            JsonWrite_Int(write.out, (int64_t)key->number);
        else if (key->value == REST_BODY_NUMBER)
            JsonWrite_Double(write.out, key->number);
        else
            JsonWrite_String(write.out, DcStr_Bounded(key->text, sizeof(key->text)));

        setCount++;
    }

    if (setCount > 0)
        JsonWrite_ObjectEnd(write.out);

    JsonWrite_ObjectEnd(write.out);
    JsonWrite_ArrayEnd(write.out);
    return 1;
}

/* legacy's createSensor's: the keys a body may have, which of them are required, and the state
   and config keys a new sensor takes */
static const char *const s_createKeys[] = { "config", "manufacturername", "modelid", "name", "recycle", "state",
                                            "swversion", "type", "uniqueid" };
static const char *const s_createRequired[] = { "manufacturername", "modelid", "name", "swversion", "type", "uniqueid" };
static const char *const s_createState[] = { "alarm", "battery", "buttonevent", "carbonmonoxide", "consumption",
                                             "current", "fire", "flag", "humidity", "lightlevel", "localtime",
                                             "lowbattery", "open", "presence", "pressure", "power", "status",
                                             "tampered", "temperature", "vibration", "voltage", "water" };
static const char *const s_createConfig[] = { "battery", "duration", "delay", "mode", "offset", "on", "reachable",
                                              "url" };

static int restSensorIsOneOf(const char *name, const char *const *names, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (Dc_streq(name, names[i]))
            return 1;
    }

    return 0;
}

static const RestBodyKey *restSensorKey(const RestBody *body, const char *name)
{
    uint32_t i;

    for (i = 0; i < body->count; i++)
    {
        if (Dc_streq(body->keys[i].name, name))
            return &body->keys[i];
    }

    return 0;
}

/* One error alone, 400 (or status), at address. */
static void restSensorFault(RestAnswer *answer, uint16_t status, uint32_t type, const char *address,
                            const char *a, const char *b, const char *c)
{
    char text[160];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    U_sstream_put_str(&ss, c);
    RestApi_Error(answer, status, type, DcStr_Bounded(address, 64), DcStr_Make(text, U_sstream_pos(&ss)));
}

/* A new sensor's state or config keys checked against legacy's and the type's items: 0 and
   the fault answered when one is refused. */
static int restSensorCheckKeys(const Model *model, const ModelVirtualSpec *spec, const RestBody *body,
                               const char *prefix, const char *const *allowed, uint32_t allowedCount,
                               RestAnswer *answer)
{
    char name[REST_BODY_KEY_TEXT_MAX + 8];
    char address[REST_BODY_KEY_TEXT_MAX + 12];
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

        if (!restSensorIsOneOf(body->keys[i].name, allowed, allowedCount))
        {
            restSensorFault(answer, 400, REST_ERR_PARAMETER_NOT_AVAILABLE, address, "parameter, ", body->keys[i].name,
                            ", not available");
            return 0;
        }

        U_sstream_init(&ss, name, sizeof(name));
        U_sstream_put_str(&ss, prefix);
        U_sstream_put_str(&ss, body->keys[i].name);
        atom = 0;
        isItem = 0;
        (void)DcAtoms_Find(model->atoms, DcStr_Make(name, U_sstream_pos(&ss)), &atom);

        for (k = 0; atom != 0 && k < spec->itemCount; k++)
            isItem = isItem || spec->items[k].def->name == atom;

        if (!isItem)
        {
            restSensorFault(answer, 400, REST_ERR_INVALID_VALUE, "/sensors", "parameter, ", body->keys[i].name,
                            ", not available");
            return 0;
        }
    }

    return 1;
}

/* A new sensor's state or config keys set; 0 and the fault answered for a value not taken. */
static int restSensorSetKeys(uint16_t id, const RestBody *body, const char *prefix, const RestSensorsWriter *writer,
                             RestAnswer *answer)
{
    char address[24];
    char name[REST_BODY_KEY_TEXT_MAX + 8];
    ModelValue value;
    U_SStream ss;
    uint32_t i;

    for (i = 0; i < body->count; i++)
    {
        U_sstream_init(&ss, name, sizeof(name));
        U_sstream_put_str(&ss, prefix);
        U_sstream_put_str(&ss, body->keys[i].name);

        if (!restSensorValue(&body->keys[i], &value) ||
            writer->setVirtual(writer->context, id, name, &value) == MODEL_ITEM_REFUSED)
        {
            U_sstream_init(&ss, address, sizeof(address));
            U_sstream_put_str(&ss, "/sensors/");
            U_sstream_put_str(&ss, prefix);
            address[U_sstream_pos(&ss) - 1] = '\0';
            restSensorFault(answer, 400, REST_ERR_INVALID_VALUE, address, "invalid value, ", body->keys[i].text, "");
            return 0;
        }
    }

    return 1;
}

/* 1 when a sensor, a device's or a virtual one, has uniqueId, in either case */
static int restSensorHasUniqueId(const Model *model, DcStr uniqueId)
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

void RestSensors_Create(const Model *model, const char *body, uint32_t length, const RestSensorsWriter *writer,
                        RestAnswer *answer)
{
    const ModelVirtualSpec *spec;
    const RestBodyKey *key;
    char id[REST_RESOURCE_ID_TEXT_MAX];
    DcAtom type = 0;
    U_SStream ss;
    uint16_t made;
    uint32_t i;

    if (RestBody_Parse(body, length, &s_body) != DC_OK)
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/sensors"), DC_STR("body contains invalid JSON"));
        return;
    }

    for (i = 0; i < sizeof(s_createRequired) / sizeof(s_createRequired[0]); i++)
    {
        key = restSensorKey(&s_body, s_createRequired[i]);

        if (!key || key->value != REST_BODY_STRING)
        {
            RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/sensors"),
                          DC_STR("invalid/missing parameters in body"));
            return;
        }
    }

    for (i = 0; i < s_body.count; i++)
    {
        if (!restSensorIsOneOf(s_body.keys[i].name, s_createKeys, sizeof(s_createKeys) / sizeof(s_createKeys[0])))
        {
            restSensorFault(answer, 400, REST_ERR_PARAMETER_NOT_AVAILABLE, "/sensors", "parameter, ",
                            s_body.keys[i].name, ", not available");
            return;
        }
    }

    key = restSensorKey(&s_body, "type");

    if (!DcStr_StartsWith(DcStr_Bounded(key->text, sizeof(key->text)), DC_STR("CLIP")))
    {
        RestApi_Error(answer, 501, REST_ERR_NOT_ALLOWED_SENSOR_TYPE, DC_STR("/sensors"),
                      DC_STR("Not allowed to create sensor type"));
        return;
    }

    (void)DcAtoms_Find(model->atoms, DcStr_Bounded(key->text, sizeof(key->text)), &type);
    spec = ModelVirtuals_Spec(&model->virtuals, type);

    if (!spec)
    {
        restSensorFault(answer, 400, REST_ERR_INVALID_VALUE, "/sensors", "invalid value, ", key->text,
                        ", for parameter, type");
        return;
    }

    key = restSensorKey(&s_body, "uniqueid");

    /* by uniqueid alone: a short one is no id */
    if (restSensorHasUniqueId(model, DcStr_Bounded(key->text, sizeof(key->text))))
    {
        restSensorFault(answer, 400, REST_ERR_DUPLICATE, "/sensors", "sensor with uniqueid, ", key->text,
                        ", already exists");
        return;
    }

    /* state and config checked before anything is made */
    if ((restSensorKey(&s_body, "state") &&
         (RestBody_Parse(restSensorKey(&s_body, "state")->raw.text, restSensorKey(&s_body, "state")->raw.length,
                         &s_configBody) != DC_OK ||
          !restSensorCheckKeys(model, spec, &s_configBody, "state/", s_createState,
                               sizeof(s_createState) / sizeof(s_createState[0]), answer))) ||
        (restSensorKey(&s_body, "config") &&
         (RestBody_Parse(restSensorKey(&s_body, "config")->raw.text, restSensorKey(&s_body, "config")->raw.length,
                         &s_configBody) != DC_OK ||
          !restSensorCheckKeys(model, spec, &s_configBody, "config/", s_createConfig,
                               sizeof(s_createConfig) / sizeof(s_createConfig[0]), answer))))
    {
        if (answer->status == 0)
            RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/sensors"), DC_STR("body contains invalid JSON"));

        return;
    }

    made = writer->addVirtual(writer->context, DcStr_Bounded(restSensorKey(&s_body, "type")->text, REST_BODY_VALUE_TEXT_MAX),
                              DcStr_Bounded(restSensorKey(&s_body, "uniqueid")->text, REST_BODY_VALUE_TEXT_MAX),
                              DcStr_Bounded(restSensorKey(&s_body, "name")->text, REST_BODY_VALUE_TEXT_MAX),
                              DcStr_Bounded(restSensorKey(&s_body, "modelid")->text, REST_BODY_VALUE_TEXT_MAX),
                              DcStr_Bounded(restSensorKey(&s_body, "manufacturername")->text, REST_BODY_VALUE_TEXT_MAX),
                              DcStr_Bounded(restSensorKey(&s_body, "swversion")->text, REST_BODY_VALUE_TEXT_MAX));

    if (made == 0)
    {
        RestApi_Error(answer, 400, REST_ERR_SENSOR_LIST_FULL, DC_STR("/sensors/"),
                      DC_STR("The Sensor List has reached its maximum capacity of 1000 sensors"));
        return;
    }

    if ((restSensorKey(&s_body, "state") &&
         (RestBody_Parse(restSensorKey(&s_body, "state")->raw.text, restSensorKey(&s_body, "state")->raw.length,
                         &s_configBody) != DC_OK ||
          !restSensorSetKeys(made, &s_configBody, "state/", writer, answer))) ||
        (restSensorKey(&s_body, "config") &&
         (RestBody_Parse(restSensorKey(&s_body, "config")->raw.text, restSensorKey(&s_body, "config")->raw.length,
                         &s_configBody) != DC_OK ||
          !restSensorSetKeys(made, &s_configBody, "config/", writer, answer))))
    {
        (void)writer->deleteVirtual(writer->context, made);
        return;
    }

    U_sstream_init(&ss, id, sizeof(id));
    U_sstream_put_ulonglong(&ss, made);
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("success"));
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("id"));
    JsonWrite_String(&answer->json, DcStr_Make(id, U_sstream_pos(&ss)));
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

/* [{"success": {key: value}}], value the id's text or true */
static void restSensorDeleted(RestAnswer *answer, uint16_t id, int isReset)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    char address[32];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);
    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    JsonWrite_ObjectBegin(&answer->json);
    JsonWrite_Key(&answer->json, DC_STR("success"));
    JsonWrite_ObjectBegin(&answer->json);

    if (isReset)
    {
        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/sensors/");
        U_sstream_put_str(&ss, text);
        U_sstream_put_str(&ss, "/reset");
        JsonWrite_Key(&answer->json, DcStr_Make(address, U_sstream_pos(&ss)));
        JsonWrite_Bool(&answer->json, 1);
    }
    else
    {
        JsonWrite_Key(&answer->json, DC_STR("id"));
        JsonWrite_String(&answer->json, DcStr_Bounded(text, sizeof(text)));
    }

    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ObjectEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

int RestSensors_Delete(const Model *model, uint16_t id, const char *body, uint32_t length,
                       const RestSensorsWriter *writer, RestAnswer *answer)
{
    const RestBodyKey *reset = 0;
    const ModelDevice *device;
    uint32_t resource;
    DcStatus status;
    uint32_t i;
    int isEmpty = 1;

    device = RestResource_Find(model, 0, id, &resource);

    if (!device && !ModelVirtuals_ByIdConst(&model->virtuals, id))
        return 0;

    for (i = 0; i < length; i++)
        isEmpty = isEmpty && (body[i] == ' ' || body[i] == '\t' || body[i] == '\r' || body[i] == '\n');

    /* the body checked before anything is deleted, where legacy deletes first */
    if (!isEmpty && RestBody_Parse(body, length, &s_body) == DC_OK)
        reset = restSensorKey(&s_body, "reset");

    if (reset && reset->value != REST_BODY_BOOL)
    {
        restSensorFault(answer, 400, REST_ERR_INVALID_VALUE, "/sensors", "invalid value, ", reset->text,
                        ", for parameter, reset");
        return 1;
    }

    if (!device)
        status = writer->deleteVirtual(writer->context, id);
    else if (reset && reset->number != 0)
        status = writer->deleteDevice(writer->context, device->ieee);
    else
        status = writer->hideSensor(writer->context, device->ieee, resource);

    if (status != DC_OK)
    {
        RestApi_Error(answer, 503, REST_ERR_BRIDGE_BUSY, DC_STR("/sensors"), DC_STR("Internal error, 951"));
        return 1;
    }

    restSensorDeleted(answer, id, device && reset && reset->number != 0);
    return 1;
}

void RestSensors_StartSearch(int isOpen, uint64_t wallMs)
{
    if (isOpen && s_search.isStarted)
        return;

    s_search.isStarted = 1;
    s_search.count = 0;
    DcTime_UtcText(wallMs, s_search.startText);
}

void RestSensors_Found(uint16_t id)
{
    uint32_t i;

    for (i = 0; i < s_search.count; i++)
    {
        if (s_search.ids[i] == id)
            return;
    }

    if (s_search.count < REST_SENSORS_FOUND_MAX)
        s_search.ids[s_search.count++] = id;
}

void RestSensors_New(const Model *model, int isOpen, JsonWrite *out)
{
    char texts[REST_SENSORS_FOUND_MAX][REST_RESOURCE_ID_TEXT_MAX];
    uint32_t order[REST_SENSORS_FOUND_MAX];
    const ModelDevice *device;
    const ModelResource *sub;
    const ModelItem *item;
    uint32_t resource;
    uint32_t swap;
    U_SStream ss;
    uint32_t i;
    uint32_t j;
    uint32_t k;

    /* by the id's text, as a QMap orders legacy's keys; lastscan after every id */
    for (i = 0; i < s_search.count; i++)
    {
        U_sstream_init(&ss, texts[i], REST_RESOURCE_ID_TEXT_MAX);
        U_sstream_put_ulonglong(&ss, s_search.ids[i]);
        order[i] = i;
    }

    for (i = 1; i < s_search.count; i++)
    {
        for (j = i; j > 0 && JsonWrite_KeyCompare(DcStr_Bounded(texts[order[j - 1]], REST_RESOURCE_ID_TEXT_MAX),
                                                  DcStr_Bounded(texts[order[j]], REST_RESOURCE_ID_TEXT_MAX)) > 0; j--)
        {
            swap = order[j];
            order[j] = order[j - 1];
            order[j - 1] = swap;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < s_search.count; i++)
    {
        device = RestResource_Find(model, 0, s_search.ids[order[i]], &resource);

        if (!device)
            continue;

        sub = &model->resources[device->firstResource + resource];
        JsonWrite_Key(out, DcStr_Bounded(texts[order[i]], REST_RESOURCE_ID_TEXT_MAX));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("name"));

        for (k = 0, item = 0; k < sub->itemCount && !item; k++)
        {
            if (DcStr_EqualText(DcAtoms_Text(model->atoms, model->items[sub->firstItem + k].def->name), "attr/name"))
                item = &model->items[sub->firstItem + k];
        }

        if (item)
            JsonWrite_String(out, DC_TEXT_GET(item->text));
        else
            JsonWrite_String(out, DC_STR(""));

        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_Key(out, DC_STR("lastscan"));

    if (isOpen)
        JsonWrite_String(out, DC_STR("active"));
    else if (s_search.isStarted)
        JsonWrite_String(out, DcStr_Bounded(s_search.startText, sizeof(s_search.startText)));
    else
        JsonWrite_String(out, DC_STR("none"));

    JsonWrite_ObjectEnd(out);
}

/* the clocks of a list, for each of its sensors */
typedef struct RestSensorsClocks
{
    uint32_t nowMs;
    uint64_t wallMs;
} RestSensorsClocks;

/* A sensor of the list, but one whose device has no model id, which legacy's getAllSensors
   leaves out (RestResourceKeep). */
static int restSensorsKeep(const Model *model, const ModelDevice *device, uint16_t id, void *context)
{
    const ModelVirtual *virtual;

    (void)context;

    if (device)
        return DcAtoms_Text(model->atoms, device->model).length > 0;

    virtual = ModelVirtuals_ByIdConst(&model->virtuals, id);
    return virtual && DC_TEXT_GET(virtual->modelId).length > 0;
}

/* a sensor of the list (RestResourceWriter) */
static int restSensorsWrite(const Model *model, uint16_t id, void *context, JsonWrite *out)
{
    const RestSensorsClocks *clocks = (const RestSensorsClocks *)context;

    return RestSensors_Sensor(model, id, clocks->nowMs, clocks->wallMs, out);
}

void RestSensors_List(const Model *model, uint32_t nowMs, uint64_t wallMs, JsonWrite *out)
{
    RestSensorsClocks clocks;

    clocks.nowMs = nowMs;
    clocks.wallMs = wallMs;
    RestResource_List(model, 0, restSensorsKeep, restSensorsWrite, &clocks, out);
}
