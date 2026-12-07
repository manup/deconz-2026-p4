/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/service.h"
#include "u_threads.h"
#include "dc_mem.h"
#include "dc_log.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "lifecycle.h"
#include "u_sstream_ex.h"
#include "http_conn.h"
#include "http_ws.h"
#include "http_events.h"
#include "http_msg.h"
#include "http_view.h"
#include "stats.h"
#include "http_actor.h"

#define HTTP_ACTOR_NO_SLOT 0xffffffffu

/* where a body going to a file is */
#define HTTP_FILE_NONE 0
#define HTTP_FILE_HELD 1                /* its head at the handler, to take or refuse */
#define HTTP_FILE_WRITING 2             /* taken: being written to its file */
#define HTTP_FILE_AT_HANDLER 3          /* written: the request at the handler, the file its */

DC_STATIC_ASSERT(http_actor_events_clients, HTTP_ACTOR_CONN_MAX <= HTTP_EVENTS_CLIENT_MAX);
DC_STATIC_ASSERT(http_actor_events_places, HTTP_ACTOR_EVENTS_MAX <= HTTP_EVENTS_SLOT_MAX);
DC_STATIC_ASSERT(http_actor_queue_count, HTTP_ACTOR_QUEUE_MAX <= 255);
DC_STATIC_ASSERT(http_actor_events_sites, HTTP_ACTOR_SITE_MAX <= HTTP_ACTOR_EVENTS_MAX);
DC_STATIC_ASSERT(http_actor_site_bits, HTTP_ACTOR_SITE_MAX <= 8);

/* what a socket's frame being sent is */
#define HTTP_SEND_NONE 0
#define HTTP_SEND_QUEUED 1
#define HTTP_SEND_LATEST 2

typedef enum HttpSlotState
{
    HTTP_SLOT_FREE = 0,
    HTTP_SLOT_LENT = 1              /* the handler's until its answer comes, however late */
} HttpSlotState;

typedef struct HttpClient
{
    int isOpen;
    uint16_t generation;            /* told apart from an earlier connection in the same place */
    PlSocket socket;
    uint32_t slot;                  /* lent for its request, or being sent; HTTP_ACTOR_NO_SLOT */
    int isForwarded;
    uint64_t forwardedAtMs;         /* when its request reached its handler: the 504's deadline's base */
    uint8_t isWaiting;              /* its request for its handler, every slot lent: it waits for one */
    uint64_t waitingSinceMs;
    int isHandshake;                /* its request a WebSocket's */
    int isSocket;
    uint8_t sites;                  /* its listener's, a bit each of the config's sites */
    uint8_t site;                   /* its request's, a socket's for good: an index of the config's sites */
    uint8_t stream;                 /* a socket's, which its handler named in the 101 (http_msg.h) */
    uint8_t kinds;                  /* a socket's kinds of event, as its handler named them; 0 when it opens */
    uint8_t hasText;                /* its client's latest text, waiting for HTTP_ACTOR_TEXT_MS to pass */
    uint32_t textLength;
    uint64_t textAtMs;              /* the last passed */
    uint8_t text[HTTP_CONN_TEXT_MAX];
    PlAddress peer;
    PlAddress local;                /* the host's address the client reached */
    uint8_t sending;                /* HTTP_SEND_* */
    uint32_t object;                /* in the store: its answer's body or its frame's, being sent; HTTP_STORE_NONE */
    uint8_t ownsObject;             /* an answer's, let go once sent; a frame's is its queue's or its place's */
    uint8_t queueHead;
    uint8_t queueCount;
    uint32_t queue[HTTP_ACTOR_QUEUE_MAX];   /* its queued events, oldest first, a reader each */
    uint8_t fileStep;               /* HTTP_FILE_*: its request's body going to a file */
    uint8_t isSendingFile;          /* its answer's body sent from file */
    PlFile file;                    /* the body's being written, or the answer's being sent */
    uint32_t fileOffset;            /* the answer's: what was read of it */
    char filePath[PL_PATH_MAX];     /* the body's, while it is written */
    HttpConn conn;
    uint8_t piece[HTTP_ACTOR_PIECE_BYTES];  /* the answer's octets being sent, copied out of the store */
} HttpClient;

typedef struct HttpActor
{
    struct am_actor actor;
    struct am_message_queue *queue;
    HttpActorConfig config;
    int isRunning;
    PlSocket listeners[HTTP_ACTOR_LISTENER_MAX];
    uint16_t ports[HTTP_ACTOR_LISTENER_MAX];
    HttpClient clients[HTTP_ACTOR_CONN_MAX];
    HttpSlotState slotStates[HTTP_ACTOR_SLOT_COUNT];
    uint32_t waitingCount;          /* clients whose request waits for a slot */
    HttpEvents events[HTTP_ACTOR_SITE_MAX]; /* each site's slots of latest events, and who holds which */
    uint32_t places[HTTP_ACTOR_EVENTS_MAX];     /* a latest event's object, by its place in s_http.events */
    uint8_t placeUsed[HTTP_ACTOR_EVENTS_MAX];
    uint8_t kindsWanted[HTTP_ACTOR_SITE_MAX];  /* each site's: what any of its sockets takes, as told */
    HttpActorStats stats;
    PlPoll polls[HTTP_ACTOR_LISTENER_MAX + HTTP_ACTOR_CONN_MAX];
    HttpClient *polled[HTTP_ACTOR_LISTENER_MAX + HTTP_ACTOR_CONN_MAX];
    uint8_t polledListener[HTTP_ACTOR_LISTENER_MAX + HTTP_ACTOR_CONN_MAX];
} HttpActor;

static HttpActor s_http;
static HttpStore s_store;
static uint8_t s_storeMemory[HTTP_ACTOR_STORE_BYTES];
static uint8_t s_slots[HTTP_ACTOR_SLOT_COUNT][HTTP_ACTOR_SLOT_BYTES];

static uint64_t httpNow(void)
{
    return Pl_MonotonicMs();
}

static const HttpActorSite *httpSite(const HttpClient *client)
{
    return &s_http.config.sites[client->site];
}

/* The site whose handler sent msg; 0 when none's did. */
static const HttpActorSite *httpSiteOf(am_actor_id src, uint8_t *index)
{
    uint32_t i;

    for (i = 0; i < s_http.config.siteCount; i++)
    {
        if (s_http.config.sites[i].handler != 0 && s_http.config.sites[i].handler == src)
        {
            *index = (uint8_t)i;
            return &s_http.config.sites[i];
        }
    }

    return 0;
}

/* The fields every answer of a site carries: its policy, and an API's legacy CORS origin. */
static void httpSiteFields(const HttpClient *client, HttpAnswer *answer)
{
    const HttpActorSite *site = httpSite(client);

    if (site->securityPolicy.length > 0)
    {
        answer->fields[answer->fieldCount].name = DC_STR("Content-Security-Policy");
        answer->fields[answer->fieldCount].value = site->securityPolicy;
        answer->fieldCount++;
    }

    if (site->isApi)
    {
        answer->fields[answer->fieldCount].name = DC_STR("Access-Control-Allow-Origin");
        answer->fields[answer->fieldCount].value = DC_STR("*");
        answer->fieldCount++;
    }
}

static void httpLogAddress(DcLogLevel level, const char *what, const PlAddress *address)
{
    char text[PL_ADDRESS_TEXT_MAX];
    DcLogLine line;

    if (!DcLog_Enabled(level) || Pl_AddressText(address, text, sizeof(text)) != DC_OK)
        return;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_HTTP);
    U_sstream_put_str(&line.ss, what);
    U_sstream_put_str(&line.ss, text);
    DcLog_LineEnd(&line);
}

static void httpOpenListeners(void)
{
    PlAddress bound;
    uint32_t i;

    for (i = 0; i < s_http.config.listenerCount; i++)
    {
        if (Pl_TcpListen(&s_http.listeners[i], &s_http.config.listeners[i], HTTP_ACTOR_BACKLOG) != DC_OK)
        {
            httpLogAddress(DC_LOG_LEVEL_WARN, "cannot listen on ", &s_http.config.listeners[i]);
            continue;
        }

        if (Pl_SocketAddress(&s_http.listeners[i], &bound) == DC_OK)
        {
            s_http.ports[i] = bound.port;
            httpLogAddress(DC_LOG_LEVEL_INFO, "listening on ", &bound);
        }

        s_http.stats.listening++;
    }
}

