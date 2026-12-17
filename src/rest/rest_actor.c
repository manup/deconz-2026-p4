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
#include "dc_digest.h"
#include "dc_log.h"
#include "dc_mem.h"
#include "dc_time.h"
#include "discovery_msg.h"
#include "json_parse.h"
#include "http_actor.h"
#include "http_msg.h"
#include "json_write.h"
#include "lifecycle.h"
#include "core_actor.h"
#include "pl.h"
#include "rest_api.h"
#include "rest_devices.h"
#include "rest_config_api.h"
#include "rest_devices_api.h"
#include "rest_groups.h"
#include "rest_lights.h"
#include "rest_lights_api.h"
#include "rest_resource_json.h"
#include "rest_sensors.h"
#include "rest_sensors_api.h"
#include "rest_groups_api.h"
#include "rest_rules_api.h"
#include "rest_resourcelinks_api.h"
#include "rest_alarmsystems.h"
#include "rest_alarmsystems_api.h"
#include "rest_graphics_api.h"
#include "rest_schedules_api.h"
#include "rest_aps.h"
#include "rest_socket.h"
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
#define REST_EVENTS_MAX 32              /* events waiting for the slot lent for the next */
#define REST_STREAM_DECONZ_V2 2            /* deCONZ v2's event stream, a WebSocket on any other path */
#define REST_EVENT_BYTES 4096u          /* one at most: a request's targets with their values */
#define REST_CHANGES_MAX 64             /* lights' and sensors' parts changed, told once the frame is done */
#define REST_RESOURCE_NAME_MAX 16
#define REST_TOLD_MAX 128               /* lights' and sensors' parts whose last event is remembered */
#define REST_PART_STATE 0x01
#define REST_PART_CONFIG 0x02
#define REST_PART_ATTR 0x04
#define REST_EVENT_STALE_MS 10000u      /* one waiting longer is dropped: no socket was open for it */
#define REST_APS_OBJECTS_MAX (HTTP_STORE_OBJECTS_MAX / 2)  /* the store's objects an APS event may be made beside */
#define REST_APS_ROOM_MIN (HTTP_ACTOR_STORE_BYTES / 4)     /* the room it leaves the answers and the other events */

typedef struct RestActor
{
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
    ApiWrite actionWrite;    /* a call's write, its answers */
    RestReads reads;                /* a call's GET's */
    uint32_t keysMade;
    uint32_t writesLost;
    int hasEventPlace;              /* the http actor's place for the next event is held */
    int isAnswering;                /* an answer is being written into the store */
    uint32_t eventPlace;
    uint32_t eventHead;             /* the oldest of the handled events waiting */
    uint32_t eventCount;
    uint32_t eventsSent;
    uint32_t eventsDropped;         /* the oldest when full, a stale one, one too long */
    RestAps aps;                    /* the APS events waiting, while a socket asks for them */
    uint32_t startMs;               /* an APS event's at counts from it */
    uint32_t apsSent;
    int isChangePosted;             /* the message that tells the changes is on the queue */
} RestActor;

/* A light's or a sensor's parts changed while the core's message runs: their events
   written once it is done, from the values it left, one a part, as deCONZ v2's event queue
   tells them after the frame. */
typedef struct RestChange
{
    uint8_t isLight;
    uint8_t parts;                  /* REST_PART_* */
    uint16_t id;
} RestChange;

/* The resource an event told is of. */
typedef enum RestToldKind
{
    REST_TOLD_SENSOR = 0,
    REST_TOLD_LIGHT = 1,
    REST_TOLD_GROUP = 2                 /* its id its address */
} RestToldKind;

/* The last event told of a light's, a sensor's or a group's part, as a hash of its text. */
typedef struct RestTold
{
    uint8_t kind;                   /* RestToldKind */
    uint8_t part;                   /* REST_PART_* */
    uint16_t id;
    uint64_t hash;
} RestTold;

/* A request's handled event, written when the model tells it, sent once a slot is held. */
typedef struct RestEvent
{
    uint32_t madeMs;
    uint8_t stream;                 /* the sockets it goes to: the requests', or deCONZ v2's */
    uint8_t wants;                  /* the kind a socket must take for it, 0 for none */
    uint32_t length;
    char text[REST_EVENT_BYTES];
} RestEvent;

/* the rest actor's own message: the changes marked are told */
#define REST_M_CHANGES AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)

static RestActor s_rest;
static RestEvent s_events[REST_EVENTS_MAX];
static uint32_t s_changeCount;
static RestChange s_changes[REST_CHANGES_MAX];
static uint32_t s_toldCount;
static uint32_t s_toldNext;               /* the one replaced next once the table is full */
static RestTold s_told[REST_TOLD_MAX];
static char s_apsText[REST_APS_TEXT_MAX];
static JsonWrite s_eventOut;              /* the event being written */
static char s_body[REST_BODY_MAX];
static JsonParseToken s_tokens[REST_TOKENS_MAX];
static RestSockets s_sockets;             /* each socket's kinds of event, as its commands named them */

