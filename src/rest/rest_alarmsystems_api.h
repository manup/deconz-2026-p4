/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_ALARMSYSTEMS_API_H
#define REST_ALARMSYSTEMS_API_H

/* The /alarmsystems resource's calls, on the core thread, the rest actor's (rest_alarmsystems.h
   writes their JSON, alarm.h keeps the system). */

#include "rest_api.h"

RestCallResult RestAlarmSystemsApi_Call(const RestCall *call);

/* GET /alarmsystems and system 1. */
void RestAlarmSystemsApi_Get(const ApiRoute *route, const ApiStateFound *found, const RestReads *reads,
                             JsonWrite *out);

#endif /* REST_ALARMSYSTEMS_API_H */
