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
    REST_SENSOR_REACHABLE           /* config.reachable, its device's state/reachable */
} RestSensorKind;

/* One sensor: its members, and the clocks its lastupdated is told by. */
typedef struct RestSensor
{
    RestResource base;
    uint32_t nowMs;
    uint64_t wallMs;
    int hasMode;
    int hasOn;
    int hasReachable;
    int isSwitch;
} RestSensor;

static RestSensor s_sensor;

void RestSensors_Route(const RestRoute *route, HttpMethod method, RestSensorsRoute *out)
{
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    Dc_memset(out, 0, sizeof(*out));

    if (route->partCount == 3)
    {
        out->kind = REST_SENSORS_LIST;
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 4 && !DcStr_EqualText(route->parts[3], "new"))
    {
        out->kind = REST_SENSORS_SENSOR;
        out->id = route->parts[3];
        out->isMethodKnown = isGet || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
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

    for (i = 0; i < base->resource->itemCount; i++)
    {
        item = &base->model->items[base->resource->firstItem + i];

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
    uint8_t endpoint = base->resource->endpoint;

    RestResource_AddAt(base, REST_RESOURCE_UNIQUEID, 0, 1, "uniqueid", 0, 0, 0);
    RestResource_AddAt(base, REST_RESOURCE_TYPE, 0, 1, "type", 0, 0, 0);
    RestResource_AddAt(base, REST_RESOURCE_ETAG, 0, 1, "etag", 0, 0, 0);
    RestResource_AddAt(base, REST_SENSOR_LASTUPDATED, 0, 2, "state", "lastupdated", 0, 0);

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

    if (!RestResource_Begin(&sensor->base, model, 0, id, restSensorMember, sensor))
        return 0;

    type = DcAtoms_Text(model->atoms, sensor->base.resource->type);
    sensor->isSwitch = DcStr_EndsWith(type, DC_STR("Switch"));

    for (i = 0; i < sensor->base.resource->itemCount; i++)
        restSensorAddItem(sensor, &model->items[sensor->base.resource->firstItem + i], 0);

    items = &model->deviceItems[Model_IndexOf(model, sensor->base.device) * MODEL_DEVICE_ITEM_MAX];

    for (i = 0; i < model->deviceItemCount; i++)
        restSensorAddItem(sensor, &items[i], 1);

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
    const ModelDevice *device;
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
    const ModelResource *sub = &write->model->resources[write->device->firstResource + write->resource];
    const ModelItem *item;
    uint32_t i;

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

    if (!item || !item->isPublic)
    {
        restSensorError(write, REST_ERR_PARAMETER_NOT_AVAILABLE, "config/", key);
        return;
    }

    if (!restSensorValue(key, &value))
    {
        restSensorError(write, REST_ERR_INVALID_VALUE, "config/", key);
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
    return write->device != 0;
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

        if (writer->set(writer->context, write.device->ieee, write.resource, "attr/name", &value) ==
            MODEL_ITEM_REFUSED)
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

/* the clocks of a list, for each of its sensors */
typedef struct RestSensorsClocks
{
    uint32_t nowMs;
    uint64_t wallMs;
} RestSensorsClocks;

/* A sensor of the list, but one whose device has no model id, which legacy's getAllSensors
   leaves out (RestResourceKeep). */
static int restSensorsKeep(const Model *model, const ModelDevice *device, void *context)
{
    (void)context;
    return DcAtoms_Text(model->atoms, device->model).length > 0;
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
