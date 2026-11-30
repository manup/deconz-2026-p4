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
#include "u_sstream_ex.h"
#include "api_write_inner.h"
#include "pl.h"

void ApiWriteInner_Begin(ApiWrite *write, const ApiWriteInputs *in)
{
    write->in = in;
    write->status = 200;
    write->answerCount = 0;
    write->commandCount = 0;
    write->paramCount = 0;
    write->isFull = 0;
    write->pathId = DcStr_Make("", 0);
    Dc_memset(&write->object, 0, sizeof(write->object));
}

static ApiWriteAnswerKind apiWriteSuccessKind(int isAlso)
{
    if (isAlso)
        return API_WRITE_ANSWER_ALSO;

    return API_WRITE_ANSWER_SUCCESS;
}

static ApiWriteAnswer *apiWriteAnswer(ApiWrite *write, ApiWriteAnswerKind kind, DcStr address)
{
    ApiWriteAnswer *answer;
    U_SStream ss;

    if (write->answerCount == API_WRITE_ANSWERS_MAX)
    {
        write->isFull = 1;
        return 0;
    }

    answer = &write->answers[write->answerCount];
    write->answerCount++;
    Dc_memset(answer, 0, sizeof(*answer));
    answer->kind = (uint8_t)kind;
    U_sstream_init(&ss, answer->address, sizeof(answer->address));
    U_sstream_put_strn(&ss, address.text, address.length);
    return answer;
}

void ApiWriteInner_Error(ApiWrite *write, uint32_t type, DcStr address, const char *part1,
                           const char *part2, const char *part3, const char *part4)
{
    ApiWriteAnswer *answer = apiWriteAnswer(write, API_WRITE_ANSWER_ERROR, address);
    U_SStream ss;

    if (!answer)
        return;

    answer->type = type;
    U_sstream_init(&ss, answer->text, sizeof(answer->text));
    U_sstream_put_str(&ss, part1);
    U_sstream_put_str(&ss, part2);
    U_sstream_put_str(&ss, part3);
    U_sstream_put_str(&ss, part4);
}

void ApiWriteInner_Fault(ApiWrite *write, uint16_t status, uint32_t type, DcStr address,
                           const char *part1, const char *part2, const char *part3, const char *part4)
{
    write->answerCount = 0;
    write->status = status;
    ApiWriteInner_Error(write, type, address, part1, part2, part3, part4);
}

void ApiWriteInner_Success(ApiWrite *write, DcStr address, DcStr value, int isAlso)
{
    ApiWriteAnswer *answer = apiWriteAnswer(write, apiWriteSuccessKind(isAlso), address);
    U_SStream ss;

    if (!answer)
        return;

    U_sstream_init(&ss, answer->text, sizeof(answer->text));
    U_sstream_put_strn(&ss, value.text, value.length);
}

void ApiWriteInner_SuccessOf(ApiWrite *write, DcStr address, DcStr value, int isAlso)
{
    ApiWriteAnswer *answer = apiWriteAnswer(write, apiWriteSuccessKind(isAlso), address);

    if (!answer)
        return;

    answer->valueView = value;
}

void ApiWriteInner_SuccessBool(ApiWrite *write, DcStr address, int value)
{
    if (value)
        ApiWriteInner_Success(write, address, DC_STR("true"), 0);
    else
        ApiWriteInner_Success(write, address, DC_STR("false"), 0);
}