static void httpFreeSlot(uint32_t slot)
{
    if (slot < HTTP_ACTOR_SLOT_COUNT)
    {
        s_http.slotStates[slot] = HTTP_SLOT_FREE;
        s_http.stats.slotsLent--;
    }
}

static uint32_t httpIndex(const HttpClient *client)
{
    return (uint32_t)(client - s_http.clients);
}

/* What it sends no more: its answer's body let go, sent or never to be; a frame's is not its own. */
static void httpReleaseObject(HttpClient *client)
{
    if (client->object != HTTP_STORE_NONE && client->ownsObject)
        HttpStore_Release(&s_store, client->object);

    client->object = HTTP_STORE_NONE;
    client->ownsObject = 0;
}

/* Its oldest queued event, sent or never to be, let go. */
static void httpDropQueued(HttpClient *client)
{
    if (client->queueCount == 0)
        return;

    HttpStore_Release(&s_store, client->queue[client->queueHead]);
    client->queueHead = (uint8_t)((client->queueHead + 1u) % HTTP_ACTOR_QUEUE_MAX);
    client->queueCount--;
}

/* The next piece of an answer sent from a file, read on from where the last ended. */
static uint32_t httpReadFilePiece(HttpClient *client, uint32_t offset)
{
    uint32_t count = 0;

    if (offset != client->fileOffset || Pl_FileRead(&client->file, client->piece, HTTP_ACTOR_PIECE_BYTES, &count) != DC_OK)
        return 0;

    client->fileOffset += count;
    return count;
}

/* An answer's file, sent or never to be, closed. */
static void httpCloseSentFile(HttpClient *client)
{
    if (!client->isSendingFile)
        return;

    Pl_FileClose(&client->file);
    client->isSendingFile = 0;
    s_http.stats.filesOpen--;
}

/* The next piece of the answer being sent, when the connection asks for one; 0 when the
   object is gone or the file read short, and the answer can never end. */
static int httpFillPiece(HttpClient *client)
{
    uint32_t offset;
    uint32_t count;

    if ((client->object == HTTP_STORE_NONE && !client->isSendingFile) || !HttpConn_NeedsPiece(&client->conn, &offset))
        return 1;

    if (client->isSendingFile)
        count = httpReadFilePiece(client, offset);
    else
        count = HttpStore_Read(&s_store, client->object, offset, client->piece, HTTP_ACTOR_PIECE_BYTES);

    if (count == 0)
        return 0;

    HttpConn_GivePiece(&client->conn, client->piece, count);
    return 1;
}

/* A latest event's place free, no socket holding it any more: its object let go. */
static void httpFreeEvent(uint32_t place)
{
    if (place >= HTTP_ACTOR_EVENTS_MAX || !s_http.placeUsed[place])
        return;

    if (s_http.places[place] != HTTP_STORE_NONE)
        HttpStore_Release(&s_store, s_http.places[place]);

    s_http.places[place] = HTTP_STORE_NONE;
    s_http.placeUsed[place] = 0;
}

static void httpFreeEvents(const HttpEventsFreed *freed)
{
    uint32_t i;

    for (i = 0; i < freed->count; i++)
        httpFreeEvent(freed->slots[i]);
}

/* A socket's frame sent whole: its queue's oldest let go, or its hold on the place. */
static void httpFrameDone(HttpClient *client)
{
    if (client->sending == HTTP_SEND_QUEUED)
        httpDropQueued(client);
    else if (client->sending == HTTP_SEND_LATEST)
        httpFreeEvent(HttpEvents_Sent(&s_http.events[client->site], httpIndex(client)));

    client->sending = HTTP_SEND_NONE;
    httpReleaseObject(client);
}

/* A frame of the store's object id, sent in pieces as an answer's body is. */
static void httpSendObject(HttpClient *client, uint32_t id, uint8_t sending, uint64_t nowMs)
{
    HttpConn_SendFramePieced(&client->conn, HTTP_WS_OP_TEXT, HttpStore_Length(&s_store, id), nowMs);
    client->object = id;
    client->ownsObject = 0;
    client->sending = sending;
    s_http.stats.eventsSent++;
}

/* A socket's next frame, when it can take one: its queue first, which must arrive, then
   the newest latest event. One closing lets go of the latest it would never send. */
static void httpNextFrame(HttpClient *client, uint64_t nowMs)
{
    uint32_t place;

    if (!client->isSocket)
        return;

    if (client->conn.closeCode != 0)
    {
        httpFreeEvent(HttpEvents_DropWaiting(&s_http.events[client->site], httpIndex(client)));
        return;
    }

    if (!HttpConn_CanSend(&client->conn))
        return;

    if (client->queueCount > 0)
    {
        httpSendObject(client, client->queue[client->queueHead], HTTP_SEND_QUEUED, nowMs);
        return;
    }

    place = HttpEvents_Start(&s_http.events[client->site], httpIndex(client));

    if (place < HTTP_ACTOR_EVENTS_MAX)
        httpSendObject(client, s_http.places[place], HTTP_SEND_LATEST, nowMs);
}

/* The kinds any open socket of site takes, told to its handler when they changed. */
static void httpTellKinds(uint8_t site)
{
    struct am_message *msg;
    uint8_t kinds = 0;
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
    {
        if (s_http.clients[i].isOpen && s_http.clients[i].isSocket && s_http.clients[i].site == site)
            kinds |= s_http.clients[i].kinds;
    }

    if (kinds == s_http.kindsWanted[site])
        return;

    msg = Rt_NewMessage(RT_ACTOR_HTTP, s_http.config.sites[site].handler, HTTP_M_KINDS_WANTED);

    if (!msg)
        return;

    HttpMsg_PutKindsWanted(msg, kinds);

    /* not told: told again at the next change */
    if (Rt_Send(msg) == DC_OK)
        s_http.kindsWanted[site] = kinds;
}

/* A connection's body going to a file let go: one not its handler's yet, being written or
   written and waiting for a slot, removed; one at its handler is the handler's. */
static void httpDropBody(HttpClient *client)
{
    if (client->fileStep == HTTP_FILE_WRITING)
    {
        Pl_FileClose(&client->file);
        (void)Pl_FileRemove(client->filePath);
        s_http.stats.filesOpen--;
        s_http.stats.bodiesBroken++;
    }
    else if (client->fileStep == HTTP_FILE_AT_HANDLER && !client->isForwarded)
    {
        (void)Pl_FileRemove(client->filePath);
        s_http.stats.bodiesBroken++;
    }

    client->fileStep = HTTP_FILE_NONE;
}

/* A request for its handler that finds every slot lent: it waits for one, behind those
   waiting already. */
static void httpWait(HttpClient *client, uint64_t nowMs)
{
    if (client->isWaiting)
        return;

    client->isWaiting = 1;
    client->waitingSinceMs = nowMs;
    s_http.waitingCount++;
    s_http.stats.slotsWaited++;
}

static void httpStopWaiting(HttpClient *client)
{
    if (client->isWaiting)
    {
        client->isWaiting = 0;
        s_http.waitingCount--;
    }
}

static void httpCloseClient(HttpClient *client)
{
    uint8_t hadKinds = client->isSocket && client->kinds != 0;

    HttpEventsFreed freed;

    Pl_SocketClose(&client->socket);
    client->isOpen = 0;
    client->generation++;

    /* a slot lent stays the handler's until it answers */
    if (client->isSocket)
    {
        HttpEvents_Drop(&s_http.events[client->site], httpIndex(client), &freed);
        httpFreeEvents(&freed);
        s_http.stats.socketsOpen--;
    }

    while (client->queueCount > 0)
        httpDropQueued(client);

    client->sending = HTTP_SEND_NONE;
    httpReleaseObject(client);
    httpCloseSentFile(client);
    httpDropBody(client);
    httpStopWaiting(client);

    s_http.stats.framesRefused += client->conn.stats.framesRefused;
    s_http.stats.textsIgnored += client->conn.stats.textsIgnored;
    client->slot = HTTP_ACTOR_NO_SLOT;
    client->isForwarded = 0;
    client->isHandshake = 0;
    client->isSocket = 0;
    client->stream = HTTP_MSG_STREAM_SITE;
    client->kinds = 0;
    s_http.stats.connsOpen--;

    if (hadKinds)
        httpTellKinds(client->site);
}

