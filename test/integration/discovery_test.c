/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The discovery actor on its thread, behind the http actor's /description.xml site, both on
   the loopback at ports the system picks, the suite's actor telling the identity as REST
   does; the suite's main thread is the client, its M-SEARCHes sent to the actor's port and
   the NOTIFYs sent to the client's, never to the group. Before the bridge id is known,
   nothing is told and /description.xml is 404; once it is, three NOTIFYs come, once; each
   target is answered apart, ssdp:all with three, others not at all, the address the
   loopback the client is on; /description.xml names the address the client reached. */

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
#include "discovery_actor.h"
#include "discovery_msg.h"

#define TEST_IDENTITY RT_ACTOR_TEST_FIRST
#define TEST_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_BRIDGE_ID 0x00212EFFFF00C5FBu
#define TEST_UUID "4238efb5-566d-481b-a0db-a9e972c9f4c3"
#define TEST_WAIT_MS 300

typedef struct Test
{
    struct am_actor identity;
    U_Semaphore started;
    U_Semaphore done;
    int hasFailed;
    U_Mutex lock;                   /* the two below, the main thread's and the identity's */
    int isKnown;                    /* the bridge id told */
    uint32_t toldKnown;             /* identities told with it */
} Test;

static Test s_test;
static char s_reply[4096];
static PlSocket s_client;               /* the main thread's, M-SEARCHes from it, NOTIFYs to it */

/* the identity last, so its start tells the main thread the others have started */
static const SupervisorComponent s_components[3] = {
    {"http", RT_ACTOR_HTTP, 2000, 2000},
    {"discovery", RT_ACTOR_DISCOVERY, 2000, 2000},
    {"identity", TEST_IDENTITY, 2000, 2000},
};

/* REST's answer: the bridge id once the main thread says it is known, and a uuid */
static void testTell(void)
{
    DiscoveryIdentity identity;
    struct am_message *msg = Rt_NewMessage(TEST_IDENTITY, RT_ACTOR_DISCOVERY, DISCOVERY_M_IDENTITY);

    if (!msg)
        return;

    memset(&identity, 0, sizeof(identity));
    memcpy(identity.name, "Phoscon-GW", 11);
    memcpy(identity.uuid, TEST_UUID, sizeof(TEST_UUID));
    identity.httpPort = HttpActor_ListenerPort(0);
    U_thread_mutex_lock(&s_test.lock);

    if (s_test.isKnown)
    {
        identity.bridgeId = TEST_BRIDGE_ID;
        s_test.toldKnown++;
    }

    U_thread_mutex_unlock(&s_test.lock);
    DiscoveryMsg_PutIdentity(msg, &identity);
    Rt_Send(msg);
}