void ApiWriteInner_SuccessInt(ApiWrite *write, DcStr address, int64_t value)
{
    char text[DC_INT_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_longlong(&ss, value);
    ApiWriteInner_Success(write, address, DcStr_Make(text, U_sstream_pos(&ss)), 0);
}

void ApiWriteInner_SuccessText(ApiWrite *write, DcStr address, DcStr text)
{
    char json[API_WRITE_TEXT_MAX];
    JsonWrite out;
    DcStr written;

    JsonWrite_Init(&out, json, sizeof(json));
    JsonWrite_String(&out, text);

    if (JsonWrite_Finish(&out, &written) != DC_OK)
        written = DC_STR("\"\"");

    ApiWriteInner_Success(write, address, written, 0);
}

void ApiWriteInner_SuccessId(ApiWrite *write, uint32_t id)
{
    char text[DC_INT_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_char(&ss, '"');
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_char(&ss, '"');
    ApiWriteInner_Success(write, DC_STR("id"), DcStr_Make(text, U_sstream_pos(&ss)), 0);
}

void ApiWriteInner_NoneSet(ApiWrite *write)
{
    (void)apiWriteAnswer(write, API_WRITE_ANSWER_NONE_SET, DC_STR(""));
}

void ApiWriteInner_NoneTaken(ApiWrite *write)
{
    (void)apiWriteAnswer(write, API_WRITE_ANSWER_NONE_TAKEN, DC_STR(""));
}

void ApiWriteInner_Busy(ApiWrite *write, DcStr address)
{
    ApiWriteInner_Fault(write, 503, API_WRITE_ERR_INTERNAL, address, API_WRITE_BUSY_TEXT, "", "", "");
}

void ApiWriteInner_BusyAt(ApiWrite *write, uint32_t index)
{
    ApiWriteAnswer *busy = &write->answers[index];

    busy->kind = API_WRITE_ANSWER_ERROR;
    busy->type = API_WRITE_ERR_INTERNAL;
    Dc_memset(busy->text, 0, sizeof(busy->text));
    Dc_memcpy(busy->text, API_WRITE_BUSY_TEXT, sizeof(API_WRITE_BUSY_TEXT) - 1);
}

DcStr ApiWriteInner_Address(const char *prefix, uint32_t id, const char *rest, const char *key, char *out,
                              uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, prefix);
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, rest);

    if (key)
    {
        U_sstream_put_char(&ss, '/');
        U_sstream_put_str(&ss, key);
    }

    return DcStr_Make(out, U_sstream_pos(&ss));
}

DcStr ApiWriteInner_ObjectAddress(const ApiWrite *write, const char *prefix, uint32_t id, const char *rest,
                                  const char *key, char *out, uint32_t cap)
{
    U_SStream ss;

    if (write->pathId.length == 0)
        return ApiWriteInner_Address(prefix, id, rest, key, out, cap);

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, prefix);
    U_sstream_put_strn(&ss, write->pathId.text, write->pathId.length);
    U_sstream_put_str(&ss, rest);

    if (key)
    {
        U_sstream_put_char(&ss, '/');
        U_sstream_put_str(&ss, key);
    }

    return DcStr_Make(out, U_sstream_pos(&ss));
}

int64_t ApiWriteInner_Clamp(int64_t value, int64_t min, int64_t max)
{
    if (value < min)
        return min;

    if (value > max)
        return max;

    return value;
}

int ApiWriteInner_Whole(const JsonKey *key, int64_t min, int64_t max, int64_t *value)
{
    double rounded;

    if (key->value != JSON_KEY_NUMBER)
        return 0;

    /* a half away from zero, as Qt 6's qRound64 on every target */
    rounded = Pl_Floor(key->number + 0.5);

    if (key->number < 0.0)
        rounded = Pl_Ceil(key->number - 0.5);

    if (rounded < (double)min || rounded > (double)max)
        return 0;

    *value = (int64_t)rounded;
    return 1;
}

DcStatus ApiWriteInner_Command(ApiWrite *write, const char *name, const char *param, int64_t value)
{
    DeviceCommandIn *command;

    if (write->commandCount == API_WRITE_COMMANDS_MAX || (param && write->paramCount == API_WRITE_PARAMS_MAX))
    {
        write->isFull = 1;
        return DC_ERR_NO_SPACE;
    }

    command = &write->commands[write->commandCount];
    command->name = DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1);
    command->paramCount = 0;
    command->params = &write->params[write->paramCount];

    if (param)
    {
        write->params[write->paramCount].name = DcStr_Bounded(param, DC_ATOM_LENGTH_MAX + 1);
        write->params[write->paramCount].value = Js_Number((double)value);
        write->paramCount++;
        command->paramCount++;
    }

    write->commandCount++;
    return DC_OK;
}

DcStatus ApiWriteInner_Param(ApiWrite *write, const char *name, JsValue value)
{
    if (write->commandCount == 0 || write->paramCount == API_WRITE_PARAMS_MAX)
    {
        write->isFull = 1;
        return DC_ERR_NO_SPACE;
    }

    write->params[write->paramCount].name = DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1);
    write->params[write->paramCount].value = value;
    write->paramCount++;
    write->commands[write->commandCount - 1].paramCount++;
    return DC_OK;
}

DcStatus ApiWriteInner_Transition(ApiWrite *write, int64_t tt)
{
    return ApiWriteInner_Param(write, "transitiontime", Js_Number((double)tt));
}

