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
#include "json_keys.h"
#include "rest_resource_json.h"
#include "rule_action.h"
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
    uint32_t round;                 /* the search's, CoreActor_SearchRound's */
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
    if (text.length < REST_SENSORS_UNIQUEID_MIN)
        return RestId_Parse(text);

    return Model_RestIdOf(model, 0, text);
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

/* What one write takes and answers; the REST thread's alone. */
static RuleActionWrite s_write;

/* the write's answers, or for no such sensor not found: 0 */
static int restSensorAnswer(int isFound, RestAnswer *answer)
{
    if (isFound)
        RestApi_WriteAnswers(answer, &s_write);

    return isFound;
}

int RestSensors_SetConfig(const Model *model, uint16_t id, const char *body, uint32_t length,
                          const RuleActionSink *sink, RestAnswer *answer)
{
    return restSensorAnswer(RuleAction_SensorConfig(&s_write, model, sink, id, body, length), answer);
}

int RestSensors_SetSensor(const Model *model, uint16_t id, const char *body, uint32_t length,
                          const RuleActionSink *sink, RestAnswer *answer)
{
    return restSensorAnswer(RuleAction_Sensor(&s_write, model, sink, id, body, length), answer);
}

int RestSensors_SetState(const Model *model, uint16_t id, const char *body, uint32_t length,
                         const RuleActionSink *sink, RestAnswer *answer)
{
    return restSensorAnswer(RuleAction_SensorState(&s_write, model, sink, id, body, length), answer);
}

void RestSensors_Create(const Model *model, const char *body, uint32_t length, const RuleActionSink *sink,
                        RestAnswer *answer)
{
    RuleAction_SensorCreate(&s_write, model, sink, body, length);
    RestApi_WriteAnswers(answer, &s_write);
}

int RestSensors_Delete(const Model *model, uint16_t id, const char *body, uint32_t length,
                       const RuleActionSink *sink, RestAnswer *answer)
{
    return restSensorAnswer(RuleAction_SensorDelete(&s_write, model, sink, id, body, length), answer);
}

void RestSensors_Found(uint32_t round, uint16_t id)
{
    uint32_t i;

    /* a new search forgets what the last found */
    if (round != s_search.round)
    {
        s_search.round = round;
        s_search.count = 0;
    }

    for (i = 0; i < s_search.count; i++)
    {
        if (s_search.ids[i] == id)
            return;
    }

    if (s_search.count < REST_SENSORS_FOUND_MAX)
        s_search.ids[s_search.count++] = id;
}

void RestSensors_New(const Model *model, int isOpen, uint32_t round, uint64_t startMs, JsonWrite *out)
{
    char start[DC_TIME_TEXT_LENGTH + 1];
    char text[REST_ID_TEXT_MAX];
    uint16_t ids[REST_SENSORS_FOUND_MAX];
    const ModelDevice *device;
    const ModelResource *sub;
    const ModelItem *item;
    uint32_t resource;
    uint32_t i;
    uint32_t k;

    /* by the id's text, as a QMap orders legacy's keys; lastscan after every id */
    if (round != s_search.round)
    {
        s_search.round = round;
        s_search.count = 0;
    }

    Dc_memcpy(ids, s_search.ids, s_search.count * sizeof(ids[0]));
    RestId_Sort(ids, s_search.count);
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < s_search.count; i++)
    {
        device = Model_ByRestId(model, 0, ids[i], &resource);

        if (!device)
            continue;

        sub = &model->resources[device->firstResource + resource];
        JsonWrite_Key(out, RestId_Text(ids[i], text));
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
    else if (round != 0)
    {
        DcTime_UtcText(startMs, start);
        JsonWrite_String(out, DcStr_Bounded(start, sizeof(start)));
    }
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
