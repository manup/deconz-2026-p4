/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The http actor on its io thread, as the supervisor's first component, with a
   handler of the suite's own as its second; the suite's main thread is the client, on
   loopback, IPv4 and IPv6, at ports the system picks. A file of the site's root, a
   directory the suite writes, 304 for one the client has, a HEAD; two requests in one
   write answered in order; a file written again its new octets and a new tag at once; a
   site's own path and its prefix its handler's though a file of the root has their name;
   a request
   forwarded to the handler and its answer from the slot; one the handler answers late
   gets 504, its slot taken back when the answer comes; 405 and 404. WebSockets: a
   handshake refused for its version, its key or by the handler, one taken; the
   handler's events to two sockets at once, queued ones in order and 64 KiB latest ones
   between; a ping answered, a close given back; a socket dropped mid-frame; one that
   reads nothing holds no other back nor the requests' slots, and is closed with 1008
   once its queue is full. A second site on the same listeners, a handler of its own at
   its path: its socket has its events only, and has them while the first site's handler
   holds the slot lent to it; a socket of another stream its handler named in the 101,
   on the same path, has that stream's events, and the site's own socket none of them.
   Bodies to files: a PUT whose body is longer than a connection holds, its head held for
   the handler, taken into a file after a 100 Continue and asked again with its body in
   the file, octet for octet; one refused before its body, the connection closed; an
   answer sent from a file, 304 for its etag. Slots: six requests at once, the two that
   find every slot lent waiting for one in turn; one that finds none let go in time, 503;
   one that waited long given its handler's whole time all the same. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "u_threads.h"
#include "harness.h"
#include "dc_log.h"
#include "pl.h"
#include "pl_net.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "lifecycle.h"
#include "supervisor.h"
#include "actor/message_rw.h"
#include "http_actor.h"
#include "http_msg.h"
#include "http_conn.h"
#include "http_ws.h"

#define TEST_HANDLER RT_ACTOR_TEST_FIRST
#define TEST_SECOND (RT_ACTOR_TEST_FIRST + 1)   /* the second site's */
#define TEST_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_POLICY "default-src 'self'"
#define TEST_QUEUED_BYTES 1024u
#define TEST_LATEST_BYTES (64u * 1024)          /* a latest event, longer than a piece */
#define TEST_STREAM 1                           /* the second site's other sockets' */
#define TEST_KINDS_STREAM 2                     /* the second site's sockets that may ask for a kind */
#define TEST_KIND 0x01u

#define TEST_ROOT "http_actor_test.root"
#define TEST_INDEX "<!doctype html><title>t</title>"
#define TEST_MODULE "export const x = 1;\n"

typedef struct Test
{
    struct am_actor handler;
    struct am_actor second;
    U_Semaphore started;
    U_Semaphore done;
    int hasFailed;
    uint32_t requests;
    uint32_t events;
    U_Mutex lock;                   /* the two below, the main thread's and the handler's */
    int isHolding;                  /* the handler keeps the event slot lent, as a slow one would */
    int hasHeld;
    uint32_t heldSlot;
    uint32_t secondRequests;
    uint32_t secondEvents;
    uint8_t kindsWanted;            /* the second site's, as the http actor told them; under lock */
    uint32_t kindsTold;
    char paused[8];                 /* the n of each /pause?n= in the order it came; under lock */
    uint32_t parkedCount;
    HttpMsgRequest parked[HTTP_ACTOR_SLOT_COUNT];   /* /park's, answered once TEST_PARK_TIMER expires;
                                                       their tag and slot alone read, the rest gone */
} Test;

#define TEST_PAUSE_MS 300u              /* a /pause's handler's work */
#define TEST_LONG_MS 1000u              /* a /pause/long's */
#define TEST_PARK_MS (HTTP_ACTOR_WAIT_MS + 1000u) /* /park's answers: past a waiting request's 503 */
#define TEST_PARK_SHORT_MS 1500u        /* /park/short's: within their 504, a waiter's slot near its 503 */
#define TEST_PARK_TIMER 1u

#define TEST_LARGE 300000u              /* an answer far longer than a slot */
#define TEST_UPLOAD_BYTES 40000u        /* a body longer than a connection holds */
#define TEST_PART "http_actor_test.part"
#define TEST_SENT "http_actor_test.sent"
#define TEST_SENT_BYTES 10000u
#define TEST_BIG "http_actor_test.big"
#define TEST_BIG_BYTES (8u * 1024 * 1024) /* an answer longer than both ends' socket buffers */
#define TEST_FILE_BYTES_MAX 100000u     /* the most a body to a file may be */

static Test s_test;
static char s_reply[8192];
static uint8_t s_frames[3][TEST_LATEST_BYTES * 3];
static uint32_t s_framesLength[3];
static uint32_t s_framesUsed[3];                /* the last frame handed out, gone at the next read */

static const SupervisorComponent s_components[2] = {
    {"http", RT_ACTOR_HTTP, 2000, 2000},
    {"handler", TEST_HANDLER, 2000, 2000},
};

static void testAnswerOf(am_actor_id handler, const HttpMsgRequest *request, uint16_t status, const char *body,
                         uint8_t stream)
{
    HttpMsgAnswer answer;
    struct am_message *msg;
    uint32_t cap;
    uint8_t *room = HttpStore_Begin(HttpActor_Store(), &cap);

    memcpy(room, body, strlen(body));
    memset(&answer, 0, sizeof(answer));
    answer.tag = request->tag;
    answer.slot = request->slot;
    answer.status = status;
    answer.object = HttpStore_Commit(HttpActor_Store(), (uint32_t)strlen(body), 1);
    answer.contentType = DC_STR("application/json");
    answer.cacheControl = DC_STR("no-store");
    answer.stream = stream;
    msg = Rt_NewMessage(handler, RT_ACTOR_HTTP, HTTP_M_ANSWER);
    HttpMsg_PutAnswer(msg, &answer);
    Rt_Send(msg);
}

/* An answer of TEST_LARGE octets, each its offset times 7, kept in the store whole. */
static void testAnswerLarge(const HttpMsgRequest *request)
{
    HttpMsgAnswer answer;
    struct am_message *msg;
    uint32_t cap;
    uint8_t *room = HttpStore_Begin(HttpActor_Store(), &cap);
    uint32_t i;

    for (i = 0; i < TEST_LARGE && i < cap; i++)
        room[i] = (uint8_t)(i * 7u);

    memset(&answer, 0, sizeof(answer));
    answer.tag = request->tag;
    answer.slot = request->slot;
    answer.status = 200;
    answer.object = HttpStore_Commit(HttpActor_Store(), TEST_LARGE, 1);
    answer.contentType = DC_STR("application/octet-stream");
    answer.cacheControl = DC_STR("no-store");
    answer.stream = HTTP_MSG_STREAM_SITE;
    msg = Rt_NewMessage(TEST_HANDLER, RT_ACTOR_HTTP, HTTP_M_ANSWER);
    HttpMsg_PutAnswer(msg, &answer);
    Rt_Send(msg);
}

static void testAnswerAs(am_actor_id handler, const HttpMsgRequest *request, uint16_t status, const char *body)
{
    testAnswerOf(handler, request, status, body, HTTP_MSG_STREAM_SITE);
}

/* A held body taken into TEST_PART. */
static void testAnswerTake(const HttpMsgRequest *request)
{
    HttpMsgAnswer answer;
    struct am_message *msg;

    memset(&answer, 0, sizeof(answer));
    answer.tag = request->tag;
    answer.slot = request->slot;
    answer.status = HTTP_MSG_TAKE;
    answer.file = DC_STR(TEST_PART);
    msg = Rt_NewMessage(TEST_HANDLER, RT_ACTOR_HTTP, HTTP_M_ANSWER);
    HttpMsg_PutAnswer(msg, &answer);
    Rt_Send(msg);
}

