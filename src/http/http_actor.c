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
#include "http_msg.h"
#include "stats.h"
#include "http_actor.h"

#define HTTP_ACTOR_NO_SLOT 0xffffffffu

typedef enum HttpSlotState
{
    HTTP_SLOT_FREE = 0,
    HTTP_SLOT_LENT = 1,             /* the handler's until its answer comes, however late */
    HTTP_SLOT_SENDING = 2           /* a connection's answer body */
} HttpSlotState;

typedef struct HttpClient
{
    int isOpen;
    uint16_t generation;            /* told apart from an earlier connection in the same place */
    PlSocket socket;
    uint32_t slot;                  /* lent for its request, or being sent; HTTP_ACTOR_NO_SLOT */
    int isForwarded;                /* its request is with the handler */
    int isHandshake;                /* that request a WebSocket's */
    int isSocket;
    int holdsEvent;                 /* sending the event slot's frame */
    HttpConn conn;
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
    uint32_t eventSlot;             /* lent for the next event, or sent as it; HTTP_ACTOR_NO_SLOT */
    int isEventLent;
    uint32_t eventHolders;          /* sockets sending it */
    HttpActorStats stats;
    PlPoll polls[HTTP_ACTOR_LISTENER_MAX + HTTP_ACTOR_CONN_MAX];
    HttpClient *polled[HTTP_ACTOR_LISTENER_MAX + HTTP_ACTOR_CONN_MAX];
} HttpActor;

static HttpActor s_http;
static uint8_t s_slots[HTTP_ACTOR_SLOT_COUNT][HTTP_ACTOR_SLOT_BYTES];

