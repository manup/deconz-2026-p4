/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_API_H
#define REST_API_H

/* A call of the REST API as a resource's module answers it: the request, its route and
   body, and the answer it writes, its status and its JSON; and legacy's answers every
   resource gives, its errors (legacy's errorToMap) and a success of an id. The rest
   actor makes the call, finds the resource by its name and sends what was written. Pure. */

#include <stdint.h>
#include "dc_digest.h"
#include "http_msg.h"
#include "json_write.h"
#include "rest_route.h"
#include "rule_action.h"

/* legacy's error types (rest_api.h) */
#define REST_ERR_UNAUTHORIZED 1
#define REST_ERR_INVALID_JSON 2
#define REST_ERR_RESOURCE_NOT_AVAILABLE 3
#define REST_ERR_METHOD_NOT_AVAILABLE 4
#define REST_ERR_MISSING_PARAMETER 5
#define REST_ERR_PARAMETER_NOT_AVAILABLE 6
#define REST_ERR_INVALID_VALUE 7
#define REST_ERR_PARAMETER_NOT_MODIFIABLE 8
#define REST_ERR_TOO_MANY_ITEMS 11
#define REST_ERR_DUPLICATE 100
#define REST_ERR_LINK_BUTTON 101
#define REST_ERR_GROUP_TABLE_FULL 301
#define REST_ERR_DEVICE_GROUP_TABLE_FULL 302
#define REST_ERR_NOT_ALLOWED_SENSOR_TYPE 501
#define REST_ERR_SENSOR_LIST_FULL 502
#define REST_ERR_RULES_FULL 601
#define REST_ERR_CONDITION 607
#define REST_ERR_ACTION 608           /* "Could not set attribute" */
#define REST_ERR_INTERNAL 901
#define REST_ERR_DEVICE_OFF 201
#define REST_ERR_DEVICE_NOT_REACHABLE 202
#define REST_ERR_NOT_CONNECTED 950
#define REST_ERR_BRIDGE_BUSY 951

/* One call's answer: its status and its JSON, written into the room the actor gives. */
typedef struct RestAnswer
{
    uint16_t status;
    int isEmpty;                    /* no body */
    JsonWrite json;
} RestAnswer;

typedef struct RestCall
{
    const HttpMsgRequest *request;
    const RestRoute *route;
    HttpMethod method;
    const char *body;               /* the request's, read before the answer is written */
    uint32_t bodyLength;
    RestAnswer *answer;
    RuleActionWrite *write;         /* a write's workspace, the actor's */
} RestCall;

/* What a resource made of a call. */
typedef enum RestCallResult
{
    REST_CALL_ANSWERED = 0,
    REST_CALL_NO_PATH = 1,          /* no path of it: legacy's resource not available */
    REST_CALL_NO_METHOD = 2         /* a path of it without the method: legacy's method not available */
} RestCallResult;

/* [{"error": {"address", "description", "type"}}], as legacy's errorToMap */
void RestApi_Error(RestAnswer *answer, uint16_t status, uint32_t type, DcStr address, DcStr description);
/* One {"error": …} of a list the caller writes, as legacy's errorToMap */
void RestApi_ErrorEntry(JsonWrite *out, uint32_t type, DcStr address, DcStr description);

/* "resource, <r>, not available" */
void RestApi_NotAvailableResource(RestAnswer *answer, const RestRoute *route);

/* A call no resource answered, as legacy's: "resource, <r>, not available" for a GET of a
   path not known, else "method, <m>, not available for resource, <r>". */
void RestApi_NotAvailable(RestAnswer *answer, const RestRoute *route, HttpMethod method, RestCallResult result);

/* [{"success": {"id": id}}], as legacy answers what it made or removed */
void RestApi_SuccessId(RestAnswer *answer, uint32_t id);

/* A write's answers as rule_action gives them: its status, and its list of errors and successes,
   a success of the same change as the one before written into it, one of no address its value alone. */
void RestApi_WriteAnswers(RestAnswer *answer, const RuleActionWrite *write);
/* The write's answers when it found its resource, isFound; 0 when not, for the route's not
   available. */
int RestApi_WriteFound(const RuleActionWrite *write, int isFound, RestAnswer *answer);

/* The call's path in rule_action's table of legacy's paths, after the key; *out always written. */
void RestApi_Route(const RestCall *call, RuleActionRoute *out);

/* A write of the call, routed, carried out by rule_action and its answers written; legacy's
   "resource, <path>, not available" for an object not there. */
void RestApi_Write(const RestCall *call, const RuleActionRoute *route, const Model *model, const Devices *devices,
                   const RuleActionSink *sink);

/* One {"success": {address: …}} of a list the caller writes: the value the caller's, between
   the two. */
void RestApi_SuccessBegin(JsonWrite *out, DcStr address);
void RestApi_SuccessEnd(JsonWrite *out);

#define REST_API_ETAG_LENGTH DC_FNV1A_HEX_LENGTH

/* An etag of a resource's JSON, its etag left out, which changes whenever anything it shows
   does (DcFnv1a_Hex), where legacy's is an MD5 of the time of its last change. */
void RestApi_Etag(DcStr json, char out[REST_API_ETAG_LENGTH + 1]);

#endif /* REST_API_H */
