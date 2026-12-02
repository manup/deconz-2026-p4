/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/net/net on a simulated network: the coordinator comes up, a router joins, they
   talk, and every request the network takes ends in exactly one confirm, whatever
   becomes of it. */

#include <string.h>
#include "harness.h"
#include "net.h"
#include "net_save.h"
#include "net_state_db.h"
#include "sim.h"
#include "zdp_spec.h"

#define TEST_CHANNEL 15
#define TEST_PAN_ID 0x4242
#define TEST_COORDINATOR_IEEE 0x00212EFFFF0A0B0Cu
#define TEST_ROUTER_IEEE 0x00212EFFFF0D0E0Fu
#define TEST_EVENT_MAX 256
#define TEST_UP_WITHIN_MS 3000
#define TEST_JOIN_WITHIN_MS 60000
#define TEST_ANSWER_WITHIN_MS 5000
/* a young link has no outgoing cost until the coordinator's first link status, which comes
   nwkLinkStatusPeriod (15 s, and jitter) after its start; a router refuses the route requests
   of a neighbour it has no cost toward (R23.1 3.6.3.5.1), and a restored coordinator, whose
   neighbour table is empty, must discover its routes */
#define TEST_LINK_STATUS_SETTLE_MS 17000

typedef struct Test
{
    SimAir air;
    SimNode coordinator;
    SimDevice router;
    Net net;
    NetConfig config;
    uint32_t nowMs;
    uint32_t eventCount;
    NetEvent events[TEST_EVENT_MAX];
    uint32_t requestsTaken;
    uint32_t confirms;
    uint32_t confirmsByTag[NET_FLOW_CAPACITY + 8];
    int hasRouter;
} Test;

static Test s_test;

static uint32_t testCount(NetEventType type);

static void testSink(void *context, const NetEvent *event)
{
    (void)context;

    if (event->type == NET_EVENT_CONFIRM)
    {
        s_test.confirms++;

        if (event->confirm.tag < NET_FLOW_CAPACITY + 8)
            s_test.confirmsByTag[event->confirm.tag]++;
    }

    if (s_test.eventCount < TEST_EVENT_MAX)
    {
        s_test.events[s_test.eventCount] = *event;
        s_test.eventCount++;
    }
}

static void testSetUp(int withRouter)
{
    memset(&s_test, 0, sizeof(s_test));
    Sim_InitAir(&s_test.air);
    Sim_InitNode(&s_test.coordinator, TEST_COORDINATOR_IEEE);
    Sim_AddNode(&s_test.air, &s_test.coordinator);
    Net_Init(&s_test.net, testSink, 0);

    s_test.config.radio = LoopbackRadio_Seam(&s_test.coordinator.radio);
    s_test.config.channel = TEST_CHANNEL;
    s_test.config.panId = TEST_PAN_ID;
    s_test.config.entropy = Sim_Entropy;
    memset(s_test.config.linkKeySeed, 0x5E, NET_KEY_OCTETS);
    s_test.config.endpointCount = 1;
    s_test.config.endpoints[0].endpoint = 0x01;
    s_test.config.endpoints[0].profileId = 0x0104;
    s_test.config.endpoints[0].deviceId = 0x0005;
    s_test.config.endpoints[0].inputClusterCount = 1;
    s_test.config.endpoints[0].inputClusters[0] = 0x0000;
    s_test.nowMs = 100;
    s_test.hasRouter = withRouter;
}

static void testTurn(void)
{
    Sim_Pump(&s_test.air, s_test.nowMs);
    Sim_Cross(&s_test.air);
    Net_Turn(&s_test.net, s_test.nowMs, 0);

    if (s_test.hasRouter)
        Sim_TurnDevice(&s_test.router, s_test.nowMs);

    s_test.nowMs += SIM_TURN_MS;
}

/* The last event of type, or 0. */
static const NetEvent *testLast(NetEventType type)
{
    uint32_t i = s_test.eventCount;

    while (i > 0)
    {
        i--;

        if (s_test.events[i].type == type)
            return &s_test.events[i];
    }

    return 0;
}