/* The file at path, of length octets, as the answer's body, its etag "f1". */
static void testAnswerFile(const HttpMsgRequest *request, const char *path, uint32_t length)
{
    HttpMsgAnswer answer;
    struct am_message *msg;

    memset(&answer, 0, sizeof(answer));
    answer.tag = request->tag;
    answer.slot = request->slot;
    answer.status = 200;
    answer.contentType = DC_STR("application/octet-stream");
    answer.file = DcStr_Bounded(path, PL_PATH_MAX);
    answer.etag = DC_STR("\"f1\"");
    answer.fileLength = length;
    msg = Rt_NewMessage(TEST_HANDLER, RT_ACTOR_HTTP, HTTP_M_ANSWER);
    HttpMsg_PutAnswer(msg, &answer);
    Rt_Send(msg);
}

static void testAnswer(const HttpMsgRequest *request, uint16_t status, const char *body)
{
    testAnswerAs(TEST_HANDLER, request, status, body);
}

/* The next event kept in the store and sent to the place lent, by turns: one queued,
   {"q":N} of 1 KiB, numbered in order; one latest, {"n":N} of 64 KiB. */
static void testEvent(uint32_t place)
{
    struct am_message *msg;
    uint32_t length;
    uint32_t cap;
    uint8_t *octets;
    uint8_t kind;

    /* paced, as a publisher of a second's stats would be, only faster */
    U_thread_msleep(20);
    s_test.events++;
    octets = HttpStore_Begin(HttpActor_Store(), &cap);

    if (s_test.events % 2 == 1)
    {
        kind = HTTP_MSG_EVENT_QUEUED;
        length = (uint32_t)snprintf((char *)octets, cap, "{\"q\":%u}", (s_test.events + 1) / 2);
        memset(octets + length, ' ', TEST_QUEUED_BYTES - length);
        length = TEST_QUEUED_BYTES;
    }
    else
    {
        kind = HTTP_MSG_EVENT_LATEST;
        length = (uint32_t)snprintf((char *)octets, cap, "{\"n\":%u}", s_test.events / 2);
        memset(octets + length, ' ', TEST_LATEST_BYTES - length);
        length = TEST_LATEST_BYTES;
    }

    msg = Rt_NewMessage(TEST_HANDLER, RT_ACTOR_HTTP, HTTP_M_EVENT);
    HttpMsg_PutEvent(msg, place, HttpStore_Commit(HttpActor_Store(), length, 1), kind, HTTP_MSG_STREAM_SITE, 0);
    Rt_Send(msg);
}

/* The second site's handler: its socket taken, of stream 1 or 2 when its query asks; its
   events by turns {"s":N}, latest ones, and {"k":N}, queued to stream 1; while a socket
   takes its kind, {"d":N} alone, droppable, to stream 2 for the sockets that take it. A
   socket's text "on" gives it the kind, any other none. */
static int testOnSecond(struct am_message *msg)
{
    HttpMsgRequest request;
    struct am_message *event;
    uint32_t length;
    uint32_t slot;
    uint32_t cap;
    uint32_t tag;
    uint8_t *octets;
    uint8_t kinds;
    DcStr text;

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_SOCKET_TEXT && HttpMsg_GetSocketText(msg, &tag, &text) == DC_OK)
    {
        kinds = 0;

        if (DcStr_Equal(text, DC_STR("on")))
            kinds = TEST_KIND;

        event = Rt_NewMessage(TEST_SECOND, RT_ACTOR_HTTP, HTTP_M_SOCKET_KINDS);
        HttpMsg_PutSocketKinds(event, tag, kinds);
        Rt_Send(event);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_KINDS_WANTED && HttpMsg_GetKindsWanted(msg, &kinds) == DC_OK)
    {
        U_thread_mutex_lock(&s_test.lock);
        s_test.kindsWanted = kinds;
        s_test.kindsTold++;
        U_thread_mutex_unlock(&s_test.lock);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_EVENT_READY && HttpMsg_GetEventReady(msg, &slot) == DC_OK)
    {
        U_thread_msleep(20);
        s_test.secondEvents++;
        octets = HttpStore_Begin(HttpActor_Store(), &cap);
        event = Rt_NewMessage(TEST_SECOND, RT_ACTOR_HTTP, HTTP_M_EVENT);
        U_thread_mutex_lock(&s_test.lock);
        kinds = s_test.kindsWanted;
        U_thread_mutex_unlock(&s_test.lock);

        if (kinds & TEST_KIND)
        {
            length = (uint32_t)snprintf((char *)octets, cap, "{\"d\":%u}", s_test.secondEvents);
            HttpMsg_PutEvent(event, slot, HttpStore_Commit(HttpActor_Store(), length, 1), HTTP_MSG_EVENT_DROPPABLE,
                             TEST_KINDS_STREAM, TEST_KIND);
        }
        else if (s_test.secondEvents % 2 == 1)
        {
            length = (uint32_t)snprintf((char *)octets, cap, "{\"s\":%u}", s_test.secondEvents);
            HttpMsg_PutEvent(event, slot, HttpStore_Commit(HttpActor_Store(), length, 1), HTTP_MSG_EVENT_LATEST,
                             HTTP_MSG_STREAM_SITE, 0);
        }
        else
        {
            length = (uint32_t)snprintf((char *)octets, cap, "{\"k\":%u}", s_test.secondEvents);
            HttpMsg_PutEvent(event, slot, HttpStore_Commit(HttpActor_Store(), length, 1), HTTP_MSG_EVENT_QUEUED,
                             TEST_STREAM, 0);
        }

        Rt_Send(event);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_REQUEST && HttpMsg_GetRequest(msg, &request) == DC_OK)
    {
        s_test.secondRequests++;

        if (!request.isUpgrade)
            testAnswerOf(TEST_SECOND, &request, 200, "{\"second\":true}", 0);
        else if (DcStr_Equal(request.query, DC_STR("stream=1")))
            testAnswerOf(TEST_SECOND, &request, 101, "", TEST_STREAM);
        else if (DcStr_Equal(request.query, DC_STR("stream=2")))
            testAnswerOf(TEST_SECOND, &request, 101, "", TEST_KINDS_STREAM);
        else
            testAnswerAs(TEST_SECOND, &request, 101, "");
        return AM_CB_STATUS_OK;
    }

    return AM_CB_STATUS_UNSUPPORTED;
}

