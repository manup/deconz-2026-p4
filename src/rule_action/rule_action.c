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

void RuleActionInner_Begin(RuleActionWrite *write, const RuleActionInputs *in)
{
    write->in = in;
    write->status = 200;
    write->answerCount = 0;
    write->commandCount = 0;
    write->paramCount = 0;
    Dc_memset(&write->object, 0, sizeof(write->object));
}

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

void RuleActionInner_Error(RuleActionWrite *write, uint32_t type, DcStr address, const char *part1,
                           const char *part2, const char *part3, const char *part4)
{
    RuleActionAnswer *answer = ruleActionAnswer(write, RULE_ACTION_ANSWER_ERROR, address);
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

void RuleActionInner_Fault(RuleActionWrite *write, uint16_t status, uint32_t type, DcStr address,
                           const char *part1, const char *part2, const char *part3, const char *part4)
{
    write->answerCount = 0;
    write->status = status;
    RuleActionInner_Error(write, type, address, part1, part2, part3, part4);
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

    answer->valueView = value;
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

void RuleActionInner_NoneSet(RuleActionWrite *write)
{
    (void)ruleActionAnswer(write, RULE_ACTION_ANSWER_NONE_SET, DC_STR(""));
}

void RuleActionInner_NoneTaken(RuleActionWrite *write)
{
    (void)ruleActionAnswer(write, RULE_ACTION_ANSWER_NONE_TAKEN, DC_STR(""));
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

/* 1 when route's object is there: its light, sensor, group, scene, rule or schedule; of a list or
   the config, 1 */
static int ruleActionIsThere(const RuleActionInputs *in, const ApiRoute *route)
{
    const Model *model = in->state.model;
    const ModelGroup *group;
    const ModelScene *scene;
    ModelRestObject sensor;
    uint32_t resource;

    if (!ApiRoute_IsNamed(route))
        return 0;

    switch (route->kind)
    {
    case API_ROUTE_LIGHT:
        return Model_ByRestId(model, 1, route->id, &resource) != 0;

    case API_ROUTE_SENSOR:
        return Model_SensorOf(model, Model_SensorRestId(model, route->idText), &sensor);

    case API_ROUTE_GROUP:
    case API_ROUTE_SCENES:
        return ModelGroups_ById(&model->groups, route->id) != 0;

    case API_ROUTE_SCENE:
        group = ModelGroups_ById(&model->groups, route->id);
        scene = 0;

        if (group && route->hasScene)
            scene = ModelScenes_FindConst(&model->scenes, group->address, route->scene);

        return scene && !scene->isDeleted;

    case API_ROUTE_RULE:
        return Rules_Find(in->state.rules, route->id) != 0;

    case API_ROUTE_SCHEDULE:
        return Schedules_Find(in->state.schedules, route->id) != 0;

    default:
        return route->kind != API_ROUTE_NONE;
    }
}

int RuleAction_Run(RuleActionWrite *write, const RuleActionInputs *in, DcStr address, DcStr method, DcStr body)
{
    HttpMethod verb = Http_Method(method);
    ApiRoute route;
    ApiPath path;

    if (!ApiPath_Parse(address, &path) || path.resource.length == 0 || (path.hasApi && path.key.length == 0))
        return 0;

    ApiRoute_Of(&path, verb, &route);

    /* a GET changes nothing: 200 for a path with GET and its object there */
    if (verb == HTTP_METHOD_GET)
        return route.isMethodKnown && ruleActionIsThere(in, &route);

    /* a write of no resource the API has, or not of its method: legacy's 404 or 405 */
    return RuleAction_Write(write, in, &route, verb, path.key, body) && write->status == 200;
}

DcStr RuleAction_AnswerValue(const RuleActionAnswer *answer)
{
    if (answer->valueView.text)
        return answer->valueView;

    return DcStr_Bounded(answer->text, sizeof(answer->text));
}