static int testHasState(NetState state)
{
    uint32_t i;

    for (i = 0; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == NET_EVENT_STATE && s_test.events[i].info.state == state)
            return 1;
    }

    return 0;
}

static void testRunUntilState(NetState state, uint32_t withinMs)
{
    uint32_t endMs = s_test.nowMs + withinMs;

    while (s_test.nowMs < endMs && Net_State(&s_test.net) != state)
        testTurn();
}

static void testRunFor(uint32_t ms)
{
    uint32_t endMs = s_test.nowMs + ms;

    while (s_test.nowMs < endMs)
        testTurn();
}

static NetDataRequest testNodeDescRequest(uint16_t tag, uint16_t nwk, uint8_t sequence)
{
    NetDataRequest request;

    memset(&request, 0, sizeof(request));
    request.tag = tag;
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = nwk;
    request.dstEndpoint = 0x00;
    request.srcEndpoint = 0x00;
    request.profileId = ZDP_PROFILE;
    request.clusterId = ZDP_NODE_DESC_REQ;
    request.asdu[0] = sequence;
    request.asdu[1] = (uint8_t)nwk;
    request.asdu[2] = (uint8_t)(nwk >> 8);
    request.asduLength = 3;
    return request;
}

static DcStatus testRequest(const NetDataRequest *request)
{
    DcStatus status;

    status = Net_Request(&s_test.net, request);

    if (status == DC_OK)
        s_test.requestsTaken++;

    return status;
}

/* Every request taken ended in exactly one confirm, and none is left. */
static void testCheckOneConfirmEach(void)
{
    uint32_t i;
    int isOnce = 1;

    for (i = 0; i < NET_FLOW_CAPACITY + 8; i++)
    {
        if (s_test.confirmsByTag[i] > 1)
            isOnce = 0;
    }

    CHECK(s_test.confirms == s_test.requestsTaken, "every request taken was confirmed");
    CHECK(isOnce, "and none twice");
    CHECK(Net_Outstanding(&s_test.net) == 0, "the network holds none afterwards");
}

static void testComesUp(void)
{
    const NetEvent *up;
    const NetEvent *confirm;
    NetDataRequest request;

    testSetUp(0);
    memset(s_test.config.linkKeySeed, 0, NET_KEY_OCTETS);
    CHECK(Net_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_ERR_INVALID,
          "a new network is refused without a link-key seed the caller keeps");
    memset(s_test.config.linkKeySeed, 0x5E, NET_KEY_OCTETS);
    CHECK(Net_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_OK, "the coordinator starts on a simulated radio");
    CHECK(Net_State(&s_test.net) == NET_STATE_STARTING, "and says it is starting");
    CHECK(Net_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_ERR_STATE, "a second start is refused");
    testRunUntilState(NET_STATE_UP, TEST_UP_WITHIN_MS);

    up = testLast(NET_EVENT_STATE);
    CHECK(up && up->info.state == NET_STATE_UP, "the network comes up");
    CHECK(up && up->info.networkAddress == 0x0000, "as the coordinator, 0x0000");
    CHECK(up && up->info.panId == TEST_PAN_ID && up->info.channel == TEST_CHANNEL, "on the PAN and channel it was given");
    CHECK(up && up->info.ieee == TEST_COORDINATOR_IEEE, "with the radio's factory address");
    CHECK(up && up->info.capacity == NET_FLOW_CAPACITY, "and tells its clients how many requests it takes");

    request = testNodeDescRequest(9, 0x0000, 0x01);
    request.srcEndpoint = 0x09;
    request.profileId = 0x0104;
    CHECK(testRequest(&request) == DC_OK, "a request from an endpoint the network does not have is taken");
    testTurn();
    confirm = testLast(NET_EVENT_CONFIRM);
    CHECK(confirm && confirm->confirm.tag == 9 && confirm->confirm.status == NET_CONFIRM_REFUSED,
          "and confirmed as refused by the stack");
    CHECK(confirm && confirm->confirm.stackStatus == ZB_ERR_NOT_FOUND, "which says it has no such endpoint");

    Net_Stop(&s_test.net);
    CHECK(Net_State(&s_test.net) == NET_STATE_STOPPING, "a stop begins at once");
    testRunUntilState(NET_STATE_STOPPED, 1000);
    CHECK(testHasState(NET_STATE_STOPPED), "and ends");
}