static int testOnMessage(struct am_message *msg)
{
    char local[PL_ADDRESS_TEXT_MAX];
    HttpMsgRequest request;
    uint32_t timerId;
    uint32_t slot;
    uint32_t i;
    int isHeld;
    uint16_t tag;

    if (Timer_IsExpired(msg, &timerId))
    {
        for (i = 0; i < s_test.parkedCount; i++)
            testAnswer(&s_test.parked[i], 200, "{\"parked\":true}");

        s_test.parkedCount = 0;
        return AM_CB_STATUS_OK;
    }

    if (msg->id == TIMER_M_START_RSP)
        return AM_CB_STATUS_OK;

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_EVENT_READY)
    {
        if (HttpMsg_GetEventReady(msg, &slot) != DC_OK)
            return AM_CB_STATUS_INVALID;

        U_thread_mutex_lock(&s_test.lock);
        isHeld = s_test.isHolding;

        if (isHeld)
        {
            s_test.heldSlot = slot;
            s_test.hasHeld = 1;
        }

        U_thread_mutex_unlock(&s_test.lock);

        if (!isHeld)
            testEvent(slot);

        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_REQUEST)
    {
        if (HttpMsg_GetRequest(msg, &request) != DC_OK)
            return AM_CB_STATUS_INVALID;

        s_test.requests++;

        /* a slot held, given back before anything else */
        U_thread_mutex_lock(&s_test.lock);
        isHeld = s_test.hasHeld && !s_test.isHolding;
        s_test.hasHeld = s_test.hasHeld && !isHeld;
        slot = s_test.heldSlot;
        U_thread_mutex_unlock(&s_test.lock);

        if (isHeld)
            testEvent(slot);

        /* a body to a file: refused at /upload/no, else taken; then read back from it */
        if (request.isHeld)
        {
            if (DcStr_Equal(request.path, DC_STR("/upload/no")))
                testAnswer(&request, 403, "{\"no\":1}");
            else
                testAnswerTake(&request);
            return AM_CB_STATUS_OK;
        }

        if (request.bodyFile.length > 0)
        {
            static uint8_t body[TEST_UPLOAD_BYTES + 1];
            char text[64];
            uint32_t length = 0;
            int isSame = DcStr_Equal(request.bodyFile, DC_STR(TEST_PART)) &&
                         Pl_ReadFile(TEST_PART, body, sizeof(body), &length) == DC_OK && length == request.bodyLength;

            for (i = 0; isSame && i < length; i++)
                isSame = body[i] == (uint8_t)('a' + i % 26);

            (void)Pl_FileRemove(TEST_PART);
            snprintf(text, sizeof(text), "{\"length\":%u,\"same\":%d}", length, isSame);
            testAnswer(&request, 200, text);
            return AM_CB_STATUS_OK;
        }

        if (DcStr_Equal(request.path, DC_STR("/file")))
        {
            testAnswerFile(&request, TEST_SENT, TEST_SENT_BYTES);
            return AM_CB_STATUS_OK;
        }

        if (DcStr_Equal(request.path, DC_STR("/big")))
        {
            testAnswerFile(&request, TEST_BIG, TEST_BIG_BYTES);
            return AM_CB_STATUS_OK;
        }

        if (request.isUpgrade)
        {
            if (DcStr_Equal(request.path, DC_STR("/events")))
                testAnswer(&request, 101, "");
            else
                testAnswer(&request, 404, "");

            return AM_CB_STATUS_OK;
        }

        /* kept, every slot lent, until the timer the first started expires */
        if ((DcStr_Equal(request.path, DC_STR("/park")) || DcStr_Equal(request.path, DC_STR("/park/short"))) &&
            s_test.parkedCount < HTTP_ACTOR_SLOT_COUNT)
        {
            if (s_test.parkedCount == 0 && DcStr_Equal(request.path, DC_STR("/park")))
                (void)Timer_Start(TEST_HANDLER, TEST_PARK_TIMER, TEST_PARK_MS);
            else if (s_test.parkedCount == 0)
                (void)Timer_Start(TEST_HANDLER, TEST_PARK_TIMER, TEST_PARK_SHORT_MS);

            s_test.parked[s_test.parkedCount] = request;
            s_test.parkedCount++;
            return AM_CB_STATUS_OK;
        }

        if (DcStr_Equal(request.path, DC_STR("/pause/long")))
        {
            U_thread_msleep(TEST_LONG_MS);
            testAnswer(&request, 200, "{\"paused\":true}");
            return AM_CB_STATUS_OK;
        }

        if (DcStr_Equal(request.path, DC_STR("/pause")))
        {
            U_thread_msleep(TEST_PAUSE_MS);
            U_thread_mutex_lock(&s_test.lock);
            i = (uint32_t)strlen(s_test.paused);

            if (request.query.length == 3 && i + 1 < sizeof(s_test.paused))
                s_test.paused[i] = request.query.text[2];

            U_thread_mutex_unlock(&s_test.lock);
            testAnswer(&request, 200, "{\"paused\":true}");
            return AM_CB_STATUS_OK;
        }

        /* late: past the actor's deadline, while the client has its 504 */
        if (DcStr_Equal(request.path, DC_STR("/slow")))
            U_thread_msleep(HTTP_ACTOR_ANSWER_MS + 300);

        if (DcStr_Equal(request.path, DC_STR("/large")))
        {
            testAnswerLarge(&request);
            return AM_CB_STATUS_OK;
        }

        if (DcStr_Equal(request.query, DC_STR("q=1")))
        {
            testAnswer(&request, 200, "{\"q\":1}");
        }
        else if (DcStr_Equal(request.query, DC_STR("local=1")))
        {
            /* the address its client reached, as text */
            if (Pl_AddressText(&request.local, local, sizeof(local)) != DC_OK)
                local[0] = '\0';

            testAnswer(&request, 200, local);
        }
        else
            testAnswer(&request, 200, "{\"stats\":true}");

        return AM_CB_STATUS_OK;
    }

    if (msg->src != RT_ACTOR_SUPERVISOR || Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_UNSUPPORTED;

    if (msg->id == LIFECYCLE_M_START)
    {
        Lifecycle_Report(TEST_HANDLER, tag, LIFECYCLE_STARTED);
        U_thread_semaphore_post(&s_test.started);
    }
    else
        Lifecycle_Report(TEST_HANDLER, tag, LIFECYCLE_STOPPED);

    return AM_CB_STATUS_OK;
}

static void testOnSupervisorDone(int hasFailed)
{
    s_test.hasFailed = hasFailed;
    U_thread_semaphore_post(&s_test.done);
}

static int testTakesFile(uint8_t method, DcStr path);

static int testStart(void)
{
    struct am_message_queue *core;
    struct am_message_queue *queue;
    HttpActorConfig config;

    memset(&config, 0, sizeof(config));
    Pl_AddressParse("127.0.0.1", 9, 0, &config.listeners[0]);
    Pl_AddressParse("::1", 3, 0, &config.listeners[1]);
    config.listenerCount = 2;
    config.siteCount = 2;
    config.sites[0].root = TEST_ROOT;
    config.sites[0].prefix = DC_STR("/api");
    config.sites[0].handler = TEST_HANDLER;
    config.sites[0].securityPolicy = DC_STR(TEST_POLICY);
    config.sites[0].takesFile = testTakesFile;
    config.sites[0].fileBytesMax = TEST_FILE_BYTES_MAX;
    config.sites[1].handler = TEST_SECOND;
    config.sites[1].path = DC_STR("/second");

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    queue = Rt_CreateQueue(TEST_QUEUE, 32);

    if (!core || !queue || Timer_Init() != DC_OK || HttpActor_Init(&config) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.handler, TEST_HANDLER, testOnMessage);
    AM_INIT_ACTOR(&s_test.second, TEST_SECOND, testOnSecond);

    if (Rt_RegisterActor(&s_test.handler, TEST_QUEUE) != DC_OK || Rt_RegisterActor(&s_test.second, TEST_QUEUE) != DC_OK ||
        Supervisor_Init(s_components, 2, testOnSupervisorDone) != DC_OK)
        return 0;

    return Rt_StartQueueThread("core", core) == DC_OK && Rt_StartQueueThread("handler", queue) == DC_OK;
}

static int testWait(PlSocket *socket, uint8_t wants)
{
    PlPoll entry;
    uint32_t ready;

    entry.socket = socket;
    entry.wants = wants;
    entry.ready = 0;
    return Pl_Poll(&entry, 1, 5000, &ready) == DC_OK && ready == 1;
}

static int testConnect(const char *host, uint16_t port, PlSocket *socket)
{
    PlAddress address;

    return Pl_AddressParse(host, (uint32_t)strlen(host), port, &address) == DC_OK &&
           Pl_TcpConnect(socket, &address) == DC_OK && testWait(socket, PL_POLL_WRITE) && Pl_TcpConnected(socket) == DC_OK;
}

static int testWrite(PlSocket *socket, const char *text)
{
    uint32_t length = (uint32_t)strlen(text);
    uint32_t sent;

    while (length > 0)
    {
        if (!testWait(socket, PL_POLL_WRITE) || Pl_TcpWrite(socket, (const uint8_t *)text, length, &sent) != DC_OK)
            return 0;

        text += sent;
        length -= sent;
    }

    return 1;
}

/* Reads until answers whole answers are in s_reply, each by its Content-Length (none
   for a HEAD's), or the peer closes. */
static uint32_t testReadAnswers(PlSocket *socket, uint32_t answers, int isHead)
{
    uint32_t length = 0;
    uint32_t whole = 0;
    uint32_t got;
    const char *at;
    const char *end;
    unsigned long body;

    s_reply[0] = '\0';

    while (whole < answers && length < sizeof(s_reply) - 1 && testWait(socket, PL_POLL_READ))
    {
        if (Pl_TcpRead(socket, (uint8_t *)s_reply + length, sizeof(s_reply) - 1 - length, &got) != DC_OK)
            break;

        length += got;
        s_reply[length] = '\0';
        whole = 0;
        at = s_reply;

        while ((end = strstr(at, "\r\n\r\n")) != 0)
        {
            body = 0;

            if (strstr(at, "Content-Length: ") && strstr(at, "Content-Length: ") < end)
                body = strtoul(strstr(at, "Content-Length: ") + 16, 0, 10);

            if (strncmp(at, "HTTP/1.1 304", 12) == 0 || isHead)
                body = 0;

            if ((uint32_t)(end + 4 + body - s_reply) > length)
                break;

            whole++;
            at = end + 4 + body;
        }
    }

    return whole;
}

