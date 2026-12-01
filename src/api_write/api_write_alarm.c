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
#include "model_uid.h"
#include "u_sstream_ex.h"
#include "zcl_spec.h"
#include "api_write_inner.h"

/* "/alarmsystems/1" and rest after it */
static DcStr apiWriteAlarmAt(const char *rest, const char *key, char *out, uint32_t cap)
{
    return ApiWriteInner_Address("/alarmsystems/", ALARM_ID, rest, key, out, cap);
}

/* deCONZ v2's errAlarmSystemNotAvailable of the path's id as written; 0 when the route names
   system 1 */
static int apiWriteAlarmIsNone(ApiWrite *write, const ApiRoute *route)
{
    char address[API_WRITE_ADDRESS_MAX];
    char text[API_WRITE_ADDRESS_MAX + 32];
    U_SStream ss;

    if (route->hasId && route->id == ALARM_ID && write->in->state.alarm)
        return 0;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/alarmsystems/");
    U_sstream_put_strn(&ss, route->idText.text, route->idText.length);
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "resource, ");
    U_sstream_put_str(&ss, address);
    U_sstream_put_str(&ss, ", not available");
    ApiWriteInner_Fault(write, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, DcStr_Bounded(address, sizeof(address)),
                        text, "", "", "");
    return 1;
}

/* the body, an object of a key at least, into write->keys; 0, answered with deCONZ v2's error, for
   any other */
static int apiWriteAlarmBody(ApiWrite *write, DcStr body)
{
    char address[API_WRITE_ADDRESS_MAX];

    if (JsonKeys_Parse(body, &write->keys) == DC_OK)
        return 1;

    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, apiWriteAlarmAt("", 0, address, sizeof(address)),
                        "body contains invalid JSON", "", "", "");
    return 0;
}

/* deCONZ v2's errParameterNotAvailable of key */
static void apiWriteAlarmNotAvailable(ApiWrite *write, const char *rest, const char *key)
{
    char address[API_WRITE_ADDRESS_MAX];

    ApiWriteInner_Fault(write, 404, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, apiWriteAlarmAt(rest, key, address,
                        sizeof(address)), "parameter, ", key, ", not available", "");
}

#define API_WRITE_ALARM_STRING_TOKENS 8     /* a string alone, in the least CJ takes */
#define API_WRITE_ALARM_CODE_BYTES (ALARM_CODE_MAX * 4u)  /* a code of 16 characters' UTF-8 */

/* a key's text as deCONZ v2's QVariant::toString gives it: a string's whole, unescaped into out of
   cap; a number's or a bool's as written; empty for a list, an object, null, or a string past cap */
static DcStr apiWriteAlarmText(const JsonKey *key, char *out, uint32_t cap)
{
    JsonParseToken tokens[API_WRITE_ALARM_STRING_TOKENS];
    JsonParse json;

    if (key->value == JSON_KEY_OTHER)
        return DC_STR("");

    if (key->value != JSON_KEY_STRING)
        return JsonKey_Text(key);

    if (JsonParse_Document(&json, key->raw.text, key->raw.length, tokens, API_WRITE_ALARM_STRING_TOKENS) != DC_OK ||
        !JsonParse_String(&json, 0, out, cap))
        return DC_STR("");

    return DcStr_Bounded(out, cap);
}

int ApiWriteAlarm_Set(ApiWrite *write, const ApiRoute *route, DcStr body)
{
    const JsonKey *key;
    char address[API_WRITE_ADDRESS_MAX];
    char text[ALARM_NAME_BYTES + 1];
    DcStr name;
    uint32_t i;

    if (apiWriteAlarmIsNone(write, route) || !apiWriteAlarmBody(write, body))
        return 1;

    /* every key checked before the name is set */
    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (!Dc_streq(key->name, "name"))
        {
            apiWriteAlarmNotAvailable(write, "", key->name);
            return 1;
        }
    }

    key = JsonKeys_Find(&write->keys, "name");
    name = apiWriteAlarmText(key, text, sizeof(text));

    if (name.length == 0 || DcStr_Utf16Length(name) > ALARM_NAME_MAX || !write->in->sink->setAlarmName(name))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, apiWriteAlarmAt("", "name", address, sizeof(address)),
                            "invalid value, ", key->text, ", for parameter, name", "");
        return 1;
    }

    ApiWriteInner_SuccessText(write, apiWriteAlarmAt("", "name", address, sizeof(address)), name);
    return 1;
}