static uint64_t httpNow(void)
{
    return Pl_MonotonicMs();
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

/* A socket done with the event's frame: the slot free once none is sending it. */
static void httpReleaseEvent(HttpClient *client)
{
    client->holdsEvent = 0;
    s_http.eventHolders--;

    if (s_http.eventHolders == 0 && !s_http.isEventLent && s_http.eventSlot != HTTP_ACTOR_NO_SLOT)
    {
        httpFreeSlot(s_http.eventSlot);
        s_http.eventSlot = HTTP_ACTOR_NO_SLOT;
    }
}

static void httpCloseClient(HttpClient *client)
{
    Pl_SocketClose(&client->socket);
    client->isOpen = 0;
    client->generation++;

    /* a slot being sent is free with it; one lent stays the handler's until it answers */
    if (client->slot != HTTP_ACTOR_NO_SLOT && s_http.slotStates[client->slot] == HTTP_SLOT_SENDING)
        httpFreeSlot(client->slot);

    if (client->holdsEvent)
        httpReleaseEvent(client);

    if (client->isSocket)
        s_http.stats.socketsOpen--;

    s_http.stats.framesRefused += client->conn.stats.framesRefused;
    client->slot = HTTP_ACTOR_NO_SLOT;
    client->isForwarded = 0;
    client->isHandshake = 0;
    client->isSocket = 0;
    s_http.stats.connsOpen--;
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

    if (s_http.config.securityPolicy.length > 0)
    {
        answer.fields[0].name = DC_STR("Content-Security-Policy");
        answer.fields[0].value = s_http.config.securityPolicy;
        answer.fieldCount = 1;
    }

    if (status == 405)
    {
        answer.fields[answer.fieldCount].name = DC_STR("Allow");
        answer.fields[answer.fieldCount].value = DC_STR("GET, HEAD");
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

static void httpAnswerFile(HttpClient *client, const HttpFile *file, uint64_t nowMs)
{
    HttpAnswer answer;
    DcStr tag = DcStr_Bounded(file->etag, 64);
    DcStr given;

    s_http.stats.files++;

    if (Http_Header(&client->conn.request, DC_STR("if-none-match"), &given) && Http_ListHas(given, tag))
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

    if (s_http.config.securityPolicy.length > 0)
    {
        answer.fields[1].name = DC_STR("Content-Security-Policy");
        answer.fields[1].value = s_http.config.securityPolicy;
        answer.fieldCount = 2;
    }

    HttpConn_Answer(&client->conn, &answer, file->octets, nowMs);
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

static void httpForward(HttpClient *client, uint64_t nowMs)
{
    HttpMsgRequest request;
    struct am_message *msg;
    uint32_t slot;

    if (client->conn.request.path.length > HTTP_MSG_PATH_MAX || client->conn.request.query.length > HTTP_MSG_PATH_MAX)
    {
        httpAnswerEmpty(client, 414, nowMs);
        return;
    }

    slot = httpLendSlot();

    if (slot == HTTP_ACTOR_NO_SLOT)
    {
        s_http.stats.slotsBusy++;
        httpAnswerEmpty(client, 503, nowMs);
        return;
    }

    msg = Rt_NewMessage(RT_ACTOR_HTTP, s_http.config.handler, HTTP_M_REQUEST);

    if (!msg)
    {
        httpFreeSlot(slot);
        httpAnswerEmpty(client, 503, nowMs);
        return;
    }

    request.tag = (uint32_t)(client - s_http.clients) << 16 | client->generation;
    request.method = (uint8_t)client->conn.request.method;
    request.path = client->conn.request.path;
    request.query = client->conn.request.query;
    request.slot = slot;
    request.isUpgrade = client->isHandshake;
    HttpMsg_PutRequest(msg, &request);

    if (Rt_Send(msg) != DC_OK)
    {
        httpFreeSlot(slot);
        httpAnswerEmpty(client, 503, nowMs);
        return;
    }

    client->slot = slot;
    client->isForwarded = 1;
    s_http.stats.forwarded++;
}

/* A WebSocket's handshake as RFC 6455 §4.2.1 asks it, then the handler's to take. */
static void httpHandshake(HttpClient *client, uint64_t nowMs)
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

    if (s_http.config.handler == 0)
    {
        httpAnswerEmpty(client, 404, nowMs);
        return;
    }

    client->isHandshake = 1;
    httpForward(client, nowMs);
}

/* Where a request goes: a file of the table, the handler, or a refusal. */
static void httpRoute(HttpClient *client, uint64_t nowMs)
{
    const HttpRequest *request = &client->conn.request;
    const HttpFile *file = 0;

    s_http.stats.requests++;

    /* a WebSocket's handshake is its handler's to take, whatever the path */
    if (request->wantsWebSocket && request->method == HTTP_METHOD_GET)
    {
        httpHandshake(client, nowMs);
        return;
    }

    if (request->method != HTTP_METHOD_GET && request->method != HTTP_METHOD_HEAD)
    {
        httpAnswerEmpty(client, 405, nowMs);
        return;
    }

    if (s_http.config.files)
        file = HttpFiles_Find(s_http.config.files, request->path);

    if (file)
        httpAnswerFile(client, file, nowMs);
    else if (s_http.config.handler != 0)
        httpForward(client, nowMs);
    else
        httpAnswerEmpty(client, 404, nowMs);
}

/* Reads what is there, hands out what is whole, sends what it can. */
static void httpTurnClient(HttpClient *client, uint8_t ready, uint64_t nowMs)
{
    const uint8_t *pending;
    uint32_t length;
    uint32_t count;
    uint8_t *space;
    DcStatus status;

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
        if (!client->isForwarded && HttpConn_Next(&client->conn, nowMs))
            httpRoute(client, nowMs);

        pending = HttpConn_Pending(&client->conn, &length);

        if (!pending || Pl_TcpWrite(&client->socket, pending, length, &count) != DC_OK)
            break;

        HttpConn_Sent(&client->conn, count, nowMs);

        if (client->holdsEvent && !HttpConn_HoldsBody(&client->conn))
            httpReleaseEvent(client);

        if (client->slot != HTTP_ACTOR_NO_SLOT && !client->isForwarded && client->conn.state != HTTP_CONN_WRITING)
        {
            httpFreeSlot(client->slot);
            client->slot = HTTP_ACTOR_NO_SLOT;
        }
    }

    if (client->isForwarded && nowMs - client->conn.sinceMs >= HTTP_ACTOR_ANSWER_MS)
    {
        /* the slot stays lent: the handler may still be writing it */
        s_http.stats.answerTimeouts++;
        client->isForwarded = 0;
        client->isHandshake = 0;
        client->slot = HTTP_ACTOR_NO_SLOT;
        httpAnswerEmpty(client, 504, nowMs);
    }

    /* a socket that takes no frame in time holds the slot every socket is sent from */
    if (HttpConn_Expire(&client->conn, nowMs) && client->isSocket)
        s_http.stats.socketsSlow++;

    if (client->conn.state == HTTP_CONN_CLOSED)
        httpCloseClient(client);
}

static void httpAccept(PlSocket *listener, uint64_t nowMs)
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
        client->isHandshake = 0;
        client->isSocket = 0;
        client->holdsEvent = 0;
        HttpConn_Init(&client->conn, nowMs);
        s_http.stats.accepted++;
        s_http.stats.connsOpen++;

        if (s_http.stats.connsOpen > s_http.stats.connsPeak)
            s_http.stats.connsPeak = s_http.stats.connsOpen;
        client = 0;
    }
}

