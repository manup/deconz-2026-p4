/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_LIGHTS_API_H
#define REST_LIGHTS_API_H

/* The /lights resource's calls, answered from the model on the core thread, the rest
   actor's: every light, a light (rest_lights.h writes their JSON). */

#include "rest_api.h"

RestCallResult RestLightsApi_Call(const RestCall *call);

/* GET /lights and a light. */
void RestLightsApi_Get(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads,
                       JsonWrite *out);

#endif /* REST_LIGHTS_API_H */
