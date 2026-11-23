/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/plugin.h"
#include "dc_log.h"
#include "dc_mem.h"
#include "dc_time.h"
#include "ddf_json.h"
#include "http_actor.h"
#include "http_msg.h"
#include "json_out.h"
#include "lifecycle.h"
#include "model_actor.h"
#include "pl.h"
#include "rest_devices.h"
#include "rest_keys.h"
#include "rest_route.h"
#include "rt.h"
#include "rt_ids.h"
#include "store.h"
#include "u_sstream_ex.h"
#include "rest_actor.h"

#define REST_TAG_LOAD 1u
#define REST_TAG_WRITE 2u
#define REST_BODY_MAX (16u * 1024)      /* the http actor's largest: HTTP_CONN_IN_MAX */
#define REST_TOKENS_MAX 256
#define REST_WRITES_MAX 8               /* keys made and not written yet */
#define REST_STREAM_REQUESTS 1          /* the API site's sockets of handled requests (http_msg.h) */
#define REST_EVENTS_MAX 8               /* handled events waiting for the slot lent for the next */
#define REST_EVENT_BYTES 4096u          /* one at most: a request's 8 targets with their values */
#define REST_EVENT_STALE_MS 10000u      /* one waiting longer is dropped: no socket was open for it */

/* legacy's error types (rest_api.h) */
#define REST_ERR_UNAUTHORIZED 1
#define REST_ERR_INVALID_JSON 2
#define REST_ERR_RESOURCE_NOT_AVAILABLE 3
#define REST_ERR_METHOD_NOT_AVAILABLE 4
#define REST_ERR_MISSING_PARAMETER 5
#define REST_ERR_INVALID_VALUE 7
#define REST_ERR_LINK_BUTTON 101
#define REST_ERR_INTERNAL 901

typedef struct RestActor
{
    RestCommands commands;          /* a POST's, read */
    struct am_actor actor;
    uint16_t startTag;
    int isStarted;
    RestKeys keys;                  /* the store's while loading, then the actor's */
    StoreJob loadJob;
    StoreJob writeJob;
    int isWriting;
    RestKey writing;                /* lent to the store */
    uint32_t writeCount;
    RestKey writes[REST_WRITES_MAX];
    uint32_t keysMade;
    uint32_t writesLost;
    int hasEventPlace;              /* the http actor's place for the next event is held */
    int isAnswering;                /* an answer is being written into the store */
    uint32_t eventPlace;
    uint32_t eventHead;             /* the oldest of the handled events waiting */
    uint32_t eventCount;
    uint32_t eventsSent;
    uint32_t eventsDropped;         /* the oldest when full, a stale one, one too long */
} RestActor;

/* A request's handled event, written when the model tells it, sent once a slot is held. */
typedef struct RestEvent
{
    uint32_t madeMs;
    uint32_t length;
    char text[REST_EVENT_BYTES];
} RestEvent;

/* One request's answer: its status and its JSON, written into the slot. */
typedef struct RestAnswer
{
    uint16_t status;
    int isEmpty;                    /* no body */
    JsonOut json;
} RestAnswer;

static RestActor s_rest;
static RestEvent s_events[REST_EVENTS_MAX];
static char s_body[REST_BODY_MAX];
static cj_token s_tokens[REST_TOKENS_MAX];

static DcStatus restLoadJob(SqlDb *db, void *context)
{
    return RestKeys_Read(db, (RestKeys *)context);
}

static DcStatus restWriteJob(SqlDb *db, void *context)
{
    return RestKeys_Write(db, (const RestKey *)context);
}

