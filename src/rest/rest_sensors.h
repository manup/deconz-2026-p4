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
   /devices, each sensor a sub-device found by its legacy id
   (model_rest_id.h). No actor nor thread of its own: the model is the caller's, on the
   thread that owns it, and a sensor is built in a buffer of the module's, one at a time. */

#include <stdint.h>
#include "device.h"
#include "http_parse.h"
#include "json_write.h"
#include "model.h"
#include "rest_api.h"
#include "api_write.h"
#include "rest_route.h"

#define REST_SENSORS_FOUND_MAX 64       /* sensors a search tells as new */

/* GET /sensors/<id> as legacy's sensorToMap: the sensor's public items, attr/ ones at the
   top and the rest under their prefixes, cap/ as capabilities, the device's own set ones
   where the sensor has none but its state/reachable; legacy's own keys beside them (ep,
   etag, mode of a switch, state.lastupdated, config.on and config.reachable where its DDF
   gives none), so config is never empty. nowMs and wallMs the clocks lastupdated is told by.
   0 for no such sensor. */
int RestSensors_Sensor(const Model *model, uint16_t id, uint32_t nowMs, uint64_t wallMs, JsonWrite *out);
/* The same, of the sensor of id, sensor its sub-device or its virtual sensor. */
void RestSensors_Write(const Model *model, uint16_t id, const ModelRestObject *sensor, uint32_t nowMs,
                       uint64_t wallMs, JsonWrite *out);

/* The sensor of id's changed event of legacy's stream, as its sensorToMap with an event:
   {"e": "changed", "id", "r": "sensors", part, "t": "event", "uniqueid"}, part "state" or
   "config" its object of that prefix, "attr" its attributes. 0 for no such sensor. */
int RestSensors_Event(const Model *model, uint16_t id, const char *part, uint32_t nowMs, uint64_t wallMs,
                      JsonWrite *out);

/* The sensor of id's added event of legacy's stream, its whole object under "sensor". 0 for
   no such sensor. */
int RestSensors_Added(const Model *model, uint16_t id, uint32_t nowMs, uint64_t wallMs, JsonWrite *out);

/* A sensor added while joining is open: told by GET /sensors/new; of a new search, round its
   CoreActor_SearchRound, what the last found forgotten. */
void RestSensors_Found(uint32_t round, uint16_t id);

/* GET /sensors/new as legacy's getNewSensors: each sensor found by its id, its name, and
   lastscan: "active" while joining is open (isOpen), else the last search's start in UTC, or
   "none" before any (round 0); the search's start startMs. */
void RestSensors_New(const Model *model, int isOpen, uint32_t round, uint64_t startMs, JsonWrite *out);

/* GET /sensors: every sensor by its id, but one whose device has no model id. */
void RestSensors_List(const Model *model, uint32_t nowMs, uint64_t wallMs, JsonWrite *out);

#endif /* REST_SENSORS_H */