static void testWithoutEntropy(void)
{
    testSetUp(0);
    s_test.config.entropy = 0;
    Net_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunFor(1000);
    CHECK(Net_State(&s_test.net) == NET_STATE_FAILED, "a radio of its own and no entropy: the network fails");
    CHECK(testLast(NET_EVENT_STATE)->info.stackStatus == ZB_ERR_UNSUPPORTED, "saying why");
    Net_Stop(&s_test.net);
    testRunUntilState(NET_STATE_STOPPED, 1000);
    CHECK(Net_State(&s_test.net) == NET_STATE_STOPPED, "a failed network still stops");
}

static void testRouterJoinsAndAnswers(void)
{
    const NetEvent *joined;
    const NetEvent *confirm;
    const NetEvent *answer;
    NetDataRequest request;
    uint32_t endMs;

    testSetUp(1);
    Net_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(NET_STATE_UP, TEST_UP_WITHIN_MS);
    CHECK(Net_PermitJoin(&s_test.net, 120) == DC_OK, "joining opens");
    CHECK(Sim_StartRouter(&s_test.router, &s_test.air, TEST_ROUTER_IEEE, TEST_CHANNEL) == DC_OK, "a router starts");

    endMs = s_test.nowMs + TEST_JOIN_WITHIN_MS;

    while (s_test.nowMs < endMs && !testLast(NET_EVENT_JOINED))
        testTurn();

    joined = testLast(NET_EVENT_JOINED);
    CHECK(joined && joined->joined.ieee == TEST_ROUTER_IEEE, "the coordinator hears it join, by its address");
    CHECK(joined && joined->joined.networkAddress == s_test.router.networkAddress && s_test.router.isUp,
          "at the address the router was given");

    if (!joined)
        return;

    testRunFor(2000);
    request = testNodeDescRequest(7, joined->joined.networkAddress, 0x55);
    CHECK(testRequest(&request) == DC_OK, "a ZDP request to it is taken");
    endMs = s_test.nowMs + TEST_ANSWER_WITHIN_MS;

    while (s_test.nowMs < endMs && !testLast(NET_EVENT_INDICATION))
        testTurn();

    testRunFor(500);
    confirm = testLast(NET_EVENT_CONFIRM);
    answer = testLast(NET_EVENT_INDICATION);
    CHECK(confirm && confirm->confirm.tag == 7 && confirm->confirm.status == NET_CONFIRM_SUCCESS,
          "the request is confirmed under the client's tag");
    CHECK(answer && answer->indication.clusterId == ZDP_NODE_DESC_RSP, "the router answers with its node descriptor");
    CHECK(answer && answer->indication.srcAddress == joined->joined.networkAddress, "from its address");
    CHECK(answer && answer->indication.asduLength >= 2 && answer->indication.asdu[0] == 0x55 &&
          answer->indication.asdu[1] == 0x00, "with the request's sequence number and success");
    CHECK(Net_Stats(&s_test.net)->apsSent == 1 && Net_Stats(&s_test.net)->apsDelivered == 1 &&
          Net_Stats(&s_test.net)->apsFailed == 0, "one APS request sent, delivered");
    CHECK(Net_Stats(&s_test.net)->apsReceived == testCount(NET_EVENT_INDICATION) &&
          Net_Stats(&s_test.net)->apsReceived >= 1, "every indication passed on counted");
    testCheckOneConfirmEach();

    /* a device deleted: its own link key forgotten at the trust centre */
    CHECK(Net_Forget(&s_test.net, TEST_ROUTER_IEEE) == DC_OK, "the router's own link key forgotten");
    CHECK(Net_Forget(&s_test.net, 0x00124B0000ABCDEFu) == DC_ERR_NOT_FOUND, "a device it holds no key of: not found");
}

