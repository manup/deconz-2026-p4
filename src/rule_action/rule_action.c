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
#include "rule_action_inner.h"

#define RULE_ACTION_PATH_PARTS 4            /* /groups/<id>/scenes/<sid>/recall after its resource */

/* A write's path: its resource and the parts after it, legacy's /api/<key> left out. */
typedef struct RuleActionPath
{
    DcStr key;                              /* legacy's /api/<key>'s, a rule's owner */
    DcStr resource;
    uint32_t partCount;
    DcStr parts[RULE_ACTION_PATH_PARTS];
} RuleActionPath;

void RuleActionInner_Begin(RuleActionWrite *write, const Model *model, const Devices *devices,
                           const RuleActionSink *sink)
{
    write->model = model;
    write->devices = devices;
    write->sink = sink;
    write->status = 200;
    write->answerCount = 0;
    write->commandCount = 0;
    write->paramCount = 0;
    write->device = 0;
    write->resource = 0;
}

static RuleActionAnswer *ruleActionAnswer(RuleActionWrite *write, int isError, DcStr address)
{
    RuleActionAnswer *answer;
    U_SStream ss;

    if (write->answerCount == RULE_ACTION_ANSWERS_MAX)
        return 0;

    answer = &write->answers[write->answerCount];
    write->answerCount++;
    Dc_memset(answer, 0, sizeof(*answer));
    answer->isError = (uint8_t)(isError != 0);
    U_sstream_init(&ss, answer->address, sizeof(answer->address));
    U_sstream_put_strn(&ss, address.text, address.length);
    return answer;
}

void RuleActionInner_Error(RuleActionWrite *write, uint32_t type, DcStr address, const char *a, const char *b,
                           const char *c, const char *d)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, 1, address);
    U_SStream ss;

    if (!answer)
        return;

    answer->type = type;
    U_sstream_init(&ss, answer->text, sizeof(answer->text));
    U_sstream_put_str(&ss, a);
    U_sstream_put_str(&ss, b);
    U_sstream_put_str(&ss, c);
    U_sstream_put_str(&ss, d);
}

void RuleActionInner_Fault(RuleActionWrite *write, uint16_t status, uint32_t type, DcStr address, const char *a,
                           const char *b, const char *c, const char *d)
{
    write->answerCount = 0;
    write->status = status;
    RuleActionInner_Error(write, type, address, a, b, c, d);
}

void RuleActionInner_Success(RuleActionWrite *write, DcStr address, DcStr value, int isJoined)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, 0, address);
    U_SStream ss;

    if (!answer)
        return;

    answer->isJoined = (uint8_t)(isJoined != 0);
    U_sstream_init(&ss, answer->text, sizeof(answer->text));
    U_sstream_put_strn(&ss, value.text, value.length);
}

void RuleActionInner_SuccessOf(RuleActionWrite *write, DcStr address, DcStr value, int isJoined)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, 0, address);

    if (!answer)
        return;

    answer->isJoined = (uint8_t)(isJoined != 0);
    answer->value = value;
}

void RuleActionInner_SuccessBool(RuleActionWrite *write, DcStr address, int value)
{
    if (value)
        RuleActionInner_Success(write, address, DC_STR("true"), 0);
    else
        RuleActionInner_Success(write, address, DC_STR("false"), 0);
}

void RuleActionInner_SuccessInt(RuleActionWrite *write, DcStr address, int64_t value)
{
    char text[24];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_longlong(&ss, value);
    RuleActionInner_Success(write, address, DcStr_Make(text, U_sstream_pos(&ss)), 0);
}

void RuleActionInner_SuccessText(RuleActionWrite *write, DcStr address, DcStr text)
{
    char json[RULE_ACTION_TEXT_MAX];
    JsonWrite out;
    DcStr written;

    JsonWrite_Init(&out, json, sizeof(json));
    JsonWrite_String(&out, text);

    if (JsonWrite_Finish(&out, &written) != DC_OK)
        written = DC_STR("\"\"");

    RuleActionInner_Success(write, address, written, 0);
}

void RuleActionInner_SuccessId(RuleActionWrite *write, uint32_t id)
{
    char text[16];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_char(&ss, '"');
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_char(&ss, '"');
    RuleActionInner_Success(write, DC_STR("id"), DcStr_Make(text, U_sstream_pos(&ss)), 0);
}

