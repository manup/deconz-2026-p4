/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_RESOURCELINKS_API_H
#define REST_RESOURCELINKS_API_H

/* The /resourcelinks resource's calls, on the core thread, the rest actor's (rest_resourcelinks.h
   writes their JSON, the model keeps the links). */

#include "rest_api.h"

RestCallResult RestResourceLinksApi_Call(const RestCall *call);

/* GET /resourcelinks and a link. */
void RestResourceLinksApi_Get(const ApiRoute *route, const ApiStateFound *found, const RestReads *reads,
                              JsonWrite *out);

#endif /* REST_RESOURCELINKS_API_H */