/* Joins the router and waits for it to settle; 0 when it did not join. */
static const NetEvent *testJoinRouter(void)
{
    uint32_t endMs;

    Net_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(NET_STATE_UP, TEST_UP_WITHIN_MS);
    Net_PermitJoin(&s_test.net, 120);
    Sim_StartRouter(&s_test.router, &s_test.air, TEST_ROUTER_IEEE, TEST_CHANNEL);
    endMs = s_test.nowMs + TEST_JOIN_WITHIN_MS;

    while (s_test.nowMs < endMs && !testLast(NET_EVENT_JOINED))
        testTurn();

    testRunFor(2000);
    return testLast(NET_EVENT_JOINED);
}

/* Asks the router for its node descriptor; 1 when it is confirmed and answered. */
static int testRouterAnswers(uint16_t nwk, uint16_t tag, uint8_t sequence)
{
    const NetEvent *confirm;
    const NetEvent *answer;
    NetDataRequest request;
    uint32_t before = s_test.eventCount;
    uint32_t i;
    int isAnswered = 0;
    int isConfirmed = 0;

    request = testNodeDescRequest(tag, nwk, sequence);
    testRequest(&request);
    testRunFor(TEST_ANSWER_WITHIN_MS);

    for (i = before; i < s_test.eventCount; i++)
    {
        confirm = &s_test.events[i];
        answer = &s_test.events[i];

        if (confirm->type == NET_EVENT_CONFIRM && confirm->confirm.tag == tag &&
            confirm->confirm.status == NET_CONFIRM_SUCCESS)
            isConfirmed = 1;

        if (answer->type == NET_EVENT_INDICATION && answer->indication.clusterId == ZDP_NODE_DESC_RSP &&
            answer->indication.asdu[0] == sequence)
            isAnswered = 1;
    }

    return isConfirmed && isAnswered;
}

static uint32_t testCount(NetEventType type)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == type)
            count++;
    }

    return count;
}

/* The proof of the store's job: the coordinator, its link to the router settled,
   stops and comes back from what was written, jumped, and the router, which never stopped,
   goes on talking to it at once and without a rejoin, its frames and the
   coordinator's accepted on both sides. */
static void testRestartKeepsNetwork(void)
{
    static NetSaved captured;
    static NetSaved loaded;
    const NetEvent *joined;
    Security_KeyState live;
    NetInfo first;
    SqlDb *db;

    testSetUp(1);
    joined = testJoinRouter();
    CHECK(joined != 0, "the router joins the first network");

    if (!joined)
        return;

    first = testLast(NET_EVENT_STATE)->info;
    CHECK(testRouterAnswers(joined->joined.networkAddress, 20, 0x61), "and answers it");
    testRunFor(TEST_LINK_STATUS_SETTLE_MS);

    CHECK(Net_Capture(&s_test.net, &captured) == DC_OK, "the running network is captured");
    CHECK(captured.state.pairCount >= 1 && captured.state.keyCount >= 1, "with the router's link key and the network key");
    Sql_Init();
    Sql_Open(":memory:", &db);
    CHECK(NetStateDb_Write(db, 0, &captured) == DC_OK && NetStateDb_Read(db, 0, &loaded) == DC_OK,
          "written to the database and read back");
    Sql_Close(db);
    CHECK(NetSave_Jump(&loaded.state) == DC_OK, "its counters jumped, as the keeper does at a start");

    Net_Stop(&s_test.net);
    testRunUntilState(NET_STATE_STOPPED, 1000);
    testRunFor(3000);

    Net_Init(&s_test.net, testSink, 0);
    s_test.config.saved = &loaded;
    CHECK(Net_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_OK, "a coordinator starts from what was read");
    testRunUntilState(NET_STATE_UP, TEST_UP_WITHIN_MS);
    CHECK(Net_State(&s_test.net) == NET_STATE_UP, "and comes up");
    CHECK(testLast(NET_EVENT_STATE)->info.panId == first.panId &&
          testLast(NET_EVENT_STATE)->info.extendedPanId == first.extendedPanId, "as the same network");
    Net_Counters(&s_test.net, &live);
    CHECK(live.outgoingFrameCounter[0] >= NetSave_RestartPoint(captured.state.keys[0].outgoingFrameCounter),
          "its network key's counter at least the jump and the bank past what was written");

    CHECK(testRouterAnswers(joined->joined.networkAddress, 21, 0x62),
          "at once the router answers the restored coordinator, every frame accepted both ways");
    CHECK(testCount(NET_EVENT_JOINED) == 1 && s_test.router.isUp && !s_test.router.hasFailed,
          "and it never joined again");
    testCheckOneConfirmEach();
}