DC_STATIC_ASSERT(rest_actor_sockets, REST_SOCKETS_MAX == HTTP_ACTOR_CONN_MAX);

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

/* deCONZ v2's local key: the Host is 127.0.0.1 or localhost, its port aside */
static int restIsLocalHost(DcStr host)
{
    uint32_t i;

    for (i = 0; i < host.length && host.text[i] != ':'; i++)
    {
    }

    host.length = i;
    return DcStr_Equal(host, DC_STR("127.0.0.1")) || DcStr_Equal(host, DC_STR("localhost"));
}

/* POST /api, as deCONZ v2's createUser: devicetype required, a username of ten or more
   characters taken as the key, else one made; a key known already answered again. */
static void restCreateUser(const HttpMsgRequest *request, uint32_t bodyLength, RestAnswer *answer)
{
    char devicetype[REST_KEY_TYPE_MAX];
    char username[REST_KEY_TEXT_MAX];
    char date[DC_TIME_TEXT_LENGTH + 1];
    uint8_t random[5];
    JsonParse json;
    JsonParseRef ref;
    DcStr key;

    /* this host, or any while the gateway is unlocked, as deCONZ v2's link button */
    if ((!request->isLocal || !restIsLocalHost(request->host)) && !CoreActor_IsUnlocked())
    {
        RestApi_Error(answer, 403, REST_ERR_LINK_BUTTON, DC_STR("/"), DC_STR("link button not pressed"));
        return;
    }

    if (bodyLength == 0 || JsonParse_Document(&json, s_body, bodyLength, s_tokens, REST_TOKENS_MAX) != DC_OK ||
        !JsonParse_IsObject(&json, 0))
    {
        RestApi_Error(answer, 400, REST_ERR_INVALID_JSON, DC_STR("/"), DC_STR("body contains invalid JSON"));
        return;
    }

    ref = JsonParse_Member(&json, 0, "devicetype");

    if (ref == JSON_PARSE_NONE || !JsonParse_String(&json, ref, devicetype, sizeof(devicetype)))
    {
        RestApi_Error(answer, 400, REST_ERR_MISSING_PARAMETER, DC_STR("/"), DC_STR("missing parameters in body"));
        return;
    }

    ref = JsonParse_Member(&json, 0, "username");

    if (ref != JSON_PARSE_NONE)
    {
        if (!JsonParse_String(&json, ref, username, sizeof(username)) ||
            Dc_strnlen(username, sizeof(username)) < REST_KEY_MADE_LENGTH)
        {
            RestApi_Error(answer, 400, REST_ERR_INVALID_VALUE, DC_STR("/"),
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
        RestApi_Error(answer, 503, REST_ERR_INTERNAL, DC_STR("/"), DC_STR("internal error, no randomness"));
        return;
    }

    key = DcStr_Bounded(username, sizeof(username));

    if (!RestKeys_Has(&s_rest.keys, key))
    {
        DcTime_UtcText(Pl_WallClockMs(), date);

        if (RestKeys_Add(&s_rest.keys, key, DcStr_Bounded(devicetype, sizeof(devicetype)),
                         DcStr_Bounded(date, sizeof(date))) != DC_OK)
        {
            RestApi_Error(answer, 503, REST_ERR_INTERNAL, DC_STR("/"), DC_STR("internal error, no room for a key"));
            return;
        }

        s_rest.keysMade++;
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_REST, "a key made, from this host");

        if (s_rest.writeCount < REST_WRITES_MAX)
        {
            s_rest.writes[s_rest.writeCount] = s_rest.keys.keys[s_rest.keys.count - 1];
            s_rest.writeCount++;
        }
        else
        {
            s_rest.writesLost++;
        }

        restWriteNext();
    }

    answer->status = 200;
    JsonWrite_ArrayBegin(&answer->json);
    RestApi_SuccessBegin(&answer->json, DC_STR("username"));
    JsonWrite_String(&answer->json, key);
    RestApi_SuccessEnd(&answer->json);
    JsonWrite_ArrayEnd(&answer->json);
}

/* The resources under /api/<key>/, by their name: each answers the calls of its paths. */
typedef struct RestRouteRow
{
    const char *name;
    RestCallResult (*call)(const RestCall *call);
    uint8_t (*stream)(const RestRoute *route);  /* a WebSocket's stream of a path of it, 0 for none */
} RestRouteRow;

static const RestRouteRow s_resources[] = {
    { "alarmsystems", RestAlarmSystemsApi_Call, 0 },
    { "config", RestConfigApi_Call, 0 },
    { "devices", RestDevicesApi_Call, RestDevicesApi_Stream },
    { "graphics", RestGraphicsApi_Call, 0 },
    { "groups", RestGroupsApi_Call, 0 },
    { "lights", RestLightsApi_Call, 0 },
    { "resourcelinks", RestResourceLinksApi_Call, 0 },
    { "rules", RestRulesApi_Call, 0 },
    { "schedules", RestSchedulesApi_Call, 0 },
    { "sensors", RestSensorsApi_Call, 0 },
};

static const RestRouteRow *restResourceOf(const RestRoute *route)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_resources) / sizeof(s_resources[0]); i++)
    {
        if (DcStr_Equal(route->path.resource, DcStr_Bounded(s_resources[i].name, REST_RESOURCE_NAME_MAX)))
            return &s_resources[i];
    }

    return 0;
}