/* the delay of a config key's name; ALARM_DELAY_COUNT for none */
static AlarmDelay apiWriteAlarmDelay(const char *name)
{
    uint32_t i;

    for (i = 0; i < ALARM_DELAY_COUNT; i++)
    {
        if (Dc_streq(name, Alarm_DelayName((AlarmDelay)i)))
            return (AlarmDelay)i;
    }

    return ALARM_DELAY_COUNT;
}

/* a config key checked: 1 when it may be set; else 0, answered */
static int apiWriteAlarmConfigKey(ApiWrite *write, const JsonKey *key)
{
    char address[API_WRITE_ADDRESS_MAX];
    char text[API_WRITE_ALARM_CODE_BYTES + 1];
    DcStr code;
    int64_t seconds;

    if (Dc_streq(key->name, "code0"))
    {
        code = apiWriteAlarmText(key, text, sizeof(text));

        if (DcStr_Utf16Length(code) >= ALARM_CODE_MIN && DcStr_Utf16Length(code) <= ALARM_CODE_MAX)
            return 1;

        /* the code is left out of the answer, where deCONZ v2 repeats it */
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE,
                            apiWriteAlarmAt("/config", "code0", address, sizeof(address)),
                            "invalid value for parameter, code0", "", "", "");
        return 0;
    }

    /* armmode, configured and alarmsystemid not written, as deCONZ v2 refuses the first two */
    if (apiWriteAlarmDelay(key->name) == ALARM_DELAY_COUNT)
    {
        apiWriteAlarmNotAvailable(write, "/config", key->name);
        return 0;
    }

    if (key->value == JSON_KEY_NUMBER && ApiWriteInner_Whole(key, 0, 255, &seconds))
        return 1;

    ApiWriteInner_Fault(write, 503, API_WRITE_ERR_INVALID_VALUE,
                        apiWriteAlarmAt("/config", key->name, address, sizeof(address)), "invalid value, ", key->text,
                        ", for parameter, ", key->name);
    return 0;
}

int ApiWriteAlarm_Config(ApiWrite *write, const ApiRoute *route, DcStr body)
{
    const ApiWriteSink *sink = write->in->sink;
    const JsonKey *key;
    char address[API_WRITE_ADDRESS_MAX];
    char text[API_WRITE_ALARM_CODE_BYTES + 1];
    int64_t seconds;
    uint32_t i;

    if (apiWriteAlarmIsNone(write, route) || !apiWriteAlarmBody(write, body))
        return 1;

    /* every key checked, then the code hashed, before any is set, where deCONZ v2 sets those
       before a fault */
    for (i = 0; i < write->keys.count; i++)
    {
        if (!apiWriteAlarmConfigKey(write, &write->keys.keys[i]))
            return 1;
    }

    key = JsonKeys_Find(&write->keys, "code0");

    if (key && sink->setAlarmCode(apiWriteAlarmText(key, text, sizeof(text))) != ALARM_REFUSED_NONE)
    {
        ApiWriteInner_Fault(write, 503, API_WRITE_ERR_INTERNAL, apiWriteAlarmAt("", 0, address, sizeof(address)),
                            "internal error, failed to set code, occured", "", "", "");
        return 1;
    }

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];

        if (Dc_streq(key->name, "code0"))
        {
            ApiWriteInner_SuccessBool(write, apiWriteAlarmAt("/config", "configured", address, sizeof(address)), 1);
            continue;
        }

        (void)ApiWriteInner_Whole(key, 0, 255, &seconds);
        sink->setAlarmDelay(apiWriteAlarmDelay(key->name), (uint8_t)seconds);
        ApiWriteInner_SuccessInt(write, apiWriteAlarmAt("/config", key->name, address, sizeof(address)), seconds);
    }

    return 1;
}

static AlarmMode apiWriteAlarmMode(DcStr op)
{
    if (DcStr_EqualText(op, "arm_stay"))
        return ALARM_MODE_ARMED_STAY;

    if (DcStr_EqualText(op, "arm_night"))
        return ALARM_MODE_ARMED_NIGHT;

    if (DcStr_EqualText(op, "arm_away"))
        return ALARM_MODE_ARMED_AWAY;

    return ALARM_MODE_DISARMED;
}

