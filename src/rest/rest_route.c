/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "rest_route.h"

void RestRoute_Parse(DcStr path, HttpMethod method, RestRoute *out)
{
    Dc_memset(out, 0, sizeof(*out));

    if (!ApiPath_Parse(path, &out->path) || !out->path.hasApi)
    {
        out->path.address = DC_STR("/");
        return;
    }

    if (out->path.key.length == 0)
    {
        out->kind = REST_ROUTE_CREATE_USER;
        out->isMethodKnown = method == HTTP_METHOD_POST;
        return;
    }

    out->kind = REST_ROUTE_RESOURCE;
}
