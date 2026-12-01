/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef API_PATH_H
#define API_PATH_H

/* Legacy's API paths: a path split as legacy splits a request's, and what it names for a method,
   for a client's call and a rule's or a schedule's action alike. Pure; views into the path. */

#include <stdint.h>
#include "dc_str.h"
#include "http_parse.h"

#define API_PATH_PARTS_MAX 7    /* after the resource: legacy's ten parts of a path, /api, its key and it */

typedef struct ApiPath
{
    int hasApi;                         /* under /api */
    DcStr key;                          /* the API key after /api; empty for none */
    DcStr resource;                     /* lights, sensors, devices…; empty for none */
    DcStr address;                      /* the path from the resource's slash on, "/" for none */
    uint32_t partCount;
    DcStr parts[API_PATH_PARTS_MAX];    /* after the resource */
} ApiPath;

typedef enum ApiRouteKind
{
    API_ROUTE_NONE = 0,
    API_ROUTE_LIGHTS,                   /* GET /lights */
    API_ROUTE_LIGHT,                    /* GET and PUT /lights/<id> */
    API_ROUTE_LIGHT_STATE,              /* PUT /lights/<id>/state */
    API_ROUTE_LIGHT_CONFIG,             /* PUT /lights/<id>/config */
    API_ROUTE_SENSORS,                  /* GET and POST /sensors */
    API_ROUTE_SENSORS_NEW,              /* GET /sensors/new */
    API_ROUTE_SENSOR,                   /* GET, PUT and DELETE /sensors/<id> */
    API_ROUTE_SENSOR_STATE,             /* PUT /sensors/<id>/state */
    API_ROUTE_SENSOR_CONFIG,            /* PUT /sensors/<id>/config */
    API_ROUTE_GROUPS,                   /* GET and POST /groups */
    API_ROUTE_GROUP,                    /* GET, PUT and DELETE /groups/<id> */
    API_ROUTE_GROUP_ACTION,             /* PUT /groups/<id>/action */
    API_ROUTE_SCENES,                   /* GET and POST /groups/<id>/scenes */
    API_ROUTE_SCENE,                    /* GET, PUT and DELETE …/scenes/<sid> */
    API_ROUTE_SCENE_STORE,              /* PUT …/scenes/<sid>/store */
    API_ROUTE_SCENE_RECALL,             /* PUT …/scenes/<sid>/recall, <sid> next and prev too */
    API_ROUTE_RULES,                    /* GET and POST /rules */
    API_ROUTE_RULE,                     /* GET, PUT and DELETE /rules/<id> */
    API_ROUTE_SCHEDULES,                /* GET and POST /schedules */
    API_ROUTE_SCHEDULE,                 /* GET, PUT and DELETE /schedules/<id> */
    API_ROUTE_RESOURCELINKS,            /* GET and POST /resourcelinks */
    API_ROUTE_RESOURCELINK,             /* GET, PUT and DELETE /resourcelinks/<id> */
    API_ROUTE_ALARMSYSTEMS,             /* GET and POST /alarmsystems */
    API_ROUTE_ALARMSYSTEM,              /* GET and PUT /alarmsystems/<id> */
    API_ROUTE_ALARMSYSTEM_CONFIG,       /* PUT /alarmsystems/<id>/config */
    API_ROUTE_ALARMSYSTEM_ARM,          /* PUT /alarmsystems/<id>/<op>: disarm, arm_stay, arm_night, arm_away */
    API_ROUTE_ALARMSYSTEM_DEVICE,       /* PUT and DELETE /alarmsystems/<id>/device/<uniqueid> */
    API_ROUTE_CONFIG                    /* GET and PUT /config */
} ApiRouteKind;

typedef struct ApiRoute
{
    ApiRouteKind kind;
    int isMethodKnown;                  /* PATCH as PUT where legacy takes it */
    DcStr idText;                       /* the id as written; a sensor's may be its uniqueid */
    int hasId;                          /* idText an id, 0 to 65535 */
    uint16_t id;
    DcStr sceneText;                    /* a scene's id, next or prev */
    int hasScene;                       /* sceneText an id, below MODEL_SCENE_IDS */
    uint8_t scene;
    DcStr partText;                     /* an alarm system's op, or its device's uniqueid */
} ApiRoute;

/* /api/<key>/<resource>/… or a rule's /<resource>/…, empty parts skipped as legacy's split skips
   them, a leading slash among them; 0 for more parts than it holds. */
int ApiPath_Parse(DcStr path, ApiPath *out);

/* 0 when route names a light, a group, a scene, a rule, a schedule or a resource link by text that
   is no id; an alarm system's write answers that itself, as deCONZ v2 answers it;
   else 1. A scene's next or prev counts as an id for a recall only. */
int ApiRoute_IsNamed(const ApiRoute *route);

/* What path names for method, of the resources of the route kinds; *out always written. */
void ApiRoute_Of(const ApiPath *path, HttpMethod method, ApiRoute *out);

#endif /* API_PATH_H */