static void httpCloseAll(void)
{
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
    {
        if (s_http.clients[i].isOpen)
            httpCloseClient(&s_http.clients[i]);
    }

    for (i = 0; i < HTTP_ACTOR_LISTENER_MAX; i++)
        Pl_SocketClose(&s_http.listeners[i]);

    s_http.stats.listening = 0;
}

/* An answer of no body, with the policy and the request's own keep-alive. */
static void httpAnswerEmpty(HttpClient *client, uint16_t status, uint64_t nowMs)
{
    HttpAnswer answer;

    HttpAnswer_Init(&answer, status, 1);
    httpSiteFields(client, &answer);

    if (status == 405)
    {
        answer.fields[answer.fieldCount].name = DC_STR("Allow");
        answer.fields[answer.fieldCount].value = DC_STR("GET, HEAD");
        answer.fieldCount++;
    }

    /* no room now: a moment later there is */
    if (status == 503)
    {
        answer.fields[answer.fieldCount].name = DC_STR("Retry-After");
        answer.fields[answer.fieldCount].value = DC_STR("1");
        answer.fieldCount++;
    }

    /* the one version this server speaks (RFC 6455 §4.4) */
    if (status == 426)
    {
        answer.fields[answer.fieldCount].name = DC_STR("Sec-WebSocket-Version");
        answer.fields[answer.fieldCount].value = DC_STR("13");
        answer.fieldCount++;
    }

    HttpConn_Answer(&client->conn, &answer, 0, nowMs);
}

/* 1 when the request names etag in its If-None-Match: its answer a 304. */
static int httpIsNotModified(const HttpClient *client, DcStr etag)
{
    DcStr given;

    return etag.length > 0 && Http_Header(&client->conn.request, DC_STR("if-none-match"), &given) &&
           Http_ListHas(given, etag);
}

/* head as a 304, of no body, for a request that names its etag. */
static void httpAnswerNotModified(HttpClient *client, HttpAnswer *head, uint64_t nowMs)
{
    head->status = 304;
    head->contentType = DC_STR("");
    HttpConn_Answer(&client->conn, head, 0, nowMs);
}

/* The client's file, open, sent as head's body of length octets, in pieces; closed once
   sent, at once for a HEAD; a head that cannot be written loses the connection. */
static void httpSendFile(HttpClient *client, HttpAnswer *head, uint64_t length, uint64_t nowMs)
{
    s_http.stats.filesOpen++;
    client->isSendingFile = 1;
    client->fileOffset = 0;
    head->contentLength = length;

    if (HttpConn_AnswerPieced(&client->conn, head, nowMs) != DC_OK)
        HttpConn_Lost(&client->conn);

    if (!HttpConn_HoldsBody(&client->conn))
        httpCloseSentFile(client);
}

static void httpAnswerFile(HttpClient *client, const HttpFile *file, uint64_t nowMs)
{
    HttpAnswer answer;
    DcStr tag = DcStr_Bounded(file->etag, 64);

    s_http.stats.files++;

    if (httpIsNotModified(client, tag))
    {
        HttpAnswer_Init(&answer, 304, 1);
        answer.etag = tag;
        HttpConn_Answer(&client->conn, &answer, 0, nowMs);
        return;
    }

    HttpAnswer_Init(&answer, 200, 1);
    answer.contentLength = file->length;
    answer.contentType = DcStr_Bounded(file->type, 128);
    answer.etag = tag;
    answer.cacheControl = DC_STR("no-cache");
    answer.fields[0].name = DC_STR("X-Content-Type-Options");
    answer.fields[0].value = DC_STR("nosniff");
    answer.fieldCount = 1;
    httpSiteFields(client, &answer);
    HttpConn_Answer(&client->conn, &answer, file->octets, nowMs);
}

/* A file of a site's root, opened by the lookup: 304 when the request names its tag, else
   sent from it. */
static void httpAnswerRootFile(HttpClient *client, HttpRootFile *found, uint64_t nowMs)
{
    HttpAnswer head;

    s_http.stats.files++;
    HttpAnswer_Init(&head, 200, 1);
    head.etag = DcStr_Make(found->etag, found->etagLength);
    head.cacheControl = DC_STR("no-cache");
    head.contentType = found->type;
    head.fields[0].name = DC_STR("X-Content-Type-Options");
    head.fields[0].value = DC_STR("nosniff");
    head.fieldCount = 1;
    httpSiteFields(client, &head);

    if (httpIsNotModified(client, head.etag))
    {
        Pl_FileClose(&found->file);
        httpAnswerNotModified(client, &head, nowMs);
        return;
    }

    client->file = found->file;
    httpSendFile(client, &head, found->size, nowMs);
}

static uint32_t httpLendSlot(void)
{
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_SLOT_COUNT; i++)
    {
        if (s_http.slotStates[i] == HTTP_SLOT_FREE)
        {
            s_http.slotStates[i] = HTTP_SLOT_LENT;
            s_http.stats.slotsLent++;

            if (s_http.stats.slotsLent > s_http.stats.slotsPeak)
                s_http.stats.slotsPeak = s_http.stats.slotsLent;
            return i;
        }
    }

    return HTTP_ACTOR_NO_SLOT;
}

/* A request that does not reach its handler, answered status: its body's file, which the
   handler never had, removed. */
static void httpRefuseForward(HttpClient *client, uint16_t status, uint64_t nowMs)
{
    httpDropBody(client);
    httpStopWaiting(client);
    client->isHandshake = 0;
    httpAnswerEmpty(client, status, nowMs);
}

static void httpForward(HttpClient *client, uint64_t nowMs)
{
    HttpMsgRequest request;
    struct am_message *msg;
    DcStr host = DC_STR("");
    uint32_t slot = HTTP_ACTOR_NO_SLOT;

    if (client->conn.request.path.length > HTTP_MSG_PATH_MAX || client->conn.request.query.length > HTTP_MSG_PATH_MAX)
    {
        httpRefuseForward(client, 414, nowMs);
        return;
    }

    /* none passes those waiting already */
    if (client->isWaiting || s_http.waitingCount == 0)
        slot = httpLendSlot();

    if (slot == HTTP_ACTOR_NO_SLOT)
    {
        httpWait(client, nowMs);
        return;
    }

    httpStopWaiting(client);
    msg = Rt_NewMessage(RT_ACTOR_HTTP, httpSite(client)->handler, HTTP_M_REQUEST);

    if (!msg)
    {
        httpFreeSlot(slot);
        httpRefuseForward(client, 503, nowMs);
        return;
    }

    request.tag = (uint32_t)(client - s_http.clients) << 16 | client->generation;
    request.method = (uint8_t)client->conn.request.method;
    request.path = client->conn.request.path;
    request.query = client->conn.request.query;
    request.slot = slot;
    request.isUpgrade = client->isHandshake;
    request.isLocal = HttpView_IsLocal(&client->peer, &client->conn.request);
    request.isHeld = client->fileStep == HTTP_FILE_HELD;
    request.bodyFile = DC_STR("");

    /* the body at the slot's start, which the handler reads before it writes its answer
       there; or not read yet, or in its file */
    request.bodyLength = client->conn.body.length;

    if (request.bodyLength > HTTP_ACTOR_SLOT_BYTES)
        request.bodyLength = 0;

    Dc_memcpy(s_slots[slot], client->conn.body.text, request.bodyLength);

    if (client->fileStep != HTTP_FILE_NONE)
        request.bodyLength = (uint32_t)client->conn.request.contentLength;

    if (client->fileStep == HTTP_FILE_AT_HANDLER)
        request.bodyFile = DcStr_Bounded(client->filePath, sizeof(client->filePath));

    if (Http_Header(&client->conn.request, DC_STR("host"), &host) && host.length > HTTP_MSG_HOST_MAX)
        host.length = 0;

    request.host = host;
    request.local = client->local;
    HttpMsg_PutRequest(msg, &request);

    if (Rt_Send(msg) != DC_OK)
    {
        httpFreeSlot(slot);
        httpRefuseForward(client, 503, nowMs);
        return;
    }

    client->slot = slot;
    client->isForwarded = 1;
    client->forwardedAtMs = nowMs;
    s_http.stats.forwarded++;

    if (client->fileStep == HTTP_FILE_AT_HANDLER)
        s_http.stats.bodiesToFiles++;
}

