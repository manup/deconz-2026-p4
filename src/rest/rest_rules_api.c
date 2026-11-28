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

static int restRulesGet(const ApiRoute *route, const RestReads *reads, JsonWrite *out)
{
    if (route->kind == API_ROUTE_RULES)
    {
        RestRules_List(reads->rules, out);
        return 1;
    }

    return route->hasId && RestRules_Rule(reads->rules, route->id, out);
}

RestCallResult RestRulesApi_Call(const RestCall *call)
{
    return RestApi_Call(call, restRulesGet);
}
