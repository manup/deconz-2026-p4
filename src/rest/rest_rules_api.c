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

RestCallResult RestRulesApi_Call(const RestCall *call)
{
    RestAnswer *answer = call->answer;
    const RestRoute *route = call->route;
    int isGet = call->method == HTTP_METHOD_GET || call->method == HTTP_METHOD_HEAD;
    static RestRulesBody body;
    char address[32];
    U_SStream ss;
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

        if (!RestRules_ReadMake(CoreActor_Rules(), call->body, call->bodyLength, &body, answer))
            return REST_CALL_ANSWERED;

        /* its owner the key of the call that makes it, as legacy's */
        id = CoreActor_RuleMake(&body.input, route->key);

        if (id == 0)
            RestApi_ErrorOf(answer, 400, REST_ERR_RULES_FULL, DC_STR("/rules/"),
                            "The Rule Engine has reached its maximum capacity of 500 rules", "", "", "");
        else
            RestApi_SuccessIdText(answer, id);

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

    if (call->method == HTTP_METHOD_DELETE && CoreActor_RuleDelete(id))
    {
        RestApi_SuccessIdText(answer, id);
        return REST_CALL_ANSWERED;
    }

    if ((call->method == HTTP_METHOD_PUT || call->method == HTTP_METHOD_PATCH) && Rules_Find(CoreActor_Rules(), id))
    {
        if (!RestRules_ReadSet(CoreActor_Rules(), id, call->body, call->bodyLength, &body, answer))
            return REST_CALL_ANSWERED;

        if (CoreActor_RuleSet(id, &body.input))
        {
            RestRules_SetAnswer(id, &body, answer);
            return REST_CALL_ANSWERED;
        }

        U_sstream_init(&ss, address, sizeof(address));
        U_sstream_put_str(&ss, "/rules/");
        U_sstream_put_ulonglong(&ss, id);
        RestApi_ErrorOf(answer, 503, REST_ERR_INTERNAL, DcStr_Make(address, U_sstream_pos(&ss)),
                        "Internal error, no room for the rule", "", "", "");
        return REST_CALL_ANSWERED;
    }

    RestApi_NotAvailableResource(answer, route);
    return REST_CALL_ANSWERED;
}