/* The requests waiting, oldest first, each forwarded with a slot let go. */
static void httpServeWaiting(uint64_t nowMs)
{
    HttpClient *oldest;
    HttpClient *client;
    uint32_t i;

    while (s_http.waitingCount > 0 && s_http.stats.slotsLent < HTTP_ACTOR_SLOT_COUNT)
    {
        oldest = 0;

        for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
        {
            client = &s_http.clients[i];

            if (client->isOpen && client->isWaiting && (!oldest || client->waitingSinceMs < oldest->waitingSinceMs))
                oldest = client;
        }

        if (!oldest)
            break;

        httpForward(oldest, nowMs);

        if (oldest->isWaiting)
            break;
    }
}

/* A WebSocket's handshake as RFC 6455 §4.2.1 asks it, then its site's handler's to take. */
static void httpHandshake(HttpClient *client, int isTaken, uint64_t nowMs)
{
    const HttpRequest *request = &client->conn.request;
    char accept[HTTP_WS_ACCEPT_LENGTH + 1];
    DcStr value;

    if (!Http_Header(request, DC_STR("sec-websocket-version"), &value) || !DcStr_Equal(value, DC_STR("13")))
    {
        httpAnswerEmpty(client, 426, nowMs);
        return;
    }

    if (request->versionMinor != 1 || !Http_Header(request, DC_STR("sec-websocket-key"), &value) ||
        HttpWs_Accept(value, accept) != DC_OK)
    {
        httpAnswerEmpty(client, 400, nowMs);
        return;
    }

    if (!isTaken)
    {
        httpAnswerEmpty(client, 404, nowMs);
        return;
    }

    client->isHandshake = 1;
    httpForward(client, nowMs);
}

/* An API's preflight, as legacy answers OPTIONS on any path (de_web_plugin.cpp): the
   request's Origin, or *, and the connection closed after it. */
static void httpAnswerOptions(HttpClient *client, uint64_t nowMs)
{
    static const char *const names[] = { "Pragma", "Access-Control-Max-Age", "Access-Control-Allow-Credentials",
                                         "Access-Control-Allow-Methods", "Access-Control-Allow-Headers",
                                         "Access-Control-Expose-Headers" };
    static const char *const values[] = { "no-cache", "0", "true", "POST, GET, OPTIONS, PUT, DELETE",
                                          "Authorization, Access-Control-Allow-Origin, Content-Type",
                                          "Gateway-Name, Gateway-Uuid" };
    HttpAnswer answer;
    DcStr origin = DC_STR("*");
    uint32_t i;

    HttpAnswer_Init(&answer, 200, 0);
    answer.cacheControl = DC_STR("no-store, no-cache, must-revalidate, post-check=0, pre-check=0");
    answer.contentType = DC_STR("text/html");
    Http_Header(&client->conn.request, DC_STR("origin"), &origin);
    answer.fields[0].name = DC_STR("Access-Control-Allow-Origin");
    answer.fields[0].value = origin;
    answer.fieldCount = 1;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        answer.fields[answer.fieldCount].name = DcStr_Bounded(names[i], 64);
        answer.fields[answer.fieldCount].value = DcStr_Bounded(values[i], 128);
        answer.fieldCount++;
    }

    HttpConn_Answer(&client->conn, &answer, 0, nowMs);
}

/* 1 when path is prefix or a path under it. */
static int httpIsUnder(DcStr path, DcStr prefix)
{
    if (prefix.length == 0 || !DcStr_StartsWith(path, prefix))
        return 0;

    return path.length == prefix.length || path.text[prefix.length] == '/';
}

/* The file of site's root path names, opened into found: 1, or 0 for none. */
static int httpFindRootFile(const HttpActorSite *site, DcStr path, HttpRootFile *found)
{
    DcStatus status;
    DcLogLine line;

    if (!site->root || site->root[0] == '\0')
        return 0;

    status = HttpRoot_Open(site->root, path, found);

    if (status == DC_ERR_NO_SPACE)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_HTTP);
        U_sstream_put_str(&line.ss, "a file larger than ");
        U_sstream_put_ulonglong(&line.ss, HTTP_ROOT_FILE_BYTES_MAX);
        U_sstream_put_str(&line.ss, " octets is not served: ");
        U_sstream_put_strn(&line.ss, path.text, path.length);
        DcLog_LineEnd(&line);
    }

    return status == DC_OK;
}

/* The site of the client's listener a request is: the one whose path it is, or under whose
   prefix it lies; else, for a GET or HEAD, one of whose files it names, from its table or
   its root, a root's opened into found; else the one that takes every path. Its handler
   takes it when *isTaken; else the listener's first site's, to refuse it. */
static uint8_t httpSiteFor(const HttpClient *client, const HttpFile **file, HttpRootFile *found, int *isFound,
                           int *isTaken)
{
    const HttpRequest *request = &client->conn.request;
    const HttpActorSite *site;
    uint32_t pass;
    uint32_t i;
    int isRead = !request->wantsWebSocket && Http_IsGet(request->method);

    *file = 0;
    *isFound = 0;
    *isTaken = 0;

    for (pass = 0; pass < 3; pass++)
    {
        for (i = 0; i < s_http.config.siteCount; i++)
        {
            site = &s_http.config.sites[i];

            if (!(client->sites & (1u << i)))
                continue;

            if (pass == 0 && site->handler != 0 &&
                ((site->path.length > 0 && DcStr_Equal(site->path, request->path)) ||
                 httpIsUnder(request->path, site->prefix)))
                *isTaken = 1;

            if (pass == 1 && isRead && site->files)
                *file = HttpFiles_Find(site->files, request->path);

            if (pass == 1 && isRead && !*file)
                *isFound = httpFindRootFile(site, request->path, found);

            if (pass == 2 && site->handler != 0 && site->path.length == 0)
                *isTaken = 1;

            if (*file || *isFound || *isTaken)
                return (uint8_t)i;
        }
    }

    for (i = 0; i < s_http.config.siteCount && !(client->sites & (1u << i)); i++)
    {
    }

    return (uint8_t)i;
}

/* Where a request goes: a file of a site's, a site's handler, or a refusal. */
static void httpRoute(HttpClient *client, uint64_t nowMs)
{
    const HttpActorSite *site;
    const HttpRequest *request = &client->conn.request;
    const HttpFile *file;
    HttpRootFile found;
    int isFound;
    int isTaken;

    s_http.stats.requests++;
    client->site = httpSiteFor(client, &file, &found, &isFound, &isTaken);
    site = httpSite(client);

    /* a WebSocket's handshake is its site's handler's to take */
    if (request->wantsWebSocket && request->method == HTTP_METHOD_GET)
    {
        httpHandshake(client, isTaken, nowMs);
        return;
    }

    if (site->isApi && request->method == HTTP_METHOD_OPTIONS)
    {
        httpAnswerOptions(client, nowMs);
        return;
    }

    if (!site->isApi && !Http_IsGet(request->method))
    {
        httpAnswerEmpty(client, 405, nowMs);
        return;
    }

    if (file)
        httpAnswerFile(client, file, nowMs);
    else if (isFound)
        httpAnswerRootFile(client, &found, nowMs);
    else if (isTaken)
        httpForward(client, nowMs);
    else
        httpAnswerEmpty(client, 404, nowMs);
}

/* Bodies going to files now: a head held at its handler or waiting for a slot, a body being
   written, or one written, at its handler or waiting for a slot. */
static uint32_t httpFilesBusy(void)
{
    uint32_t busy = 0;
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
    {
        if (s_http.clients[i].isOpen && s_http.clients[i].fileStep != HTTP_FILE_NONE)
            busy++;
    }

    return busy;
}

/* A head held with its body: to its handler when its site takes the body into a file,
   else its body read as any other's. */
