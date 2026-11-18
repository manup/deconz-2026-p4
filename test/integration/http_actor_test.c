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
   loopback, IPv4 and IPv6, at ports the system picks. A file of the table, 304 for one
   the client has, a HEAD; two requests in one write answered in order; a request
   forwarded to the handler and its answer from the slot; one the handler answers late
   gets 504, its slot taken back when the answer comes; 405 and 404. */

#include <stdio.h>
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

#define TEST_HANDLER RT_ACTOR_TEST_FIRST
#define TEST_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_POLICY "default-src 'self'"

static const uint8_t s_index[] = "<!doctype html><title>t</title>";
static const uint8_t s_module[] = "export const x = 1;\n";
static const HttpFile s_rows[] = {
    {"/index.html", 11, "text/html; charset=utf-8", s_index, sizeof(s_index) - 1, "\"i1\""},
    {"/js/main.js", 11, "text/javascript; charset=utf-8", s_module, sizeof(s_module) - 1, "\"m1\""},
};
static const HttpFiles s_files = {s_rows, 2};

typedef struct Test
{
    struct am_actor handler;
    U_Semaphore started;
    U_Semaphore done;
    int hasFailed;
    uint32_t requests;
} Test;

static Test s_test;
static char s_reply[8192];

static const SupervisorComponent s_components[2] = {
    {"http", RT_ACTOR_HTTP, 2000, 2000},
    {"handler", TEST_HANDLER, 2000, 2000},
};

static void testAnswer(const HttpMsgRequest *request, uint16_t status, const char *body)
{
    HttpMsgAnswer answer;
    struct am_message *msg;
    uint32_t cap;
    uint8_t *slot = HttpActor_Slot(request->slot, &cap);

    memcpy(slot, body, strlen(body));
    answer.tag = request->tag;
    answer.slot = request->slot;
    answer.status = status;
    answer.length = (uint32_t)strlen(body);
    answer.contentType = DC_STR("application/json");
    answer.cacheControl = DC_STR("no-store");
    msg = Rt_NewMessage(TEST_HANDLER, RT_ACTOR_HTTP, HTTP_M_ANSWER);
    HttpMsg_PutAnswer(msg, &answer);
    Rt_Send(msg);
}

static int testOnMessage(struct am_message *msg)
{
    HttpMsgRequest request;
    uint16_t tag;

    if (msg->src == RT_ACTOR_HTTP && msg->id == HTTP_M_REQUEST)
    {
        if (HttpMsg_GetRequest(msg, &request) != DC_OK)
            return AM_CB_STATUS_INVALID;

        s_test.requests++;

        /* late: past the actor's deadline, while the client has its 504 */
        if (DcStr_Equal(request.path, DC_STR("/slow")))
            U_thread_msleep(HTTP_ACTOR_ANSWER_MS + 300);

        if (DcStr_Equal(request.query, DC_STR("q=1")))
            testAnswer(&request, 200, "{\"q\":1}");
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

static int testStart(void)
{
    struct am_message_queue *core;
    struct am_message_queue *queue;
    HttpActorConfig config;

    memset(&config, 0, sizeof(config));
    Pl_AddressParse("127.0.0.1", 9, 0, &config.listeners[0]);
    Pl_AddressParse("::1", 3, 0, &config.listeners[1]);
    config.listenerCount = 2;
    config.files = &s_files;
    config.handler = TEST_HANDLER;
    config.securityPolicy = DC_STR(TEST_POLICY);

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    queue = Rt_CreateQueue(TEST_QUEUE, 32);

    if (!core || !queue || Timer_Init() != DC_OK || HttpActor_Init(&config) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.handler, TEST_HANDLER, testOnMessage);

    if (Rt_RegisterActor(&s_test.handler, TEST_QUEUE) != DC_OK ||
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

static void testFiles(uint16_t port)
{
    PlSocket socket;

    CHECK(testConnect("127.0.0.1", port, &socket), "a connection over IPv4");
    testWrite(&socket, "GET / HTTP/1.1\r\nHost: p4\r\n\r\n");
    CHECK(testRead(&socket, 1) == 1 && strncmp(s_reply, "HTTP/1.1 200 OK\r\n", 17) == 0, "the index");
    CHECK(strstr(s_reply, "Content-Type: text/html; charset=utf-8\r\n") && strstr(s_reply, "ETag: \"i1\"\r\n") &&
              strstr(s_reply, "Cache-Control: no-cache\r\n") && strstr(s_reply, "Content-Security-Policy: " TEST_POLICY "\r\n") &&
              strstr(s_reply, "\r\n\r\n<!doctype html><title>t</title>"),
          "its type, tag, policy and octets");

    testWrite(&socket, "GET /index.html HTTP/1.1\r\nHost: p4\r\nIf-None-Match: \"x\", \"i1\"\r\n\r\n");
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

int main(void)
{
    HttpActorStats stats;
    uint16_t port;

    U_thread_semaphore_init(&s_test.started, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    CHECK(testStart(), "the runtime, the http actor and the handler start");
    Supervisor_RequestStart();
    U_thread_semaphore_wait(&s_test.started);
    port = HttpActor_ListenerPort(0);
    CHECK(port != 0 && HttpActor_ListenerPort(1) != 0, "both listeners bound, at ports the system picked");

    testFiles(port);
    testForwarded(port);

    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_Shutdown();
    HttpActor_GetStats(&stats);
    DcLog_Shutdown();

    CHECK(!s_test.hasFailed, "the supervisor ends without a failure");
    CHECK(s_test.requests == 3 && stats.forwarded == 3 && stats.answerTimeouts == 1, "three forwarded, one too late");
    CHECK(stats.slotsLent == 0, "every slot back, the late one's too");
    CHECK(stats.accepted == 4 && stats.connsOpen == 0 && stats.listening == 0, "every connection and listener closed");
    return Harness_Finish("http_actor");
}
