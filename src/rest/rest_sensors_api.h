/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_SENSORS_API_H
#define REST_SENSORS_API_H

/* The /sensors resource's calls, answered from the model on the core thread, the rest
   actor's: every sensor, a sensor (rest_sensors.h writes their JSON). */

#include "rest_api.h"

RestCallResult RestSensorsApi_Call(const RestCall *call);

/* GET /sensors, /sensors/new and a sensor, by the clocks and the search of reads. */
void RestSensorsApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads,
                        JsonWrite *out);

#endif /* REST_SENSORS_API_H */