/* The next key made, lent to the store; one at a time. */
static void restWriteNext(void)
{
    uint32_t i;

    if (s_rest.isWriting || s_rest.writeCount == 0)
        return;

    s_rest.writing = s_rest.writes[0];

    for (i = 1; i < s_rest.writeCount; i++)
        s_rest.writes[i - 1] = s_rest.writes[i];

    s_rest.writeCount--;
    s_rest.isWriting = Store_Submit(RT_ACTOR_REST, REST_TAG_WRITE, &s_rest.writeJob) == DC_OK;

    if (!s_rest.isWriting)
    {
        s_rest.writesLost++;
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_REST, "a key made could not be kept: it holds for this run");
    }
}

/* [{"error": {"address", "description", "type"}}], as legacy's errorToMap */
static void restError(RestAnswer *answer, uint16_t status, uint32_t type, DcStr address, DcStr description)
{
    answer->status = status;
    JsonOut_ArrayBegin(&answer->json);
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("error"));
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("address"));
    JsonOut_String(&answer->json, address);
    JsonOut_Key(&answer->json, DC_STR("description"));
    JsonOut_String(&answer->json, description);
    JsonOut_Key(&answer->json, DC_STR("type"));
    JsonOut_UInt(&answer->json, type);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ArrayEnd(&answer->json);
}

/* "resource, <r>, not available" or "method, <m>, not available for resource, <r>" */
static void restNotAvailable(RestAnswer *answer, const RestRoute *route, HttpMethod method)
{
    static const char *const methods[] = { "OTHER", "GET", "HEAD", "POST", "PUT", "DELETE", "OPTIONS", "PATCH" };
    char text[HTTP_MSG_PATH_MAX + 64];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));

    if (method == HTTP_METHOD_GET && route->kind == REST_ROUTE_OTHER)
    {
        U_sstream_put_str(&ss, "resource, ");
        U_sstream_put_strn(&ss, route->resource.text, route->resource.length);
        U_sstream_put_str(&ss, ", not available");
        restError(answer, 404, REST_ERR_RESOURCE_NOT_AVAILABLE, route->resource, DcStr_Make(text, U_sstream_pos(&ss)));
        return;
    }

    U_sstream_put_str(&ss, "method, ");

    if ((uint32_t)method < sizeof(methods) / sizeof(methods[0]))
        U_sstream_put_str(&ss, methods[method]);

    U_sstream_put_str(&ss, ", not available for resource, ");
    U_sstream_put_strn(&ss, route->resource.text, route->resource.length);
    restError(answer, 404, REST_ERR_METHOD_NOT_AVAILABLE, route->resource, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* "resource, <r>, not available", whatever the method */
static void restNotAvailableResource(RestAnswer *answer, const RestRoute *route)
{
    char text[HTTP_MSG_PATH_MAX + 64];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "resource, ");
    U_sstream_put_strn(&ss, route->resource.text, route->resource.length);
    U_sstream_put_str(&ss, ", not available");
    restError(answer, 404, REST_ERR_RESOURCE_NOT_AVAILABLE, route->resource, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* legacy's local key: the Host is 127.0.0.1 or localhost, its port aside */
static int restIsLocalHost(DcStr host)
{
    uint32_t i;

    for (i = 0; i < host.length && host.text[i] != ':'; i++)
    {
    }

    host.length = i;
    return DcStr_Equal(host, DC_STR("127.0.0.1")) || DcStr_Equal(host, DC_STR("localhost"));
}

/* POST /api, as legacy's createUser: devicetype required, a username of ten or more
   characters taken as the key, else one made; a key known already answered again. */
static void restCreateUser(const HttpMsgRequest *request, uint32_t bodyLength, RestAnswer *answer)
{
    char devicetype[REST_KEY_TYPE_MAX];
    char username[REST_KEY_TEXT_MAX];
    char date[DC_TIME_TEXT_LENGTH + 1];
    uint8_t random[5];
    DdfJson json;
    cj_token_ref ref;
    DcStr key;

    if (!request->isLocal || !restIsLocalHost(request->host))
    {
        restError(answer, 403, REST_ERR_LINK_BUTTON, DC_STR("/"), DC_STR("link button not pressed"));
        return;
    }

    if (bodyLength == 0 || DdfJson_Parse(&json, s_body, bodyLength, s_tokens, REST_TOKENS_MAX) != DC_OK ||
        !DdfJson_IsObject(&json, 0))
    {
        restError(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/"), DC_STR("body contains invalid JSON"));
        return;
    }

    ref = DdfJson_Member(&json, 0, "devicetype");

    if (ref == DDF_JSON_NONE || !DdfJson_String(&json, ref, devicetype, sizeof(devicetype)))
    {
        restError(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/"), DC_STR("missing parameters in body"));
        return;
    }

    ref = DdfJson_Member(&json, 0, "username");

    if (ref != DDF_JSON_NONE)
    {
        if (!DdfJson_String(&json, ref, username, sizeof(username)) ||
            Dc_strnlen(username, sizeof(username)) < REST_KEY_MADE_LENGTH)
        {
            restError(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/"),
                      DC_STR("invalid value for parameter, username"));
            return;
        }
    }
    else if (Pl_Entropy(random, sizeof(random)) == DC_OK)
    {
        RestKeys_Make(random, username);
    }
    else
    {
        restError(answer, 503, REST_ERR_INTERNAL, DC_STR("/"), DC_STR("internal error, no randomness"));
        return;
    }

    key = DcStr_Bounded(username, sizeof(username));

    if (!RestKeys_Has(&s_rest.keys, key))
    {
        DcTime_UtcText(Pl_WallClockMs(), date);

        if (RestKeys_Add(&s_rest.keys, key, DcStr_Bounded(devicetype, sizeof(devicetype)),
                         DcStr_Bounded(date, sizeof(date))) != DC_OK)
        {
            restError(answer, 503, REST_ERR_INTERNAL, DC_STR("/"), DC_STR("internal error, no room for a key"));
            return;
        }

        s_rest.keysMade++;
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_REST, "a key made, from this host");

        if (s_rest.writeCount < REST_WRITES_MAX)
            s_rest.writes[s_rest.writeCount++] = s_rest.keys.keys[s_rest.keys.count - 1];
        else
            s_rest.writesLost++;

        restWriteNext();
    }

    answer->status = 200;
    JsonOut_ArrayBegin(&answer->json);
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("success"));
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("username"));
    JsonOut_String(&answer->json, key);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ArrayEnd(&answer->json);
}

/* [{"success": {"id": id}}], as legacy answers what it made or removed */
static void restSuccessId(RestAnswer *answer, uint32_t id)
{
    answer->status = 200;
    JsonOut_ArrayBegin(&answer->json);
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("success"));
    JsonOut_ObjectBegin(&answer->json);
    JsonOut_Key(&answer->json, DC_STR("id"));
    JsonOut_UInt(&answer->json, id);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ObjectEnd(&answer->json);
    JsonOut_ArrayEnd(&answer->json);
}