void RuleActionInner_Raw(RuleActionWrite *write, DcStr json)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, 0, DC_STR(""));
    U_SStream ss;

    if (!answer)
        return;

    answer->isRaw = 1;
    U_sstream_init(&ss, answer->text, sizeof(answer->text));
    U_sstream_put_strn(&ss, json.text, json.length);
}

void RuleActionInner_Busy(RuleActionWrite *write, uint32_t index)
{
    RuleActionAnswer *busy = &write->answers[index];

    busy->isError = 1;
    busy->isJoined = 0;
    busy->type = RULE_ACTION_ERR_INTERNAL;
    Dc_memset(busy->text, 0, sizeof(busy->text));
    Dc_memcpy(busy->text, "Internal error, 951", 19);
}

DcStr RuleActionInner_Address(const char *prefix, uint32_t id, const char *rest, const char *key, char *out,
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

const JsonKey *RuleActionInner_Key(const JsonKeys *keys, const char *name)
{
    uint32_t i;

    for (i = 0; i < keys->count; i++)
    {
        if (Dc_streq(keys->keys[i].name, name))
            return &keys->keys[i];
    }

    return 0;
}

int64_t RuleActionInner_Clamp(int64_t value, int64_t min, int64_t max)
{
    if (value < min)
        return min;

    if (value > max)
        return max;

    return value;
}

void RuleActionInner_Command(RuleActionWrite *write, const char *name, const char *param, int64_t value)
{
    DeviceCommandIn *command;

    if (write->commandCount == RULE_ACTION_COMMANDS_MAX)
        return;

    command = &write->commands[write->commandCount];
    command->name = name;
    command->paramCount = 0;
    command->params = &write->params[write->paramCount];

    if (param)
    {
        write->params[write->paramCount].name = param;
        write->params[write->paramCount].value = Js_Number((double)value);
        write->paramCount++;
        command->paramCount++;
    }

    write->commandCount++;
}

void RuleActionInner_Transition(RuleActionWrite *write, int64_t tt)
{
    if (write->commandCount == 0)
        return;

    write->params[write->paramCount].name = "transitiontime";
    write->params[write->paramCount].value = Js_Number((double)tt);
    write->paramCount++;
    write->commands[write->commandCount - 1].paramCount++;
}

/* address read into *out, legacy's /api/<key> before its resource or none; 0 for another path */
static int ruleActionPath(DcStr address, RuleActionPath *out)
{
    DcStr rest = address;
    DcStr part;

    Dc_memset(out, 0, sizeof(*out));

    if (!DcStr_StartsWith(rest, DC_STR("/")))
        return 0;

    rest = DcStr_Make(rest.text + 1, rest.length - 1);

    if (DcStr_StartsWith(rest, DC_STR("api/")))
    {
        rest = DcStr_Make(rest.text + 4, rest.length - 4);

        if (!DcStr_Split(&rest, '/', &part) || part.length == 0 || !rest.text)
            return 0;

        out->key = part;
    }

    if (!DcStr_Split(&rest, '/', &out->resource) || out->resource.length == 0)
        return 0;

    while (rest.text && out->partCount < RULE_ACTION_PATH_PARTS)
    {
        (void)DcStr_Split(&rest, '/', &out->parts[out->partCount]);
        out->partCount++;
    }

    return !rest.text;
}

int RuleActionInner_Id(DcStr text, uint16_t *id)
{
    uint32_t value = 0;
    uint32_t i;

    if (text.length == 0 || text.length > 5 || (text.text[0] == '0' && text.length > 1))
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9')
            return 0;

        value = value * 10 + (uint32_t)(text.text[i] - '0');
    }

    if (value > 0xffff)
        return 0;

    *id = (uint16_t)value;
    return 1;
}

/* a sensor's id of a path: its id, or of a uniqueid's length its uniqueid, as legacy's getSensor
   takes either; 0 for none */
static uint16_t ruleActionSensorId(const Model *model, DcStr text)
{
    uint16_t id = 0;

    if (text.length >= RULE_ACTION_UNIQUEID_MIN)
        return Model_RestIdOf(model, 0, text);

    if (!RuleActionInner_Id(text, &id))
        return 0;

    return id;
}