static uint32_t testRead(PlSocket *socket, uint32_t answers)
{
    return testReadAnswers(socket, answers, 0);
}

/* A large answer from the store, read whole: 1 when every octet is as written. */
static int testReadLarge(PlSocket *socket)
{
    static uint8_t buffer[TEST_LARGE + 1024];
    uint32_t length = 0;
    uint32_t got;
    const char *end;
    uint32_t head = 0;
    uint32_t i;

    while (length < sizeof(buffer) && testWait(socket, PL_POLL_READ))
    {
        if (Pl_TcpRead(socket, buffer + length, sizeof(buffer) - length, &got) != DC_OK)
            break;

        length += got;

        if (head == 0 && (end = strstr((const char *)buffer, "\r\n\r\n")) != 0 && end < (const char *)buffer + length)
            head = (uint32_t)(end + 4 - (const char *)buffer);

        if (head != 0 && length >= head + TEST_LARGE)
            break;
    }

    if (head == 0 || length != head + TEST_LARGE || strncmp((const char *)buffer, "HTTP/1.1 200 OK\r\n", 17) != 0 ||
        !strstr((const char *)buffer, "Content-Length: 300000\r\n"))
        return 0;

    for (i = 0; i < TEST_LARGE; i++)
    {
        if (buffer[head + i] != (uint8_t)(i * 7u))
            return 0;
    }

    return 1;
}

/* An answer far longer than a slot, from the store in pieces: while its client reads
   nothing, another is answered. */
static void testLargeAnswer(uint16_t port)
{
    HttpActorStats stats;
    PlSocket slow;
    PlSocket other;

    CHECK(testConnect("127.0.0.1", port, &slow) && testConnect("127.0.0.1", port, &other), "two connections");
    testWrite(&slow, "GET /large HTTP/1.1\r\nHost: p4\r\n\r\n");
    U_thread_msleep(300);
    HttpActor_GetStats(&stats);
    CHECK(stats.storePeak >= TEST_LARGE, "300 kB asked for and not read yet, kept whole in the store");
    testWrite(&other, "GET /stats?q=1 HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&other, 1) == 1 && strstr(s_reply, "\r\n\r\n{\"q\":1}"),
          "another client is answered while the first reads nothing");
    CHECK(testReadLarge(&slow), "then the first reads its answer whole, every octet as the handler wrote it");
    Pl_SocketClose(&slow);
    Pl_SocketClose(&other);
}

static int testWriteRootFile(const char *name, const char *text)
{
    char path[PL_PATH_MAX];

    return Pl_PathJoin(path, sizeof(path), TEST_ROOT, name) == DC_OK &&
           Pl_WriteFile(path, (const uint8_t *)text, (uint32_t)strlen(text), 0) == DC_OK;
}

/* The site's root: its index and a module, and files named as the second site's path and
   under the first's prefix, which their handlers take all the same. */
static int testWriteRoot(void)
{
    return Pl_MakeDirs(TEST_ROOT "/js") == DC_OK && Pl_MakeDirs(TEST_ROOT "/api") == DC_OK &&
           testWriteRootFile("index.html", TEST_INDEX) && testWriteRootFile("js/main.js", TEST_MODULE) &&
           testWriteRootFile("api/x.js", "shadowed") && testWriteRootFile("second", "shadowed");
}

/* The ETag of the answer in s_reply into tag; 0 when it has none. */
static int testEtag(char *tag, uint32_t cap)
{
    const char *at = strstr(s_reply, "ETag: ");
    const char *end;

    if (!at)
        return 0;

    at += 6;
    end = strstr(at, "\r\n");

    if (!end || (uint32_t)(end - at) >= cap)
        return 0;

    memcpy(tag, at, (size_t)(end - at));
    tag[end - at] = '\0';
    return 1;
}

static void testFiles(uint16_t port)
{
    char tag[HTTP_ROOT_ETAG_MAX];
    char text[256];
    PlSocket socket;

    CHECK(testWriteRoot(), "a root of the suite's own");
    CHECK(testConnect("127.0.0.1", port, &socket), "a connection over IPv4");
    testWrite(&socket, "GET / HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 OK\r\n", 17) == 0, "the index");
    CHECK(strstr(s_reply, "Content-Type: text/html; charset=utf-8\r\n") && testEtag(tag, sizeof(tag)) &&
              strstr(s_reply, "Cache-Control: no-cache\r\n") && strstr(s_reply, "X-Content-Type-Options: nosniff\r\n") &&
              strstr(s_reply, "Content-Security-Policy: " TEST_POLICY "\r\n") && strstr(s_reply, "\r\n\r\n" TEST_INDEX),
          "its type, tag, policy and octets");

    snprintf(text, sizeof(text), "GET /index.html HTTP/1.1\r\nHost: p4\r\nIf-None-Match: \"x\", %s\r\n\r\n", tag);
    testWrite(&socket, text);
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 304 Not Modified\r\n", 27) == 0 &&
              strstr(s_reply, "Content-Length") == 0,
          "a 304 for a tag the client has, on the same connection");

    testWrite(&socket, "GET /js/main.js HTTP/1.1\r\nHost: p4\r\n\r\nGET / HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 2) == 2, "two requests in one write, two answers");
    CHECK(strstr(s_reply, "export const") && strstr(s_reply, "<!doctype") &&
              strstr(s_reply, "export const") < strstr(s_reply, "<!doctype"),
          "in the order asked");

    testWrite(&socket, "POST / HTTP/1.1\r\nHost: p4\r\nContent-Length: 0\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 405 ", 13) == 0 &&
              strstr(s_reply, "Allow: GET, HEAD\r\n"),
          "405 for another method, with the methods allowed");
    Pl_SocketClose(&socket);

    CHECK(testConnect("::1", HttpActor_ListenerPort(1), &socket), "a connection over IPv6");
    testWrite(&socket, "HEAD /js/main.js HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testReadAnswers(&socket, 1, 1) == 1 && strstr(s_reply, "Content-Length: 20\r\n") && strstr(s_reply, "export") == 0,
          "a HEAD: the length, no body");
    Pl_SocketClose(&socket);
}

/* A file edited while the actor runs, and the paths the handlers take before the root's. */
static void testRootLive(uint16_t port)
{
    char before[HTTP_ROOT_ETAG_MAX];
    char after[HTTP_ROOT_ETAG_MAX];
    char text[256];
    PlSocket socket;

    CHECK(testConnect("127.0.0.1", port, &socket), "a connection for a file edited");
    testWrite(&socket, "GET /js/main.js HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && testEtag(before, sizeof(before)), "the module and its tag");
    CHECK(testWriteRootFile("js/main.js", "export const x = 22;\n"), "the module written again");
    snprintf(text, sizeof(text), "GET /js/main.js HTTP/1.1\r\nHost: p4\r\nIf-None-Match: %s\r\n\r\n", before);
    testWrite(&socket, text);
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 ", 13) == 0 && testEtag(after, sizeof(after)) &&
              strcmp(before, after) != 0 && strstr(s_reply, "\r\n\r\nexport const x = 22;\n"),
          "at once its new octets, a new tag, though the client asked with the old");

    testWrite(&socket, "GET /api/x.js HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strstr(s_reply, "{\"stats\":true}") && !strstr(s_reply, "shadowed"),
          "a path under the site's prefix its handler's, not the root's file");
    testWrite(&socket, "GET /second HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strstr(s_reply, "{\"second\":true}") && !strstr(s_reply, "shadowed"),
          "another site's own path its handler's, not the root's file");
    testWrite(&socket, "GET /apix.js HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strstr(s_reply, "{\"stats\":true}"),
          "a path that only starts like the prefix: no file, so the handler that takes every path");
    Pl_SocketClose(&socket);
}

static char s_expected[64];

