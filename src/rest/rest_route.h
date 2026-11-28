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

/* A REST request's path: a key made, or a resource of a key, whose module reads the path's parts
   after it (api_path.h). Pure; views into the path. */

#include <stdint.h>
#include "api_path.h"
#include "http_parse.h"

typedef enum RestRouteKind
{
    REST_ROUTE_NONE = 0,            /* no /api path */
    REST_ROUTE_CREATE_USER = 1,     /* /api */
    REST_ROUTE_RESOURCE = 2         /* /api/<key>/…, none for /api/<key> */
} RestRouteKind;

typedef struct RestRoute
{
    RestRouteKind kind;
    int isMethodKnown;              /* of /api, POST */
    ApiPath path;
} RestRoute;

/* What path names for method; *out always written. */
void RestRoute_Parse(DcStr path, HttpMethod method, RestRoute *out);

#endif /* REST_ROUTE_H */