int ApiWrite_Action(ApiWrite *write, const ApiWriteInputs *in, DcStr address, DcStr method, DcStr body)
{
    HttpMethod verb = Http_Method(method);
    ApiStateFound found;
    ApiRoute route;
    ApiPath path;

    if (!ApiPath_Parse(address, &path) || path.resource.length == 0 || (path.hasApi && path.key.length == 0))
        return 0;

    ApiRoute_Of(&path, verb, &route);

    if (verb == HTTP_METHOD_GET)
        return route.isMethodKnown && ApiState_Find(&in->state, &route, &found);

    return ApiWrite_Call(write, in, &route, verb, path.key, body) && write->status == 200;
}

DcStr ApiWrite_AnswerValue(const ApiWriteAnswer *answer)
{
    if (answer->valueView.text)
        return answer->valueView;

    return DcStr_Bounded(answer->text, sizeof(answer->text));
}

/* a target's value as the model holds one a client set */
static void apiWriteModelValue(const JsValue *value, ModelValue *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->kind = MODEL_VALUE_NUMBER;
    out->number = value->number;

    if (value->type == JS_BOOL)
    {
        out->kind = MODEL_VALUE_BOOL;
    }
    else if (value->type == JS_STRING)
    {
        out->kind = MODEL_VALUE_STRING;
        out->text = DcStr_Make(value->text, value->length);
    }
}

/* a request's refusal as a client is told it */
static ApiWriteItemVerdict apiWriteRefusalVerdict(DeviceRefusal refusal)
{
    if (refusal == DEVICE_REFUSED_INVALID_VALUE)
        return API_WRITE_ITEM_INVALID;

    if (refusal == DEVICE_REFUSED_FULL)
        return API_WRITE_ITEM_BUSY;

    return API_WRITE_ITEM_REFUSED;
}

ApiWriteItemVerdict ApiWriteInner_SetObjectItems(ApiWrite *write, const DeviceTarget *targets, uint32_t count,
                                                 int isHiddenTaken)
{
    const ApiWriteSink *sink = write->in->sink;
    const Model *model = write->in->state.model;
    const Devices *devices = write->in->state.devices;
    const ModelItem *items[API_WRITE_ITEMS_MAX];
    DeviceRefusal refusal = DEVICE_REFUSED_NONE;
    ModelValue value;
    uint32_t i;

    if (count == 0 || count > API_WRITE_ITEMS_MAX)
        return API_WRITE_ITEM_REFUSED;

    for (i = 0; i < count; i++)
    {
        items[i] = Model_ObjectItem(model, &write->object, targets[i].name.text);

        if (!items[i] || (!items[i]->isPublic && !isHiddenTaken))
            return API_WRITE_ITEM_NOT_AVAILABLE;
    }

    for (i = 1; i < count; i++)
    {
        if (Device_IsItemWritten(devices, items[i]) != Device_IsItemWritten(devices, items[0]))
            return API_WRITE_ITEM_REFUSED;
    }

    if (Device_IsItemWritten(devices, items[0]))
    {
        if (sink->requestItems(write->object.device->ieee, write->object.resource, targets, count, &refusal) != 0)
            return API_WRITE_ITEM_SET;

        return apiWriteRefusalVerdict(refusal);
    }

    for (i = 0; i < count; i++)
    {
        if (items[i]->def->access == 'R' || Device_IsItemFromDevice(devices, items[i]))
            return API_WRITE_ITEM_NOT_MODIFIABLE;
    }

    for (i = 0; i < count; i++)
    {
        apiWriteModelValue(&targets[i].value, &value);

        if (sink->setItem(write->object.device->ieee, write->object.resource, targets[i].name.text, &value) ==
            MODEL_ITEM_REFUSED)
            return API_WRITE_ITEM_INVALID;
    }

    return API_WRITE_ITEM_SET;
}

void ApiWriteInner_ItemError(ApiWrite *write, ApiWriteItemVerdict verdict, DcStr at, const char *name,
                             const char *text, const char *parameter)
{
    switch (verdict)
    {
    case API_WRITE_ITEM_NOT_AVAILABLE:
        ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, at, "parameter, ", name, ", not available",
                              "");
        break;

    case API_WRITE_ITEM_INVALID:
        ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE, at, "invalid value, ", text, ", for parameter, ",
                              parameter);
        break;

    case API_WRITE_ITEM_NOT_MODIFIABLE:
        ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_MODIFIABLE, at, "parameter, ", name,
                              ", not modifiable", "");
        break;

    case API_WRITE_ITEM_BUSY:
        ApiWriteInner_Error(write, API_WRITE_ERR_INTERNAL, at, API_WRITE_BUSY_TEXT, "", "", "");
        break;

    case API_WRITE_ITEM_REFUSED:
        ApiWriteInner_Error(write, API_WRITE_ERR_ACTION, at, "Could not set attribute", "", "", "");
        break;

    default:
        break;
    }
}