/* Every network key's counter written by back frames earlier than written says. */
static void testWrittenEarlier(NetSaved *written, uint32_t back)
{
    uint32_t i;

    for (i = 0; i < written->state.keyCount; i++)
        written->state.keys[i].outgoingFrameCounter -= back;
}

/* 1 when a network key's counter ran past the bank beyond written. */
static int testHasPassed(const NetSaved *written)
{
    Security_KeyState live;

    Net_Counters(&s_test.net, &live);
    return NetSave_HasPassed(&written->state, &live);
}

/* The index of tag's confirm among the events, or the count of events when there is none. */
static uint32_t testConfirmAt(uint16_t tag)
{
    uint32_t i;

    for (i = 0; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == NET_EVENT_CONFIRM && s_test.events[i].confirm.tag == tag)
            return i;
    }

    return s_test.eventCount;
}

static const NetEvent *testConfirmOf(uint16_t tag)
{
    if (testConfirmAt(tag) == s_test.eventCount)
        return 0;

    return &s_test.events[testConfirmAt(tag)];
}

/* While the network's state cannot be written, its requests wait, queued, where a
   counter reaches its hold point, and go on, in their order, only once a save catches
   up; one held until its held deadline leaves as held, never sent, so its device is not
   counted as failing. */
static void testHeldForASave(void)
{
    static NetSaved written;
    const NetEvent *joined;
    NetDataRequest request;
    uint32_t sent;
    uint16_t nwk;

    testSetUp(1);
    joined = testJoinRouter();
    CHECK(joined != 0, "the router joins");

    if (!joined)
        return;

    nwk = joined->joined.networkAddress;
    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "the network is captured, as a save writes it");
    Net_Hold(&s_test.net, &written);
    CHECK(testRouterAnswers(nwk, 30, 0x71), "armed, its counters near what was written, a request goes on");
    CHECK(!Net_IsHolding(&s_test.net), "and nothing waits");

    testWrittenEarlier(&written, ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE);
    sent = Net_Stats(&s_test.net)->apsSent;
    request = testNodeDescRequest(31, nwk, 0x72);
    request.isResent = 1;
    CHECK(testRequest(&request) == DC_OK, "at the hold point a request is still taken");
    testRunFor(TEST_ANSWER_WITHIN_MS);
    CHECK(Net_IsHolding(&s_test.net), "but waits, and the network says it holds");
    CHECK(Net_Stats(&s_test.net)->apsSent == sent && Net_Outstanding(&s_test.net) == 1 && !testConfirmOf(31),
          "queued: never handed to the stack, nor confirmed");
    request = testNodeDescRequest(32, nwk, 0x73);
    request.isResent = 1;
    testRequest(&request);
    testRunFor(1000);
    CHECK(Net_Outstanding(&s_test.net) == 2 && Net_Stats(&s_test.net)->requestsHeld == 2, "a second one waits behind it");
    CHECK(!testHasPassed(&written), "held a reserve short of the bank, nothing passed it");

    /* the counter short of the hold point again, as when requests in flight are confirmed: no save */
    testWrittenEarlier(&written, NET_SAVE_STACK_RESERVE - ZB_STATE_COUNTER_BANK);
    testRunFor(1000);
    CHECK(Net_IsHolding(&s_test.net) && Net_Outstanding(&s_test.net) == 2 && Net_Stats(&s_test.net)->apsSent == sent,
          "a hold begun goes on until a save is given");

    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "a save of the network as it runs");
    testWrittenEarlier(&written, ZB_STATE_COUNTER_BANK + 1);
    Net_Hold(&s_test.net, &written);
    CHECK(Net_IsHolding(&s_test.net) && !testHasPassed(&written),
          "one written a bank and a frame behind leaves it held, though a restart's jump still covers it");
    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "a save of the network as it runs");
    testWrittenEarlier(&written, NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK + 1);
    Net_Hold(&s_test.net, &written);
    CHECK(Net_IsHolding(&s_test.net) && testHasPassed(&written),
          "one written the jump, a bank and a frame behind says the counter passed what a restart comes back to");
    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "a save of the network as it runs");
    Net_Hold(&s_test.net, &written);
    CHECK(!Net_IsHolding(&s_test.net), "ends the hold");
    testRunFor(TEST_ANSWER_WITHIN_MS);
    CHECK(testConfirmOf(31) && testConfirmOf(31)->confirm.status == NET_CONFIRM_SUCCESS && testConfirmOf(32) &&
          testConfirmOf(32)->confirm.status == NET_CONFIRM_SUCCESS, "both go out and are confirmed");
    CHECK(testConfirmAt(31) < testConfirmAt(32), "in the order they were taken");

    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "captured once more");
    testWrittenEarlier(&written, ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE);
    request = testNodeDescRequest(33, nwk, 0x74);
    request.isResent = 1;
    testRequest(&request);
    testRunFor(NET_HELD_TIMEOUT_MS - 500);
    CHECK(!testConfirmOf(33), "one held, which its client sends again, waits until its held deadline");
    testRunFor(1000);
    CHECK(testConfirmOf(33) && testConfirmOf(33)->confirm.status == NET_CONFIRM_HELD,
          "and leaves at it as held, long before it would time out");
    CHECK(Net_Stats(&s_test.net)->requestsHeld == 3 && Net_Stats(&s_test.net)->requestsHeldOut == 1 &&
          Net_Stats(&s_test.net)->requestsExpired == 0, "each request held counted once, the one that left so too");
    Net_Hold(&s_test.net, 0);
    CHECK(!Net_IsHolding(&s_test.net), "a hold disarmed ends it");
    testCheckOneConfirmEach();
}

