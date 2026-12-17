/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/net on a simulated network: the coordinator comes up, a router joins, they
   talk, and every request the network takes ends in exactly one confirm, whatever
   becomes of it. */

#include "dc_mem.h"
#include "harness.h"
#include "zigbee.h"
#include "zigbee_save.h"
#include "zigbee_state_db.h"
#include "nwk_permit.h"
#include "zb_core.h"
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
    Zigbee net;
    ZigbeeConfig config;
    uint32_t nowMs;
    uint32_t eventCount;
    ZigbeeEvent events[TEST_EVENT_MAX];
    uint32_t requestsTaken;
    uint32_t confirms;
    uint32_t confirmsByTag[ZIGBEE_REQUESTS_CAPACITY + 8];
    int hasRouter;
} Test;

static Test s_test;

static uint32_t testCount(ZigbeeEventType type);

static void testSink(void *context, const ZigbeeEvent *event)
{
    (void)context;

    if (event->type == ZIGBEE_EVENT_APS_DATA_CONFIRM)
    {
        s_test.confirms++;

        if (event->confirm.tag < ZIGBEE_REQUESTS_CAPACITY + 8)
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
    Dc_memset(&s_test, 0, sizeof(s_test));
    Sim_InitAir(&s_test.air);
    Sim_InitNode(&s_test.coordinator, TEST_COORDINATOR_IEEE);
    Sim_AddNode(&s_test.air, &s_test.coordinator);
    Zigbee_Init(&s_test.net, testSink, 0);

    s_test.config.radio = LoopbackRadio_Seam(&s_test.coordinator.radio);
    s_test.config.channel = TEST_CHANNEL;
    s_test.config.panId = TEST_PAN_ID;
    s_test.config.entropy = Sim_Entropy;
    Dc_memset(s_test.config.linkKeySeed, 0x5E, ZIGBEE_KEY_OCTETS);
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
    Zigbee_Turn(&s_test.net, s_test.nowMs, 0);

    if (s_test.hasRouter)
        Sim_TurnDevice(&s_test.router, s_test.nowMs);

    s_test.nowMs += SIM_TURN_MS;
}

/* The last event of type, or 0. */
static const ZigbeeEvent *testLast(ZigbeeEventType type)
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

static int testHasState(ZigbeeState state)
{
    uint32_t i;

    for (i = 0; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == ZIGBEE_EVENT_STATE && s_test.events[i].info.state == state)
            return 1;
    }

    return 0;
}

static void testRunUntilState(ZigbeeState state, uint32_t withinMs)
{
    uint32_t endMs = s_test.nowMs + withinMs;

    while (s_test.nowMs < endMs && Zigbee_State(&s_test.net) != state)
        testTurn();
}

static void testRunFor(uint32_t ms)
{
    uint32_t endMs = s_test.nowMs + ms;

    while (s_test.nowMs < endMs)
        testTurn();
}

static ZigbeeApsDataRequest testNodeDescRequest(uint16_t tag, uint16_t nwk, uint8_t sequence)
{
    ZigbeeApsDataRequest request;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = tag;
    request.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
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

static DcStatus testRequest(const ZigbeeApsDataRequest *request)
{
    DcStatus status;

    status = Zigbee_ApsDataRequest(&s_test.net, request);

    if (status == DC_OK)
        s_test.requestsTaken++;

    return status;
}

/* Every request taken ended in exactly one confirm, and none is left. */
static void testCheckOneConfirmEach(void)
{
    uint32_t i;
    int isOnce = 1;

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY + 8; i++)
    {
        if (s_test.confirmsByTag[i] > 1)
            isOnce = 0;
    }

    CHECK(s_test.confirms == s_test.requestsTaken, "every request taken was confirmed");
    CHECK(isOnce, "and none twice");
    CHECK(Zigbee_Outstanding(&s_test.net) == 0, "the network holds none afterwards");
}

