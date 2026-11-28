/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_rules.h"
#include "rest_rules_api.h"

void RestRulesApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads, JsonWrite *out)
{
    if (route->kind == API_ROUTE_RULES)
        RestRules_List(reads->core->rules, out);
    else
        RestRules_Write(reads->core->rules, found->rule, out);
}

RestCallResult RestRulesApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestRulesApi_Get);
}