static void restReadsNow(RestReads *out)
{
    const CoreClock *clock = CoreActor_Clock();

    out->state = CoreActor_State();
    out->nowMs = clock->monotonicMs;
    out->wallMs = clock->wallMs;
    out->utcOffsetS = 0;
    (void)Pl_UtcOffset((int64_t)(out->wallMs / 1000u), &out->utcOffsetS);
    Pl_TimeZoneName(out->timeZone, sizeof(out->timeZone));
    out->permitLeftS = CoreActor_JoiningSecondsLeft();
    out->isUnlocked = CoreActor_IsUnlocked();
    out->searchRound = CoreActor_SearchRound(&out->searchStartMs);
}

/* GET /api/config or GET /api/<any>/config, which deCONZ v2 answers without a key */
static int restIsBasicConfig(uint8_t method, const RestRoute *route)
{
    const ApiPath *path = &route->path;

    if (!Http_IsGet(method))
        return 0;

    if (path->resource.length == 0)
        return DcStr_EqualText(path->key, "config");

    return DcStr_EqualText(path->resource, "config") && path->partCount == 0;
}

static void restHandle(const HttpMsgRequest *request, uint32_t bodyLength, RestAnswer *answer)
{
    const RestRouteRow *resource;
    RestCallResult result = REST_CALL_NO_PATH;
    RestRoute route;
    RestUpload upload;
    RestCall call;

    RestRoute_Parse(request->path, (HttpMethod)request->method, &route);

    if (route.kind == REST_ROUTE_NONE)
    {
        RestApi_Error(answer, 404, REST_ERR_RESOURCE_NOT_AVAILABLE, request->path, DC_STR("resource not available"));
        return;
    }

    if (route.kind == REST_ROUTE_CREATE_USER)
    {
        if (route.isMethodKnown)
            restCreateUser(request, bodyLength, answer);
        else
            RestApi_NotAvailable(answer, &route, (HttpMethod)request->method, REST_CALL_NO_METHOD);

        return;
    }

    if (!RestKeys_Has(&s_rest.keys, route.path.key) && restIsBasicConfig(request->method, &route))
    {
        answer->status = 200;
        restReadsNow(&s_rest.reads);
        RestConfigApi_Basic(&s_rest.reads, &answer->json);
        return;
    }

    if (!RestKeys_Has(&s_rest.keys, route.path.key))
    {
        RestApi_Error(answer, 403, REST_ERR_UNAUTHORIZED, route.path.address, DC_STR("unauthorized user"));
        return;
    }

    /* GET /api/<key>: the whole state, as deCONZ v2's getFullState */
    if (route.path.resource.length == 0 && Http_IsGet(request->method))
    {
        answer->status = 200;
        restReadsNow(&s_rest.reads);
        RestConfigApi_FullState(&s_rest.reads, &answer->json);
        return;
    }

    resource = restResourceOf(&route);

    if (resource)
    {
        Dc_memset(&call, 0, sizeof(call));
        upload.isHeld = request->isHeld;
        upload.file = request->bodyFile;
        upload.length = request->bodyLength;
        upload.tag = request->tag;
        call.upload = &upload;
        call.route = &route;
        call.method = (HttpMethod)request->method;
        call.query = request->query;
        call.body = DcStr_Make(s_body, bodyLength);
        call.answer = answer;
        call.write = &s_rest.actionWrite;
        call.in = CoreActor_ApiWriteInputs();
        call.reads = &s_rest.reads;

        if (Http_IsGet(request->method))
            restReadsNow(&s_rest.reads);

        result = resource->call(&call);
    }

    if (result != REST_CALL_ANSWERED)
        RestApi_NotAvailable(answer, &route, (HttpMethod)request->method, result);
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

static void restAnswerSite(const HttpMsgRequest *request, uint16_t status, uint32_t object)
{
    restAnswerOf(request, status, object, HTTP_MSG_STREAM_SITE);
}

/* An answer of a file: a held body's to write (HTTP_MSG_TAKE), or one to send from it. */
static void restAnswerFile(const HttpMsgRequest *request, const RestAnswer *answer)
{
    HttpMsgAnswer out;
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_REST, RT_ACTOR_HTTP, HTTP_M_ANSWER);

    if (!msg)
        return;

    Dc_memset(&out, 0, sizeof(out));
    out.tag = request->tag;
    out.slot = request->slot;
    out.status = answer->status;
    out.object = HTTP_STORE_NONE;
    out.contentType = DC_STR("application/octet-stream");
    out.cacheControl = DC_STR("no-cache");
    out.stream = HTTP_MSG_STREAM_SITE;
    out.file = DcStr_Bounded(answer->file, sizeof(answer->file));
    out.etag = DcStr_Bounded(answer->etag, sizeof(answer->etag));
    out.fileLength = answer->fileLength;
    HttpMsg_PutAnswer(msg, &out);
    (void)Rt_Send(msg);
}