static void testComesUp(void)
{
    const ZigbeeEvent *up;
    const ZigbeeEvent *confirm;
    ZigbeeApsDataRequest request;

    testSetUp(0);
    Dc_memset(s_test.config.linkKeySeed, 0, ZIGBEE_KEY_OCTETS);
    CHECK(Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_ERR_INVALID,
          "a new network is refused without a link-key seed the caller keeps");
    Dc_memset(s_test.config.linkKeySeed, 0x5E, ZIGBEE_KEY_OCTETS);
    CHECK(Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_OK, "the coordinator starts on a simulated radio");
    CHECK(Zigbee_State(&s_test.net) == ZIGBEE_STATE_STARTING, "and says it is starting");
    CHECK(Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_ERR_STATE, "a second start is refused");
    testRunUntilState(ZIGBEE_STATE_UP, TEST_UP_WITHIN_MS);

    up = testLast(ZIGBEE_EVENT_STATE);
    CHECK(up && up->info.state == ZIGBEE_STATE_UP, "the network comes up");
    CHECK(up && up->info.networkAddress == 0x0000, "as the coordinator, 0x0000");
    CHECK(up && up->info.panId == TEST_PAN_ID && up->info.channel == TEST_CHANNEL, "on the PAN and channel it was given");
    CHECK(up && up->info.ieee == TEST_COORDINATOR_IEEE, "with the radio's factory address");
    CHECK(up && up->info.capacity == ZIGBEE_REQUESTS_CAPACITY, "and tells its clients how many requests it takes");

    request = testNodeDescRequest(9, 0x0000, 0x01);
    request.srcEndpoint = 0x09;
    request.profileId = 0x0104;
    CHECK(testRequest(&request) == DC_OK, "a request from an endpoint the network does not have is taken");
    testTurn();
    confirm = testLast(ZIGBEE_EVENT_APS_DATA_CONFIRM);
    CHECK(confirm && confirm->confirm.tag == 9 && confirm->confirm.status == ZIGBEE_CONFIRM_REFUSED,
          "and confirmed as refused by the stack");
    CHECK(confirm && confirm->confirm.stackStatus == ZB_ERR_NOT_FOUND, "which says it has no such endpoint");

    Zigbee_Stop(&s_test.net);
    CHECK(Zigbee_State(&s_test.net) == ZIGBEE_STATE_STOPPING, "a stop begins at once");
    testRunUntilState(ZIGBEE_STATE_STOPPED, 1000);
    CHECK(testHasState(ZIGBEE_STATE_STOPPED), "and ends");
}

static void testWithoutEntropy(void)
{
    testSetUp(0);
    s_test.config.entropy = 0;
    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunFor(1000);
    CHECK(Zigbee_State(&s_test.net) == ZIGBEE_STATE_FAILED, "a radio of its own and no entropy: the network fails");
    CHECK(testLast(ZIGBEE_EVENT_STATE)->info.stackStatus == ZB_ERR_UNSUPPORTED, "saying why");
    Zigbee_Stop(&s_test.net);
    testRunUntilState(ZIGBEE_STATE_STOPPED, 1000);
    CHECK(Zigbee_State(&s_test.net) == ZIGBEE_STATE_STOPPED, "a failed network still stops");
}

