/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_RULES_API_H
#define REST_RULES_API_H

/* The /rules resource's calls, on the core thread, the rest actor's (rest_rules.h
   writes their JSON, rule.h keeps the rules). */

#include "rest_api.h"

RestCallResult RestRulesApi_Call(const RestCall *call);

/* GET /rules and a rule. */
void RestRulesApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads,
                      JsonWrite *out);

#endif /* REST_RULES_API_H */
