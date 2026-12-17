/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The zigbee actor on its own thread, as a supervisor component, with a client actor:
   on a loopback radio and no other device. The network comes up when the supervisor
   starts it, takes the client's requests, confirms a malformed one at once, and
   stops when the supervisor stops it. */

#include "dc_mem.h"
#include "u_threads.h"
#include "harness.h"
#include "dc_log.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "supervisor.h"
#include "zigbee_actor.h"
#include "zigbee_msg.h"
#include "sim.h"

#define TEST_CLIENT RT_ACTOR_TEST_FIRST
#define TEST_CLIENT_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_STATE_MAX 16
#define TEST_JOINING_MAX 4
#define TEST_TAG_BROADCAST 1
#define TEST_TAG_MALFORMED 2

typedef struct Test
{
    struct am_actor client;
    SimNode radio;
    U_Mutex lock;
    U_Semaphore confirmed;
    U_Semaphore done;
    int hasFailed;
    uint32_t stateCount;
    ZigbeeState states[TEST_STATE_MAX];
    ZigbeeInfo up;
    uint32_t confirmCount;
    ZigbeeApsDataConfirm broadcast;
    ZigbeeApsDataConfirm malformed;
    uint32_t joiningCount;
    uint8_t joiningSeconds[TEST_JOINING_MAX];
    uint32_t badMessages;
} Test;

static Test s_test;

static const SupervisorComponent s_components[1] = {
    { "network 0", RT_ACTOR_ZIGBEE0, 3000, 2000 }
};

static void testSendRequests(void)
{
    struct am_message *msg;
    ZigbeeApsDataRequest request;
    ZigbeePermitJoin permit;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = TEST_TAG_BROADCAST;
    request.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request.dstAddress = 0xFFFC;
    request.dstEndpoint = 0xFF;
    request.srcEndpoint = 0x01;
    request.profileId = 0x0104;
    request.clusterId = 0x0006;
    request.asduLength = 3;
    request.asdu[0] = 0x01;
    request.asdu[1] = 0x10;
    request.asdu[2] = 0x02;

    msg = Rt_NewMessage(TEST_CLIENT, RT_ACTOR_ZIGBEE0, ZIGBEE_M_APS_DATA_REQUEST);
    ZigbeeMsg_PutApsDataRequest(msg, &request);
    Rt_Send(msg);

    /* the tag alone: the rest is missing */
    msg = Rt_NewMessage(TEST_CLIENT, RT_ACTOR_ZIGBEE0, ZIGBEE_M_APS_DATA_REQUEST);
    Rt_Api()->msg_put_u32(msg, TEST_TAG_MALFORMED);
    Rt_Send(msg);

    permit.tag = 3;
    permit.seconds = 60;
    msg = Rt_NewMessage(TEST_CLIENT, RT_ACTOR_ZIGBEE0, ZIGBEE_M_PERMIT_JOIN);
    ZigbeeMsg_PutPermitJoin(msg, &permit);
    Rt_Send(msg);
}

static void testOnState(struct am_message *msg)
{
    ZigbeeInfo info;

    if (ZigbeeMsg_GetState(msg, &info) != DC_OK)
    {
        s_test.badMessages++;
        return;
    }

    if (s_test.stateCount < TEST_STATE_MAX)
    {
        s_test.states[s_test.stateCount] = info.state;
        s_test.stateCount++;
    }

    if (info.state == ZIGBEE_STATE_UP)
    {
        s_test.up = info;
        testSendRequests();
    }
}

static void testOnConfirm(struct am_message *msg)
{
    ZigbeeApsDataConfirm confirm;

    if (ZigbeeMsg_GetApsDataConfirm(msg, &confirm) != DC_OK)
    {
        s_test.badMessages++;
        return;
    }

    if (confirm.tag == TEST_TAG_BROADCAST)
        s_test.broadcast = confirm;
    else
        s_test.malformed = confirm;

    s_test.confirmCount++;

    if (s_test.confirmCount == 2)
        U_thread_semaphore_post(&s_test.confirmed);
}

static void testOnJoining(struct am_message *msg)
{
    ZigbeePermitJoining joining;

    if (ZigbeeMsg_GetPermitJoining(msg, &joining) != DC_OK)
    {
        s_test.badMessages++;
        return;
    }

    if (s_test.joiningCount < TEST_JOINING_MAX)
        s_test.joiningSeconds[s_test.joiningCount] = joining.seconds;

    s_test.joiningCount++;
}