static void httpRouteHeld(HttpClient *client, uint64_t nowMs)
{
    const HttpRequest *request = &client->conn.request;
    const HttpActorSite *site;
    const HttpFile *file;
    HttpRootFile found;
    int isFound;
    int isTaken;

    client->site = httpSiteFor(client, &file, &found, &isFound, &isTaken);
    site = httpSite(client);

    if (isFound)
        Pl_FileClose(&found.file);

    if (!isTaken || !site->takesFile || !site->takesFile((uint8_t)request->method, request->path))
    {
        (void)HttpConn_ReadBody(&client->conn, nowMs);
        return;
    }

    s_http.stats.requests++;

    if (request->contentLength > site->fileBytesMax)
    {
        httpAnswerEmpty(client, 413, nowMs);
        return;
    }

    if (httpFilesBusy() >= HTTP_ACTOR_FILES_AT_ONCE)
    {
        httpAnswerEmpty(client, 503, nowMs);
        return;
    }

    client->fileStep = HTTP_FILE_HELD;
    httpForward(client, nowMs);
}

/* A body taken into the file its handler named: made, and the body streamed to it. */
static void httpTakeBody(HttpClient *client, DcStr path, uint64_t nowMs)
{
    if (path.length == 0 || path.length >= sizeof(client->filePath))
    {
        client->fileStep = HTTP_FILE_NONE;
        httpAnswerEmpty(client, 500, nowMs);
        return;
    }

    Dc_memcpy(client->filePath, path.text, path.length);
    client->filePath[path.length] = '\0';

    if (Pl_FileCreate(&client->file, client->filePath) != DC_OK)
    {
        s_http.stats.bodiesBroken++;
        client->fileStep = HTTP_FILE_NONE;
        httpAnswerEmpty(client, 500, nowMs);
        return;
    }

    client->fileStep = HTTP_FILE_WRITING;
    s_http.stats.filesOpen++;
    (void)HttpConn_StreamBody(&client->conn, nowMs);
}

/* What of a body being written has come, into its file; at its end, synced and closed,
   the request to its handler again, the file the handler's once the request reaches it. */
static void httpWriteBody(HttpClient *client, uint64_t nowMs)
{
    const uint8_t *data;
    uint32_t length;

    while ((data = HttpConn_TakeStreamed(&client->conn, &length)) != 0)
    {
        if (Pl_FileWrite(&client->file, data, length) != DC_OK)
        {
            HttpConn_Close(&client->conn, 0, nowMs);
            return;
        }

        HttpConn_Streamed(&client->conn, length, nowMs);
    }

    if (client->conn.state != HTTP_CONN_WAITING)
        return;

    if (Pl_FileSync(&client->file) != DC_OK)
    {
        HttpConn_Close(&client->conn, 0, nowMs);
        return;
    }

    Pl_FileClose(&client->file);
    s_http.stats.filesOpen--;
    client->fileStep = HTTP_FILE_AT_HANDLER;
    httpForward(client, nowMs);
}

/* A socket's client's text frame kept as its latest, replacing one that waits. */
static void httpKeepText(HttpClient *client, DcStr text)
{
    if (client->hasText)
        s_http.stats.textsReplaced++;

    Dc_memcpy(client->text, text.text, text.length);
    client->textLength = text.length;
    client->hasText = 1;
}

/* A socket's latest text to its site's handler, tagged as the socket's request was, once
   HTTP_ACTOR_TEXT_MS have passed since the last; lost when no message can be had, as a
   frame dropped on the way would be. */
static void httpPassText(HttpClient *client, uint64_t nowMs)
{
    struct am_message *msg;

    if (!client->hasText || (client->textAtMs != 0 && nowMs - client->textAtMs < HTTP_ACTOR_TEXT_MS))
        return;

    client->hasText = 0;
    client->textAtMs = nowMs;
    msg = Rt_NewMessage(RT_ACTOR_HTTP, httpSite(client)->handler, HTTP_M_SOCKET_TEXT);

    if (!msg)
        return;

    HttpMsg_PutSocketText(msg, httpIndex(client) << 16 | client->generation,
                          DcStr_Make((const char *)client->text, client->textLength));

    if (Rt_Send(msg) == DC_OK)
        s_http.stats.textsPassed++;
}

/* Reads what is there, hands out what is whole, sends what it can. */
static void httpTurnClient(HttpClient *client, uint8_t ready, uint64_t nowMs)
{
    const uint8_t *pending;
    uint32_t length;
    uint32_t count;
    uint8_t *space;
    DcStatus status;
    DcStr text;

    if (ready & (PL_POLL_READ | PL_POLL_ERROR))
    {
        space = HttpConn_InSpace(&client->conn, &length);

        if (space)
        {
            status = Pl_TcpRead(&client->socket, space, length, &count);

            if (status == DC_OK)
                HttpConn_Received(&client->conn, count, nowMs);
            else if (status != DC_ERR_WOULD_BLOCK)
                HttpConn_PeerClosed(&client->conn);
        }
        else if (ready & PL_POLL_ERROR)
            HttpConn_PeerClosed(&client->conn);
    }

    /* each answer sent whole lets the next pipelined request be read */
    for (;;)
    {
        int next = 0;

        if (client->fileStep == HTTP_FILE_WRITING && client->conn.state == HTTP_CONN_STREAM)
            httpWriteBody(client, nowMs);

        if (!client->isForwarded && !client->isWaiting && client->fileStep != HTTP_FILE_WRITING)
            next = HttpConn_Next(&client->conn, nowMs);

        if (next == 1)
            httpRoute(client, nowMs);
        else if (next == 2)
            httpRouteHeld(client, nowMs);

        /* each text taken lets the frames after it be read; the latest passed on in time */
        while (client->isSocket && HttpConn_TakeText(&client->conn, &text))
        {
            httpKeepText(client, text);
            (void)HttpConn_Next(&client->conn, nowMs);
        }

        if (client->isSocket)
            httpPassText(client, nowMs);

        httpNextFrame(client, nowMs);

        if (!httpFillPiece(client))
        {
            HttpConn_Close(&client->conn, HTTP_WS_CLOSE_GOING_AWAY, nowMs);
            break;
        }

        pending = HttpConn_Pending(&client->conn, &length);

        if (!pending)
            break;

        status = Pl_TcpWrite(&client->socket, pending, length, &count);

        /* a client gone sends nothing more: closed now, not when the answer's time runs out,
           as a poll would wake for its error on every turn till then */
        if (status != DC_OK && status != DC_ERR_WOULD_BLOCK)
            HttpConn_Lost(&client->conn);

        if (status != DC_OK)
            break;

        HttpConn_Sent(&client->conn, count, nowMs);

        /* a refusal sent whole, its body draining: the client told no more comes */
        if (client->conn.wantsShutdown)
        {
            Pl_TcpShutdownWrite(&client->socket);
            client->conn.wantsShutdown = 0;
        }

        if (client->object != HTTP_STORE_NONE && !HttpConn_HoldsBody(&client->conn))
            httpReleaseObject(client);

        if (client->isSendingFile && !HttpConn_HoldsBody(&client->conn))
            httpCloseSentFile(client);

        if (client->sending != HTTP_SEND_NONE && !HttpConn_HoldsBody(&client->conn))
            httpFrameDone(client);

        if (client->slot != HTTP_ACTOR_NO_SLOT && !client->isForwarded && client->conn.state != HTTP_CONN_WRITING)
        {
            httpFreeSlot(client->slot);
            client->slot = HTTP_ACTOR_NO_SLOT;
        }
    }

    /* the handler's own time: a wait for a slot is not counted */
    if (client->isForwarded && nowMs - client->forwardedAtMs >= HTTP_ACTOR_ANSWER_MS)
    {
        /* the slot stays lent: the handler may still be writing it */
        s_http.stats.answerTimeouts++;
        client->isForwarded = 0;
        client->isHandshake = 0;
        client->slot = HTTP_ACTOR_NO_SLOT;
        client->fileStep = HTTP_FILE_NONE;
        httpAnswerEmpty(client, 504, nowMs);
    }

    if (client->isWaiting && nowMs - client->waitingSinceMs >= HTTP_ACTOR_WAIT_MS)
    {
        s_http.stats.slotsBusy++;
        httpRefuseForward(client, 503, nowMs);
    }

    /* a socket that takes no frame in time holds the slot every socket is sent from */
    if (HttpConn_Expire(&client->conn, nowMs) && client->isSocket)
        s_http.stats.socketsSlow++;

    if (client->conn.state == HTTP_CONN_CLOSED)
        httpCloseClient(client);
}

