/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_resourcelinks.h"
#include "rest_resourcelinks_api.h"

void RestResourceLinksApi_Get(const ApiRoute *route, const ApiStateFound *found, const RestReads *reads,
                              JsonWrite *out)
{
    const ModelResourceLinks *links = &reads->state->model->resourceLinks;

    if (route->kind == API_ROUTE_RESOURCELINKS)
        RestResourceLinks_List(links, out);
    else
        RestResourceLinks_Write(links, found->resourceLink, out);
}

RestCallResult RestResourceLinksApi_Call(const RestCall *call)
{
    return RestApi_Call(call, RestResourceLinksApi_Get);
}