/* A request refused whole (ModelRefusal), as legacy's errors: the command refused and why. */
static void restRefused(RestAnswer *answer, const RestRoute *route, ModelRefusal refusal, uint32_t refused)
{
    static const char *const why[] = {
        "", "no such device", "no such sub-device", "an item it has not", "an item that is not writable",
        "a value it does not take", "no command, or more than one request takes", "too many requests open",
        "a command it is not offered", "a parameter it has not, or one missing or out of range",
        "a value it reads is not known yet", "a command with nothing to verify", "a command that cannot be sent"
    };
    uint32_t type = REST_ERR_INVALID_VALUE;
    uint16_t status = 400;
    char text[160];
    U_SStream ss;

    if (refusal == MODEL_REFUSED_NO_COMMAND || refusal == MODEL_REFUSED_NO_PARAM)
        type = 6;                       /* legacy's parameter not available */
    else if (refusal == MODEL_REFUSED_COUNT)
        type = 11;                      /* too many items */
    else if (refusal == MODEL_REFUSED_FULL)
        type = 951;                     /* bridge busy */

    if (refusal == MODEL_REFUSED_FULL)
        status = 503;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "command ");
    U_sstream_put_ulonglong(&ss, refused);
    U_sstream_put_str(&ss, ": ");

    if ((uint32_t)refusal < sizeof(why) / sizeof(why[0]))
        U_sstream_put_str(&ss, why[refusal]);

    restError(answer, status, type, route->resource, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* …/subdevices/<uniqueid>/commands: its listing, or a request of the POST's commands */
static void restCommands(const RestRoute *route, HttpMethod method, uint32_t bodyLength, RestAnswer *answer)
{
    const Model *model = ModelActor_Model();
    const ModelDevice *device = RestDevices_Find(model, route->device);
    ModelRefusal refusal = MODEL_REFUSED_NONE;
    uint32_t refused = 0;
    uint32_t resource;
    uint32_t id;

    if (!device || !RestDevices_SubDevice(model, device, route->subDevice, &resource))
    {
        restNotAvailableResource(answer, route);
        return;
    }

    if (method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD)
    {
        answer->status = 200;
        RestDevices_Commands(model, device, resource, &answer->json);
        return;
    }

    if (RestDevices_ParseCommands(s_body, bodyLength, &s_rest.commands, &refused) != DC_OK)
    {
        restError(answer, 400, REST_ERR_INVALID_JSON, route->resource,
                  DC_STR("body contains invalid JSON: a list of {\"command\", \"params\"} is due"));
        return;
    }

    id = ModelActor_RequestCommands(device->ieee, resource, s_rest.commands.commands, s_rest.commands.count, &refusal,
                                    &refused);

    if (id == 0)
    {
        restRefused(answer, route, refusal, refused);
        return;
    }

    restSuccessId(answer, id);
}

/* /devices/requests/<id>: an open request's state, or cancelled */
static void restRequest(const RestRoute *route, HttpMethod method, RestAnswer *answer)
{
    const ModelRequest *request = 0;
    uint64_t id = 0;
    uint32_t i;

    for (i = 0; i < route->requestId.length && route->requestId.length <= 10; i++)
    {
        if (route->requestId.text[i] < '0' || route->requestId.text[i] > '9')
            break;

        id = id * 10 + (uint64_t)(route->requestId.text[i] - '0');
    }

    if (i == route->requestId.length && id > 0 && id <= 0xffffffffu)
        request = Model_RequestOf(ModelActor_Model(), (uint32_t)id);

    /* forgotten once handled: an id not open is no resource */
    if (!request)
    {
        restNotAvailableResource(answer, route);
        return;
    }

    if (method == HTTP_METHOD_DELETE)
    {
        (void)ModelActor_Cancel((uint32_t)id);
        restSuccessId(answer, (uint32_t)id);
        return;
    }

    answer->status = 200;
    RestDevices_Request(ModelActor_Model(), request, &answer->json);
}

static void restHandle(const HttpMsgRequest *request, uint32_t bodyLength, RestAnswer *answer)
{
    RestRoute route;

    RestRoute_Parse(request->path, (HttpMethod)request->method, &route);

    if (route.kind == REST_ROUTE_NONE)
    {
        restError(answer, 404, REST_ERR_RESOURCE_NOT_AVAILABLE, request->path, DC_STR("resource not available"));
        return;
    }

    if (route.kind == REST_ROUTE_CREATE_USER)
    {
        if (route.isMethodKnown)
            restCreateUser(request, bodyLength, answer);
        else
            restNotAvailable(answer, &route, (HttpMethod)request->method);

        return;
    }

    if (!RestKeys_Has(&s_rest.keys, route.key))
    {
        restError(answer, 403, REST_ERR_UNAUTHORIZED, route.resource, DC_STR("unauthorized user"));
        return;
    }

    if (route.kind == REST_ROUTE_DEVICES && route.isMethodKnown)
    {
        answer->status = 200;
        RestDevices_List(ModelActor_Model(), &answer->json);
        return;
    }

    /* legacy's getDevice: a device not known is a 404 of no body */
    if (route.kind == REST_ROUTE_DEVICE && route.isMethodKnown)
    {
        answer->status = 404;
        answer->isEmpty = !RestDevices_Device(ModelActor_Model(), RestDevices_Find(ModelActor_Model(), route.device),
                                              (uint32_t)Pl_MonotonicMs(), Pl_WallClockMs(), &answer->json);

        if (!answer->isEmpty)
            answer->status = 200;

        return;
    }

    if (route.kind == REST_ROUTE_COMMANDS && route.isMethodKnown)
    {
        restCommands(&route, (HttpMethod)request->method, bodyLength, answer);
        return;
    }

    if (route.kind == REST_ROUTE_REQUEST && route.isMethodKnown)
    {
        restRequest(&route, (HttpMethod)request->method, answer);
        return;
    }

    /* its WebSocket's path: a list of the open requests is not built */
    if (route.kind == REST_ROUTE_REQUESTS && route.isMethodKnown)
    {
        restNotAvailableResource(answer, &route);
        return;
    }

    restNotAvailable(answer, &route, (HttpMethod)request->method);
}

/* The answer, its body the store's object, which the http actor lets go once sent; lost on
   its way, let go here. */
static void restAnswerOf(const HttpMsgRequest *request, uint16_t status, uint32_t object, uint8_t stream)
{
    HttpMsgAnswer answer;
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_REST, RT_ACTOR_HTTP, HTTP_M_ANSWER);

    if (!msg)
    {
        if (object != HTTP_STORE_NONE)
            HttpStore_Release(HttpActor_Store(), object);

        return;
    }

    Dc_memset(&answer, 0, sizeof(answer));
    answer.tag = request->tag;
    answer.slot = request->slot;
    answer.status = status;
    answer.object = object;
    answer.contentType = DC_STR("application/json; charset=utf-8");
    answer.cacheControl = DC_STR("");               /* none; a view of no text would not go into a message */
    answer.stream = stream;
    HttpMsg_PutAnswer(msg, &answer);

    if (Rt_Send(msg) != DC_OK && object != HTTP_STORE_NONE)
        HttpStore_Release(HttpActor_Store(), object);
}