static int testOnMessage(struct am_message *msg)
{
    uint16_t tag;

    if (msg->src == RT_ACTOR_DISCOVERY && msg->id == DISCOVERY_M_ASK)
    {
        testTell();
        return AM_CB_STATUS_OK;
    }

    if (msg->src != RT_ACTOR_SUPERVISOR || Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_UNSUPPORTED;

    if (msg->id == LIFECYCLE_M_START)
    {
        Lifecycle_Report(TEST_IDENTITY, tag, LIFECYCLE_STARTED);
        U_thread_semaphore_post(&s_test.started);
    }
    else
        Lifecycle_Report(TEST_IDENTITY, tag, LIFECYCLE_STOPPED);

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
    HttpActorConfig http;
    DiscoveryActorConfig discovery;

    memset(&http, 0, sizeof(http));
    Pl_AddressParse("127.0.0.1", 9, 0, &http.listeners[0]);
    http.listenerCount = 1;
    http.siteCount = 1;
    http.sites[0].handler = RT_ACTOR_DISCOVERY;
    http.sites[0].path = DC_STR("/description.xml");
    memset(&discovery, 0, sizeof(discovery));
    discovery.identity = TEST_IDENTITY;
    discovery.hasSsdp = 1;
    Pl_AddressParse("127.0.0.1", 9, 0, &discovery.bind);

    if (Pl_AddressParse("127.0.0.1", 9, 0, &discovery.notifyTo) != DC_OK ||
        Pl_UdpOpen(&s_client, &discovery.notifyTo) != DC_OK || Pl_SocketAddress(&s_client, &discovery.notifyTo) != DC_OK)
        return 0;

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    queue = Rt_CreateQueue(TEST_QUEUE, 32);

    if (!core || !queue || Timer_Init() != DC_OK || HttpActor_Init(&http) != DC_OK ||
        DiscoveryActor_Init(&discovery) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.identity, TEST_IDENTITY, testOnMessage);

    if (Rt_RegisterActor(&s_test.identity, TEST_QUEUE) != DC_OK || Supervisor_Init(s_components, 3, testOnSupervisorDone) != DC_OK)
        return 0;

    return Rt_StartQueueThread("core", core) == DC_OK && Rt_StartQueueThread("identity", queue) == DC_OK;
}

/* the datagrams that come to the client in TEST_WAIT_MS, the last of them in s_reply */
static uint32_t testReceive(void)
{
    PlAddress from;
    PlPoll poll;
    uint32_t ready;
    uint32_t length;
    uint32_t count = 0;

    poll.socket = &s_client;
    poll.wants = PL_POLL_READ;

    while (Pl_Poll(&poll, 1, TEST_WAIT_MS, &ready) == DC_OK && ready == 1)
    {
        if (Pl_UdpReceive(&s_client, (uint8_t *)s_reply, sizeof(s_reply) - 1, &length, &from) != DC_OK)
            break;

        s_reply[length] = '\0';
        count++;
    }

    return count;
}

/* the M-SEARCH for target from the client to the actor: the answers that came in TEST_WAIT_MS,
   the last of them in s_reply */
static uint32_t testSearch(const char *target)
{
    char search[256];
    PlAddress actor;

    snprintf(search, sizeof(search),
             "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s\r\n\r\n", target);
    Pl_AddressParse("127.0.0.1", 9, DiscoveryActor_Port(), &actor);
    Pl_UdpSend(&s_client, &actor, (const uint8_t *)search, (uint32_t)strlen(search));
    return testReceive();
}

/* GET /description.xml from the http actor, the whole answer in s_reply */
static int testDescription(uint16_t port)
{
    static const char request[] = "GET /description.xml HTTP/1.1\r\nHost: p4\r\nConnection: close\r\n\r\n";
    PlAddress address;
    PlSocket socket;
    PlPoll poll;
    uint32_t ready;
    uint32_t length = 0;
    uint32_t got;
    uint32_t sent;

    poll.socket = &socket;
    poll.wants = PL_POLL_WRITE;

    if (Pl_AddressParse("127.0.0.1", 9, port, &address) != DC_OK || Pl_TcpConnect(&socket, &address) != DC_OK ||
        Pl_Poll(&poll, 1, 1000, &ready) != DC_OK || Pl_TcpConnected(&socket) != DC_OK ||
        Pl_TcpWrite(&socket, (const uint8_t *)request, sizeof(request) - 1, &sent) != DC_OK || sent != sizeof(request) - 1)
        return 0;

    poll.wants = PL_POLL_READ;

    while (length < sizeof(s_reply) - 1 && Pl_Poll(&poll, 1, 1000, &ready) == DC_OK && ready == 1 &&
           Pl_TcpRead(&socket, (uint8_t *)s_reply + length, sizeof(s_reply) - 1 - length, &got) == DC_OK)
        length += got;

    s_reply[length] = '\0';
    Pl_SocketClose(&socket);
    return length > 0;
}

/* until the identity actor has told the bridge id and the actor has had it */
static int testWaitKnown(void)
{
    uint32_t told = 0;
    uint32_t waited;

    U_thread_mutex_lock(&s_test.lock);
    s_test.isKnown = 1;
    U_thread_mutex_unlock(&s_test.lock);

    for (waited = 0; waited < 3000 && told == 0; waited += 20)
    {
        U_thread_msleep(20);
        U_thread_mutex_lock(&s_test.lock);
        told = s_test.toldKnown;
        U_thread_mutex_unlock(&s_test.lock);
    }

    U_thread_msleep(100);
    return told > 0;
}

int main(void)
{
    char expected[128];
    DiscoveryActorStats stats;
    uint16_t port;

    U_thread_semaphore_init(&s_test.started, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    U_thread_mutex_init(&s_test.lock);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    CHECK(testStart(), "the runtime, the http and discovery actors and the identity start");
    Supervisor_RequestStart();
    U_thread_semaphore_wait(&s_test.started);
    port = HttpActor_ListenerPort(0);
    CHECK(port != 0 && DiscoveryActor_Port() != 0, "the listener and the SSDP socket bound, at ports the system picked");

    CHECK(testSearch("upnp:rootdevice") == 0, "no bridge id yet: no answer, no NOTIFY");
    CHECK(testDescription(port) && strncmp(s_reply, "HTTP/1.1 404 ", 13) == 0, "nor a description, 404");

    CHECK(testWaitKnown(), "the bridge id told at an ask");
    snprintf(expected, sizeof(expected), ":%u/description.xml\r\n", port);
    CHECK(testReceive() == 3 && strncmp(s_reply, "NOTIFY * HTTP/1.1\r\n", 19) == 0 && strstr(s_reply, expected) &&
              strstr(s_reply, "\r\nNT: urn:schemas-upnp-org:device:basic:1\r\n"),
          "three NOTIFYs once it is known, basic:1's last, at the address the system sends to the group from");
    U_thread_msleep(DISCOVERY_ACTOR_ASK_MS);
    CHECK(testReceive() == 0, "and none an ask period later: the next come the NOTIFY period after");
    snprintf(expected, sizeof(expected), "\r\nLOCATION: http://127.0.0.1:%u/description.xml\r\n", port);
    CHECK(testSearch("upnp:rootdevice") == 1 && strncmp(s_reply, "HTTP/1.1 200 OK\r\n", 17) == 0 &&
              strstr(s_reply, expected) && strstr(s_reply, "\r\nGWID.phoscon.de: 00212EFFFF00C5FB\r\n") &&
              strstr(s_reply, "\r\nST: upnp:rootdevice\r\nUSN: uuid:" TEST_UUID "::upnp:rootdevice\r\n\r\n"),
          "upnp:rootdevice answered once, the loopback's address, the uuid made of the bridge id");
    CHECK(testSearch("ssdp:all") == 3 && strstr(s_reply, "\r\nST: urn:schemas-upnp-org:device:basic:1\r\n"),
          "ssdp:all with three answers, basic:1's last");
    CHECK(testSearch("urn:schemas-upnp-org:device:MediaRenderer:1") == 0 &&
              testSearch("urn:schemas-upnp-org:device:Basic:1") == 0,
          "another target none, Basic:1 in capitals neither");

    snprintf(expected, sizeof(expected), "<URLBase>http://127.0.0.1:%u/</URLBase>", port);
    CHECK(testDescription(port) && strncmp(s_reply, "HTTP/1.1 200 OK\r\n", 17) == 0 &&
              strstr(s_reply, "Content-Type: application/xml\r\n") && strstr(s_reply, expected) &&
              strstr(s_reply, "<serialNumber>00212E00C5FB</serialNumber>") &&
              strstr(s_reply, "<UDN>uuid:" TEST_UUID "</UDN>"),
          "the description, the address the client reached (the fallback's too on a host with only the loopback)");

    Pl_SocketClose(&s_client);
    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_Shutdown();
    DiscoveryActor_GetStats(&stats);
    DcLog_Shutdown();

    CHECK(!s_test.hasFailed, "the supervisor ends without a failure");
    CHECK(stats.searches == 2 && stats.answers == 4 && stats.notifies == 3 && stats.sendsFailed == 0 &&
              stats.descriptions == 1,
          "two searches answered with four datagrams, three NOTIFYs, one description");
    return Harness_Finish("discovery");
}
