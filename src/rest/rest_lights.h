/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_LIGHTS_H
#define REST_LIGHTS_H

/* /lights' answers as legacy's rest_lights.cpp writes them, from the model: a face of
   /devices (docs/internal/lights-plan.md), each light a sub-device found by its legacy id
   (model_light.h). Each row against legacy's in docs/internal/http-parity.md. Pure: the
   model is the caller's, on the thread that owns it. */

#include <stdint.h>
#include "json_out.h"
#include "model.h"
#include "rest_route.h"

typedef enum RestLightsKind
{
    REST_LIGHTS_NONE = 0,           /* no path of /lights served */
    REST_LIGHTS_LIST = 1,           /* GET /lights */
    REST_LIGHTS_LIGHT = 2,          /* GET /lights/<id> */
    REST_LIGHTS_STATE = 3           /* PUT /lights/<id>/state */
} RestLightsKind;

typedef struct RestLightsRoute
{
    RestLightsKind kind;
    int isMethodKnown;              /* the path has the request's method */
    uint16_t id;                    /* 0: the path's id is none a light can have */
} RestLightsRoute;

/* What route, a path of /lights, names for method; *out always written. */
void RestLights_Route(const RestRoute *route, HttpMethod method, RestLightsRoute *out);

/* The device and the index of its sub-device whose light id is id: the device, or 0. */
const ModelDevice *RestLights_Find(const Model *model, uint16_t id, uint32_t *resource);

/* GET /lights/<id> as legacy's lightToMap: the light's public items, attr/ ones at the top
   and the rest under their prefixes, cap/ as capabilities, the device's own where the light
   has none; legacy's own keys beside them (colorcapabilities, ctmin, ctmax, etag, hascolor)
   and its forms of alert, xy and the startup values. 0 for no such light. */
int RestLights_Light(const Model *model, uint16_t id, JsonOut *out);

/* GET /lights: every light by its id. */
void RestLights_List(const Model *model, JsonOut *out);

#endif /* REST_LIGHTS_H */