/* 1 when a site of these takes bodies into files: their connections hold heads. */
static int httpTakesFiles(uint8_t sites)
{
    uint32_t i;

    for (i = 0; i < s_http.config.siteCount; i++)
    {
        if ((sites & (1u << i)) && s_http.config.sites[i].takesFile)
            return 1;
    }

    return 0;
}

static void httpAccept(PlSocket *listener, uint8_t sites, uint64_t nowMs)
{
    HttpClient *client = 0;
    PlSocket socket;
    PlAddress peer;
    uint32_t i;

    while (Pl_TcpAccept(listener, &socket, &peer) == DC_OK)
    {
        for (i = 0; i < HTTP_ACTOR_CONN_MAX && !client; i++)
        {
            if (!s_http.clients[i].isOpen)
                client = &s_http.clients[i];
        }

        if (!client)
        {
            s_http.stats.refusedFull++;
            Pl_SocketClose(&socket);
            continue;
        }

        client->isOpen = 1;
        client->socket = socket;
        client->slot = HTTP_ACTOR_NO_SLOT;
        client->isForwarded = 0;
        client->isWaiting = 0;
        client->isHandshake = 0;
        client->isSocket = 0;
        client->sites = sites;
        client->site = 0;
        client->stream = HTTP_MSG_STREAM_SITE;
        client->kinds = 0;
        client->hasText = 0;
        client->textAtMs = 0;
        client->peer = peer;

        if (Pl_SocketAddress(&socket, &client->local) != DC_OK)
            client->local.family = 0;

        client->sending = HTTP_SEND_NONE;
        client->object = HTTP_STORE_NONE;
        client->ownsObject = 0;
        client->queueHead = 0;
        client->queueCount = 0;
        client->fileStep = HTTP_FILE_NONE;
        client->isSendingFile = 0;
        client->file.handle = -1;
        HttpConn_Init(&client->conn, nowMs);
        client->conn.holdsHeads = (uint8_t)httpTakesFiles(sites);
        s_http.stats.accepted++;
        s_http.stats.connsOpen++;

        if (s_http.stats.connsOpen > s_http.stats.connsPeak)
            s_http.stats.connsPeak = s_http.stats.connsOpen;
        client = 0;
    }
}

/* A slot lent for the next event of each site with a socket open and none out: to its handler. */
/* A latest event's place, free: HTTP_ACTOR_NO_SLOT when every one is in use. */
static uint32_t httpTakePlace(void)
{
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_EVENTS_MAX; i++)
    {
        if (!s_http.placeUsed[i])
        {
            s_http.placeUsed[i] = 1;
            s_http.places[i] = HTTP_STORE_NONE;
            return i;
        }
    }

    return HTTP_ACTOR_NO_SLOT;
}

/* Each site with sockets, at most one at a time, its handler told it may send the next
   event, at a place that is its until the event comes. */
static void httpLendEvent(void)
{
    struct am_message *msg;
    uint32_t place;
    uint32_t site;
    uint32_t i;

    if (s_http.stats.socketsOpen == 0)
        return;

    for (site = 0; site < s_http.config.siteCount; site++)
    {
        if (!HttpEvents_CanLend(&s_http.events[site]))
            continue;

        for (i = 0; i < HTTP_ACTOR_CONN_MAX &&
                    !(s_http.clients[i].isOpen && s_http.clients[i].isSocket && s_http.clients[i].site == site);
             i++)
        {
        }

        if (i == HTTP_ACTOR_CONN_MAX)
            continue;

        place = httpTakePlace();

        if (place == HTTP_ACTOR_NO_SLOT)
            return;

        msg = Rt_NewMessage(RT_ACTOR_HTTP, s_http.config.sites[site].handler, HTTP_M_EVENT_READY);

        if (!msg)
        {
            httpFreeEvent(place);
            return;
        }

        HttpMsg_PutEventReady(msg, place);

        if (Rt_Send(msg) != DC_OK)
        {
            httpFreeEvent(place);
            return;
        }

        HttpEvents_Lend(&s_http.events[site], place);
    }
}

/* One wait on every socket, then each one's turn. */
static void httpPoll(void)
{
    uint32_t count = 0;
    uint32_t ready;
    uint32_t length;
    uint64_t nowMs;
    HttpClient *client;
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_LISTENER_MAX; i++)
    {
        if (!s_http.listeners[i].isOpen)
            continue;

        s_http.polls[count].socket = &s_http.listeners[i];
        s_http.polls[count].wants = PL_POLL_READ;
        s_http.polled[count] = 0;
        s_http.polledListener[count] = (uint8_t)i;
        count++;
    }

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
    {
        client = &s_http.clients[i];

        if (!client->isOpen)
            continue;

        s_http.polls[count].socket = &client->socket;
        s_http.polls[count].wants = 0;

        if (HttpConn_InSpace(&client->conn, &length))
            s_http.polls[count].wants |= PL_POLL_READ;

        if (HttpConn_Pending(&client->conn, &length))
            s_http.polls[count].wants |= PL_POLL_WRITE;

        s_http.polled[count] = client;
        count++;
    }

    if (count == 0)
    {
        U_thread_msleep(HTTP_ACTOR_POLL_MS);
        return;
    }

    if (Pl_Poll(s_http.polls, count, HTTP_ACTOR_POLL_MS, &ready) != DC_OK)
        return;

    nowMs = httpNow();

    for (i = 0; i < count; i++)
    {
        if (!s_http.polled[i])
        {
            if (s_http.polls[i].ready & PL_POLL_READ)
                httpAccept(s_http.polls[i].socket, s_http.config.listenerSites[s_http.polledListener[i]], nowMs);
        }
        else if (s_http.polled[i]->isOpen)
            httpTurnClient(s_http.polled[i], s_http.polls[i].ready, nowMs);
    }

    httpServeWaiting(nowMs);
    httpLendEvent();
}

/* A handshake the handler took: the 101, and the connection a socket of stream. */
static void httpOpenSocket(HttpClient *client, uint8_t stream, uint64_t nowMs)
{
    char accept[HTTP_WS_ACCEPT_LENGTH + 1];
    HttpAnswer head;
    DcStr key = DC_STR("");

    Http_Header(&client->conn.request, DC_STR("sec-websocket-key"), &key);
    HttpWs_Accept(key, accept);
    HttpAnswer_Init(&head, 101, 1);
    head.fields[0].name = DC_STR("Upgrade");
    head.fields[0].value = DC_STR("websocket");
    head.fields[1].name = DC_STR("Connection");
    head.fields[1].value = DC_STR("Upgrade");
    head.fields[2].name = DC_STR("Sec-WebSocket-Accept");
    head.fields[2].value = DcStr_Make(accept, HTTP_WS_ACCEPT_LENGTH);
    head.fieldCount = 3;

    if (HttpConn_Upgrade(&client->conn, &head, nowMs) != DC_OK)
    {
        httpCloseClient(client);
        return;
    }

    client->isSocket = 1;
    client->stream = stream;
    s_http.stats.upgrades++;
    s_http.stats.socketsOpen++;
    httpTurnClient(client, 0, nowMs);
}

/* A queued event to the queue of every socket of its site and stream that takes what it
   wants, a reader each: one whose queue is full is closed; a droppable one is dropped for
   it where the queue is half full, and kept from the room the rest must have. */
static void httpQueueEvent(uint8_t site, uint8_t stream, uint32_t object, uint8_t wants, int isDroppable,
                           uint64_t nowMs)
{
    HttpClient *client;
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
    {
        client = &s_http.clients[i];

        if (!client->isOpen || !client->isSocket || client->conn.closeCode != 0 || client->site != site ||
            client->stream != stream || (client->kinds & wants) != wants)
            continue;

        if (isDroppable && client->queueCount >= HTTP_ACTOR_QUEUE_MAX / 2)
        {
            s_http.stats.eventsDropped++;
            continue;
        }

        /* an event that must arrive and cannot: the socket is told so, and closed */
        if (client->queueCount == HTTP_ACTOR_QUEUE_MAX || !HttpStore_Retain(&s_store, object, 1))
        {
            s_http.stats.socketsFull++;
            HttpConn_Close(&client->conn, HTTP_WS_CLOSE_POLICY, nowMs);
            continue;
        }

        client->queue[(client->queueHead + client->queueCount) % HTTP_ACTOR_QUEUE_MAX] = object;
        client->queueCount++;
    }
}

