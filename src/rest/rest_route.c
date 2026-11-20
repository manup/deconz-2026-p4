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

static int restRouteIs(DcStr part, const char *name)
{
    return DcStr_Equal(part, DcStr_Bounded(name, 32));
}

/* The parts between slashes, empty ones skipped as QString::split's SkipEmptyParts does. */
static void restRouteSplit(DcStr path, RestRoute *out)
{
    uint32_t start = 0;
    uint32_t i;

    for (i = 0; i <= path.length && out->partCount < REST_ROUTE_PARTS_MAX; i++)
    {
        if (i < path.length && path.text[i] != '/')
            continue;

        if (i > start)
        {
            out->parts[out->partCount] = DcStr_Make(path.text + start, i - start);
            out->partCount++;
        }

        start = i + 1;
    }
}

static void restRouteDevices(HttpMethod method, RestRoute *out)
{
    const DcStr *parts = out->parts;
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    if (out->partCount == 3)
    {
        out->kind = REST_ROUTE_DEVICES;
        out->isMethodKnown = isGet;
    }
    else if (out->partCount == 5 && restRouteIs(parts[3], "requests"))
    {
        out->kind = REST_ROUTE_REQUEST;
        out->requestId = parts[4];
        out->isMethodKnown = isGet || method == HTTP_METHOD_DELETE;
    }
    else if (out->partCount == 4 && restRouteIs(parts[3], "requests"))
    {
        out->kind = REST_ROUTE_REQUESTS;
        out->isMethodKnown = method == HTTP_METHOD_GET;
    }
    else if (out->partCount == 4)
    {
        out->kind = REST_ROUTE_DEVICE;
        out->device = parts[3];
        out->isMethodKnown = isGet;
    }
    else if (out->partCount == 7 && restRouteIs(parts[4], "subdevices") && restRouteIs(parts[6], "commands"))
    {
        out->kind = REST_ROUTE_COMMANDS;
        out->device = parts[3];
        out->subDevice = parts[5];
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;
    }
}

void RestRoute_Parse(DcStr path, HttpMethod method, RestRoute *out)
{
    const char *end;

    Dc_memset(out, 0, sizeof(*out));
    out->resource = DC_STR("/");
    restRouteSplit(path, out);

    if (out->partCount == 0 || !restRouteIs(out->parts[0], "api"))
        return;

    if (out->partCount == 1)
    {
        out->kind = REST_ROUTE_CREATE_USER;
        out->isMethodKnown = method == HTTP_METHOD_POST;
        return;
    }

    out->kind = REST_ROUTE_OTHER;
    out->key = out->parts[1];

    /* legacy's address: the parts after the key joined, from the first's slash on */
    if (out->partCount > 2)
    {
        end = out->parts[out->partCount - 1].text + out->parts[out->partCount - 1].length;
        out->resource = DcStr_Make(out->parts[2].text - 1, (uint32_t)(end - (out->parts[2].text - 1)));
    }

    if (restRouteIs(out->parts[2], "devices"))
        restRouteDevices(method, out);
}