static void restAnswer(const HttpMsgRequest *request, uint16_t status, uint32_t object)
{
    restAnswerOf(request, status, object, HTTP_MSG_STREAM_SITE);
}

/* A handshake: on /api/<key>/devices/requests with a key known, a socket of the handled
   requests' stream; with a key not known, legacy's unauthorized user's status. Any other
   path is legacy's event stream, not built yet. */
static void restUpgrade(const HttpMsgRequest *request)
{
    RestRoute route;

    RestRoute_Parse(request->path, HTTP_METHOD_GET, &route);

    if (route.kind != REST_ROUTE_REQUESTS)
        restAnswer(request, 404, HTTP_STORE_NONE);
    else if (!RestKeys_Has(&s_rest.keys, route.key))
        restAnswer(request, 403, HTTP_STORE_NONE);
    else
        restAnswerOf(request, 101, HTTP_STORE_NONE, REST_STREAM_REQUESTS);
}

static void restDropEvent(void)
{
    s_rest.eventHead = (s_rest.eventHead + 1) % REST_EVENTS_MAX;
    s_rest.eventCount--;
    s_rest.eventsDropped++;
}

/* The oldest handled event kept in the store and sent to the place lent, queued to the
   requests' sockets; the next told once the http actor has it. Not while an answer is
   being written: the store is the answer's writer's then, and the event goes after it. */
