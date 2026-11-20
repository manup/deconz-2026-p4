/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_ROUTE_H
#define REST_ROUTE_H

/* A REST request's path, split as legacy splits it (/api/<key>/<resource>…), and what
   it names: legacy's routes as this tree has them, and /devices' extension
   (docs/internals/ddf-commands.md §7, state-change-parity.md §7). Pure; the views are
   into the path, which must outlive them. */

#include <stdint.h>
#include "dc_str.h"
#include "http_parse.h"

#define REST_ROUTE_PARTS_MAX 10         /* as legacy: more is 431 before it gets here */

typedef enum RestRouteKind
{
    REST_ROUTE_NONE = 0,            /* no /api path */
    REST_ROUTE_CREATE_USER = 1,     /* POST /api */
    REST_ROUTE_OTHER = 2,           /* /api/<key>/… that names nothing this tree has */
    REST_ROUTE_DEVICES = 3,         /* GET /api/<key>/devices */
    REST_ROUTE_DEVICE = 4,          /* GET /api/<key>/devices/<uniqueid> */
    REST_ROUTE_COMMANDS = 5,        /* GET, POST /api/<key>/devices/<uniqueid>/subdevices/<uniqueid>/commands */
    REST_ROUTE_REQUEST = 6,         /* GET, DELETE /api/<key>/devices/requests/<id> */
    REST_ROUTE_REQUESTS = 7         /* GET /api/<key>/devices/requests: the WebSocket of their handled events */
} RestRouteKind;

typedef struct RestRoute
{
    RestRouteKind kind;
    int isMethodKnown;              /* the route has the request's method */
    DcStr key;                      /* the API key, parts[1]; empty for none */
    DcStr resource;                 /* the path after the key, "/" for none: legacy's errors' address */
    DcStr device;                   /* a device's uniqueid */
    DcStr subDevice;                /* a sub-device's */
    DcStr requestId;
    uint32_t partCount;
    DcStr parts[REST_ROUTE_PARTS_MAX];
} RestRoute;

/* What path names for method; *out always written. */
void RestRoute_Parse(DcStr path, HttpMethod method, RestRoute *out);

#endif /* REST_ROUTE_H */