/* A handshake: on a path of a resource's stream, /api/<key>/devices/requests, with a key
   known, a socket of that stream; with a key not known, deCONZ v2's unauthorized user's
   status. Any other path is deCONZ v2's event stream. */
static void restUpgrade(const HttpMsgRequest *request)
{
    const RestRouteRow *resource;
    uint8_t stream = 0;
    RestRoute route;

    RestRoute_Parse(request->path, HTTP_METHOD_GET, &route);
    resource = restResourceOf(&route);

    if (route.kind == REST_ROUTE_RESOURCE && resource && resource->stream)
        stream = resource->stream(&route);

    if (stream == 0)
        restAnswerOf(request, 101, HTTP_STORE_NONE, REST_STREAM_DECONZ_V2);
    else if (!RestKeys_Has(&s_rest.keys, route.path.key))
        restAnswerSite(request, 403, HTTP_STORE_NONE);
    else
        restAnswerOf(request, 101, HTTP_STORE_NONE, stream);
}

static void restDropEvent(void)
{
    s_rest.eventHead = (s_rest.eventHead + 1) % REST_EVENTS_MAX;
    s_rest.eventCount--;
    s_rest.eventsDropped++;
}

/* The oldest APS event kept in the store and sent to the place lent, droppable, to the
   deCONZ v2 stream's sockets that asked for them. Made only while the store has room to
   spare beside it, for the answers and the events that must arrive. */
