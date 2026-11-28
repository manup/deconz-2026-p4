/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef HARNESS_REST_H
#define HARNESS_REST_H

/* A suite's calls of the REST API's dispatch, by method and path, as the rest actor makes them. */

#include "rest_api.h"

#define HARNESS_REST_JSON_MAX 8192

typedef struct HarnessRest
{
    const RuleActionInputs *in;
    const RestReads *reads;             /* a GET's: the suite's core, and the clocks */
    RestApiGet get;                     /* the resource's GETs; HarnessRest_NoGet for a suite of writes */
    RuleActionWrite *write;
    RestAnswer answer;
    char json[HARNESS_REST_JSON_MAX];
    RestCallResult result;
} HarnessRest;

/* method on /api/KEY<path> with body: its result kept, its answer in rest->answer and rest->json. */
RestCallResult HarnessRest_Call(HarnessRest *rest, HttpMethod method, const char *path, const char *body,
                                uint32_t length);

/* The last call answered with status and, unless expected is 0, that JSON whole. */
int HarnessRest_Is(HarnessRest *rest, uint16_t status, const char *expected);

/* method on /api/KEY<path>, answered with status and, unless expected is 0, that JSON whole. */
int HarnessRest_Answers(HarnessRest *rest, HttpMethod method, const char *path, const char *body, uint16_t status,
                        const char *expected);

/* method on /api/KEY/<resource>/<id> with body: 1 when its object is there, not answered 404. */
int HarnessRest_CallOne(HarnessRest *rest, HttpMethod method, const char *resource, uint32_t id, const char *body,
                        uint32_t length);

/* A GET of no resource: for a suite that calls only writes. */
void HarnessRest_NoGet(const ApiRoute *route, const RuleActionObject *found, const RestReads *reads, JsonWrite *out);

#endif /* HARNESS_REST_H */