/* A slot lent for the next event while a socket is open and none is out. */
static void httpLendEvent(void)
{
    struct am_message *msg;
    uint32_t slot;

    if (s_http.stats.socketsOpen == 0 || s_http.eventSlot != HTTP_ACTOR_NO_SLOT)
        return;

    slot = httpLendSlot();

    if (slot == HTTP_ACTOR_NO_SLOT)
        return;

    msg = Rt_NewMessage(RT_ACTOR_HTTP, s_http.config.handler, HTTP_M_EVENT_SLOT);

    if (!msg)
    {
        httpFreeSlot(slot);
        return;
    }

    HttpMsg_PutEventSlot(msg, slot);

    if (Rt_Send(msg) != DC_OK)
    {
        httpFreeSlot(slot);
        return;
    }

    s_http.eventSlot = slot;
    s_http.isEventLent = 1;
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
                httpAccept(s_http.polls[i].socket, nowMs);
        }
        else if (s_http.polled[i]->isOpen)
            httpTurnClient(s_http.polled[i], s_http.polls[i].ready, nowMs);
    }

    httpLendEvent();
}

/* A handshake the handler took: the 101, and the connection a socket. */
static void httpOpenSocket(HttpClient *client, uint64_t nowMs)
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
    s_http.stats.upgrades++;
    s_http.stats.socketsOpen++;
    httpTurnClient(client, 0, nowMs);
}

/* The handler's event: one frame, sent to every socket from the slot it is in. */
static void httpOnEvent(struct am_message *msg)
{
    HttpClient *client;
    uint32_t length;
    uint32_t slot;
    uint64_t nowMs = httpNow();
    uint32_t i;

    if (HttpMsg_GetEvent(msg, &slot, &length) != DC_OK || !s_http.isEventLent || slot != s_http.eventSlot)
        return;

    s_http.isEventLent = 0;

    if (length > HTTP_ACTOR_SLOT_BYTES)
        length = 0;

    for (i = 0; i < HTTP_ACTOR_CONN_MAX && length > 0; i++)
    {
        client = &s_http.clients[i];

        if (!client->isOpen || !client->isSocket)
            continue;

        /* one still busy with a control frame, or its 101, has the next */
        if (HttpConn_SendFrame(&client->conn, HTTP_WS_OP_TEXT, s_slots[slot], length, nowMs) != DC_OK)
        {
            s_http.stats.eventsMissed++;
            continue;
        }

        client->holdsEvent = 1;
        s_http.eventHolders++;
        s_http.stats.eventsSent++;
    }

    if (s_http.eventHolders == 0)
    {
        httpFreeSlot(slot);
        s_http.eventSlot = HTTP_ACTOR_NO_SLOT;
        return;
    }

    s_http.slotStates[slot] = HTTP_SLOT_SENDING;

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
    {
        if (s_http.clients[i].isOpen && s_http.clients[i].holdsEvent)
            httpTurnClient(&s_http.clients[i], 0, nowMs);
    }
}

/* A handler's answer: sent from its slot, or, for a connection gone or given up on, the
   slot taken back. */