static void restSendAps(void)
{
    HttpStore *store = HttpActor_Store();
    const RestApsEvent *aps = RestAps_Oldest(&s_rest.aps, (uint32_t)Pl_MonotonicMs());
    HttpStoreStats stats;
    struct am_message *msg;
    uint8_t *room;
    uint32_t cap = 0;
    uint32_t object;
    JsonWrite out;
    DcStr text;

    if (!aps)
        return;

    JsonWrite_Init(&out, s_apsText, sizeof(s_apsText));
    RestAps_Event(aps, s_rest.startMs, &out);
    RestAps_Pop(&s_rest.aps);
    HttpStore_GetStats(store, &stats);

    if (JsonWrite_Finish(&out, &text) != DC_OK || stats.live >= REST_APS_OBJECTS_MAX)
    {
        s_rest.aps.dropped++;
        return;
    }

    room = HttpStore_Begin(store, &cap);

    if (cap >= REST_APS_ROOM_MIN && text.length <= cap)
        Dc_memcpy(room, text.text, text.length);
    else
        text.length = 0;

    object = HttpStore_Commit(store, text.length, 1);

    if (object == HTTP_STORE_NONE)
    {
        s_rest.aps.dropped++;
        return;
    }

    msg = Rt_NewMessage(RT_ACTOR_REST, RT_ACTOR_HTTP, HTTP_M_EVENT);

    if (!msg)
    {
        HttpStore_Release(store, object);
        return;
    }

    HttpMsg_PutEvent(msg, s_rest.eventPlace, object, HTTP_MSG_EVENT_DROPPABLE, REST_STREAM_DECONZ_V2, REST_SOCKET_APS);

    if (Rt_Send(msg) != DC_OK)
    {
        HttpStore_Release(store, object);
        return;
    }

    s_rest.hasEventPlace = 0;
    s_rest.apsSent++;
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

    if (!s_rest.hasEventPlace || s_rest.isAnswering)
        return;

    /* the events that must arrive first, then an APS event */
    if (s_rest.eventCount == 0)
    {
        restSendAps();
        return;
    }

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

    HttpMsg_PutEvent(msg, s_rest.eventPlace, object, HTTP_MSG_EVENT_QUEUED, event->stream, event->wants);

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

/* The next event's place, the oldest dropped when as many wait as are kept. */
static RestEvent *restNextEvent(JsonWrite *out, uint8_t stream)
{
    RestEvent *entry;

    if (s_rest.eventCount == REST_EVENTS_MAX)
        restDropEvent();

    entry = &s_events[(s_rest.eventHead + s_rest.eventCount) % REST_EVENTS_MAX];
    entry->stream = stream;
    entry->wants = 0;
    JsonWrite_Init(out, entry->text, sizeof(entry->text));
    return entry;
}

static int restIsQueued(const RestEvent *entry, DcStr text)
{
    const RestEvent *queued;
    uint32_t i;

    for (i = 0; i < s_rest.eventCount; i++)
    {
        queued = &s_events[(s_rest.eventHead + i) % REST_EVENTS_MAX];

        if (queued->stream == entry->stream && queued->wants == entry->wants && queued->length == text.length &&
            Dc_memcmp(queued->text, text.text, text.length) == 0)
            return 1;
    }

    return 0;
}

/* The event text written into entry queued, and sent when a place is lent; one the same as
   an event still waiting left out, as deCONZ v2's event queue leaves it. */
static void restQueueText(RestEvent *entry, DcStr text)
{
    if (restIsQueued(entry, text))
        return;

    entry->madeMs = (uint32_t)Pl_MonotonicMs();
    entry->length = text.length;
    s_rest.eventCount++;
    restSendEvent();
}

static void restQueueEvent(RestEvent *entry, JsonWrite *out)
{
    DcStr text;

    if (JsonWrite_Finish(out, &text) != DC_OK)
    {
        s_rest.eventsDropped++;
        return;
    }

    restQueueText(entry, text);
}

/* The graphic files' event a call made, queued to deCONZ v2's stream's sockets that asked
   for graphics' events alone; dropped itself rather than push out an event that must
   arrive when the queue is full. */
static void restTellGraphics(void)
{
    char text[256];
    JsonWrite out;
    JsonWrite unused;
    RestEvent *entry;
    DcStr made;

    JsonWrite_Init(&out, text, sizeof(text));

    if (!RestGraphicsApi_TakeEvent(&out) || JsonWrite_Finish(&out, &made) != DC_OK)
        return;

    if (s_rest.eventCount == REST_EVENTS_MAX)
    {
        s_rest.eventsDropped++;
        return;
    }

    entry = restNextEvent(&unused, REST_STREAM_DECONZ_V2);
    entry->wants = REST_SOCKET_GRAPHICS;
    Dc_memcpy(entry->text, made.text, made.length);
    restQueueText(entry, DcStr_Make(entry->text, made.length));
}

/* The device layer's events: a request's end written as its handled event while the
   request is still there to read. */
static void restOnDeviceEvent(void *context, const DeviceEvent *event)
{
    RestEvent *entry;
    JsonWrite out;

    (void)context;

    if (event->type != DEVICE_EVENT_REQUEST_HANDLED || !event->request)
        return;

    entry = restNextEvent(&out, REST_DEVICES_STREAM_REQUESTS);
    RestDevices_Handled(CoreActor_State()->model, event->device, event->request, &out);
    restQueueEvent(entry, &out);
}

/* 1 when hash is the last event told of the resource's part, which is then left out: nothing
   it shows changed, a sensor's lastupdated to the millisecond among it; else hash remembered as
   its last. */
static int restIsLastTold(RestToldKind kind, uint16_t id, uint8_t part, uint64_t hash)
{
    RestTold *told;
    uint32_t i;

    for (i = 0; i < s_toldCount; i++)
    {
        told = &s_told[i];

        if (told->kind == (uint8_t)kind && told->id == id && told->part == part)
        {
            if (told->hash == hash)
                return 1;

            told->hash = hash;
            return 0;
        }
    }

    if (s_toldCount < REST_TOLD_MAX)
    {
        told = &s_told[s_toldCount];
        s_toldCount++;
    }
    else
    {
        told = &s_told[s_toldNext];
        s_toldNext = (s_toldNext + 1) % REST_TOLD_MAX;
    }

    told->kind = (uint8_t)kind;
    told->id = id;
    told->part = part;
    told->hash = hash;
    return 0;
}

/* A light's or a sensor's changed event of part on deCONZ v2's stream, but one the same as its
   last. */
static void restTellPart(int isLight, uint16_t id, uint8_t part)
{
    RestEvent *entry = restNextEvent(&s_eventOut, REST_STREAM_DECONZ_V2);
    const char *name = "attr";
    RestToldKind kind;
    DcStr text;
    int isWritten;

    if (part == REST_PART_STATE)
        name = "state";
    else if (part == REST_PART_CONFIG)
        name = "config";

    if (isLight)
        isWritten = RestLights_Event(CoreActor_State()->model, id, name, &s_eventOut);
    else
        isWritten = RestSensors_Event(CoreActor_State()->model, id, name, (uint32_t)Pl_MonotonicMs(), Pl_WallClockMs(),
                                      &s_eventOut);

    if (!isWritten)
        return;

    if (JsonWrite_Finish(&s_eventOut, &text) != DC_OK)
    {
        s_rest.eventsDropped++;
        return;
    }

    kind = REST_TOLD_SENSOR;

    if (isLight)
        kind = REST_TOLD_LIGHT;

    if (!restIsLastTold(kind, id, part, DcFnv1a_64(DC_FNV1A_64_OFFSET, text.text, text.length)))
        restQueueText(entry, text);
}

/* The groups of the light of id told their state, any_on and all_on, but one the same as its
   last, as deCONZ v2's handleGroupEvent tells a group's at each of its lights' changes. */
static void restTellGroups(uint16_t id)
{
    const Model *model = CoreActor_State()->model;
    const ModelRestId *light = ModelRestIds_ById(&model->lights, id);
    RestEvent *entry;
    DcStr text;
    uint32_t i;

    for (i = 0; light && i < light->groupCount; i++)
    {
        entry = restNextEvent(&s_eventOut, REST_STREAM_DECONZ_V2);

        if (!RestGroups_Event(model, light->groups[i], &s_eventOut))
            continue;

        if (JsonWrite_Finish(&s_eventOut, &text) != DC_OK)
        {
            s_rest.eventsDropped++;
            continue;
        }

        if (!restIsLastTold(REST_TOLD_GROUP, light->groups[i], REST_PART_STATE,
                            DcFnv1a_64(DC_FNV1A_64_OFFSET, text.text, text.length)))
            restQueueText(entry, text);
    }
}

/* Every change marked told, a part an event, and forgotten. */
static void restTellChanges(void)
{
    const RestChange *change;
    uint32_t i;

    s_rest.isChangePosted = 0;

    for (i = 0; i < s_changeCount; i++)
    {
        change = &s_changes[i];

        if ((change->parts & REST_PART_STATE) != 0)
            restTellPart(change->isLight, change->id, REST_PART_STATE);

        if ((change->parts & REST_PART_STATE) != 0 && change->isLight)
            restTellGroups(change->id);

        if ((change->parts & REST_PART_CONFIG) != 0)
            restTellPart(change->isLight, change->id, REST_PART_CONFIG);

        if ((change->parts & REST_PART_ATTR) != 0)
            restTellPart(change->isLight, change->id, REST_PART_ATTR);
    }

    s_changeCount = 0;
}

/* A light's or a sensor's part changed, told once the core's message is done: the rest
   actor's own message, behind it on the core queue. Told at once when none is left. */
static void restMarkChange(int isLight, uint16_t id, uint8_t part)
{
    struct am_message *msg;
    RestChange *change = 0;
    uint32_t i;

    for (i = 0; i < s_changeCount && !change; i++)
    {
        if (s_changes[i].isLight == (uint8_t)(isLight != 0) && s_changes[i].id == id)
            change = &s_changes[i];
    }

    if (!change && s_changeCount == REST_CHANGES_MAX)
        restTellChanges();

    if (!change)
    {
        change = &s_changes[s_changeCount];
        s_changeCount++;
        change->isLight = (uint8_t)(isLight != 0);
        change->id = id;
        change->parts = 0;
    }

    change->parts |= part;

    if (s_rest.isChangePosted)
        return;

    msg = Rt_NewMessage(RT_ACTOR_REST, RT_ACTOR_REST, REST_M_CHANGES);

    /* the tag the runtime asks of every message: none of its own */
    if (msg)
        Rt_Api()->msg_put_u16(msg, 0);

    if (msg && Rt_Send(msg) == DC_OK)
        s_rest.isChangePosted = 1;
    else
        restTellChanges();
}

/* A light's or a sensor's item set, as deCONZ v2's stream tells it: a sensor's state item on
   every set, since each stamps its state.lastupdated, as deCONZ v2's DDF devices do; any other
   when it changed. */
static void restItemSet(const ModelEvent *event)
{
    DcStr name = DcAtoms_Text(CoreActor_State()->model->atoms, event->item->def->name);
    const ModelResource *resource = event->resource;
    int isChanged = event->type == MODEL_EVENT_ITEM_CHANGED;

    if (DcStr_StartsWith(name, DC_STR("state/")) && (isChanged || !resource->isLight))
        restMarkChange(resource->isLight, resource->restId, REST_PART_STATE);
    else if (isChanged && DcStr_StartsWith(name, DC_STR("config/")))
        restMarkChange(resource->isLight, resource->restId, REST_PART_CONFIG);
    else if (isChanged && DcStr_StartsWith(name, DC_STR("attr/")))
        restMarkChange(resource->isLight, resource->restId, REST_PART_ATTR);
}

/* A light's or a sensor's added or deleted event on deCONZ v2's stream, at once: a deleted
   one's sub-device is there only now. */
static void restTellPresence(const ModelResource *resource, int isAdded)
{
    RestEvent *entry = restNextEvent(&s_eventOut, REST_STREAM_DECONZ_V2);
    const Model *model = CoreActor_State()->model;
    const char *r = "sensors";
    ModelRestKind kind = MODEL_REST_KIND_SENSORS;
    int isWritten;

    if (resource->isLight)
    {
        r = "lights";
        kind = MODEL_REST_KIND_LIGHTS;
    }

    if (!isAdded)
        isWritten = RestResource_Deleted(model, kind, resource->restId, r, &s_eventOut);
    else if (resource->isLight)
        isWritten = RestLights_Added(model, resource->restId, &s_eventOut);
    else
        isWritten = RestSensors_Added(model, resource->restId, (uint32_t)Pl_MonotonicMs(), Pl_WallClockMs(),
                                      &s_eventOut);

    if (isWritten)
        restQueueEvent(entry, &s_eventOut);
}

/* The alarm system's parts changed, each its changed event at once, as deCONZ v2 pushes each of
   its items' events: every second of a delay among them. */
static void restOnAlarm(void *context, uint8_t parts)
{
    static const uint8_t each[] = { ALARM_PART_ATTR, ALARM_PART_CONFIG, ALARM_PART_STATE };
    RestEvent *entry;
    uint32_t i;

    (void)context;

    for (i = 0; i < sizeof(each) / sizeof(each[0]); i++)
    {
        if ((parts & each[i]) == 0)
            continue;

        entry = restNextEvent(&s_eventOut, REST_STREAM_DECONZ_V2);
        RestAlarmSystems_Event(CoreActor_State()->alarm, each[i], &s_eventOut);
        restQueueEvent(entry, &s_eventOut);
    }
}

/* The model's events as deCONZ v2's stream tells them, once the core's message is done
   (restMarkChange): a light's or a sensor's item set (restItemSet), its object of that
   prefix (state, config or attr); a device unreachable or heard again, its lights' state and
   its sensors' config, whose reachable is the device's. At once: a device's lights and
   sensors made while joining is open, added, as deCONZ v2 tells a DDF's then; a device
   deleted, its lights and sensors deleted. */
static void restOnModelEvent(void *context, const ModelEvent *event)
{
    const ModelDevice *device = event->device;
    const ModelResource *resource;
    RestEvent *entry;
    DcStr name;
    uint32_t r;

    (void)context;

    /* a virtual sensor's, of no device: its item set, as a sensor's; its deletion at once */
    if (event->virtualId != 0 && event->item)
    {
        name = DcAtoms_Text(CoreActor_State()->model->atoms, event->item->def->name);

        if (DcStr_StartsWith(name, DC_STR("state/")))
            restMarkChange(0, event->virtualId, REST_PART_STATE);
        else if (event->type == MODEL_EVENT_ITEM_CHANGED && DcStr_StartsWith(name, DC_STR("config/")))
            restMarkChange(0, event->virtualId, REST_PART_CONFIG);

        return;
    }

    if (event->virtualId != 0 && event->type == MODEL_EVENT_DELETED)
    {
        entry = restNextEvent(&s_eventOut, REST_STREAM_DECONZ_V2);

        if (RestResource_Deleted(CoreActor_State()->model, MODEL_REST_KIND_SENSORS, event->virtualId, "sensors",
                                 &s_eventOut))
            restQueueEvent(entry, &s_eventOut);

        return;
    }

    if (event->virtualId != 0)
        return;

    if ((event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED) && event->resource &&
        event->item && event->resource->restId != 0)
    {
        restItemSet(event);
        return;
    }

    /* a sensor deleted alone: its deleted event while its id is there */
    if (event->type == MODEL_EVENT_HIDDEN && event->resource && event->resource->restId != 0)
    {
        restTellPresence(event->resource, 0);
        return;
    }

    if (device && (event->type == MODEL_EVENT_DELETED ||
                   (event->type == MODEL_EVENT_RESOURCES && CoreActor_JoiningSecondsLeft() > 0)))
    {
        for (r = 0; r < device->resourceCount; r++)
        {
            resource = &CoreActor_State()->model->resources[device->firstResource + r];

            if (resource->restId != 0)
                restTellPresence(resource, event->type == MODEL_EVENT_RESOURCES);

            /* a sensor a search found, as GET /sensors/new tells it */
            if (resource->restId != 0 && !resource->isLight && event->type == MODEL_EVENT_RESOURCES)
                RestSensors_Found(CoreActor_SearchRound(0), resource->restId);
        }

        return;
    }

    if ((event->type != MODEL_EVENT_UNREACHABLE && event->type != MODEL_EVENT_REACHABLE) || !device)
        return;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &CoreActor_State()->model->resources[device->firstResource + r];

        if (resource->isLight && resource->restId != 0)
            restMarkChange(1, resource->restId, REST_PART_STATE);
        else if (resource->restId != 0)
            restMarkChange(0, resource->restId, REST_PART_CONFIG);
    }
}