int ApiWriteAlarm_Arm(ApiWrite *write, const ApiRoute *route, DcStr body)
{
    const JsonKey *key;
    char address[API_WRITE_ADDRESS_MAX];
    char text[API_WRITE_ALARM_CODE_BYTES + 1];
    AlarmMode mode = apiWriteAlarmMode(route->partText);

    if (apiWriteAlarmIsNone(write, route) || !apiWriteAlarmBody(write, body))
        return 1;

    key = JsonKeys_Find(&write->keys, "code0");

    if (!key)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_MISSING_PARAMETER, apiWriteAlarmAt("", 0, address, sizeof(address)),
                            "missing parameter, code0", "", "", "");
        return 1;
    }

    /* the code is left out of the answer, where deCONZ v2 repeats it */
    if (write->in->sink->armAlarm(mode, apiWriteAlarmText(key, text, sizeof(text))) != ALARM_REFUSED_NONE)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, apiWriteAlarmAt("", "code0", address, sizeof(address)),
                            "invalid value for parameter, code0", "", "", "");
        return 1;
    }

    ApiWriteInner_SuccessText(write, apiWriteAlarmAt("/config", "armmode", address, sizeof(address)),
                              DcStr_Bounded(Alarm_ModeName(mode), 16));
    return 1;
}

/* deCONZ v2's errAlarmSystemDeviceNotAvailable of the path's uniqueid, at the system's address, or
   another error of its at the device's */
static void apiWriteAlarmDeviceFault(ApiWrite *write, const ApiRoute *route, uint16_t status, uint32_t type,
                                     const char *key, const char *part1, const char *part2, const char *part3)
{
    char address[API_WRITE_ADDRESS_MAX];
    char text[API_WRITE_ADDRESS_MAX + 32];
    U_SStream ss;

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/alarmsystems/1/device/");
    U_sstream_put_strn(&ss, route->partText.text, route->partText.length);

    if (key)
    {
        U_sstream_put_str(&ss, "/");
        U_sstream_put_str(&ss, key);
    }

    if (type != API_WRITE_ERR_RESOURCE_NOT_AVAILABLE)
    {
        ApiWriteInner_Fault(write, status, type, DcStr_Make(address, U_sstream_pos(&ss)), part1, part2, part3, "");
        return;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "resource, ");
    U_sstream_put_str(&ss, address);
    U_sstream_put_str(&ss, ", not available");
    ApiWriteInner_Fault(write, status, type, DC_STR("/alarmsystems/1"), text, "", "", "");
}

/* the sensor or the light of the route's uniqueid, a device's, as deCONZ v2's getSensorNodeForUniqueId
   and getLightNodeForId find it; 0 for none */
static int apiWriteAlarmObject(const ApiWrite *write, const ApiRoute *route, ModelRestObject *out, int *isSensor)
{
    const Model *model = write->in->state.model;
    uint16_t id = Model_RestIdOf(model, MODEL_REST_KIND_SENSORS, route->partText);

    Dc_memset(out, 0, sizeof(*out));
    *isSensor = id != 0 && Model_SensorOf(model, id, out) && out->device;

    if (*isSensor)
        return 1;

    Dc_memset(out, 0, sizeof(*out));
    id = Model_RestIdOf(model, MODEL_REST_KIND_LIGHTS, route->partText);

    if (id != 0)
        out->device = Model_ByRestId(model, MODEL_REST_KIND_LIGHTS, id, &out->resource);

    return out->device != 0;
}

/* 1 when the sensor's endpoint sends IAS ACE, a keypad's or a key fob's, by its simple descriptor */
static int apiWriteAlarmIsKeypad(const ApiWrite *write, const ModelRestObject *object)
{
    const Model *model = write->in->state.model;
    const ModelDevice *device = object->device;
    uint8_t endpoint = model->resources[device->firstResource + object->resource].endpoint;
    const ZdpSimpleDesc *simple;
    uint32_t i;
    uint32_t c;

    for (i = 0; i < device->simpleCount; i++)
    {
        simple = &device->simple[i];

        for (c = 0; simple->endpoint == endpoint && c < simple->outputCount; c++)
        {
            if (simple->outputClusters[c] == ZCL_CLUSTER_IAS_ACE)
                return 1;
        }
    }

    return 0;
}

/* an arm mask of A, S and N as flags; 0 for one of any other letter, or empty */
static uint32_t apiWriteAlarmMask(DcStr mask)
{
    uint32_t flags = 0;
    uint32_t i;

    for (i = 0; i < mask.length; i++)
    {
        if (mask.text[i] == 'A')
            flags |= ALARM_FLAG_ARMED_AWAY;
        else if (mask.text[i] == 'S')
            flags |= ALARM_FLAG_ARMED_STAY;
        else if (mask.text[i] == 'N')
            flags |= ALARM_FLAG_ARMED_NIGHT;
        else
            return 0;
    }

    return flags;
}

