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

/* A call of the REST API: its request, route, body and answer; its one dispatch, and the answers
   and errors every resource gives as legacy's errorToMap writes them. Pure. */

#include <stdint.h>
#include "dc_digest.h"
#include "http_msg.h"
#include "json_write.h"
#include "pl.h"
#include "rest_route.h"
#include "api_write.h"

/* legacy's error types */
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
#define REST_ANSWER_ETAG_MAX 48

typedef struct RestAnswer
{
    uint16_t status;
    int isEmpty;                    /* no body */
    JsonWrite json;
    char file[PL_PATH_MAX];         /* a held body's file to write (status HTTP_MSG_TAKE), or the
                                       file the body is sent from; empty: the JSON */
    char etag[REST_ANSWER_ETAG_MAX];  /* the file's */
    uint32_t fileLength;
} RestAnswer;

#define REST_READS_ZONE_MAX 64

/* What a GET reads: the core's state, and the clocks, the time zone and the gateway's windows
   at the call. */
typedef struct RestReads
{
    const ApiState *state;
    uint32_t nowMs;
    uint64_t wallMs;
    int32_t utcOffsetS;
    char timeZone[REST_READS_ZONE_MAX];
    uint32_t permitLeftS;
    int isUnlocked;
    uint32_t searchRound;
    uint64_t searchStartMs;
} RestReads;

/* A request's body as the http actor holds it (http_msg.h): not read yet, of length, or
   in its file; tag its connection's. */
typedef struct RestUpload
{
    int isHeld;
    DcStr file;                     /* empty: none */
    uint32_t length;
    uint32_t tag;
} RestUpload;

typedef struct RestCall
{
    const RestRoute *route;
    HttpMethod method;
    DcStr query;                    /* the request's, after "?" */
    DcStr body;                     /* the request's, read before the answer is written */
    RestAnswer *answer;
    ApiWrite *write;         /* a write's workspace, the actor's */
    const ApiWriteInputs *in;     /* what a write reads and acts through */
    const RestReads *reads;         /* what a GET reads */
    const RestUpload *upload;       /* the body held or in a file; 0: in body */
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

/* A call no resource answered, as legacy's: "resource, <r>, not available" for a GET, of a
   path not known or one of other methods alone, else "method, <m>, not available for
   resource, <r>". */
void RestApi_NotAvailable(RestAnswer *answer, const RestRoute *route, HttpMethod method, RestCallResult result);

/* [{"success": {"id": id}}], as legacy answers what it made or removed */
void RestApi_SuccessId(RestAnswer *answer, uint32_t id);

/* A write's answers as api_write gives them: its status, and its list of errors and successes,
   a success of the same change as the one before written into it, one of no address its value alone. */
void RestApi_WriteAnswers(RestAnswer *answer, const ApiWrite *write);
/* A resource's GET of route written to out, of the object found for it. */
typedef void (*RestApiGet)(const ApiRoute *route, const ApiStateFound *found, const RestReads *reads,
                           JsonWrite *out);

/* A call of a resource of api_path's table: its path or its method not there, for legacy's not
   available; a write carried out by api_write, its answers written; a GET of an object
   ApiState_Find finds written by get, else legacy's not available. */
RestCallResult RestApi_Call(const RestCall *call, RestApiGet get);

/* One {"success": {address: …}} of a list the caller writes: the value the caller's, between
   the two. */
void RestApi_SuccessBegin(JsonWrite *out, DcStr address);
void RestApi_SuccessEnd(JsonWrite *out);

#define REST_API_ETAG_LENGTH DC_FNV1A_HEX_LENGTH

/* An etag of a resource's JSON, its etag left out, which changes whenever anything it shows
   does (DcFnv1a_Hex), where legacy's is an MD5 of the time of its last change. */
void RestApi_Etag(DcStr json, char out[REST_API_ETAG_LENGTH + 1]);

#endif /* REST_API_H */