static void restSendEvent(void)
{
    HttpStore *store = HttpActor_Store();
    struct am_message *msg;
    RestEvent *event;
    uint8_t *room;
    uint32_t cap = 0;
    uint32_t object;
    uint32_t nowMs = (uint32_t)Pl_MonotonicMs();

    while (s_rest.eventCount > 0 && nowMs - s_events[s_rest.eventHead].madeMs > REST_EVENT_STALE_MS)
        restDropEvent();

    if (!s_rest.hasEventPlace || s_rest.eventCount == 0 || s_rest.isAnswering)
        return;

    event = &s_events[s_rest.eventHead];
    room = HttpStore_Begin(store, &cap);

    if (event->length <= cap)
        Dc_memcpy(room, event->text, event->length);

    object = HttpStore_Commit(store, event->length, 1);

    /* no room: kept, and tried again at the next event or place */
    if (object == HTTP_STORE_NONE)
        return;

    msg = Rt_NewMessage(RT_ACTOR_REST, RT_ACTOR_HTTP, HTTP_M_EVENT);

    if (!msg)
    {
        HttpStore_Release(store, object);
        return;
    }

    HttpMsg_PutEvent(msg, s_rest.eventPlace, object, HTTP_MSG_EVENT_QUEUED, REST_STREAM_REQUESTS);

    if (Rt_Send(msg) != DC_OK)
    {
        HttpStore_Release(store, object);
        return;
    }

    s_rest.hasEventPlace = 0;
    s_rest.eventHead = (s_rest.eventHead + 1) % REST_EVENTS_MAX;
    s_rest.eventCount--;
    s_rest.eventsSent++;
}