/* a write of /groups run; -1 when it is no write of this module's */
static int ruleActionGroupWrite(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                                const RuleActionPath *path, DcStr method, DcStr body)
{
    int isPut = DcStr_EqualText(method, "PUT") || DcStr_EqualText(method, "PATCH");
    int isDelete = DcStr_EqualText(method, "DELETE");
    uint16_t id = 0;

    if (path->partCount == 0 && DcStr_EqualText(method, "POST"))
    {
        RuleAction_GroupCreate(write, model, sink, body.text, body.length);
        return 1;
    }

    if (path->partCount == 0 || !RuleActionInner_Id(path->parts[0], &id))
        return -1;

    if (path->partCount == 1 && isPut)
        return RuleAction_GroupSet(write, model, sink, id, body.text, body.length);

    if (path->partCount == 1 && isDelete)
        return RuleAction_GroupDelete(write, model, sink, id);

    if (path->partCount == 2 && isPut && DcStr_EqualText(path->parts[1], "action"))
        return RuleAction_GroupAction(write, model, sink, id, body.text, body.length);

    if (!DcStr_EqualText(path->parts[1], "scenes"))
        return -1;

    if (path->partCount == 2 && DcStr_EqualText(method, "POST"))
        return RuleAction_SceneCreate(write, model, sink, id, body.text, body.length);

    if (path->partCount == 3 && isPut)
        return RuleAction_Scene(write, model, sink, id, path->parts[2], RULE_ACTION_SCENE_NAME, body.text,
                                body.length);

    if (path->partCount == 3 && isDelete)
        return RuleAction_Scene(write, model, sink, id, path->parts[2], RULE_ACTION_SCENE_DELETE, body.text,
                                body.length);

    if (path->partCount == 4 && isPut && DcStr_EqualText(path->parts[3], "store"))
        return RuleAction_Scene(write, model, sink, id, path->parts[2], RULE_ACTION_SCENE_STORE, body.text,
                                body.length);

    if (path->partCount == 4 && isPut && DcStr_EqualText(path->parts[3], "recall"))
        return RuleAction_Scene(write, model, sink, id, path->parts[2], RULE_ACTION_SCENE_RECALL, body.text,
                                body.length);

    return -1;
}

/* a write of /rules or /schedules run; -1 when it is no write of this module's */
static int ruleActionRuleWrite(RuleActionWrite *write, const Model *model, const RuleActionSink *sink,
                               const RuleActionPath *path, DcStr method, DcStr body)
{
    int isRules = DcStr_EqualText(path->resource, "rules");
    int isPut = DcStr_EqualText(method, "PUT") || DcStr_EqualText(method, "PATCH");
    uint16_t id = 0;

    if (path->partCount == 0 && DcStr_EqualText(method, "POST") && isRules)
    {
        /* its owner the key in the action's address, as legacy's */
        RuleAction_RuleCreate(write, model, sink, path->key, body.text, body.length);
        return 1;
    }

    if (path->partCount == 0 && DcStr_EqualText(method, "POST"))
    {
        RuleAction_ScheduleCreate(write, model, sink, body.text, body.length);
        return 1;
    }

    if (path->partCount != 1 || !RuleActionInner_Id(path->parts[0], &id))
        return -1;

    if (isPut && isRules)
        return RuleAction_RuleSet(write, model, sink, id, body.text, body.length);

    if (isPut)
        return RuleAction_ScheduleSet(write, model, sink, id, body.text, body.length);

    if (DcStr_EqualText(method, "DELETE") && isRules)
        return RuleAction_RuleDelete(write, model, sink, id);

    if (DcStr_EqualText(method, "DELETE"))
        return RuleAction_ScheduleDelete(write, model, sink, id);

    return -1;
}

