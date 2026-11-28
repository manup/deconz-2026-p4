/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_GROUPS_API_H
#define REST_GROUPS_API_H

/* The /groups resource's calls, answered from the model on the core thread, the rest actor's
   (rest_groups.h writes their JSON). */

#include "rest_api.h"

RestCallResult RestGroupsApi_Call(const RestCall *call);

/* GET /groups, a group, its scenes or a scene. */
void RestGroupsApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads,
                       JsonWrite *out);

#endif /* REST_GROUPS_API_H */
