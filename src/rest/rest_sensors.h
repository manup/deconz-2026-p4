/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_SENSORS_H
#define REST_SENSORS_H

/* /sensors' answers as legacy's rest_sensors.cpp writes them, from the model: a face of
   /devices (docs/internal/sensors-plan.md), each sensor a sub-device found by its legacy id
   (model_rest_id.h). Each row against legacy's in docs/internal/http-parity.md. Pure: the
   model is the caller's, on the thread that owns it. */

#include <stdint.h>
#include "http_parse.h"
#include "json_write.h"
#include "model.h"
#include "rest_route.h"

#define REST_SENSORS_UNIQUEID_MIN 26    /* legacy's MIN_UNIQUEID_LENGTH: a path's id this long is a uniqueid */

typedef enum RestSensorsKind
{
    REST_SENSORS_NONE = 0,          /* no path of /sensors served */
    REST_SENSORS_LIST = 1,          /* GET /sensors */
    REST_SENSORS_SENSOR = 2         /* GET /sensors/<id> */
} RestSensorsKind;

typedef struct RestSensorsRoute
{
    RestSensorsKind kind;
    int isMethodKnown;              /* the path has the request's method */
    DcStr id;                       /* the path's id, or a uniqueid, as it was written */
} RestSensorsRoute;

/* What route, a path of /sensors, names for method; *out always written. */
void RestSensors_Route(const RestRoute *route, HttpMethod method, RestSensorsRoute *out);

/* The sensor id a path's id names: its decimal text, or a sensor's uniqueid of
   REST_SENSORS_UNIQUEID_MIN or more characters, as legacy's getSensor takes either; 0 for
   none. */
uint16_t RestSensors_Id(const Model *model, DcStr text);

/* GET /sensors/<id> as legacy's sensorToMap: the sensor's public items, attr/ ones at the
   top and the rest under their prefixes, cap/ as capabilities, the device's own set ones
   where the sensor has none but its state/reachable; legacy's own keys beside them (ep,
   etag, mode of a switch, state.lastupdated, config.on and config.reachable where its DDF
   gives none), so config is never empty. nowMs and wallMs the clocks lastupdated is told by.
   0 for no such sensor. */
int RestSensors_Sensor(const Model *model, uint16_t id, uint32_t nowMs, uint64_t wallMs, JsonWrite *out);

/* The sensor of id's changed event of legacy's stream, as its sensorToMap with an event:
   {"e": "changed", "id", "r": "sensors", part, "t": "event", "uniqueid"}, part "state" or
   "config" its object of that prefix, "attr" its attributes. 0 for no such sensor. */
int RestSensors_Event(const Model *model, uint16_t id, const char *part, uint32_t nowMs, uint64_t wallMs,
                      JsonWrite *out);

/* The sensor of id's added event of legacy's stream, its whole object under "sensor". 0 for
   no such sensor. */
int RestSensors_Added(const Model *model, uint16_t id, uint32_t nowMs, uint64_t wallMs, JsonWrite *out);

/* GET /sensors: every sensor by its id, but one whose device has no model id. */
void RestSensors_List(const Model *model, uint32_t nowMs, uint64_t wallMs, JsonWrite *out);

#endif /* REST_SENSORS_H */
