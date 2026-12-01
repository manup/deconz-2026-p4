/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef API_STATE_H
#define API_STATE_H

/* What the API reads of the core, and the object a route names found in it, for a client's GET
   and a rule's or a schedule's alike. Pure. */

#include <stdint.h>
#include "api_path.h"
#include "device.h"
#include "model.h"
#include "rule.h"
#include "schedule.h"
#include "alarm.h"

/* The core's state, read only. */
typedef struct ApiState
{
    const Model *model;
    const Devices *devices;
    const Rules *rules;
    const Schedules *schedules;
    const AlarmSystem *alarm;
} ApiState;

/* The object a route names; all 0 for a list or the config. */
typedef struct ApiStateFound
{
    uint16_t id;                            /* a light's or a sensor's REST id, also when the route names
                                               a sensor by its uniqueid */
    ModelRestObject object;                 /* a light's or a sensor's */
    const ModelGroup *group;                /* a group's, its scenes' or a scene's */
    const ModelScene *scene;
    const Rule *rule;
    const Schedule *schedule;
    const ModelResourceLink *resourceLink;
    const AlarmSystem *alarm;
} ApiStateFound;

/* 1 and *out when the object route names is there: its light, sensor, group, scene, rule, schedule,
   resource link or alarm system; of a list or the config, 1. */
int ApiState_Find(const ApiState *state, const ApiRoute *route, ApiStateFound *out);

#endif /* API_STATE_H */
