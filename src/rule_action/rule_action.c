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

/* a success's kind: one more of the success before it, or one of its own */
static RuleActionAnswerKind ruleActionSuccessKind(int isAlso)
{
    if (isAlso)
        return RULE_ACTION_ANSWER_ALSO;

    return RULE_ACTION_ANSWER_SUCCESS;
}

static RuleActionAnswer *ruleActionAnswer(RuleActionWrite *write, RuleActionAnswerKind kind, DcStr address)
{
    RuleActionAnswer *answer;
    U_SStream ss;

    if (write->answerCount == RULE_ACTION_ANSWERS_MAX)
        return 0;

    answer = &write->answers[write->answerCount];
    write->answerCount++;
    Dc_memset(answer, 0, sizeof(*answer));
    answer->kind = (uint8_t)kind;
    U_sstream_init(&ss, answer->address, sizeof(answer->address));
    U_sstream_put_strn(&ss, address.text, address.length);
    return answer;
}

void RuleActionInner_Error(RuleActionWrite *write, uint32_t type, DcStr address, const char *a, const char *b,
                           const char *c, const char *d)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, RULE_ACTION_ANSWER_ERROR, address);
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

void RuleActionInner_Success(RuleActionWrite *write, DcStr address, DcStr value, int isAlso)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, ruleActionSuccessKind(isAlso), address);
    U_SStream ss;

    if (!answer)
        return;

    U_sstream_init(&ss, answer->text, sizeof(answer->text));
    U_sstream_put_strn(&ss, value.text, value.length);
}

void RuleActionInner_SuccessOf(RuleActionWrite *write, DcStr address, DcStr value, int isAlso)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, ruleActionSuccessKind(isAlso), address);

    if (!answer)
        return;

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

void RuleActionInner_NoneSet(RuleActionWrite *write, RuleActionAnswerKind kind)
{
    (void)ruleActionAnswer(write, kind, DC_STR(""));
}

void RuleActionInner_Busy(RuleActionWrite *write, DcStr address)
{
    RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_INTERNAL, address, RULE_ACTION_BUSY_TEXT, "", "", "");
}

void RuleActionInner_BusyAt(RuleActionWrite *write, uint32_t index)
{
    RuleActionAnswer *busy = &write->answers[index];

    busy->kind = RULE_ACTION_ANSWER_ERROR;
    busy->type = RULE_ACTION_ERR_INTERNAL;
    Dc_memset(busy->text, 0, sizeof(busy->text));
    Dc_memcpy(busy->text, RULE_ACTION_BUSY_TEXT, sizeof(RULE_ACTION_BUSY_TEXT) - 1);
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

/* a method's text as legacy's rule action writes it; HTTP_METHOD_OTHER for another */
static HttpMethod ruleActionMethod(DcStr method)
{
    static const char *const names[] = { "GET", "HEAD", "POST", "PUT", "DELETE", "OPTIONS", "PATCH" };
    uint32_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        if (DcStr_EqualText(method, names[i]))
            return (HttpMethod)(HTTP_METHOD_GET + i);
    }

    return HTTP_METHOD_OTHER;
}

/* a GET as legacy's handlers answer one: 200 for a path of the API's with the method and its
   object there, or the config; nothing changed */
static int ruleActionGet(const Model *model, const RuleActionSink *sink, const RuleActionRoute *route)
{
    const ModelGroup *group;
    const ModelScene *scene;
    uint32_t resource;

    if (!route->isMethodKnown)
        return 0;

    switch (route->kind)
    {
    case RULE_ACTION_ROUTE_LIGHT:
        return Model_ByRestId(model, 1, route->id, &resource) != 0;

    case RULE_ACTION_ROUTE_SENSOR:
        return Model_ByRestId(model, 0, Model_SensorRestId(model, route->idText), &resource) != 0 ||
               ModelVirtuals_ByIdConst(&model->virtuals, Model_SensorRestId(model, route->idText));

    case RULE_ACTION_ROUTE_GROUP:
    case RULE_ACTION_ROUTE_SCENES:
        return route->hasId && ModelGroups_ById(&model->groups, route->id) != 0;

    case RULE_ACTION_ROUTE_SCENE:
        group = ModelGroups_ById(&model->groups, route->id);
        scene = 0;

        if (group && route->hasId && route->hasScene)
            scene = ModelScenes_FindConst(&model->scenes, group->address, route->scene);

        return scene && !scene->isDeleted;

    case RULE_ACTION_ROUTE_RULE:
        return route->hasId && Rules_Find(sink->rules(sink->context), route->id) != 0;

    case RULE_ACTION_ROUTE_SCHEDULE:
        return route->hasId && Schedules_Find(sink->schedules(sink->context), route->id) != 0;

    default:
        return route->kind != RULE_ACTION_ROUTE_NONE;
    }
}

int RuleAction_Run(RuleActionWrite *write, const Model *model, const Devices *devices, const RuleActionSink *sink,
                   DcStr address, DcStr method, DcStr body)
{
    HttpMethod verb = ruleActionMethod(method);
    RuleActionRoute route;
    RuleActionPath path;

    if (!ruleActionPath(address, &path))
        return 0;

    RuleAction_Route(path.resource, path.parts, path.partCount, verb, &route);

    if (verb == HTTP_METHOD_GET)
        return ruleActionGet(model, sink, &route);

    /* a write of no resource the API has, or not of its method: legacy's 404 or 405 */
    return RuleAction_Write(write, model, devices, sink, &route, verb, path.key, body) && write->status == 200;
}