/* The model's events: a request's end written as its handled event while the request
   is still there to read, the oldest dropped when as many wait as are kept. */
static void restOnModelEvent(void *context, const ModelEvent *event)
{
    RestEvent *entry;
    JsonOut out;
    DcStr text;

    (void)context;

    if (event->type != MODEL_EVENT_REQUEST_HANDLED || !event->request)
        return;

    if (s_rest.eventCount == REST_EVENTS_MAX)
        restDropEvent();

    entry = &s_events[(s_rest.eventHead + s_rest.eventCount) % REST_EVENTS_MAX];
    JsonOut_Init(&out, entry->text, sizeof(entry->text));
    RestDevices_Handled(ModelActor_Model(), event->device, event->request, &out);

    if (JsonOut_Finish(&out, &text) != DC_OK)
    {
        s_rest.eventsDropped++;
        return;
    }

    entry->madeMs = (uint32_t)Pl_MonotonicMs();
    entry->length = text.length;
    s_rest.eventCount++;
    restSendEvent();
}

static void restOnRequest(struct am_message *msg)
{
    HttpMsgRequest request;
    RestAnswer answer;
    HttpStore *store = HttpActor_Store();
    uint8_t *slot;
    uint8_t *room;
    uint32_t cap = 0;
    uint32_t bodyLength;
    uint32_t object;
    DcStatus status;
    DcStr text;

    if (HttpMsg_GetRequest(msg, &request) != DC_OK)
        return;

    slot = HttpActor_Slot(request.slot, &cap);

    if (!slot)
        return;

    if (request.isUpgrade)
    {
        restUpgrade(&request);
        return;
    }

    /* the body is read before the answer is written over it */
    bodyLength = request.bodyLength;

    if (bodyLength > REST_BODY_MAX)
        bodyLength = 0;

    Dc_memcpy(s_body, slot, bodyLength);

    /* the answer written into the store's room, however long, and kept there: no room, 503 */
    Dc_memset(&answer, 0, sizeof(answer));
    s_rest.isAnswering = 1;
    room = HttpStore_Begin(store, &cap);
    JsonOut_Init(&answer.json, (char *)room, cap);
    restHandle(&request, bodyLength, &answer);
    status = DC_OK;

    if (!answer.isEmpty)
        status = JsonOut_Finish(&answer.json, &text);

    if (answer.isEmpty || status != DC_OK)
    {
        (void)HttpStore_Commit(store, 0, 1);
        s_rest.isAnswering = 0;
        restSendEvent();

        if (status == DC_ERR_NO_SPACE)
            restAnswer(&request, 503, HTTP_STORE_NONE);
        else if (status != DC_OK)
            restAnswer(&request, 500, HTTP_STORE_NONE);
        else
            restAnswer(&request, answer.status, HTTP_STORE_NONE);

        return;
    }

    object = HttpStore_Commit(store, text.length, 1);
    s_rest.isAnswering = 0;
    restSendEvent();

    if (object == HTTP_STORE_NONE)
        restAnswer(&request, 503, HTTP_STORE_NONE);
    else
        restAnswer(&request, answer.status, object);
}