static void testRouterJoinsAndAnswers(void)
{
    const ZigbeeEvent *joined;
    const ZigbeeEvent *confirm;
    const ZigbeeEvent *answer;
    ZigbeeApsDataRequest request;
    uint32_t endMs;

    testSetUp(1);
    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(ZIGBEE_STATE_UP, TEST_UP_WITHIN_MS);
    CHECK(Zigbee_PermitJoin(&s_test.net, 120) == DC_OK, "joining opens");
    CHECK(Sim_StartRouter(&s_test.router, &s_test.air, TEST_ROUTER_IEEE, TEST_CHANNEL) == DC_OK, "a router starts");

    endMs = s_test.nowMs + TEST_JOIN_WITHIN_MS;

    while (s_test.nowMs < endMs && !testLast(ZIGBEE_EVENT_DEVICE_ANNCE))
        testTurn();

    joined = testLast(ZIGBEE_EVENT_DEVICE_ANNCE);
    CHECK(joined && joined->joined.ieee == TEST_ROUTER_IEEE, "the coordinator hears it join, by its address");
    CHECK(joined && joined->joined.networkAddress == s_test.router.networkAddress && s_test.router.isUp,
          "at the address the router was given");

    if (!joined)
        return;

    testRunFor(2000);
    request = testNodeDescRequest(7, joined->joined.networkAddress, 0x55);
    CHECK(testRequest(&request) == DC_OK, "a ZDP request to it is taken");
    endMs = s_test.nowMs + TEST_ANSWER_WITHIN_MS;

    while (s_test.nowMs < endMs && !testLast(ZIGBEE_EVENT_APS_DATA_INDICATION))
        testTurn();

    testRunFor(500);
    confirm = testLast(ZIGBEE_EVENT_APS_DATA_CONFIRM);
    answer = testLast(ZIGBEE_EVENT_APS_DATA_INDICATION);
    CHECK(confirm && confirm->confirm.tag == 7 && confirm->confirm.status == ZIGBEE_CONFIRM_SUCCESS,
          "the request is confirmed under the client's tag");
    CHECK(answer && answer->indication.clusterId == ZDP_NODE_DESC_RSP, "the router answers with its node descriptor");
    CHECK(answer && answer->indication.srcAddress == joined->joined.networkAddress, "from its address");
    CHECK(answer && answer->indication.asduLength >= 2 && answer->indication.asdu[0] == 0x55 &&
          answer->indication.asdu[1] == 0x00, "with the request's sequence number and success");
    CHECK(Zigbee_Stats(&s_test.net)->apsSent == 1 && Zigbee_Stats(&s_test.net)->apsDelivered == 1 &&
          Zigbee_Stats(&s_test.net)->apsFailed == 0, "one APS request sent, delivered");
    CHECK(Zigbee_Stats(&s_test.net)->apsReceived == testCount(ZIGBEE_EVENT_APS_DATA_INDICATION) &&
          Zigbee_Stats(&s_test.net)->apsReceived >= 1, "every indication passed on counted");
    testCheckOneConfirmEach();

    /* a device deleted: its own link key forgotten at the trust centre */
    CHECK(Zigbee_ForgetLinkKey(&s_test.net, TEST_ROUTER_IEEE) == DC_OK, "the router's own link key forgotten");
    CHECK(Zigbee_ForgetLinkKey(&s_test.net, 0x00124B0000ABCDEFu) == DC_ERR_NOT_FOUND, "a device it holds no key of: not found");
}

/* Joins the router and waits for it to settle; 0 when it did not join. */
static const ZigbeeEvent *testJoinRouter(void)
{
    uint32_t endMs;

    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(ZIGBEE_STATE_UP, TEST_UP_WITHIN_MS);
    Zigbee_PermitJoin(&s_test.net, 120);
    Sim_StartRouter(&s_test.router, &s_test.air, TEST_ROUTER_IEEE, TEST_CHANNEL);
    endMs = s_test.nowMs + TEST_JOIN_WITHIN_MS;

    while (s_test.nowMs < endMs && !testLast(ZIGBEE_EVENT_DEVICE_ANNCE))
        testTurn();

    testRunFor(2000);
    return testLast(ZIGBEE_EVENT_DEVICE_ANNCE);
}

/* Asks the router for its node descriptor; 1 when it is confirmed and answered. */
static int testRouterAnswers(uint16_t nwk, uint16_t tag, uint8_t sequence)
{
    const ZigbeeEvent *confirm;
    const ZigbeeEvent *answer;
    ZigbeeApsDataRequest request;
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

        if (confirm->type == ZIGBEE_EVENT_APS_DATA_CONFIRM && confirm->confirm.tag == tag &&
            confirm->confirm.status == ZIGBEE_CONFIRM_SUCCESS)
            isConfirmed = 1;

        if (answer->type == ZIGBEE_EVENT_APS_DATA_INDICATION && answer->indication.clusterId == ZDP_NODE_DESC_RSP &&
            answer->indication.asdu[0] == sequence)
            isAnswered = 1;
    }

    return isConfirmed && isAnswered;
}

