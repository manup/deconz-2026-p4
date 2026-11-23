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

/* A REST request's path, split as legacy splits it (/api/<key>/<resource>…): its key,
   and the resource it names, whose module reads the parts after (rest_api.h). Pure; the
   views are into the path, which must outlive them. */

#include <stdint.h>
#include "dc_str.h"
#include "http_parse.h"

#define REST_ROUTE_PARTS_MAX 10         /* as legacy: more is 431 before it gets here */

typedef enum RestRouteKind
{
    REST_ROUTE_NONE = 0,            /* no /api path */
    REST_ROUTE_CREATE_USER = 1,     /* /api */
    REST_ROUTE_RESOURCE = 2         /* /api/<key>/…, its resource by name, none for /api/<key> */
} RestRouteKind;

typedef struct RestRoute
{
    RestRouteKind kind;
    int isMethodKnown;              /* the route has the request's method: of /api, POST */
    DcStr key;                      /* the API key, parts[1]; empty for none */
    DcStr name;                     /* the resource's, parts[2]: devices, lights…; empty for none */
    DcStr resource;                 /* the path after the key, "/" for none: legacy's errors' address */
    uint32_t partCount;
    DcStr parts[REST_ROUTE_PARTS_MAX];
} RestRoute;

/* What path names for method; *out always written. */
void RestRoute_Parse(DcStr path, HttpMethod method, RestRoute *out);

#endif /* REST_ROUTE_H */