static void testForwarded(uint16_t port)
{
    PlSocket socket;
    PlSocket other;

    CHECK(testConnect("127.0.0.1", port, &socket), "a connection for the handler");
    testWrite(&socket, "GET /stats?q=1 HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 OK\r\n", 17) == 0 &&
              strstr(s_reply, "Content-Type: application/json\r\nContent-Length: 7\r\n") &&
              strstr(s_reply, "Cache-Control: no-store\r\n") && strstr(s_reply, "\r\n\r\n{\"q\":1}"),
          "a path not in the table goes to the handler, its query with it, the body from the slot");
    snprintf(s_expected, sizeof(s_expected), "\r\n\r\n127.0.0.1:%u", port);
    testWrite(&socket, "GET /stats?local=1 HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strstr(s_reply, s_expected), "the handler told the address its client reached");

    testWrite(&socket, "GET /slow HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 504 ", 13) == 0, "an answer too late: 504");

    /* while the handler still sleeps on the slow one, its slot lent */
    CHECK(testConnect("127.0.0.1", port, &other), "another connection meanwhile");
    testWrite(&other, "GET /index.html HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&other, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 ", 13) == 0, "files are answered all the same");
    Pl_SocketClose(&other);

    U_thread_msleep(500);
    testWrite(&socket, "GET /stats HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strstr(s_reply, "{\"stats\":true}"), "the next request is answered, not the late one");
    Pl_SocketClose(&socket);
}

/* Six requests, a handler's work each, written one after another: four lend the slots,
   the fifth and the sixth wait and are forwarded in turn as slots are let go. */
static void testSlotsWait(uint16_t port)
{
    PlSocket sockets[6];
    char text[64];
    char paused[sizeof(s_test.paused)];
    uint32_t answered = 0;
    uint32_t i;

    for (i = 0; i < 6; i++)
    {
        CHECK(testConnect("127.0.0.1", port, &sockets[i]), "a connection for a request of the six");
        snprintf(text, sizeof(text), "GET /pause?n=%u HTTP/1.1\r\nHost: p4\r\n\r\n", i + 1);
        testWrite(&sockets[i], text);
        U_thread_msleep(10);
    }

    for (i = 0; i < 6; i++)
    {
        if (testRead(&sockets[i], 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 ", 13) == 0 &&
            strstr(s_reply, "{\"paused\":true}"))
            answered++;

        Pl_SocketClose(&sockets[i]);
    }

    U_thread_mutex_lock(&s_test.lock);
    memcpy(paused, s_test.paused, sizeof(paused));
    U_thread_mutex_unlock(&s_test.lock);
    CHECK(answered == 6, "six requests at once, four slots: every one answered 200, none 503");
    CHECK(strcmp(paused, "123456") == 0, "the two that waited forwarded in the order they came");
}

/* Every slot lent to a handler that answers late: a request that waits HTTP_ACTOR_WAIT_MS
   for one is answered 503; the slots, back with the late answers, serve the next. */
static void testSlotsBusy(uint16_t port)
{
    PlSocket parked[HTTP_ACTOR_SLOT_COUNT];
    PlSocket socket;
    uint64_t sentMs;
    uint64_t waitedMs;
    uint32_t late = 0;
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_SLOT_COUNT; i++)
    {
        CHECK(testConnect("127.0.0.1", port, &parked[i]), "a connection for a request kept at its handler");
        testWrite(&parked[i], "GET /park HTTP/1.1\r\nHost: p4\r\n\r\n");
    }

    U_thread_msleep(200);
    CHECK(testConnect("127.0.0.1", port, &socket), "a connection while every slot is lent");
    sentMs = Pl_MonotonicMs();
    testWrite(&socket, "GET /stats HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 503 ", 13) == 0 &&
              strstr(s_reply, "Retry-After: 1\r\n"),
          "no slot let go in time: 503, Retry-After: 1");
    waitedMs = Pl_MonotonicMs() - sentMs;
    CHECK(waitedMs >= HTTP_ACTOR_WAIT_MS && waitedMs < TEST_PARK_MS, "after it waited HTTP_ACTOR_WAIT_MS");
    Pl_SocketClose(&socket);

    for (i = 0; i < HTTP_ACTOR_SLOT_COUNT; i++)
    {
        if (testRead(&parked[i], 1) == 1 && strncmp(s_reply, "HTTP/1.1 504 ", 13) == 0)
            late++;

        Pl_SocketClose(&parked[i]);
    }

    CHECK(late == HTTP_ACTOR_SLOT_COUNT, "the kept ones answered 504, their slots still lent");

    U_thread_msleep(TEST_PARK_MS - HTTP_ACTOR_WAIT_MS + 800);
    CHECK(testConnect("127.0.0.1", port, &socket), "a connection once the late answers came");
    testWrite(&socket, "GET /stats HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strstr(s_reply, "{\"stats\":true}"), "the slots back: the next is answered");
    Pl_SocketClose(&socket);
}

/* A request that waited for a slot nearly as long as HTTP_ACTOR_WAIT_MS: its handler, taking
   longer than what was left of HTTP_ACTOR_ANSWER_MS since it came, answers in time all the same. */