/* A request whose client never sends it again, an answer or a groupcast the client was
   told is done, is not given up at the held deadline: it waits for the network's own,
   and goes out once a save ends the hold in time. */
static void testHeldNotResent(void)
{
    static NetSaved written;
    const NetEvent *joined;
    NetDataRequest request;
    uint16_t nwk;

    testSetUp(1);
    joined = testJoinRouter();
    CHECK(joined != 0, "the router joins");

    if (!joined)
        return;

    nwk = joined->joined.networkAddress;
    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "captured");
    testWrittenEarlier(&written, ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE);
    Net_Hold(&s_test.net, &written);
    request = testNodeDescRequest(34, nwk, 0x75);
    testRequest(&request);
    testRunFor(NET_HELD_TIMEOUT_MS + 2000);
    CHECK(Net_IsHolding(&s_test.net) && !testConfirmOf(34) && Net_Outstanding(&s_test.net) == 1,
          "held past the held deadline, it is still the network's");
    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "a save of the network as it runs");
    Net_Hold(&s_test.net, &written);
    testRunFor(TEST_ANSWER_WITHIN_MS);
    CHECK(testConfirmOf(34) && testConfirmOf(34)->confirm.status == NET_CONFIRM_SUCCESS,
          "the save ends the hold, and it goes out, once");

    testWrittenEarlier(&written, ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE);
    request = testNodeDescRequest(35, nwk, 0x76);
    testRequest(&request);
    testRunFor(NET_REQUEST_TIMEOUT_MS - 500);
    CHECK(!testConfirmOf(35), "one held with no save written waits for the network's deadline");
    testRunFor(1000);
    CHECK(testConfirmOf(35) && testConfirmOf(35)->confirm.status == NET_CONFIRM_HELD &&
              Net_Stats(&s_test.net)->requestsExpired == 0, "and leaves at it as held, never sent: lost");
    testCheckOneConfirmEach();
}