static uint32_t testCount(ZigbeeEventType type)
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
    static ZigbeeSaved captured;
    static ZigbeeSaved loaded;
    static ZigbeeSaved restored;
    const ZigbeeEvent *joined;
    ZigbeeInfo first;
    SqlDb *db;

    testSetUp(1);
    joined = testJoinRouter();
    CHECK(joined != 0, "the router joins the first network");

    if (!joined)
        return;

    first = testLast(ZIGBEE_EVENT_STATE)->info;
    CHECK(testRouterAnswers(joined->joined.networkAddress, 20, 0x61), "and answers it");
    testRunFor(TEST_LINK_STATUS_SETTLE_MS);

    CHECK(Zigbee_Capture(&s_test.net, &captured) == DC_OK, "the running network is captured");
    CHECK(captured.state.pairCount >= 1 && captured.state.keyCount >= 1, "with the router's link key and the network key");
    Sql_Init();
    Sql_Open(":memory:", &db);
    CHECK(ZigbeeStateDb_Write(db, 0, &captured) == DC_OK && ZigbeeStateDb_Read(db, 0, &loaded) == DC_OK,
          "written to the database and read back");
    Sql_Close(db);
    CHECK(ZigbeeSave_Jump(&loaded.state) == DC_OK, "its counters jumped, as the db sync does at a start");

    Zigbee_Stop(&s_test.net);
    testRunUntilState(ZIGBEE_STATE_STOPPED, 1000);
    testRunFor(3000);

    Zigbee_Init(&s_test.net, testSink, 0);
    s_test.config.saved = &loaded;
    CHECK(Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs) == DC_OK, "a coordinator starts from what was read");
    testRunUntilState(ZIGBEE_STATE_UP, TEST_UP_WITHIN_MS);
    CHECK(Zigbee_State(&s_test.net) == ZIGBEE_STATE_UP, "and comes up");
    CHECK(testLast(ZIGBEE_EVENT_STATE)->info.panId == first.panId &&
          testLast(ZIGBEE_EVENT_STATE)->info.extendedPanId == first.extendedPanId, "as the same network");
    CHECK(Zigbee_Capture(&s_test.net, &restored) == DC_OK &&
              restored.state.keys[0].outgoingFrameCounter >=
                  ZigbeeSave_RestartPoint(captured.state.keys[0].outgoingFrameCounter),
          "its network key's counter at least the jump and the bank past what was written");

    CHECK(testRouterAnswers(joined->joined.networkAddress, 21, 0x62),
          "at once the router answers the restored coordinator, every frame accepted both ways");
    CHECK(testCount(ZIGBEE_EVENT_DEVICE_ANNCE) == 1 && s_test.router.isUp && !s_test.router.hasFailed,
          "and it never joined again");
    testCheckOneConfirmEach();
}

/* A new network with no channel named scans 11, 15, 20 and 25 and forms on the one
   ZigbeeChannel_Choose takes; levels is indexed by channel - 11, as the radio's script. */
static uint8_t testScanAndStart(const int32_t *levels, uint32_t count, int hasEnergyScan)
{
    const ZigbeeEvent *state;

    testSetUp(0);
    s_test.config.channel = 0;
    s_test.coordinator.radio.caps.hasEnergyScan = hasEnergyScan;

    if (count != 0)
        LoopbackRadio_ScriptEnergy(&s_test.coordinator.radio, levels, count);

    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(ZIGBEE_STATE_UP, TEST_UP_WITHIN_MS);
    state = testLast(ZIGBEE_EVENT_STATE);

    if (!state || state->info.state != ZIGBEE_STATE_UP)
        return 0;

    return state->info.channel;
}