static void testSlotsWaitLong(uint16_t port)
{
    PlSocket parked[HTTP_ACTOR_SLOT_COUNT];
    PlSocket socket;
    uint32_t answered = 0;
    uint32_t i;

    for (i = 0; i < HTTP_ACTOR_SLOT_COUNT; i++)
    {
        CHECK(testConnect("127.0.0.1", port, &parked[i]), "a connection for a request kept a while");
        testWrite(&parked[i], "GET /park/short HTTP/1.1\r\nHost: p4\r\n\r\n");
    }

    U_thread_msleep(200);
    CHECK(testConnect("127.0.0.1", port, &socket), "a connection while every slot is lent");
    testWrite(&socket, "GET /pause/long HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 ", 13) == 0,
          "a long wait for a slot takes nothing of its handler's time: 200, not 504");
    Pl_SocketClose(&socket);

    for (i = 0; i < HTTP_ACTOR_SLOT_COUNT; i++)
    {
        if (testRead(&parked[i], 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 ", 13) == 0)
            answered++;

        Pl_SocketClose(&parked[i]);
    }

    CHECK(answered == HTTP_ACTOR_SLOT_COUNT, "the kept ones answered in time");
}

static int testWriteOctets(PlSocket *socket, const uint8_t *octets, uint32_t length)
{
    uint32_t sent;

    while (length > 0)
    {
        if (!testWait(socket, PL_POLL_WRITE) || Pl_TcpWrite(socket, octets, length, &sent) != DC_OK)
            return 0;

        octets += sent;
        length -= sent;
    }

    return 1;
}

/* A client's frame, masked, of opcode and payload. */
static int testSendFrame(PlSocket *socket, uint8_t opcode, const uint8_t *payload, uint32_t length)
{
    static const uint8_t mask[4] = {0xa1, 0xb2, 0xc3, 0xd4};
    uint8_t frame[HTTP_WS_HEAD_MAX + HTTP_WS_CONTROL_MAX];
    uint32_t head = HttpWs_WriteHead(frame, sizeof(frame), opcode, 1, length, mask);
    uint32_t i;

    for (i = 0; i < length; i++)
        frame[head + i] = payload[i] ^ mask[i & 3];

    return testWriteOctets(socket, frame, head + length);
}

/* The next whole frame socket's stream has, read as it comes: 1, its head and where its
   payload lies in s_frames[which], and the frame then gone from it at the next call. */
static int testReadFrame(PlSocket *socket, uint32_t which, HttpWsFrame *frame, const uint8_t **payload)
{
    uint8_t *octets = s_frames[which];
    uint32_t got;
    uint32_t i;

    /* the last frame handed out goes */
    for (i = s_framesUsed[which]; i < s_framesLength[which]; i++)
        octets[i - s_framesUsed[which]] = octets[i];

    s_framesLength[which] -= s_framesUsed[which];
    s_framesUsed[which] = 0;

    for (;;)
    {
        if (HttpWs_ParseHead(octets, s_framesLength[which], frame) == HTTP_WS_PARSE_DONE &&
            frame->headLength + frame->payloadLength <= s_framesLength[which])
        {
            *payload = octets + frame->headLength;
            s_framesUsed[which] = frame->headLength + (uint32_t)frame->payloadLength;
            return 1;
        }

        if (s_framesLength[which] == sizeof(s_frames[which]) || !testWait(socket, PL_POLL_READ) ||
            Pl_TcpRead(socket, octets + s_framesLength[which], sizeof(s_frames[which]) - s_framesLength[which], &got) !=
                DC_OK)
            return 0;

        s_framesLength[which] += got;
    }
}

/* A handshake's answer: its head, up to the empty line, read alone. */
static int testReadHead(PlSocket *socket)
{
    uint32_t length = 0;
    uint32_t got;

    s_reply[0] = '\0';

    while (strstr(s_reply, "\r\n\r\n") == 0 && length < sizeof(s_reply) - 1 && testWait(socket, PL_POLL_READ))
    {
        /* one octet at a time, so no frame after the head is taken with it */
        if (Pl_TcpRead(socket, (uint8_t *)s_reply + length, 1, &got) != DC_OK)
            return 0;

        length += got;
        s_reply[length] = '\0';
    }

    return strstr(s_reply, "\r\n\r\n") != 0;
}

static const char s_handshake[] = "GET /events HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                  "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
static const char s_secondHandshake[] = "GET /second HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                        "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";

static const char s_streamHandshake[] = "GET /second?stream=1 HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\n"
                                        "Connection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                                        "Sec-WebSocket-Version: 13\r\n\r\n";

static const char s_kindsHandshake[] = "GET /second?stream=2 HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\n"
                                       "Connection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                                       "Sec-WebSocket-Version: 13\r\n\r\n";

static int testOpenSocketBy(uint16_t port, PlSocket *socket, uint32_t which, const char *handshake)
{
    s_framesLength[which] = 0;
    s_framesUsed[which] = 0;
    return testConnect("127.0.0.1", port, socket) && testWrite(socket, handshake) && testReadHead(socket) &&
           strncmp(s_reply, "HTTP/1.1 101 Switching Protocols\r\n", 34) == 0;
}

static int testOpenSocket(uint16_t port, PlSocket *socket, uint32_t which)
{
    return testOpenSocketBy(port, socket, which, s_handshake);
}

static void testHandshakes(uint16_t port)
{
    PlSocket socket;

    CHECK(testConnect("127.0.0.1", port, &socket), "a connection for the handshakes");
    testWrite(&socket, "GET /events HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 8\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 426 Upgrade Required\r\n", 31) == 0 &&
              strstr(s_reply, "Sec-WebSocket-Version: 13\r\n"),
          "another version: 426, and the one spoken");
    testWrite(&socket, "GET /events HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Key: short\r\nSec-WebSocket-Version: 13\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 400 ", 13) == 0, "a key not of 16 octets: 400");
    testWrite(&socket, "GET /other HTTP/1.1\r\nHost: p4\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 404 ", 13) == 0,
          "one the handler does not take: its status, the connection kept");

    testWrite(&socket, s_handshake);
    CHECK(testReadHead(&socket) && strncmp(s_reply, "HTTP/1.1 101 Switching Protocols\r\n", 34) == 0 &&
              strstr(s_reply, "Upgrade: websocket\r\n") && strstr(s_reply, "Connection: Upgrade\r\n") &&
              strstr(s_reply, "Sec-WebSocket-Accept: s3pPLMBiTxaQ9kYGzzhZRbK+xOo=\r\n"),
          "one taken on the same connection: 101 and the RFC's accept");
    Pl_SocketClose(&socket);
}

/* Frames of socket which until a deadline, each checked: a queued one the next of its
   numbers, a latest one the whole slot. The frames read, 0 on a close or an error. */
static uint32_t testReadEvents(PlSocket *socket, uint32_t which, uint64_t untilMs, uint32_t *queued)
{
    const uint8_t *payload;
    HttpWsFrame frame;
    uint32_t count = 0;
    unsigned number;

    while (Pl_MonotonicMs() < untilMs)
    {
        if (!testReadFrame(socket, which, &frame, &payload) || frame.opcode != HTTP_WS_OP_TEXT)
            return 0;

        if (sscanf((const char *)payload, "{\"q\":%u}", &number) == 1)
        {
            CHECK(frame.payloadLength == TEST_QUEUED_BYTES && (*queued == 0 || number == *queued + 1),
                  "a queued event, the next of its numbers");
            *queued = number;
        }
        else
            CHECK(frame.payloadLength == TEST_LATEST_BYTES && payload[2] == 'n', "a latest event, sent whole in pieces");

        count++;
    }

    return count;
}

static void testSockets(uint16_t port)
{
    static const uint8_t ping[] = {'p', '4'};
    static const uint8_t normal[] = {0x03, 0xe8};
    const uint8_t *payload;
    HttpWsFrame frame;
    PlSocket first;
    PlSocket second;
    PlSocket silent;
    PlSocket request;
    uint32_t queued = 0;
    uint32_t secondQueued = 0;
    uint32_t count;
    int hasPong = 0;
    uint32_t i;

    CHECK(testOpenSocket(port, &first, 0) && testOpenSocket(port, &second, 1), "two sockets");
    CHECK(testReadEvents(&first, 0, Pl_MonotonicMs() + 600, &queued) > 10 && queued > 3, "the first has the events");
    CHECK(testReadEvents(&second, 1, Pl_MonotonicMs() + 200, &secondQueued) > 0, "the second too");

    testSendFrame(&first, HTTP_WS_OP_PING, ping, sizeof(ping));

    for (i = 0; i < 40 && !hasPong && testReadFrame(&first, 0, &frame, &payload); i++)
    {
        hasPong = frame.opcode == HTTP_WS_OP_PONG && frame.payloadLength == 2 && payload[0] == 'p';

        /* the queued ones among them still counted */
        if (frame.opcode == HTTP_WS_OP_TEXT && payload[2] == 'q')
            sscanf((const char *)payload, "{\"q\":%u}", &queued);
    }

    CHECK(hasPong, "a ping answered between the events, with its payload");

    /* the second gone mid-frame: what it held is the others' again */
    Pl_SocketClose(&second);
    CHECK(testReadEvents(&first, 0, Pl_MonotonicMs() + 300, &queued) > 3, "events go on after one socket went");

    /* one that reads nothing: the reader keeps the publisher's pace, requests their slots */
    CHECK(testOpenSocket(port, &silent, 1), "a socket that will read nothing");
    testReadEvents(&first, 0, Pl_MonotonicMs() + 3000, &queued);
    count = testReadEvents(&first, 0, Pl_MonotonicMs() + 1000, &queued);
    CHECK(count >= 25, "the reader still has an event every 20 ms or so, the silent one held");
    CHECK(testConnect("127.0.0.1", port, &request), "a request meanwhile");
    testWrite(&request, "GET /stats HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&request, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 ", 13) == 0, "answered, a slot free for it");
    Pl_SocketClose(&request);

    /* what the silent one was sent, then its close: its queue overflowed */
    for (i = 0; i < 4000 && testReadFrame(&silent, 1, &frame, &payload) && frame.opcode != HTTP_WS_OP_CLOSE; i++)
    {
    }

    CHECK(frame.opcode == HTTP_WS_OP_CLOSE && frame.payloadLength == 2 && payload[0] == 0x03 && payload[1] == 0xf0,
          "the silent one, read at last, closed with 1008");
    Pl_SocketClose(&silent);

    testSendFrame(&first, HTTP_WS_OP_CLOSE, normal, sizeof(normal));

    for (i = 0; i < 400 && testReadFrame(&first, 0, &frame, &payload) && frame.opcode != HTTP_WS_OP_CLOSE; i++)
    {
    }

    CHECK(frame.opcode == HTTP_WS_OP_CLOSE && frame.payloadLength == 2 && payload[0] == 0x03 && payload[1] == 0xe8,
          "a close given back with its code");
    CHECK(!testReadFrame(&first, 0, &frame, &payload), "then the connection closed");
    Pl_SocketClose(&first);
}