/* A site's handler's event, its object in the store: queued to every socket of the site
   and its stream, the handler's reader let go; or the latest, held at its place for the
   site's own; then the next lent. */
static void httpOnEvent(struct am_message *msg, uint8_t site)
{
    HttpEventsFreed freed;
    uint32_t sockets = 0;
    uint32_t object;
    uint32_t place;
    uint8_t kind;
    uint8_t stream;
    uint8_t wants;
    uint64_t nowMs = httpNow();
    uint32_t i;

    if (HttpMsg_GetEvent(msg, &place, &object, &kind, &stream, &wants) != DC_OK)
        return;

    /* not at the place lent: never to be sent */
    if (place != s_http.events[site].lent)
    {
        if (object != HTTP_STORE_NONE)
            HttpStore_Release(&s_store, object);

        return;
    }

    if (kind != HTTP_MSG_EVENT_LATEST || object == HTTP_STORE_NONE)
    {
        if (object != HTTP_STORE_NONE)
        {
            httpQueueEvent(site, stream, object, wants, kind == HTTP_MSG_EVENT_DROPPABLE, nowMs);
            HttpStore_Release(&s_store, object);
        }

        HttpEvents_Return(&s_http.events[site], place);
        httpFreeEvent(place);
    }
    else
    {
        for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
        {
            if (s_http.clients[i].isOpen && s_http.clients[i].isSocket && s_http.clients[i].conn.closeCode == 0 &&
                s_http.clients[i].site == site && s_http.clients[i].stream == HTTP_MSG_STREAM_SITE)
                sockets |= 1u << i;
        }

        s_http.places[place] = object;
        HttpEvents_Publish(&s_http.events[site], place, sockets, &freed);
        httpFreeEvents(&freed);
    }

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
    {
        if (s_http.clients[i].isOpen && s_http.clients[i].isSocket)
            httpTurnClient(&s_http.clients[i], 0, nowMs);
    }

    httpLendEvent();
}

/* An answer whose body is a file: 304 when the request names its etag, else sent from it
   in pieces; 500 when it cannot be opened, 503 when it is no longer the size its handler
   saw, replaced on the way. */
static void httpAnswerFromFile(HttpClient *client, const HttpMsgAnswer *answer, uint64_t nowMs)
{
    char path[PL_PATH_MAX];
    HttpAnswer head;
    uint64_t size = 0;

    s_http.stats.filesSent++;
    HttpAnswer_Init(&head, answer->status, 1);
    head.etag = answer->etag;
    head.cacheControl = answer->cacheControl;
    httpSiteFields(client, &head);

    if (httpIsNotModified(client, answer->etag))
    {
        httpAnswerNotModified(client, &head, nowMs);
        return;
    }

    if (answer->file.length >= sizeof(path))
    {
        httpAnswerEmpty(client, 500, nowMs);
        return;
    }

    Dc_memcpy(path, answer->file.text, answer->file.length);
    path[answer->file.length] = '\0';

    if (Pl_FileOpen(&client->file, path) != DC_OK)
    {
        httpAnswerEmpty(client, 500, nowMs);
        return;
    }

    if (Pl_FileSize(&client->file, &size) != DC_OK || size != answer->fileLength)
    {
        Pl_FileClose(&client->file);
        httpAnswerEmpty(client, 503, nowMs);
        return;
    }

    head.contentType = answer->contentType;
    httpSendFile(client, &head, answer->fileLength, nowMs);
}

/* A handler's answer: its slot taken back at once, as the body is in the store, and the
   body sent from there; for a connection gone, given up on or another site's, the body
   let go too. */
static void httpOnAnswer(struct am_message *msg)
{
    HttpMsgAnswer answer;
    HttpAnswer head;
    HttpClient *client;
    uint32_t index;
    uint64_t nowMs = httpNow();

    if (HttpMsg_GetAnswer(msg, &answer) != DC_OK)
        return;

    if (answer.slot >= HTTP_ACTOR_SLOT_COUNT || s_http.slotStates[answer.slot] != HTTP_SLOT_LENT)
    {
        if (answer.object != HTTP_STORE_NONE)
            HttpStore_Release(&s_store, answer.object);

        return;
    }

    index = answer.tag >> 16;
    client = 0;

    if (index < HTTP_ACTOR_CONN_MAX)
        client = &s_http.clients[index];

    httpFreeSlot(answer.slot);

    if (!client || !client->isOpen || client->generation != (uint16_t)answer.tag || !client->isForwarded ||
        client->slot != answer.slot || httpSite(client)->handler != msg->src)
    {
        if (answer.object != HTTP_STORE_NONE)
            HttpStore_Release(&s_store, answer.object);

        return;
    }

    client->slot = HTTP_ACTOR_NO_SLOT;
    client->isForwarded = 0;

    /* a held body taken: written to its file, the request asked again once it is */
    if (client->fileStep == HTTP_FILE_HELD && answer.status == HTTP_MSG_TAKE)
    {
        if (answer.object != HTTP_STORE_NONE)
            HttpStore_Release(&s_store, answer.object);

        httpTakeBody(client, answer.file, nowMs);
        httpTurnClient(client, 0, nowMs);
        return;
    }

    client->fileStep = HTTP_FILE_NONE;

    if (answer.status == HTTP_MSG_TAKE)
        answer.status = 500;

    if (answer.file.length > 0 && answer.object == HTTP_STORE_NONE)
    {
        httpAnswerFromFile(client, &answer, nowMs);

        if (client->isOpen)
            httpTurnClient(client, 0, nowMs);
        return;
    }

    if (client->isHandshake)
    {
        client->isHandshake = 0;

        if (answer.status == 101)
        {
            if (answer.object != HTTP_STORE_NONE)
                HttpStore_Release(&s_store, answer.object);

            httpOpenSocket(client, answer.stream, nowMs);
            return;
        }
    }
    else if (answer.status == 101)
        answer.status = 500;

    if (answer.status == 503 && answer.object == HTTP_STORE_NONE)
        s_http.stats.storeRefused++;

    HttpAnswer_Init(&head, answer.status, 1);
    head.contentLength = 0;

    if (answer.object != HTTP_STORE_NONE)
        head.contentLength = HttpStore_Length(&s_store, answer.object);

    head.contentType = answer.contentType;
    head.cacheControl = answer.cacheControl;
    httpSiteFields(client, &head);

    if (answer.status == 503)
    {
        head.fields[head.fieldCount].name = DC_STR("Retry-After");
        head.fields[head.fieldCount].value = DC_STR("1");
        head.fieldCount++;
    }

    client->object = answer.object;
    client->ownsObject = 1;

    if (HttpConn_AnswerPieced(&client->conn, &head, nowMs) != DC_OK)
    {
        httpCloseClient(client);
        return;
    }

    /* a HEAD's answer, or one of no body, holds none */
    if (!HttpConn_HoldsBody(&client->conn))
        httpReleaseObject(client);

    httpTurnClient(client, 0, nowMs);
}

/* A handler's kinds of event for one of its site's sockets: kept, and the site's told
   again when what any socket takes changed. One closed or of another site's: dropped. */
static void httpOnSocketKinds(struct am_message *msg, uint8_t site)
{
    HttpClient *client;
    uint32_t index;
    uint32_t tag;
    uint8_t kinds;

    if (HttpMsg_GetSocketKinds(msg, &tag, &kinds) != DC_OK)
        return;

    index = tag >> 16;

    if (index >= HTTP_ACTOR_CONN_MAX)
        return;

    client = &s_http.clients[index];

    if (!client->isOpen || !client->isSocket || client->generation != (uint16_t)tag || client->site != site)
        return;

    client->kinds = kinds;
    httpTellKinds(site);
}

/* Latest events every site's sockets skipped. */
static uint32_t httpReplaced(void)
{
    uint32_t replaced = 0;
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_SITE_MAX; i++)
        replaced += s_http.events[i].replaced;

    return replaced;
}