/* Requests held for a save, more than the stack takes at once: the save ends the hold,
   the stack takes what it has room for, and one still queued, marked held, reaches its
   held deadline after the hold has ended. It leaves as held, decided by its mark, not
   by whether the network holds now, so its device does not count it as failed. */
static void testHeldStillQueued(void)
{
    static NetSaved written;
    NetDataRequest request;
    uint32_t heldOut;
    uint32_t queued;
    uint32_t i;
    uint32_t startMs;

    testSetUp(0);
    Net_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(NET_STATE_UP, TEST_UP_WITHIN_MS);
    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "captured");
    testWrittenEarlier(&written, ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE);
    Net_Hold(&s_test.net, &written);
    startMs = s_test.nowMs;

    /* to an address no device has: each stays with the stack while its route is sought */
    for (i = 0; i < ZB_LIMIT_APS_TX + 4; i++)
    {
        request = testNodeDescRequest((uint16_t)(10 + i), 0x1234, (uint8_t)i);
        request.isResent = 1;
        testRequest(&request);
    }

    testRunFor(NET_HELD_TIMEOUT_MS - 1000);
    CHECK(Net_IsHolding(&s_test.net) && Net_Outstanding(&s_test.net) == ZB_LIMIT_APS_TX + 4 &&
              Net_Stats(&s_test.net)->requestsHeld == ZB_LIMIT_APS_TX + 4, "all held");
    CHECK(Net_Capture(&s_test.net, &written) == DC_OK, "a save of the network as it runs");
    Net_Hold(&s_test.net, &written);
    testTurn();
    queued = Net_Outstanding(&s_test.net) - NetFlow_SentCount(&s_test.net.flow);
    CHECK(!Net_IsHolding(&s_test.net) && NetFlow_SentCount(&s_test.net.flow) > 0 && queued > 0,
          "the hold ended: the stack takes what it has room for, the rest still queued");
    heldOut = Net_Stats(&s_test.net)->requestsHeldOut;

    while (s_test.nowMs < startMs + NET_HELD_TIMEOUT_MS + 200)
        testTurn();

    CHECK(Net_Stats(&s_test.net)->requestsHeldOut == heldOut + queued && Net_Stats(&s_test.net)->requestsExpired == 0,
          "at the held deadline, each still queued leaves as held, the hold over");
    CHECK(testLast(NET_EVENT_CONFIRM) && testLast(NET_EVENT_CONFIRM)->confirm.status == NET_CONFIRM_HELD,
          "confirmed as held, which no device counts as a failure");
    testRunFor(NET_REQUEST_TIMEOUT_MS);
    testCheckOneConfirmEach();
}

/* A new network with no channel named scans 11, 15, 20 and 25 and forms on the one
   NetChannel_Choose takes; levels is indexed by channel - 11, as the radio's script. */
static uint8_t testScanAndStart(const int32_t *levels, uint32_t count, int hasEnergyScan)
{
    const NetEvent *state;

    testSetUp(0);
    s_test.config.channel = 0;
    s_test.coordinator.radio.caps.hasEnergyScan = hasEnergyScan;

    if (count != 0)
        LoopbackRadio_ScriptEnergy(&s_test.coordinator.radio, levels, count);

    Net_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(NET_STATE_UP, TEST_UP_WITHIN_MS);
    state = testLast(NET_EVENT_STATE);

    if (!state || state->info.state != NET_STATE_UP)
        return 0;

    return state->info.channel;
}