static void testScan(void)
{
    /* channel:              11   12   13   14   15   16   17   18   19   20   21   22   23   24   25   26 */
    static const int32_t quiet20[16] = { -60, -99, -99, -99, -70, -99, -99, -99, -99, -95, -99, -99, -99, -99, -90, -99 };
    static const int32_t tie11[16] = { -92, -99, -99, -99, -60, -99, -99, -99, -99, -60, -99, -99, -99, -99, -90, -99 };
    const ZigbeeEvent *scan;

    CHECK(testScanAndStart(quiet20, 16, 1) == 20,
          "a new network forms on the quietest primary channel, never on a quieter channel that is no candidate");
    CHECK(testHasState(ZIGBEE_STATE_SCANNING), "after scanning");
    scan = testLast(ZIGBEE_EVENT_SCAN);
    CHECK(scan && scan->scan.count == 4 && scan->scan.chosenChannel == 20, "the scan reports the four candidates and its choice");
    CHECK(testScanAndStart(tie11, 16, 1) == 25, "within 3 dB 25 is preferred to 11");
    CHECK(testScanAndStart(0, 0, 1) == ZIGBEE_CHANNEL_DEFAULT, "a scan that measured nothing leaves channel 15");
    CHECK(testScanAndStart(quiet20, 16, 0) == ZIGBEE_CHANNEL_DEFAULT, "and so does a radio without an energy scan");
    scan = testLast(ZIGBEE_EVENT_SCAN);
    CHECK(scan && scan->scan.stackStatus == ZB_ERR_UNSUPPORTED, "which the scan says");
}

static void testUnreachable(void)
{
    const ZigbeeEvent *confirm;
    ZigbeeApsDataRequest request;

    testSetUp(0);
    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);
    request = testNodeDescRequest(3, 0x1234, 0x01);
    CHECK(testRequest(&request) == DC_OK, "a request before the network is up is taken");
    testRunUntilState(ZIGBEE_STATE_UP, TEST_UP_WITHIN_MS);
    testRunFor(ZIGBEE_REQUEST_TIMEOUT_MS + 1000);

    confirm = testLast(ZIGBEE_EVENT_APS_DATA_CONFIRM);
    CHECK(confirm && confirm->confirm.tag == 3, "it is sent once the network is up and confirmed");
    CHECK(confirm && confirm->confirm.status != ZIGBEE_CONFIRM_SUCCESS, "as failed: no device has the address");
    testCheckOneConfirmEach();
}

static void testFullAndStopped(void)
{
    ZigbeeApsDataRequest request;
    uint32_t i;
    int isTaken = 1;

    testSetUp(0);
    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);

    for (i = 0; i < ZIGBEE_REQUESTS_CAPACITY; i++)
    {
        request = testNodeDescRequest((uint16_t)i, 0x2000, (uint8_t)i);

        if (testRequest(&request) != DC_OK)
            isTaken = 0;
    }

    CHECK(isTaken, "the network takes as many requests as it says");
    request = testNodeDescRequest(ZIGBEE_REQUESTS_CAPACITY, 0x2000, 0);
    CHECK(Zigbee_ApsDataRequest(&s_test.net, &request) == DC_ERR_NO_SPACE, "and refuses one more");
    CHECK(Zigbee_Stats(&s_test.net)->requestsRefused == 1, "counting it");
    request.asduLength = ZIGBEE_ASDU_MAX + 1;
    CHECK(Zigbee_ApsDataRequest(&s_test.net, &request) == DC_ERR_INVALID, "an ASDU longer than the limit is refused");

    Zigbee_Stop(&s_test.net);
    CHECK(s_test.confirms == ZIGBEE_REQUESTS_CAPACITY && testLast(ZIGBEE_EVENT_APS_DATA_CONFIRM)->confirm.status == ZIGBEE_CONFIRM_STOPPED,
          "a stop confirms every outstanding request as stopped");
    CHECK(Zigbee_ApsDataRequest(&s_test.net, &request) == DC_ERR_STATE, "a stopping network takes nothing");
    testRunUntilState(ZIGBEE_STATE_STOPPED, 1000);
    testCheckOneConfirmEach();
}

/* Joining told every router: one that missed the broadcasts is opened by the minute's,
   for 65 s at most, closed by an early close, opened at once again, and closed as joining
   runs out. */