/* The http actor's part of the overview, on its own thread (stats.h). */
static void httpReport(am_actor_id asker, uint16_t tag)
{
    HttpStoreStats store;
    StatsReport report;

    Stats_Begin(&report, DC_STR("http"), DC_STR("io"));
    Stats_Region(&report, DC_STR("connections"), STATS_REGION_ENTRIES, HTTP_ACTOR_CONN_MAX, s_http.stats.connsOpen,
                 s_http.stats.connsPeak, s_http.stats.refusedFull);
    Stats_Region(&report, DC_STR("body slots"), STATS_REGION_ENTRIES, HTTP_ACTOR_SLOT_COUNT, s_http.stats.slotsLent,
                 s_http.stats.slotsPeak, s_http.stats.slotsBusy);
    HttpStore_GetStats(&s_store, &store);
    Stats_Region(&report, DC_STR("answers and events"), STATS_REGION_BYTES, HTTP_ACTOR_STORE_BYTES,
                 (uint64_t)store.topChunks * HTTP_STORE_CHUNK, (uint64_t)store.peakChunks * HTTP_STORE_CHUNK,
                 store.refused);
    Stats_Counter(&report, DC_STR("accepted"), s_http.stats.accepted);
    Stats_Counter(&report, DC_STR("requests"), s_http.stats.requests);
    Stats_Counter(&report, DC_STR("files"), s_http.stats.files);
    Stats_Counter(&report, DC_STR("forwarded"), s_http.stats.forwarded);
    Stats_Counter(&report, DC_STR("bodiesToFiles"), s_http.stats.bodiesToFiles);
    Stats_Counter(&report, DC_STR("bodiesBroken"), s_http.stats.bodiesBroken);
    Stats_Counter(&report, DC_STR("filesSent"), s_http.stats.filesSent);
    Stats_Counter(&report, DC_STR("answerTimeouts"), s_http.stats.answerTimeouts);
    Stats_Counter(&report, DC_STR("slotsWaited"), s_http.stats.slotsWaited);
    Stats_Counter(&report, DC_STR("upgrades"), s_http.stats.upgrades);
    Stats_Counter(&report, DC_STR("socketsOpen"), s_http.stats.socketsOpen);
    Stats_Counter(&report, DC_STR("eventsSent"), s_http.stats.eventsSent);
    Stats_Counter(&report, DC_STR("eventsReplaced"), httpReplaced());
    Stats_Counter(&report, DC_STR("socketsFull"), s_http.stats.socketsFull);
    Stats_Counter(&report, DC_STR("socketsSlow"), s_http.stats.socketsSlow);
    Stats_Counter(&report, DC_STR("framesRefused"), s_http.stats.framesRefused);
    Stats_Counter(&report, DC_STR("eventsDropped"), s_http.stats.eventsDropped);
    Stats_Counter(&report, DC_STR("textsPassed"), s_http.stats.textsPassed);
    Stats_Counter(&report, DC_STR("textsReplaced"), s_http.stats.textsReplaced);
    Stats_Send(RT_ACTOR_HTTP, asker, tag, &report);
}

static int httpOnMessage(struct am_message *msg)
{
    uint16_t tag;
    uint8_t site = 0;

    if (Stats_IsAsk(msg, &tag))
    {
        httpReport(msg->src, tag);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_SUPERVISOR && (msg->id == LIFECYCLE_M_START || msg->id == LIFECYCLE_M_STOP))
    {
        if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
            return AM_CB_STATUS_INVALID;

        if (msg->id == LIFECYCLE_M_START)
        {
            if (!s_http.isRunning)
                httpOpenListeners();

            s_http.isRunning = 1;
            Lifecycle_Report(RT_ACTOR_HTTP, tag, LIFECYCLE_STARTED);
        }
        else
        {
            httpCloseAll();
            s_http.isRunning = 0;
            Lifecycle_Report(RT_ACTOR_HTTP, tag, LIFECYCLE_STOPPED);
        }

        return AM_CB_STATUS_OK;
    }

    if (msg->id == HTTP_M_ANSWER && httpSiteOf(msg->src, &site))
    {
        httpOnAnswer(msg);
        httpServeWaiting(httpNow());
        return AM_CB_STATUS_OK;
    }

    if (msg->id == HTTP_M_EVENT && httpSiteOf(msg->src, &site))
    {
        httpOnEvent(msg, site);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == HTTP_M_SOCKET_KINDS && httpSiteOf(msg->src, &site))
    {
        httpOnSocketKinds(msg, site);
        return AM_CB_STATUS_OK;
    }

    return AM_CB_STATUS_UNSUPPORTED;
}

static void httpMain(void *arg)
{
    (void)arg;

    while (Rt_IsRunning())
    {
        if (AM_Tick(s_http.queue) == 0)
            break;

        if (s_http.isRunning)
            httpPoll();
        else
            U_thread_msleep(HTTP_ACTOR_POLL_MS);
    }

    httpCloseAll();
}

DcStatus HttpActor_Init(const HttpActorConfig *config)
{
    DcStatus status;
    uint32_t left = HTTP_ACTOR_EVENTS_MAX;
    uint32_t cap;
    uint32_t i;

    Dc_memset(&s_http, 0, (uint32_t)sizeof(s_http));
    HttpStore_Init(&s_store, s_storeMemory, sizeof(s_storeMemory));
    s_http.config = *config;

    if (s_http.config.listenerCount > HTTP_ACTOR_LISTENER_MAX)
        s_http.config.listenerCount = HTTP_ACTOR_LISTENER_MAX;

    if (s_http.config.siteCount > HTTP_ACTOR_SITE_MAX)
        s_http.config.siteCount = HTTP_ACTOR_SITE_MAX;

    /* a listener of no site known serves every site */
    for (i = 0; i < s_http.config.listenerCount; i++)
    {
        s_http.config.listenerSites[i] &= (uint8_t)((1u << s_http.config.siteCount) - 1);

        if (s_http.config.listenerSites[i] == 0)
            s_http.config.listenerSites[i] = (uint8_t)((1u << s_http.config.siteCount) - 1);
    }

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
        s_http.clients[i].slot = HTTP_ACTOR_NO_SLOT;

    /* each site's events' cap, what is left kept for the sites after it */
    for (i = 0; i < HTTP_ACTOR_SITE_MAX; i++)
    {
        cap = HTTP_ACTOR_EVENT_SLOTS;

        if (i < s_http.config.siteCount && s_http.config.sites[i].eventSlots != 0 &&
            s_http.config.sites[i].eventSlots < cap)
            cap = s_http.config.sites[i].eventSlots;

        if (i < s_http.config.siteCount && cap > left - (s_http.config.siteCount - 1 - i))
            cap = left - (s_http.config.siteCount - 1 - i);

        if (i < s_http.config.siteCount)
            left -= cap;

        HttpEvents_Init(&s_http.events[i], cap);
    }

    s_http.queue = Rt_CreateQueue(RT_QUEUE_IO, HTTP_ACTOR_QUEUE_CAPACITY);

    if (!s_http.queue)
        return DC_ERR_NO_SPACE;

    AM_INIT_ACTOR(&s_http.actor, RT_ACTOR_HTTP, httpOnMessage);
    status = Rt_RegisterActor(&s_http.actor, RT_QUEUE_IO);

    if (status != DC_OK)
        return status;

    return Rt_StartThread("io", httpMain, 0);
}

uint8_t *HttpActor_Slot(uint32_t slot, uint32_t *cap)
{
    *cap = 0;

    if (slot >= HTTP_ACTOR_SLOT_COUNT)
        return 0;

    *cap = HTTP_ACTOR_SLOT_BYTES;
    return s_slots[slot];
}

HttpStore *HttpActor_Store(void)
{
    return &s_store;
}

uint16_t HttpActor_ListenerPort(uint32_t index)
{
    if (index >= HTTP_ACTOR_LISTENER_MAX)
        return 0;

    return s_http.ports[index];
}

void HttpActor_GetStats(HttpActorStats *stats)
{
    HttpStoreStats store;

    *stats = s_http.stats;
    stats->eventsReplaced = httpReplaced();
    HttpStore_GetStats(&s_store, &store);
    stats->objectsLive = store.live;
    stats->storePeak = store.peakChunks * HTTP_STORE_CHUNK;
}