static void testScan(void)
{
    /* channel:              11   12   13   14   15   16   17   18   19   20   21   22   23   24   25   26 */
    static const int32_t quiet20[16] = { -60, -99, -99, -99, -70, -99, -99, -99, -99, -95, -99, -99, -99, -99, -90, -99 };
    static const int32_t tie11[16] = { -92, -99, -99, -99, -60, -99, -99, -99, -99, -60, -99, -99, -99, -99, -90, -99 };
    const NetEvent *scan;

    CHECK(testScanAndStart(quiet20, 16, 1) == 20,
          "a new network forms on the quietest primary channel, never on a quieter channel that is no candidate");
    CHECK(testHasState(NET_STATE_SCANNING), "after scanning");
    scan = testLast(NET_EVENT_SCAN);
    CHECK(scan && scan->scan.count == 4 && scan->scan.chosenChannel == 20, "the scan reports the four candidates and its choice");
    CHECK(testScanAndStart(tie11, 16, 1) == 25, "within 3 dB 25 is preferred to 11");
    CHECK(testScanAndStart(0, 0, 1) == NET_CHANNEL_DEFAULT, "a scan that measured nothing leaves channel 15");
    CHECK(testScanAndStart(quiet20, 16, 0) == NET_CHANNEL_DEFAULT, "and so does a radio without an energy scan");
    scan = testLast(NET_EVENT_SCAN);
    CHECK(scan && scan->scan.stackStatus == ZB_ERR_UNSUPPORTED, "which the scan says");
}

static void testUnreachable(void)
{
    const NetEvent *confirm;
    NetDataRequest request;

    testSetUp(0);
    Net_Start(&s_test.net, &s_test.config, s_test.nowMs);
    request = testNodeDescRequest(3, 0x1234, 0x01);
    CHECK(testRequest(&request) == DC_OK, "a request before the network is up is taken");
    testRunUntilState(NET_STATE_UP, TEST_UP_WITHIN_MS);
    testRunFor(NET_REQUEST_TIMEOUT_MS + 1000);

    confirm = testLast(NET_EVENT_CONFIRM);
    CHECK(confirm && confirm->confirm.tag == 3, "it is sent once the network is up and confirmed");
    CHECK(confirm && confirm->confirm.status != NET_CONFIRM_SUCCESS, "as failed: no device has the address");
    testCheckOneConfirmEach();
}

static void testFullAndStopped(void)
{
    NetDataRequest request;
    uint32_t i;
    int isTaken = 1;

    testSetUp(0);
    Net_Start(&s_test.net, &s_test.config, s_test.nowMs);

    for (i = 0; i < NET_FLOW_CAPACITY; i++)
    {
        request = testNodeDescRequest((uint16_t)i, 0x2000, (uint8_t)i);

        if (testRequest(&request) != DC_OK)
            isTaken = 0;
    }

    CHECK(isTaken, "the network takes as many requests as it says");
    request = testNodeDescRequest(NET_FLOW_CAPACITY, 0x2000, 0);
    CHECK(Net_Request(&s_test.net, &request) == DC_ERR_NO_SPACE, "and refuses one more");
    CHECK(Net_Stats(&s_test.net)->requestsRefused == 1, "counting it");
    request.asduLength = NET_ASDU_MAX + 1;
    CHECK(Net_Request(&s_test.net, &request) == DC_ERR_INVALID, "an ASDU longer than the limit is refused");

    Net_Stop(&s_test.net);
    CHECK(s_test.confirms == NET_FLOW_CAPACITY && testLast(NET_EVENT_CONFIRM)->confirm.status == NET_CONFIRM_STOPPED,
          "a stop confirms every outstanding request as stopped");
    CHECK(Net_Request(&s_test.net, &request) == DC_ERR_STATE, "a stopping network takes nothing");
    testRunUntilState(NET_STATE_STOPPED, 1000);
    testCheckOneConfirmEach();
}

int main(void)
{
    testComesUp();
    testWithoutEntropy();
    testRouterJoinsAndAnswers();
    testUnreachable();
    testFullAndStopped();
    testRestartKeepsNetwork();
    testHeldForASave();
    testHeldNotResent();
    testHeldStillQueued();
    testScan();
    return Harness_Finish("sim.net");
}