static void restKeepAps(const RestApsEvent *event)
{
    if (RestAps_Add(&s_rest.aps, event, (uint32_t)Pl_MonotonicMs()))
        restSendEvent();
}

static void restOnApsDataRequest(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;

    if (s_rest.aps.isWanted)
        RestAps_Sent(&s_rest.aps, request, (uint32_t)Pl_MonotonicMs());
}

static void restOnApsDataConfirm(void *context, const ZigbeeApsDataConfirm *confirm)
{
    RestApsEvent event;

    (void)context;

    if (!s_rest.aps.isWanted)
        return;

    if (RestAps_Confirmed(&s_rest.aps, confirm, &event))
        restKeepAps(&event);
}

static void restOnApsDataIndication(void *context, const ZigbeeApsDataIndication *indication)
{
    RestApsEvent event;

    (void)context;

    if (!s_rest.aps.isWanted)
        return;

    RestAps_Received(indication, (uint32_t)Pl_MonotonicMs(), &event);
    restKeepAps(&event);
}

/* A socket's client's text: a command turning its kinds of event on or off, those it had
   kept, told to the http actor; any other text is ignored. */
static void restOnSocketText(struct am_message *msg)
{
    struct am_message *out;
    uint32_t tag;
    uint8_t on;
    uint8_t off;
    uint8_t kinds;
    DcStr text;

    if (HttpMsg_GetSocketText(msg, &tag, &text) != DC_OK || !RestSocket_Command(text, &on, &off))
        return;

    kinds = RestSockets_Apply(&s_sockets, tag, on, off);

    out = Rt_NewMessage(RT_ACTOR_REST, RT_ACTOR_HTTP, HTTP_M_SOCKET_KINDS);

    if (!out)
        return;

    HttpMsg_PutSocketKinds(out, tag, kinds);
    (void)Rt_Send(out);
}