/* the write of path and method run; -1 when it is no write of this module's */
static int ruleActionWrite(RuleActionWrite *write, const Model *model, const Devices *devices,
                           const RuleActionSink *sink, const RuleActionPath *path, DcStr method, DcStr body)
{
    int isPut = DcStr_EqualText(method, "PUT") || DcStr_EqualText(method, "PATCH");
    uint16_t id = 0;

    /* PUT alone, as /lights' route takes it */
    if (DcStr_EqualText(path->resource, "lights") && path->partCount == 2 && DcStr_EqualText(method, "PUT") &&
        RuleActionInner_Id(path->parts[0], &id) && id != 0 && DcStr_EqualText(path->parts[1], "state"))
        return RuleAction_LightState(write, model, devices, sink, id, body.text, body.length);

    if (DcStr_EqualText(path->resource, "groups"))
        return ruleActionGroupWrite(write, model, sink, path, method, body);

    if (DcStr_EqualText(path->resource, "config") && path->partCount == 0 && DcStr_EqualText(method, "PUT"))
    {
        RuleAction_Config(write, model, sink, body.text, body.length);
        return 1;
    }

    if (DcStr_EqualText(path->resource, "rules") || DcStr_EqualText(path->resource, "schedules"))
        return ruleActionRuleWrite(write, model, sink, path, method, body);

    if (!DcStr_EqualText(path->resource, "sensors"))
        return -1;

    if (path->partCount == 0 && DcStr_EqualText(method, "POST"))
    {
        RuleAction_SensorCreate(write, model, sink, body.text, body.length);
        return 1;
    }

    if (path->partCount >= 1)
        id = ruleActionSensorId(model, path->parts[0]);

    if (path->partCount == 1 && isPut)
        return RuleAction_Sensor(write, model, sink, id, body.text, body.length);

    if (path->partCount == 1 && DcStr_EqualText(method, "DELETE"))
        return RuleAction_SensorDelete(write, model, sink, id, body.text, body.length);

    if (path->partCount == 2 && isPut && DcStr_EqualText(path->parts[1], "state"))
        return RuleAction_SensorState(write, model, sink, id, body.text, body.length);

    if (path->partCount == 2 && isPut && DcStr_EqualText(path->parts[1], "config"))
        return RuleAction_SensorConfig(write, model, sink, id, body.text, body.length);

    return -1;
}

/* a GET as legacy's handlers answer one: 200 for a resource of the API's and its object there, its
   list, or the config; nothing changed */
static int ruleActionGet(const Model *model, const RuleActionSink *sink, const RuleActionPath *path)
{
    uint32_t resource;
    uint16_t id = 0;

    if (DcStr_EqualText(path->resource, "config"))
        return 1;

    if (!DcStr_EqualText(path->resource, "lights") && !DcStr_EqualText(path->resource, "sensors") &&
        !DcStr_EqualText(path->resource, "groups") && !DcStr_EqualText(path->resource, "rules") &&
        !DcStr_EqualText(path->resource, "schedules"))
        return 0;

    if (path->partCount == 0)
        return 1;

    if (DcStr_EqualText(path->resource, "sensors"))
        id = ruleActionSensorId(model, path->parts[0]);
    else if (!RuleActionInner_Id(path->parts[0], &id))
        return 0;

    if (DcStr_EqualText(path->resource, "lights"))
        return Model_ByRestId(model, 1, id, &resource) != 0;

    if (DcStr_EqualText(path->resource, "sensors"))
        return Model_ByRestId(model, 0, id, &resource) != 0 || ModelVirtuals_ByIdConst(&model->virtuals, id);

    if (DcStr_EqualText(path->resource, "groups"))
        return RuleActionInner_Group(model, id) != 0;

    if (DcStr_EqualText(path->resource, "rules"))
        return Rules_Find(sink->rules(sink->context), id) != 0;

    return Schedules_Find(sink->schedules(sink->context), id) != 0;
}

int RuleAction_Run(RuleActionWrite *write, const Model *model, const Devices *devices, const RuleActionSink *sink,
                   DcStr address, DcStr method, DcStr body)
{
    RuleActionPath path;
    int isFound = -1;

    if (!ruleActionPath(address, &path))
        return 0;

    if (DcStr_EqualText(method, "GET"))
        return ruleActionGet(model, sink, &path);

    isFound = ruleActionWrite(write, model, devices, sink, &path, method, body);

    /* a write of no resource the API has, or not of its method: legacy's 404 or 405 */
    return isFound > 0 && write->status == 200;
}