static void testHold(int isHolding)
{
    U_thread_mutex_lock(&s_test.lock);
    s_test.isHolding = isHolding;
    U_thread_mutex_unlock(&s_test.lock);
}

static int testHasHeld(void)
{
    int hasHeld;

    U_thread_mutex_lock(&s_test.lock);
    hasHeld = s_test.hasHeld;
    U_thread_mutex_unlock(&s_test.lock);
    return hasHeld;
}

/* The first site's handler holding the slot lent for its next event: the second site's
   handler is lent one all the same, and its socket has its events only. */
static void testSites(uint16_t port)
{
    const uint8_t *payload;
    HttpWsFrame frame;
    PlSocket first;
    PlSocket second;
    PlSocket stream;
    PlSocket request;
    uint32_t count = 0;
    uint32_t streamCount = 0;
    uint32_t i;
    int isOwn = 1;
    int isStreams = 1;
    uint64_t untilMs;

    testHold(1);
    CHECK(testOpenSocket(port, &first, 0), "a socket of the first site");

    for (i = 0; i < 100 && !testHasHeld(); i++)
        U_thread_msleep(10);

    CHECK(testHasHeld(), "its handler holds the slot lent for its next event");

    CHECK(testOpenSocketBy(port, &second, 1, s_secondHandshake), "the second site's socket, on its path");
    untilMs = Pl_MonotonicMs() + 600;

    while (Pl_MonotonicMs() < untilMs && testReadFrame(&second, 1, &frame, &payload))
    {
        isOwn = isOwn && frame.opcode == HTTP_WS_OP_TEXT && payload[2] == 's';
        count++;
    }

    CHECK(count >= 5 && isOwn, "has its own events meanwhile, one every 40 ms or so, and only its own");

    /* a socket of another stream beside it: each has its stream's events alone */
    CHECK(testOpenSocketBy(port, &stream, 2, s_streamHandshake), "a socket of the second site's other stream");
    untilMs = Pl_MonotonicMs() + 600;
    count = 0;

    while (Pl_MonotonicMs() < untilMs && testReadFrame(&stream, 2, &frame, &payload))
    {
        isStreams = isStreams && frame.opcode == HTTP_WS_OP_TEXT && payload[2] == 'k';
        streamCount++;

        if (!testReadFrame(&second, 1, &frame, &payload))
            break;

        isStreams = isStreams && frame.opcode == HTTP_WS_OP_TEXT && payload[2] == 's';
        count++;
    }

    CHECK(streamCount >= 5 && count >= 5 && isStreams,
          "the stream's socket has the queued events of its stream, the site's own the latest ones alone");
    Pl_SocketClose(&stream);
    Pl_SocketClose(&second);

    /* the held slot given back at the handler's next request */
    testHold(0);
    CHECK(testConnect("127.0.0.1", port, &request), "a request to the first site's handler");
    testWrite(&request, "GET /stats HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&request, 1) == 1 && strstr(s_reply, "{\"stats\":true}"), "answered");
    Pl_SocketClose(&request);
    CHECK(testReadFrame(&first, 0, &frame, &payload) && frame.opcode == HTTP_WS_OP_TEXT && payload[2] != 's',
          "and the first site's socket has its handler's events again, none of the second's");
    Pl_SocketClose(&first);
}

static uint8_t testKindsWanted(uint32_t *told)
{
    uint8_t kinds;

    U_thread_mutex_lock(&s_test.lock);
    kinds = s_test.kindsWanted;
    *told = s_test.kindsTold;
    U_thread_mutex_unlock(&s_test.lock);
    return kinds;
}

/* 1 when the kinds told reach kinds within a second. */
static int testKindsBecome(uint8_t kinds)
{
    uint32_t told;
    uint32_t i;

    for (i = 0; i < 100 && testKindsWanted(&told) != kinds; i++)
        U_thread_msleep(10);

    return testKindsWanted(&told) == kinds;
}

/* 1 when nothing comes on socket for ms. */
static int testQuiet(PlSocket *socket, uint32_t ms)
{
    PlPoll entry;
    uint32_t ready = 0;

    entry.socket = socket;
    entry.wants = PL_POLL_READ;
    entry.ready = 0;
    return Pl_Poll(&entry, 1, ms, &ready) == DC_OK && ready == 0;
}

/* Two sockets of the second site's stream 2: neither takes a kind, so none is told and no
   event of it comes; one sends twenty "off" and an "on" in a burst: the first passed at
   once, the rest kept as the latest, "on" passed a moment later; the handler names its
   kind, and is told it is wanted:
   that socket has the droppable events, the other none; it closes, and the handler is told
   none is wanted any more. */
static void testKinds(uint16_t port)
{
    static const uint8_t on[] = {'o', 'n'};
    static const uint8_t off[] = {'o', 'f', 'f'};
    const uint8_t *payload;
    HttpWsFrame frame;
    PlSocket asks;
    PlSocket other;
    uint32_t count = 0;
    uint32_t told = 0;
    uint64_t untilMs;
    int isDropped = 1;
    int isSent = 1;
    uint32_t i;

    CHECK(testOpenSocketBy(port, &asks, 1, s_kindsHandshake) && testOpenSocketBy(port, &other, 2, s_kindsHandshake),
          "two sockets of the stream whose events want a kind");
    CHECK(testQuiet(&asks, 300) && testKindsWanted(&told) == 0 && told == 0, "neither asked: none told, no event");

    for (i = 0; i < 20; i++)
        isSent = isSent && testSendFrame(&asks, HTTP_WS_OP_TEXT, off, sizeof(off));

    CHECK(isSent && testSendFrame(&asks, HTTP_WS_OP_TEXT, on, sizeof(on)), "one sends a burst of texts, \"on\" last");
    CHECK(testKindsBecome(TEST_KIND), "the handler named its kind, and is told it is wanted");
    untilMs = Pl_MonotonicMs() + 400;

    while (Pl_MonotonicMs() < untilMs && testReadFrame(&asks, 1, &frame, &payload))
    {
        isDropped = isDropped && frame.opcode == HTTP_WS_OP_TEXT && payload[2] == 'd';
        count++;
    }

    CHECK(count >= 5 && isDropped, "that socket has the droppable events");
    CHECK(testQuiet(&other, 100), "the other none");

    Pl_SocketClose(&asks);
    CHECK(testKindsBecome(0), "it closed: told none is wanted any more");
    Pl_SocketClose(&other);
}

/* TEST_SENT's answer read whole: 1 when its etag is there and every octet as written. */
static int testReadSent(PlSocket *socket)
{
    static uint8_t buffer[TEST_SENT_BYTES + 1024];
    uint32_t length = 0;
    uint32_t head = 0;
    uint32_t got;
    const char *end;
    uint32_t i;

    memset(buffer, 0, sizeof(buffer));

    while (length < sizeof(buffer) - 1 && testWait(socket, PL_POLL_READ))
    {
        if (Pl_TcpRead(socket, buffer + length, sizeof(buffer) - 1 - length, &got) != DC_OK)
            break;

        length += got;

        if (head == 0 && (end = strstr((const char *)buffer, "\r\n\r\n")) != 0)
            head = (uint32_t)(end + 4 - (const char *)buffer);

        if (head != 0 && length >= head + TEST_SENT_BYTES)
            break;
    }

    if (head == 0 || length != head + TEST_SENT_BYTES || strncmp((const char *)buffer, "HTTP/1.1 200 OK\r\n", 17) != 0 ||
        !strstr((const char *)buffer, "Content-Length: 10000\r\n") || !strstr((const char *)buffer, "ETag: \"f1\""))
        return 0;

    for (i = 0; i < TEST_SENT_BYTES; i++)
    {
        if (buffer[head + i] != (uint8_t)(i * 3u))
            return 0;
    }

    return 1;
}

static int testTakesFile(uint8_t method, DcStr path)
{
    return method == HTTP_METHOD_PUT && DcStr_StartsWith(path, DC_STR("/upload/"));
}

/* 1 when the file at path is gone within a second. */
static int testGone(const char *path)
{
    PlFile file;
    uint32_t i;

    for (i = 0; i < 100; i++)
    {
        if (Pl_FileOpen(&file, path) != DC_OK)
            return 1;

        Pl_FileClose(&file);
        U_thread_msleep(10);
    }

    return 0;
}

