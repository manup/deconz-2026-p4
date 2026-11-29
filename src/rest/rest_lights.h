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
   /devices, each light a sub-device found by its legacy id
   (model_rest_id.h). No actor nor thread of its own: the model is the caller's, on the
   thread that owns it, and a light is built in a buffer of the module's, one at a time. */

#include <stdint.h>
#include "json_parse.h"
#include "json_write.h"
#include "device.h"
#include "model.h"
#include "rest_api.h"
#include "json_keys.h"
#include "rest_route.h"

/* GET /lights/<id> as legacy's lightToMap: the light's public items, attr/ ones at the top
   and the rest under their prefixes, cap/ as capabilities, the device's own where the light
   has none; legacy's own keys beside them (colorcapabilities, ctmin, ctmax, etag, hascolor)
   and its forms of alert, xy and the startup values. 0 for no such light. */
int RestLights_Light(const Model *model, uint16_t id, JsonWrite *out);
/* The same, of the light of id, light its sub-device. */
void RestLights_Write(const Model *model, uint16_t id, const ModelRestObject *light, JsonWrite *out);

/* The light of id's changed event of legacy's stream, as its lightToMap with an event:
   {"e": "changed", "id", "r": "lights", part, "t": "event", "uniqueid"}, part "state" or
   "config" its object of that prefix, "attr" its attributes. 0 for no such light. */
int RestLights_Event(const Model *model, uint16_t id, const char *part, JsonWrite *out);

/* The light of id's added event of legacy's stream, its whole object under "light". 0 for
   no such light. */
int RestLights_Added(const Model *model, uint16_t id, JsonWrite *out);

/* GET /lights: every light by its id. */
void RestLights_List(const Model *model, JsonWrite *out);

#endif /* REST_LIGHTS_H */