static void restLogKeys(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_REST);
    U_sstream_put_str(&line.ss, "");
    U_sstream_put_ulonglong(&line.ss, s_rest.keys.count);
    U_sstream_put_str(&line.ss, " keys of the auth table");

    if (s_rest.keys.refused > 0)
    {
        U_sstream_put_str(&line.ss, ", ");
        U_sstream_put_ulonglong(&line.ss, s_rest.keys.refused);
        U_sstream_put_str(&line.ss, " left out: too long, or beyond the table");
    }

    DcLog_LineEnd(&line);
}

static int restOnMessage(struct am_message *msg)
{
    DcStatus status;
    uint16_t tag;

    if (msg->id == HTTP_M_REQUEST && msg->src == RT_ACTOR_HTTP)
    {
        /* no keys yet: nobody is known */
        restOnRequest(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == HTTP_M_EVENT_READY && msg->src == RT_ACTOR_HTTP)
    {
        if (HttpMsg_GetEventReady(msg, &s_rest.eventPlace) != DC_OK)
            return AM_CB_STATUS_INVALID;

        s_rest.hasEventPlace = 1;
        restSendEvent();
        return AM_CB_STATUS_OK;
    }

    if (Store_IsJobDone(msg, &tag, &status))
    {
        if (tag == REST_TAG_LOAD)
        {
            if (status != DC_OK)
                DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_REST, "the auth table could not be read: no key is known");

            restLogKeys();
            s_rest.isStarted = 1;
            Lifecycle_Report(RT_ACTOR_REST, s_rest.startTag, LIFECYCLE_STARTED);
        }
        else if (tag == REST_TAG_WRITE)
        {
            s_rest.isWriting = 0;

            if (status != DC_OK)
            {
                s_rest.writesLost++;
                DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_REST, "a key made could not be kept: it holds for this run");
            }

            restWriteNext();
        }

        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_SUPERVISOR && (msg->id == LIFECYCLE_M_START || msg->id == LIFECYCLE_M_STOP))
    {
        if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
            return AM_CB_STATUS_INVALID;

        if (msg->id == LIFECYCLE_M_STOP)
        {
            Lifecycle_Report(RT_ACTOR_REST, tag, LIFECYCLE_STOPPED);
            return AM_CB_STATUS_OK;
        }

        s_rest.startTag = tag;

        if (Store_Submit(RT_ACTOR_REST, REST_TAG_LOAD, &s_rest.loadJob) != DC_OK)
        {
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_REST, "the store took no read: no key is known");
            Lifecycle_Report(RT_ACTOR_REST, tag, LIFECYCLE_STARTED);
        }

        return AM_CB_STATUS_OK;
    }

    return AM_CB_STATUS_UNSUPPORTED;
}

DcStatus RestActor_Init(void)
{
    Dc_memset(&s_rest, 0, sizeof(s_rest));
    s_rest.loadJob.run = restLoadJob;
    s_rest.loadJob.context = &s_rest.keys;
    s_rest.writeJob.run = restWriteJob;
    s_rest.writeJob.context = &s_rest.writing;
    AM_INIT_ACTOR(&s_rest.actor, RT_ACTOR_REST, restOnMessage);
    ModelActor_Watch(restOnModelEvent, 0);
    return Rt_RegisterActor(&s_rest.actor, RT_QUEUE_CORE);
}