static void testRoutersPermitJoining(void)
{
    const Nwk_Nwk *routerNwk = Zb_CoreNwk(Zb_StackCore(&s_test.router.stack));
    const ZigbeeEvent *joining;
    uint32_t joiningTold;
    uint32_t windowMs;

    testSetUp(1);

    if (!testJoinRouter())
    {
        CHECK(0, "the router joins");
        return;
    }

    CHECK(Zigbee_PermitJoin(&s_test.net, 200) == DC_OK, "joining opened for 200 s");
    joining = testLast(ZIGBEE_EVENT_PERMIT_JOINING);
    CHECK(joining && joining->joining.seconds == 200, "and its window told, its full 200 s");
    testRunFor(1000);
    CHECK(Zb_StackPermitJoining(&s_test.router.stack, 0) == ZB_OK &&
              !Nwk_PermitJoiningActive(routerNwk), "a router that missed the broadcast does not permit");
    testRunFor(ZIGBEE_PERMIT_RESEND_MS);
    windowMs = routerNwk->permitUntilMs - s_test.nowMs;
    CHECK(Nwk_PermitJoiningActive(routerNwk), "the minute's broadcast opens it");
    CHECK(windowMs > 60000 && windowMs <= 65000, "for 65 s, not the 140 left");
    CHECK(Zigbee_PermitJoin(&s_test.net, 0) == DC_OK, "joining closed early");
    joining = testLast(ZIGBEE_EVENT_PERMIT_JOINING);
    CHECK(joining && joining->joining.seconds == 0, "and told closed");
    testRunFor(1000);
    CHECK(!Nwk_PermitJoiningActive(routerNwk), "the router closes with it");
    CHECK(Zigbee_PermitJoin(&s_test.net, 30) == DC_OK, "joining opened for 30 s");
    testRunFor(1000);
    CHECK(Nwk_PermitJoiningActive(routerNwk), "the router opens at once");
    testRunFor(30000);
    CHECK(!Nwk_PermitJoiningActive(routerNwk), "and closes as joining runs out");
    joiningTold = testCount(ZIGBEE_EVENT_PERMIT_JOINING);
    CHECK(Zigbee_PermitJoin(&s_test.net, 255) == DC_ERR_INVALID, "255, a permit with no end, refused");
    CHECK(testCount(ZIGBEE_EVENT_PERMIT_JOINING) == joiningTold, "and no window told for it");
    CHECK(Zigbee_Stats(&s_test.net)->permitsRefused == 0 && Zigbee_Stats(&s_test.net)->permitsFailed == 0,
          "no broadcast refused or failed");
}

/* --permit-join: the stack opens the coordinator as the network comes up, the routers are
   told at once, and so is the caller, after the state up. */
static void testPermitOnUp(void)
{
    const ZigbeeEvent *told;
    const ZigbeeEvent *joining;
    const ZigbeeEvent *up;

    testSetUp(0);
    s_test.config.permitSeconds = 30;
    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);
    testRunUntilState(ZIGBEE_STATE_UP, TEST_UP_WITHIN_MS);
    testRunFor(100);
    told = testLast(ZIGBEE_EVENT_PERMIT_BROADCAST);
    CHECK(told && told->permit.outcome == ZIGBEE_PERMIT_OUTCOME_SENT && told->permit.seconds == 30,
          "the routers told for the configured 30 s as the network is up");
    CHECK(Zigbee_Stats(&s_test.net)->permitsSent == 1, "once");
    joining = testLast(ZIGBEE_EVENT_PERMIT_JOINING);
    up = testLast(ZIGBEE_EVENT_STATE);
    CHECK(joining && joining->joining.seconds == 30 && testCount(ZIGBEE_EVENT_PERMIT_JOINING) == 1 && up &&
              up->info.state == ZIGBEE_STATE_UP && joining > up,
          "the caller told the 30 s window once, after it heard the network up");
}

int main(void)
{
    testComesUp();
    testWithoutEntropy();
    testRouterJoinsAndAnswers();
    testUnreachable();
    testFullAndStopped();
    testRestartKeepsNetwork();
    testScan();
    testRoutersPermitJoining();
    testPermitOnUp();
    return Harness_Finish("sim.zigbee");
}
