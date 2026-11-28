/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_SCHEDULES_API_H
#define REST_SCHEDULES_API_H

/* The /schedules resource's calls, on the core thread, the rest actor's (rest_schedules.h
   writes their JSON, schedule.h keeps the schedules). */

#include "rest_api.h"

RestCallResult RestSchedulesApi_Call(const RestCall *call);

/* GET /schedules and a schedule. */
void RestSchedulesApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads,
                          JsonWrite *out);

#endif /* REST_SCHEDULES_API_H */