/* PUT …/device/<uniqueid>, as deCONZ v2's putAlarmSystemDevice: a keypad of IAS ACE by its body or
   none, any other device by its arm mask. Its trigger is neither kept nor, in effect, checked: deCONZ
   v2 refuses a device without one only when it has no flags, which an arm mask has given it. */
static void apiWriteAlarmPut(ApiWrite *write, const ApiRoute *route, DcStr body)
{
    const JsonKey *mask;
    ModelRestObject object;
    char text[API_WRITE_ADDRESS_MAX + 16];
    char maskText[8];
    uint32_t flags = 0;
    AlarmRefusal refusal;
    JsonParse json;
    U_SStream ss;
    int isSensor;

    if (!apiWriteAlarmObject(write, route, &object, &isSensor))
    {
        apiWriteAlarmDeviceFault(write, route, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, 0, 0, 0, 0);
        return;
    }

    write->keys.count = 0;

    /* any JSON, as deCONZ v2's Json::parse takes it, its keys an object's, none for any other or an
       empty one: a keypad's body */
    if (JsonParse_Document(&json, body.text, body.length, write->tokens, API_WRITE_TOKENS) != DC_OK ||
        (JsonParse_IsObject(&json, 0) && JsonKeys_Read(&json, 0, &write->keys) != DC_OK))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/alarmsystems/1"),
                            "body contains invalid JSON", "", "", "");
        return;
    }

    if (isSensor && apiWriteAlarmIsKeypad(write, &object))
        flags |= ALARM_FLAG_KEYPAD;

    mask = JsonKeys_Find(&write->keys, "armmask");

    if (write->keys.count == 0 && flags == 0)
    {
        apiWriteAlarmDeviceFault(write, route, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, 0, 0, 0, 0);
        return;
    }

    if (mask && apiWriteAlarmMask(apiWriteAlarmText(mask, maskText, sizeof(maskText))) == 0)
    {
        apiWriteAlarmDeviceFault(write, route, 400, API_WRITE_ERR_INVALID_VALUE, "armmask", "invalid value, ",
                                 mask->text, ", for parameter, armmask");
        return;
    }

    if (!mask && flags == 0)
    {
        apiWriteAlarmDeviceFault(write, route, 400, API_WRITE_ERR_MISSING_PARAMETER, 0, "missing parameter, armmask", "",
                                 "");
        return;
    }

    if (mask)
        flags |= apiWriteAlarmMask(apiWriteAlarmText(mask, maskText, sizeof(maskText)));

    refusal = write->in->sink->putAlarmDevice(route->partText, object.device->ieee, flags);

    if (refusal == ALARM_REFUSED_FULL)
    {
        ApiWriteInner_Fault(write, 503, API_WRITE_ERR_INTERNAL, DC_STR("/alarmsystems/1"),
                            "internal error, the alarm system's devices are full", "", "", "");
        return;
    }

    if (refusal != ALARM_REFUSED_NONE)
    {
        apiWriteAlarmDeviceFault(write, route, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, 0, 0, 0, 0);
        return;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "/alarmsystems/1/device/");
    U_sstream_put_strn(&ss, route->partText.text, route->partText.length);
    ApiWriteInner_SuccessText(write, DC_STR("added"), DcStr_Make(text, U_sstream_pos(&ss)));
}

int ApiWriteAlarm_Device(ApiWrite *write, const ApiRoute *route, HttpMethod method, DcStr body)
{
    char text[API_WRITE_ADDRESS_MAX + 16];
    uint64_t ieee = 0;
    U_SStream ss;

    if (apiWriteAlarmIsNone(write, route))
        return 1;

    if (method != HTTP_METHOD_DELETE)
    {
        apiWriteAlarmPut(write, route, body);
        return 1;
    }

    if (ModelUid_DeviceOf(route->partText, &ieee) != DC_OK || !write->in->sink->removeAlarmDevice(ieee))
    {
        apiWriteAlarmDeviceFault(write, route, 404, API_WRITE_ERR_RESOURCE_NOT_AVAILABLE, 0, 0, 0, 0);
        return 1;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "/alarmsystems/1/device/");
    U_sstream_put_strn(&ss, route->partText.text, route->partText.length);
    ApiWriteInner_SuccessText(write, DC_STR("removed"), DcStr_Make(text, U_sstream_pos(&ss)));
    return 1;
}
