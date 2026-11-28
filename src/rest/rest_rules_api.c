/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_actor.h"
#include "rest_resource_json.h"
#include "rest_rules.h"
#include "rest_rules_api.h"
#include "u_sstream_ex.h"

/* What one write takes and answers; the REST thread's alone. */
static RuleActionWrite s_write;

RestCallResult RestRulesApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    const RestRoute *route = call->route;
    int isGet = call->method == HTTP_METHOD_GET || call->method == HTTP_METHOD_HEAD;
    int isFound = 0;
    uint16_t id;

    if (route->partCount == 3)
    {
        if (isGet)
        {
            answer->status = 200;
            RestRules_List(CoreActor_Rules(), &answer->json);
            return REST_CALL_ANSWERED;
        }

        if (call->method != HTTP_METHOD_POST)
            return REST_CALL_NO_METHOD;

        /* its owner the key of the call that makes it, as legacy's */
        RuleAction_RuleCreate(&s_write, CoreActor_Model(), CoreActor_ActionSink(), route->key, call->body,
                              call->bodyLength);
        RestApi_WriteAnswers(answer, &s_write);
        return REST_CALL_ANSWERED;
    }

    if (route->partCount != 4)
        return REST_CALL_NO_PATH;

    if (!isGet && call->method != HTTP_METHOD_PUT && call->method != HTTP_METHOD_PATCH &&
        call->method != HTTP_METHOD_DELETE)
        return REST_CALL_NO_METHOD;

    id = RestId_Parse(route->parts[3]);

    if (isGet && RestRules_Rule(CoreActor_Rules(), id, &answer->json))
    {
        answer->status = 200;
        return REST_CALL_ANSWERED;
    }

    if (call->method == HTTP_METHOD_DELETE)
        isFound = RuleAction_RuleDelete(&s_write, CoreActor_Model(), CoreActor_ActionSink(), id);
    else if (!isGet)
        isFound = RuleAction_RuleSet(&s_write, CoreActor_Model(), CoreActor_ActionSink(), id, call->body,
                                     call->bodyLength);

    if (isFound)
        RestApi_WriteAnswers(answer, &s_write);
    else
        RestApi_NotAvailableResource(answer, route);

    return REST_CALL_ANSWERED;
}