static int testOnMessage(struct am_message *msg)
{
    if (msg->src != RT_ACTOR_ZIGBEE0)
        return AM_CB_STATUS_UNSUPPORTED;

    if (msg->id == ZIGBEE_M_STATE)
        testOnState(msg);
    else if (msg->id == ZIGBEE_M_APS_DATA_CONFIRM)
        testOnConfirm(msg);
    else if (msg->id == ZIGBEE_M_PERMIT_JOINING)
        testOnJoining(msg);

    return AM_CB_STATUS_OK;
}

static void testOnDone(int hasFailed)
{
    s_test.hasFailed = hasFailed;
    U_thread_semaphore_post(&s_test.done);

    /* a start that fails ends the supervisor before any confirm: the wait for them ends too */
    if (hasFailed)
        U_thread_semaphore_post(&s_test.confirmed);
}

static int testStart(void)
{
    ZigbeeActorConfig config;
    struct am_message_queue *core;
    struct am_message_queue *client;

    Dc_memset(&config, 0, sizeof(config));
    Sim_InitNode(&s_test.radio, 0x00212EFFFF112233u);
    config.client = TEST_CLIENT;
    config.net.radio = LoopbackRadio_Seam(&s_test.radio.radio);
    config.net.channel = 20;
    config.net.panId = 0x7A7A;
    config.net.entropy = ZigbeeActor_Entropy;
    config.net.endpointCount = 1;
    config.net.endpoints[0].endpoint = 0x01;
    config.net.endpoints[0].profileId = 0x0104;
    config.net.endpoints[0].deviceId = 0x0005;

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    client = Rt_CreateQueue(TEST_CLIENT_QUEUE, 32);

    if (!core || !client || Timer_Init() != DC_OK || ZigbeeActor_Init(&config) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.client, TEST_CLIENT, testOnMessage);

    if (Rt_RegisterActor(&s_test.client, TEST_CLIENT_QUEUE) != DC_OK)
        return 0;

    if (Supervisor_Init(s_components, 1, testOnDone) != DC_OK)
        return 0;

    if (Rt_StartQueueThread("core", core) != DC_OK || Rt_StartQueueThread("client", client) != DC_OK)
        return 0;

    return Supervisor_RequestStart() == DC_OK;
}

int main(void)
{
    static const ZigbeeState expected[] = { ZIGBEE_STATE_STARTING, ZIGBEE_STATE_UP, ZIGBEE_STATE_STOPPING, ZIGBEE_STATE_STOPPED };
    RtStats stats;
    uint32_t i;
    int isSame;

    U_thread_mutex_init(&s_test.lock);
    U_thread_semaphore_init(&s_test.confirmed, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    CHECK(testStart(), "the runtime, the network and the client start");
    U_thread_semaphore_wait(&s_test.confirmed);
    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_GetStats(&stats);
    Rt_Shutdown();
    DcLog_Shutdown();

    isSame = s_test.stateCount == sizeof(expected) / sizeof(expected[0]);

    for (i = 0; isSame && i < s_test.stateCount; i++)
        isSame = s_test.states[i] == expected[i];

    CHECK(isSame, "the client hears the network start, come up, stop and end, in that order");
    CHECK(s_test.up.networkAddress == 0x0000 && s_test.up.panId == 0x7A7A && s_test.up.channel == 20,
          "up as the coordinator on its PAN and channel");
    CHECK(s_test.broadcast.status == ZIGBEE_CONFIRM_SUCCESS, "a broadcast is confirmed as sent");
    CHECK(s_test.malformed.tag == TEST_TAG_MALFORMED && s_test.malformed.status == ZIGBEE_CONFIRM_INVALID,
          "a request that does not decode is confirmed at once, under its tag, as invalid");
    CHECK(s_test.confirmCount == 2, "one confirm per request");
    CHECK(s_test.joiningCount == 2 && s_test.joiningSeconds[0] == 0 && s_test.joiningSeconds[1] == 60,
          "the client is told joining closed as the network comes up, then open for the 60 s it asked");
    CHECK(s_test.badMessages == 0, "every message from the network decodes");
    CHECK(!s_test.hasFailed, "the supervisor ends without a failure");
    CHECK(stats.memoryRefused == 0 && stats.messagesRefused == 0 && stats.sendsFailed == 0,
          "the runtime had room for everything");
    return Harness_Finish("zigbee_actor");
}