/* The kinds any socket takes: the APS events made while one asks for them, none else. */
static void restOnKindsWanted(struct am_message *msg)
{
    uint8_t kinds;

    if (HttpMsg_GetKindsWanted(msg, &kinds) != DC_OK)
        return;

    RestAps_Want(&s_rest.aps, (kinds & REST_SOCKET_APS) != 0);
}

/* A request's body file removed once its call is over: one the call put in place is gone
   already, and one it never reached, a key refused on the way or no slot, is no one's. */
static void restForgetBodyFile(DcStr file)
{
    char path[PL_PATH_MAX];

    if (file.length == 0 || file.length >= sizeof(path))
        return;

    Dc_memcpy(path, file.text, file.length);
    path[file.length] = '\0';
    (void)Pl_FileRemove(path);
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
    {
        restForgetBodyFile(request.bodyFile);
        return;
    }

    if (request.isUpgrade)
    {
        restUpgrade(&request);
        return;
    }

    /* the body is read before the answer is written over it; a body held, or in its file,
       is not in the slot */
    bodyLength = request.bodyLength;

    if (bodyLength > REST_BODY_MAX || request.isHeld || request.bodyFile.length > 0)
        bodyLength = 0;

    Dc_memcpy(s_body, slot, bodyLength);

    /* the answer written into the store's room, however long, and kept there: no room, 503 */
    Dc_memset(&answer, 0, sizeof(answer));
    s_rest.isAnswering = 1;
    room = HttpStore_Begin(store, &cap);
    JsonWrite_Init(&answer.json, (char *)room, cap);
    CoreActor_ReadClock();
    restHandle(&request, bodyLength, &answer);
    CoreActor_ArmTimerAndSaveNext();
    restForgetBodyFile(request.bodyFile);
    status = DC_OK;

    if (!answer.isEmpty)
        status = JsonWrite_Finish(&answer.json, &text);

    if (answer.isEmpty || status != DC_OK)
    {
        (void)HttpStore_Commit(store, 0, 1);
        s_rest.isAnswering = 0;
        restTellGraphics();
        restSendEvent();

        if (answer.file[0] != '\0' && status == DC_OK)
            restAnswerFile(&request, &answer);
        else if (status == DC_ERR_NO_SPACE)
            restAnswerSite(&request, 503, HTTP_STORE_NONE);
        else if (status != DC_OK)
            restAnswerSite(&request, 500, HTTP_STORE_NONE);
        else
            restAnswerSite(&request, answer.status, HTTP_STORE_NONE);

        return;
    }

    object = HttpStore_Commit(store, text.length, 1);
    s_rest.isAnswering = 0;
    restTellGraphics();
    restSendEvent();

    if (object == HTTP_STORE_NONE)
        restAnswerSite(&request, 503, HTTP_STORE_NONE);
    else
        restAnswerSite(&request, answer.status, object);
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

/* the gateway's identity to the discovery actor, which asked */
static void restTellIdentity(void)
{
    DiscoveryIdentity identity;
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_REST, RT_ACTOR_DISCOVERY, DISCOVERY_M_IDENTITY);

    if (!msg)
        return;

    RestConfigApi_Identity(CoreActor_State()->model, &identity);
    DiscoveryMsg_PutIdentity(msg, &identity);
    (void)Rt_Send(msg);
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

    if (msg->id == HTTP_M_SOCKET_TEXT && msg->src == RT_ACTOR_HTTP)
    {
        restOnSocketText(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == HTTP_M_KINDS_WANTED && msg->src == RT_ACTOR_HTTP)
    {
        restOnKindsWanted(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == DISCOVERY_M_ASK && msg->src == RT_ACTOR_DISCOVERY)
    {
        restTellIdentity();
        return AM_CB_STATUS_OK;
    }

    if (msg->id == REST_M_CHANGES && msg->src == RT_ACTOR_REST)
    {
        restTellChanges();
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

DcStatus RestActor_Init(uint16_t httpPort, DcStr version, DcStr deviceName)
{
    CoreActorWatchers watchers;

    Dc_memset(&s_rest, 0, sizeof(s_rest));
    Dc_memset(&watchers, 0, sizeof(watchers));
    watchers.device = restOnDeviceEvent;
    watchers.model = restOnModelEvent;
    watchers.apsDataRequest = restOnApsDataRequest;
    watchers.apsDataConfirm = restOnApsDataConfirm;
    watchers.apsDataIndication = restOnApsDataIndication;
    watchers.alarm = restOnAlarm;
    RestSockets_Init(&s_sockets);
    s_rest.startMs = (uint32_t)Pl_MonotonicMs();
    RestConfigApi_Init(httpPort, version, deviceName);
    s_rest.loadJob.run = restLoadJob;
    s_rest.loadJob.context = &s_rest.keys;
    s_rest.writeJob.run = restWriteJob;
    s_rest.writeJob.context = &s_rest.writing;
    AM_INIT_ACTOR(&s_rest.actor, RT_ACTOR_REST, restOnMessage);
    CoreActor_Watch(&watchers);
    return Rt_RegisterActor(&s_rest.actor, RT_QUEUE_CORE);
}
