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
   (model_rest_id.h). Each row against legacy's in docs/internal/http-parity.md. Pure: the
   model is the caller's, on the thread that owns it. */

#include <stdint.h>
#include "json_parse.h"
#include "json_write.h"
#include "device.h"
#include "model.h"
#include "rest_api.h"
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

#define REST_LIGHTS_KEYS_MAX 24         /* a state's keys: legacy takes 19 */
#define REST_LIGHTS_KEY_TEXT_MAX 32     /* a key's name */
#define REST_LIGHTS_VALUE_TEXT_MAX 48   /* a value's text, as an error names it */
#define REST_LIGHTS_STATE_TOKENS 128

typedef enum RestLightsValue
{
    REST_LIGHTS_VALUE_OTHER = 0,    /* a string, a list, an object, null */
    REST_LIGHTS_VALUE_BOOL = 1,
    REST_LIGHTS_VALUE_NUMBER = 2
} RestLightsValue;

/* A key of a PUT …/state body: its name, its value and the value's text as legacy's
   QVariant::toString gives it. */
typedef struct RestLightsKey
{
    char name[REST_LIGHTS_KEY_TEXT_MAX];
    char text[REST_LIGHTS_VALUE_TEXT_MAX];
    uint8_t value;                  /* RestLightsValue */
    uint8_t isInteger;              /* a number without a fraction */
    double number;                  /* a bool's 0 or 1 */
} RestLightsKey;

/* A PUT …/state body read: its keys in a QMap's order of their names, as legacy walks them. */
typedef struct RestLightsState
{
    uint32_t count;
    RestLightsKey keys[REST_LIGHTS_KEYS_MAX];
    JsonParseToken tokens[REST_LIGHTS_STATE_TOKENS];
} RestLightsState;

/* body, a JSON object of at least one key, into out: DC_ERR_INVALID for any other, legacy's
   invalid JSON; DC_ERR_NO_SPACE for more keys than it holds, or a name too long. */
DcStatus RestLights_ParseState(const char *body, uint32_t length, RestLightsState *out);

/* What route, a path of /lights, names for method; *out always written. */
void RestLights_Route(const RestRoute *route, HttpMethod method, RestLightsRoute *out);

/* The device and the index of its sub-device whose light id is id: the device, or 0. */
const ModelDevice *RestLights_Find(const Model *model, uint16_t id, uint32_t *resource);

/* GET /lights/<id> as legacy's lightToMap: the light's public items, attr/ ones at the top
   and the rest under their prefixes, cap/ as capabilities, the device's own where the light
   has none; legacy's own keys beside them (colorcapabilities, ctmin, ctmax, etag, hascolor)
   and its forms of alert, xy and the startup values. 0 for no such light. */
int RestLights_Light(const Model *model, uint16_t id, JsonWrite *out);

/* The light of id's changed event of legacy's stream, as its lightToMap with an event:
   {"e": "changed", "id", "r": "lights", part, "t": "event", "uniqueid"}, part "state" or
   "config" its object of that prefix, "attr" its attributes. 0 for no such light. */
int RestLights_Event(const Model *model, uint16_t id, const char *part, JsonWrite *out);

/* The light of id's added event of legacy's stream, its whole object under "light". 0 for
   no such light. */
int RestLights_Added(const Model *model, uint16_t id, JsonWrite *out);

/* GET /lights: every light by its id. */
void RestLights_List(const Model *model, JsonWrite *out);

/* A request of a light's commands, as CoreActor_RequestCommands makes one: *id its id, or 0
   when it is refused whole. */
typedef void (*RestLightsRequest)(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *in,
                                  uint32_t count, uint32_t *id);

/* PUT /lights/<id>/state as legacy's setLightState, into answer: a light not known, one not
   reachable and a body of no keys answered as legacy's; else each key checked, its error in
   a QMap's order of the keys, then the light's commands of the good ones (on, bri, ct, off,
   transitiontime a parameter of bri and ct) asked for in one request, each key's success in
   legacy's order, or its bridge busy when the request is refused. Legacy's keys p4 has no
   command for yet are not available. */
void RestLights_SetState(const Model *model, const Devices *devices, uint16_t id, const RestRoute *route,
                         const char *body, uint32_t length, RestLightsRequest request, void *context,
                         RestAnswer *answer);

#endif /* REST_LIGHTS_H */