static void httpOnAnswer(struct am_message *msg)
{
    HttpMsgAnswer answer;
    HttpAnswer head;
    HttpClient *client;
    uint32_t index;
    uint64_t nowMs = httpNow();

    if (HttpMsg_GetAnswer(msg, &answer) != DC_OK || answer.slot >= HTTP_ACTOR_SLOT_COUNT ||
        s_http.slotStates[answer.slot] != HTTP_SLOT_LENT)
        return;

    index = answer.tag >> 16;
    client = 0;

    if (index < HTTP_ACTOR_CONN_MAX)
        client = &s_http.clients[index];

    if (!client || !client->isOpen || client->generation != (uint16_t)answer.tag || !client->isForwarded ||
        client->slot != answer.slot)
    {
        httpFreeSlot(answer.slot);
        return;
    }

    if (client->isHandshake)
    {
        client->isHandshake = 0;

        if (answer.status == 101)
        {
            httpFreeSlot(answer.slot);
            client->slot = HTTP_ACTOR_NO_SLOT;
            client->isForwarded = 0;
            httpOpenSocket(client, nowMs);
            return;
        }
    }
    else if (answer.status == 101)
        answer.status = 500;

    if (answer.length > HTTP_ACTOR_SLOT_BYTES)
        answer.length = 0;

    HttpAnswer_Init(&head, answer.status, 1);
    head.contentLength = answer.length;
    head.contentType = answer.contentType;
    head.cacheControl = answer.cacheControl;

    if (s_http.config.securityPolicy.length > 0)
    {
        head.fields[0].name = DC_STR("Content-Security-Policy");
        head.fields[0].value = s_http.config.securityPolicy;
        head.fieldCount = 1;
    }

    client->isForwarded = 0;
    s_http.slotStates[answer.slot] = HTTP_SLOT_SENDING;

    if (HttpConn_Answer(&client->conn, &head, s_slots[answer.slot], nowMs) != DC_OK)
    {
        httpFreeSlot(answer.slot);
        client->slot = HTTP_ACTOR_NO_SLOT;
        httpCloseClient(client);
        return;
    }

    httpTurnClient(client, 0, nowMs);
}

/* The http actor's part of the overview, on its own thread (stats.h). */
static void httpReport(am_actor_id asker, uint16_t tag)
{
    StatsReport report;

    Stats_Begin(&report, DC_STR("http"), DC_STR("io"));
    Stats_Region(&report, DC_STR("connections"), STATS_REGION_ENTRIES, HTTP_ACTOR_CONN_MAX, s_http.stats.connsOpen,
                 s_http.stats.connsPeak, s_http.stats.refusedFull);
    Stats_Region(&report, DC_STR("body slots"), STATS_REGION_ENTRIES, HTTP_ACTOR_SLOT_COUNT, s_http.stats.slotsLent,
                 s_http.stats.slotsPeak, s_http.stats.slotsBusy);
    Stats_Counter(&report, DC_STR("accepted"), s_http.stats.accepted);
    Stats_Counter(&report, DC_STR("requests"), s_http.stats.requests);
    Stats_Counter(&report, DC_STR("files"), s_http.stats.files);
    Stats_Counter(&report, DC_STR("forwarded"), s_http.stats.forwarded);
    Stats_Counter(&report, DC_STR("answerTimeouts"), s_http.stats.answerTimeouts);
    Stats_Counter(&report, DC_STR("upgrades"), s_http.stats.upgrades);
    Stats_Counter(&report, DC_STR("socketsOpen"), s_http.stats.socketsOpen);
    Stats_Counter(&report, DC_STR("eventsSent"), s_http.stats.eventsSent);
    Stats_Counter(&report, DC_STR("eventsMissed"), s_http.stats.eventsMissed);
    Stats_Counter(&report, DC_STR("socketsSlow"), s_http.stats.socketsSlow);
    Stats_Counter(&report, DC_STR("framesRefused"), s_http.stats.framesRefused);
    Stats_Send(RT_ACTOR_HTTP, asker, tag, &report);
}

static int httpOnMessage(struct am_message *msg)
{
    uint16_t tag;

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

    if (msg->id == HTTP_M_ANSWER && msg->src == s_http.config.handler)
    {
        httpOnAnswer(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == HTTP_M_EVENT && msg->src == s_http.config.handler)
    {
        httpOnEvent(msg);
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
    uint32_t i;

    Dc_memset(&s_http, 0, (uint32_t)sizeof(s_http));
    s_http.config = *config;

    if (s_http.config.listenerCount > HTTP_ACTOR_LISTENER_MAX)
        s_http.config.listenerCount = HTTP_ACTOR_LISTENER_MAX;

    for (i = 0; i < HTTP_ACTOR_CONN_MAX; i++)
        s_http.clients[i].slot = HTTP_ACTOR_NO_SLOT;

    s_http.eventSlot = HTTP_ACTOR_NO_SLOT;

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

uint16_t HttpActor_ListenerPort(uint32_t index)
{
    if (index >= HTTP_ACTOR_LISTENER_MAX)
        return 0;

    return s_http.ports[index];
}

void HttpActor_GetStats(HttpActorStats *stats)
{
    *stats = s_http.stats;
}