/* TEST_BIG written, in pieces. */
static int testWriteBig(void)
{
    static uint8_t piece[64 * 1024];
    PlFile file;
    uint32_t i;
    int isWritten;

    (void)Pl_FileRemove(TEST_BIG);

    if (Pl_FileCreate(&file, TEST_BIG) != DC_OK)
        return 0;

    for (i = 0, isWritten = 1; isWritten && i < TEST_BIG_BYTES / sizeof(piece); i++)
        isWritten = Pl_FileWrite(&file, piece, sizeof(piece)) == DC_OK;

    Pl_FileClose(&file);
    return isWritten;
}

/* Bodies cut off and answers given up on: a body longer than the site takes refused before
   it is read; one whose connection goes in the middle of it, its file removed; an answer
   from a file whose client goes before its end. The files' closing is told at the end, by
   the stats. */
static void testUploadsBroken(uint16_t port)
{
    static char half[TEST_UPLOAD_BYTES / 2 + 1];
    char head[256];
    PlSocket socket;
    uint32_t i;

    CHECK(testConnect("127.0.0.1", port, &socket), "a connection for a body past the site's most");
    testWrite(&socket, "PUT /upload/a HTTP/1.1\r\nHost: p4\r\nContent-Length: 4294967297\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 413 ", 13) == 0 &&
              strstr(s_reply, "Connection: close") != 0,
          "a length past 4 GiB, which 32 bits would cut short, refused 413 before its handler sees it");
    Pl_SocketClose(&socket);

    for (i = 0; i < TEST_UPLOAD_BYTES / 2; i++)
        half[i] = (char)('a' + i % 26);
    CHECK(testConnect("127.0.0.1", port, &socket), "a connection to be cut off in its body");
    snprintf(head, sizeof(head), "PUT /upload/a HTTP/1.1\r\nHost: p4\r\nExpect: 100-continue\r\nContent-Length: %u\r\n\r\n",
             TEST_UPLOAD_BYTES);
    testWrite(&socket, head);
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 100 Continue\r\n\r\n", 25) == 0, "taken");
    testWrite(&socket, half);
    U_thread_msleep(100);
    Pl_SocketClose(&socket);
    CHECK(testGone(TEST_PART), "half its body sent, the connection gone: its file removed");

    CHECK(testWriteBig(), "a file far longer than a socket holds");
    CHECK(testConnect("127.0.0.1", port, &socket), "a connection to give up on an answer");
    testWrite(&socket, "GET /big HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testWait(&socket, PL_POLL_READ), "its answer begun");
    Pl_SocketClose(&socket);
    U_thread_msleep(100);
    (void)Pl_FileRemove(TEST_BIG);
}

static void testUploads(uint16_t port)
{
    static char body[TEST_UPLOAD_BYTES + 1];
    static uint8_t sent[TEST_SENT_BYTES];
    char head[256];
    PlSocket socket;
    uint32_t i;

    for (i = 0; i < TEST_UPLOAD_BYTES; i++)
        body[i] = (char)('a' + i % 26);
    for (i = 0; i < TEST_SENT_BYTES; i++)
        sent[i] = (uint8_t)(i * 3u);
    (void)Pl_FileRemove(TEST_PART);
    CHECK(Pl_WriteFile(TEST_SENT, sent, sizeof(sent), 0) == DC_OK, "a file to send");

    CHECK(testConnect("127.0.0.1", port, &socket), "a connection for uploads");
    snprintf(head, sizeof(head), "PUT /upload/a HTTP/1.1\r\nHost: p4\r\nExpect: 100-continue\r\nContent-Length: %u\r\n\r\n",
             TEST_UPLOAD_BYTES);
    testWrite(&socket, head);
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 100 Continue\r\n\r\n", 25) == 0,
          "a body longer than a connection holds: held, taken, the client asked to go on");
    testWrite(&socket, body);
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 ", 13) == 0 &&
              strstr(s_reply, "{\"length\":40000,\"same\":1}") != 0,
          "the body written to the file the handler named, octet for octet, and the request asked again");

    testWrite(&socket, "GET /file HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testReadSent(&socket), "an answer sent from a file, in pieces, with its etag");
    testWrite(&socket, "GET /file HTTP/1.1\r\nHost: p4\r\nIf-None-Match: \"f1\"\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 304 ", 13) == 0, "304 to a client that has it");
    Pl_SocketClose(&socket);

    CHECK(testConnect("127.0.0.1", port, &socket), "a connection to be refused");
    testWrite(&socket, "PUT /upload/no HTTP/1.1\r\nHost: p4\r\nContent-Length: 30000\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 403 ", 13) == 0 &&
              strstr(s_reply, "Connection: close") != 0,
          "one refused before its body: the answer, the connection closing");
    Pl_SocketClose(&socket);
    CHECK(Pl_FileRemove(TEST_PART) == DC_ERR_NOT_FOUND, "and no file made of it");
}

int main(void)
{
    HttpActorStats stats;
    uint16_t port;

    U_thread_semaphore_init(&s_test.started, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    U_thread_mutex_init(&s_test.lock);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    CHECK(testStart(), "the runtime, the http actor and the handler start");
    Supervisor_RequestStart();
    U_thread_semaphore_wait(&s_test.started);
    port = HttpActor_ListenerPort(0);
    CHECK(port != 0 && HttpActor_ListenerPort(1) != 0, "both listeners bound, at ports the system picked");

    testFiles(port);
    testRootLive(port);
    testForwarded(port);
    testSlotsWait(port);
    testSlotsBusy(port);
    testSlotsWaitLong(port);
    testHandshakes(port);
    testSockets(port);
    testSites(port);
    testKinds(port);
    testLargeAnswer(port);
    testUploads(port);
    testUploadsBroken(port);

    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_Shutdown();
    HttpActor_GetStats(&stats);
    DcLog_Shutdown();

    CHECK(!s_test.hasFailed, "the supervisor ends without a failure");
    CHECK(s_test.requests == 39 && s_test.secondRequests == 5 && stats.forwarded == 44 && stats.answerTimeouts == 5,
          "thirty-three requests and six handshakes forwarded to the first site, five too late; a request and four "
          "handshakes to the second");
    CHECK(stats.slotsWaited == 4 && stats.slotsBusy == 1, "four requests waited for a slot, one of them in vain");
    CHECK(stats.bodiesToFiles == 1 && stats.bodiesBroken == 1 && stats.filesSent == 3,
          "one body to a file, one cut off; three answers from one");
    CHECK(stats.filesOpen == 0, "and every file closed, the answer given up on among them");
    CHECK(stats.upgrades == 9 && stats.socketsOpen == 0, "nine sockets, none open");
    /* of the burst's 21 texts the last is passed (its kind told, above), each other passed or
       replaced: the first passed alone when the actor read it before the rest came, replaced
       when the whole burst came in one read; one of its middle passed when its sends spread
       past HTTP_ACTOR_TEXT_MS */
    if (!(stats.textsPassed >= 1 && stats.textsPassed + stats.textsReplaced == 21))
        fprintf(stderr, "burst: textsPassed %u, textsReplaced %u\n", stats.textsPassed, stats.textsReplaced);

    CHECK(stats.textsPassed >= 1 && stats.textsPassed + stats.textsReplaced == 21,
          "of the burst, the last text passed, each other passed or replaced, none counted twice");
    CHECK(stats.socketsFull == 1 && stats.socketsSlow == 0, "the one that read nothing closed for its queue");
    CHECK(stats.eventsReplaced > 0, "latest events skipped by the slow ones");
    CHECK(stats.eventsSent > 100 && s_test.events > 100, "events sent");
    CHECK(stats.slotsLent == 0, "every slot back, the late one's and the events' too");
    CHECK(stats.accepted == 40 && stats.connsOpen == 0 && stats.listening == 0, "every connection and listener closed");
    CHECK(stats.objectsLive == 0 && stats.storePeak >= TEST_LARGE, "every answer's body let go, the late one's too");
    return Harness_Finish("http_actor");
}
