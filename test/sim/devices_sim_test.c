/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The simulated devices against the coordinator: the LEDVANCE plug joins src/zigbee/zigbee's
   network and answers it as the real plug does, and a sleeper polls the coordinator, its
   parent. Every frame either side writes is spelled out here as octets, so the suite
   checks the device against the Cluster Library and not against itself. */

#include "dc_mem.h"
#include "harness.h"
#include "zigbee.h"
#include "sim.h"
#include "zdp_spec.h"
#include "dev_ikea_rodret.h"
#include "dev_ledvance_plug.h"

#define TEST_CHANNEL 15
#define TEST_PAN_ID 0x4242
#define TEST_COORDINATOR_IEEE 0x00212EFFFF0A0B0Cu
#define TEST_PLUG_IEEE 0xF0D1B8FFFE000001u      /* not the bench plug's own address */
#define TEST_SLEEPER_IEEE 0x8C6FB9FFFE000002u
#define TEST_POLL_MS 1000
#define TEST_EVENT_MAX 512
#define TEST_UP_WITHIN_MS 3000
#define TEST_JOIN_WITHIN_MS 60000
#define TEST_ANSWER_WITHIN_MS 5000
#define TEST_REPORT_WITHIN_MS 3000
#define TEST_ENDPOINT 0x01

typedef struct Test
{
    SimAir air;
    SimNode coordinator;
    SimNode plugNode;               /* the device under test: the plug, or a sleeper in its place */
    DevDevice plug;
    Zigbee net;
    ZigbeeConfig config;
    uint32_t nowMs;
    uint32_t eventCount;
    ZigbeeEvent events[TEST_EVENT_MAX];
    uint32_t requestsTaken;
    uint32_t confirms;
    uint16_t plugAddress;
    int hasPlug;
} Test;

static Test s_test;

static void testSink(void *context, const ZigbeeEvent *event)
{
    (void)context;

    if (event->type == ZIGBEE_EVENT_APS_DATA_CONFIRM)
        s_test.confirms++;

    if (s_test.eventCount < TEST_EVENT_MAX)
    {
        s_test.events[s_test.eventCount] = *event;
        s_test.eventCount++;
    }
}

static ZbStatus testEntropy(void *context, uint8_t *out, uint32_t len)
{
    Sim_Entropy(context, out, len);
    return ZB_OK;
}

static void testTurn(void)
{
    Sim_Pump(&s_test.air, s_test.nowMs);
    Sim_Cross(&s_test.air);
    Zigbee_Turn(&s_test.net, s_test.nowMs, 0);

    if (s_test.hasPlug)
        Dev_Turn(&s_test.plug, s_test.nowMs, 0);

    s_test.nowMs += SIM_TURN_MS;
}

static void testRunFor(uint32_t ms)
{
    uint32_t endMs = s_test.nowMs + ms;

    while (s_test.nowMs < endMs)
        testTurn();
}

/* The first event of type since index from, from the plug when it is an indication; 0 when none came. */
static const ZigbeeEvent *testSince(uint32_t from, ZigbeeEventType type, uint16_t clusterId)
{
    const ZigbeeEvent *event;
    uint32_t i;

    for (i = from; i < s_test.eventCount; i++)
    {
        event = &s_test.events[i];

        if (event->type != type)
            continue;

        if (type != ZIGBEE_EVENT_APS_DATA_INDICATION)
            return event;

        if (event->indication.srcAddress == s_test.plugAddress && event->indication.clusterId == clusterId)
            return event;
    }

    return 0;
}

static const ZigbeeEvent *testAwait(uint32_t from, ZigbeeEventType type, uint16_t clusterId, uint32_t withinMs)
{
    uint32_t endMs = s_test.nowMs + withinMs;

    while (s_test.nowMs < endMs && !testSince(from, type, clusterId))
        testTurn();

    return testSince(from, type, clusterId);
}

/* A frame from the coordinator's endpoint to the plug's; the index events after it start at. */
static uint32_t testSend(uint16_t tag, uint16_t profileId, uint8_t endpoint, uint16_t clusterId, const uint8_t *asdu,
                         uint32_t length)
{
    ZigbeeApsDataRequest request;
    uint32_t from = s_test.eventCount;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = tag;
    request.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request.dstAddress = s_test.plugAddress;
    request.dstEndpoint = endpoint;
    request.srcEndpoint = endpoint;
    request.profileId = profileId;
    request.clusterId = clusterId;
    Dc_memcpy(request.asdu, asdu, length);
    request.asduLength = length;

    if (Zigbee_ApsDataRequest(&s_test.net, &request) == DC_OK)
        s_test.requestsTaken++;

    return from;
}

static uint32_t testZcl(uint16_t tag, uint16_t clusterId, const uint8_t *asdu, uint32_t length)
{
    return testSend(tag, 0x0104, TEST_ENDPOINT, clusterId, asdu, length);
}

static int testAsduIs(const ZigbeeEvent *event, const uint8_t *expected, uint32_t length)
{
    if (!event || event->indication.asduLength != length)
        return 0;

    return Dc_memcmp(event->indication.asdu, expected, length) == 0;
}

static void testPutIeee(uint8_t *out, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < 8; i++)
        out[i] = (uint8_t)(ieee >> (8 * i));
}

/* The coordinator up, the device of profile joined through it at ieee, an older device when
   keepJoinedLinkKey, a sleepy end device polling every TEST_POLL_MS when sleepy; 0 when it did not join. */
static int testSetUpDevice(const DevProfile *profile, uint64_t ieee, int keepJoinedLinkKey, int sleepy)
{
    DevStart start;
    const ZigbeeEvent *joined;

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
    s_test.config.endpoints[0].endpoint = TEST_ENDPOINT;
    s_test.config.endpoints[0].profileId = 0x0104;
    s_test.config.endpoints[0].deviceId = 0x0005;
    s_test.config.endpoints[0].inputClusterCount = 1;
    s_test.config.endpoints[0].inputClusters[0] = 0x0000;
    s_test.config.permitSeconds = 120;
    s_test.nowMs = 100;

    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);

    while (s_test.nowMs < 100 + TEST_UP_WITHIN_MS && Zigbee_State(&s_test.net) != ZIGBEE_STATE_UP)
        testTurn();

    Sim_InitNode(&s_test.plugNode, ieee);
    Sim_AddNode(&s_test.air, &s_test.plugNode);
    Dc_memset(&start, 0, sizeof(start));
    start.radio = LoopbackRadio_Seam(&s_test.plugNode.radio);
    start.channelMask = (uint32_t)1 << TEST_CHANNEL;
    start.entropy = testEntropy;
    start.keepJoinedLinkKey = keepJoinedLinkKey;
    start.sleepy = sleepy;

    if (sleepy)
        start.pollIntervalMs = TEST_POLL_MS;

    CHECK(Dev_Start(&s_test.plug, profile, &start) == DC_OK, "the simulated device starts");
    s_test.hasPlug = 1;

    joined = testAwait(0, ZIGBEE_EVENT_DEVICE_ANNCE, 0, TEST_JOIN_WITHIN_MS);
    CHECK(joined && joined->joined.ieee == ieee,
          "joining opened by the config once the network is up, the coordinator hears the device join");
    CHECK(s_test.plug.isUp && joined && joined->joined.networkAddress == s_test.plug.networkAddress,
          "at the address the device was given");

    if (!joined)
        return 0;

    s_test.plugAddress = joined->joined.networkAddress;
    testRunFor(2000);
    return 1;
}

/* The plug joined, as testSetUpDevice. */
static int testSetUp(int keepJoinedLinkKey)
{
    DevProfile profile;

    Dev_LedvancePlug(&profile);
    return testSetUpDevice(&profile, TEST_PLUG_IEEE, keepJoinedLinkKey, 0);
}

/* What an interview asks first. The simple descriptor and the active endpoints are the
   bench plug's own as deCONZ v2 kept them; of the node descriptor only the
   manufacturer code is the profile's, its other fields being the stack's. */
static void testAnswersDescriptors(void)
{
    static const uint8_t simple[] = {
        0x01, 0x04, 0x01, 0x0a, 0x01, 0x01, 0x0a, 0x00, 0x00, 0x03, 0x00, 0x04, 0x00, 0x05, 0x00, 0x06, 0x00,
        0x05, 0x0b, 0x04, 0x0b, 0x02, 0x07, 0x10, 0xfc, 0x07, 0xfc, 0x04, 0x19, 0x00, 0x00, 0x04, 0x01, 0x04,
        0x06, 0x04
    };
    uint8_t request[4];
    const ZigbeeEvent *got;
    uint32_t from;

    request[0] = 0x31;
    request[1] = (uint8_t)s_test.plugAddress;
    request[2] = (uint8_t)(s_test.plugAddress >> 8);
    from = testSend(10, ZDP_PROFILE, 0x00, ZDP_NODE_DESC_REQ, request, 3);
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, ZDP_NODE_DESC_RSP, TEST_ANSWER_WITHIN_MS);
    CHECK(got && got->indication.asduLength >= 17 && got->indication.asdu[1] == 0x00 &&
          got->indication.asdu[7] == 0x89 && got->indication.asdu[8] == 0x11,
          "the node descriptor names LEDVANCE's manufacturer code, 0x1189");

    request[0] = 0x32;
    from = testSend(11, ZDP_PROFILE, 0x00, ZDP_ACTIVE_EP_REQ, request, 3);
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, ZDP_ACTIVE_EP_RSP, TEST_ANSWER_WITHIN_MS);
    CHECK(got && got->indication.asduLength == 7 && got->indication.asdu[1] == 0x00 && got->indication.asdu[4] == 2 &&
          got->indication.asdu[5] == 0x01 && got->indication.asdu[6] == 0xf2,
          "its active endpoints are 1 and the Green Power endpoint 242, as the real plug's");

    request[0] = 0x33;
    request[3] = DEV_PLUG_ENDPOINT;
    from = testSend(12, ZDP_PROFILE, 0x00, ZDP_SIMPLE_DESC_REQ, request, 4);
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, ZDP_SIMPLE_DESC_RSP, TEST_ANSWER_WITHIN_MS);
    CHECK(got && got->indication.asduLength == 5 + sizeof(simple) && got->indication.asdu[1] == 0x00 &&
          got->indication.asdu[4] == sizeof(simple) && Dc_memcmp(got->indication.asdu + 5, simple, sizeof(simple)) == 0,
          "and endpoint 1's simple descriptor is the real plug's, octet for octet");
}

static void testAnswersBasic(void)
{
    static const uint8_t read[] = { 0x00, 0x10, 0x00, 0x04, 0x00, 0x05, 0x00, 0x00, 0x40, 0x34, 0x12 };
    static const uint8_t answer[] = {
        0x18, 0x10, 0x01,
        0x04, 0x00, 0x00, 0x42, 0x08, 'L', 'E', 'D', 'V', 'A', 'N', 'C', 'E',
        0x05, 0x00, 0x00, 0x42, 0x0c, 'P', 'L', 'U', 'G', ' ', 'E', 'U', ' ', 'E', 'M', ' ', 'T',
        0x00, 0x40, 0x00, 0x42, 0x08, '0', '3', '4', '8', '3', '7', '1', '2',
        0x34, 0x12, 0x86
    };
    const ZigbeeEvent *got;
    uint32_t from;

    from = testZcl(1, 0x0000, read, sizeof(read));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0000, TEST_ANSWER_WITHIN_MS);
    CHECK(got != 0, "the plug answers a Read Attributes of its Basic cluster");
    CHECK(got && got->indication.srcEndpoint == TEST_ENDPOINT && got->indication.profileId == 0x0104,
          "from its endpoint 1, on Home Automation");
    CHECK(testAsduIs(got, answer, sizeof(answer)),
          "with its manufacturer, model and build as strings, and the unknown identifier unsupported");
}

static void testSwitchesAndAnswers(void)
{
    static const uint8_t off[] = { 0x01, 0x11, 0x00 };
    static const uint8_t answer[] = { 0x18, 0x11, 0x0b, 0x00, 0x00 };
    const DevAttribute *onOff;
    const ZigbeeEvent *got;
    uint32_t from;

    from = testZcl(2, 0x0006, off, sizeof(off));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0006, TEST_ANSWER_WITHIN_MS);
    onOff = Dev_Attribute(&s_test.plug, DEV_PLUG_ENDPOINT, DEV_CLUSTER_ON_OFF, DEV_ATTR_ON_OFF);
    CHECK(testAsduIs(got, answer, sizeof(answer)), "an Off command is answered by a Default Response, success");
    CHECK(onOff && onOff->value[0] == 0, "and the plug is off");
}

static void testRefusesWhatItHasNot(void)
{
    static const uint8_t readColor[] = { 0x00, 0x12, 0x00, 0x00, 0x00 };
    static const uint8_t noCluster[] = { 0x18, 0x12, 0x0b, 0x00, 0xc3 };
    static const uint8_t moveToLevel[] = { 0x01, 0x13, 0x07 };
    static const uint8_t noCommand[] = { 0x18, 0x13, 0x0b, 0x07, 0x81 };
    static const uint8_t readScenes[] = { 0x00, 0x16, 0x00, 0x00, 0x00 };
    static const uint8_t noSceneCount[] = { 0x18, 0x16, 0x01, 0x00, 0x00, 0x86 };
    static const uint8_t identify[] = { 0x01, 0x17, 0x00, 0x05, 0x00 };
    static const uint8_t identified[] = { 0x18, 0x17, 0x0b, 0x00, 0x00 };
    const ZigbeeEvent *got;
    uint32_t from;

    from = testZcl(3, 0x0300, readColor, sizeof(readColor));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0300, TEST_ANSWER_WITHIN_MS);
    CHECK(testAsduIs(got, noCluster, sizeof(noCluster)), "a cluster the plug has not is answered UNSUPPORTED_CLUSTER");

    from = testZcl(8, 0x0005, readScenes, sizeof(readScenes));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0005, TEST_ANSWER_WITHIN_MS);
    CHECK(testAsduIs(got, noSceneCount, sizeof(noSceneCount)),
          "a cluster it advertises answers as one it has: an attribute not modelled is unsupported, not the cluster");

    from = testZcl(9, 0x0003, identify, sizeof(identify));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0003, TEST_ANSWER_WITHIN_MS);
    CHECK(testAsduIs(got, identified, sizeof(identified)), "an Identify command succeeds");

    from = testZcl(4, 0x0006, moveToLevel, sizeof(moveToLevel));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0006, TEST_ANSWER_WITHIN_MS);
    CHECK(testAsduIs(got, noCommand, sizeof(noCommand)),
          "a command its On/Off cluster has not is answered UNSUP_CLUSTER_COMMAND");
}

static void testBindsAndReports(void)
{
    static const uint8_t configure[] = { 0x00, 0x14, 0x06, 0x00, 0x00, 0x00, 0x10, 0x01, 0x00, 0x2c, 0x01 };
    static const uint8_t configured[] = { 0x18, 0x14, 0x07, 0x00 };
    static const uint8_t toggleQuiet[] = { 0x11, 0x15, 0x02 };
    static const uint8_t reportOn[] = { 0x00, 0x00, 0x10, 0x01 };
    uint8_t bind[22];
    const ZigbeeEvent *got;
    uint32_t from;
    uint32_t i;
    int isQuiet = 1;

    bind[0] = 0x21;
    testPutIeee(bind + 1, TEST_PLUG_IEEE);
    bind[9] = DEV_PLUG_ENDPOINT;
    bind[10] = 0x06;
    bind[11] = 0x00;
    bind[12] = ZDP_ADDR_MODE_IEEE;
    testPutIeee(bind + 13, TEST_COORDINATOR_IEEE);
    bind[21] = TEST_ENDPOINT;

    from = testSend(5, ZDP_PROFILE, 0x00, ZDP_BIND_REQ, bind, sizeof(bind));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, ZDP_BIND_RSP, TEST_ANSWER_WITHIN_MS);
    CHECK(got && got->indication.asduLength == 2 && got->indication.asdu[0] == 0x21 && got->indication.asdu[1] == 0x00,
          "the plug binds its On/Off cluster to the coordinator");

    from = testZcl(6, 0x0006, configure, sizeof(configure));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0006, TEST_ANSWER_WITHIN_MS);
    CHECK(testAsduIs(got, configured, sizeof(configured)), "a Configure Reporting of On/Off, 1 to 300 s, succeeds");

    from = s_test.eventCount;
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0006, TEST_REPORT_WITHIN_MS);
    CHECK(got && got->indication.asduLength == 7 && got->indication.asdu[0] == 0x18 && got->indication.asdu[2] == 0x0a &&
          got->indication.asdu[3] == 0x00 && got->indication.asdu[4] == 0x00 && got->indication.asdu[5] == 0x10 &&
          got->indication.asdu[6] == 0x00, "then it reports through its binding that it is off");
    CHECK(got && got->indication.dstEndpoint == TEST_ENDPOINT, "to the endpoint bound");

    from = testZcl(7, 0x0006, toggleQuiet, sizeof(toggleQuiet));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0006, TEST_REPORT_WITHIN_MS);

    for (i = from; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == ZIGBEE_EVENT_APS_DATA_INDICATION && s_test.events[i].indication.asduLength >= 3 &&
            s_test.events[i].indication.asdu[2] == 0x0b)
            isQuiet = 0;
    }

    CHECK(isQuiet, "a Toggle that asks for no Default Response gets none");
    CHECK(got && got->indication.asduLength == 7 && got->indication.asdu[2] == 0x0a &&
          Dc_memcmp(got->indication.asdu + 3, reportOn, sizeof(reportOn)) == 0,
          "and the plug reports that it is on again");
    CHECK(s_test.plug.stats.sendsRefused == 0, "the stack took every frame the plug sent");
}

/* What devsim does on an RCP between two runs: the plug is captured, stopped and started
   again from its state, without a join, and the coordinator still takes its frames. */
static void testComesBack(void)
{
    static const uint8_t read[] = { 0x00, 0x20, 0x00, 0x05, 0x00 };
    static Zb_State state;
    DevProfile profile;
    DevStart start;
    const ZigbeeEvent *got;
    uint32_t joins = 0;
    uint32_t from;
    uint32_t endMs;
    uint32_t i;

    CHECK(Zb_StackCapture(&s_test.plug.stack, 1, &state) == ZB_OK, "the plug's network can be captured");
    Dev_Stop(&s_test.plug);
    endMs = s_test.nowMs + 1000;

    while (s_test.nowMs < endMs && !s_test.plug.isStopped)
        testTurn();

    CHECK(s_test.plug.isStopped, "the plug stops");
    s_test.hasPlug = 0;
    testRunFor(5000);

    Dev_LedvancePlug(&profile);
    Sim_InitNode(&s_test.plugNode, TEST_PLUG_IEEE);
    Dc_memset(&start, 0, sizeof(start));
    start.radio = LoopbackRadio_Seam(&s_test.plugNode.radio);
    start.channelMask = (uint32_t)1 << TEST_CHANNEL;
    start.entropy = testEntropy;
    start.state = &state;
    start.channel = TEST_CHANNEL;
    from = s_test.eventCount;
    CHECK(Dev_Start(&s_test.plug, &profile, &start) == DC_OK, "and starts again from its state");
    s_test.hasPlug = 1;
    endMs = s_test.nowMs + TEST_UP_WITHIN_MS;

    while (s_test.nowMs < endMs && !s_test.plug.isUp)
        testTurn();

    CHECK(s_test.plug.isUp && s_test.plug.networkAddress == s_test.plugAddress, "back up at its address");
    testRunFor(2000);

    for (i = from; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == ZIGBEE_EVENT_DEVICE_ANNCE)
            joins++;
    }

    CHECK(joins == 0, "without a join");
    from = testZcl(20, 0x0000, read, sizeof(read));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0000, TEST_ANSWER_WITHIN_MS);
    CHECK(got && got->indication.asduLength >= 6 && got->indication.asdu[5] == 0x00,
          "and its answers are taken: its counters are past the coordinator's windows");
}

/* The coordinator's pair for the plug, as its saved state holds it; 0 when it holds none. */
static const Zb_StatePair *testPlugPair(ZigbeeSaved *saved)
{
    uint32_t i;

    if (Zigbee_Capture(&s_test.net, saved) != DC_OK)
        return 0;

    for (i = 0; i < saved->state.pairCount; i++)
    {
        if (saved->state.pairs[i].deviceIeee == TEST_PLUG_IEEE)
            return &saved->state.pairs[i];
    }

    return 0;
}

/* Zigbee 3.0's link key update (R23.1 4.7.3.8): the plug asks for a key
   of its own and verifies it; an older device that never asks keeps working on the one it
   joined with. */
static void testLinkKeys(void)
{
    static const uint8_t read[] = { 0x00, 0x30, 0x00, 0x05, 0x00 };
    static ZigbeeSaved saved;
    const Zb_StatePair *pair;
    const ZigbeeEvent *got;
    uint32_t from;

    if (!testSetUp(0))
        return;

    testRunFor(10000);
    pair = testPlugPair(&saved);
    CHECK(pair && pair->keyAttributes == 0x02 && pair->keyPresent,
          "a Zigbee 3.0 joiner asks for a link key of its own, and the coordinator holds it verified");

    if (!testSetUp(1))
        return;

    testRunFor(10000);
    pair = testPlugPair(&saved);
    CHECK(!pair || pair->keyAttributes != 0x02, "an older device that never asks has no verified key of its own");
    from = testZcl(30, 0x0000, read, sizeof(read));
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0000, TEST_ANSWER_WITHIN_MS);
    CHECK(got && got->indication.asduLength >= 6 && got->indication.asdu[5] == 0x00,
          "and still answers: it is served on the key it joined with");
}

/* The first poll since index from whose framePending is pending; 0 when none came within withinMs. */
static const ZigbeeEvent *testAwaitPoll(uint32_t from, int pending, uint32_t withinMs)
{
    uint32_t endMs = s_test.nowMs + withinMs;
    uint32_t i = from;

    for (;;)
    {
        for (; i < s_test.eventCount; i++)
        {
            if (s_test.events[i].type == ZIGBEE_EVENT_POLLED && s_test.events[i].polled.framePending == pending)
                return &s_test.events[i];
        }

        if (s_test.nowMs >= endMs)
            return 0;

        testTurn();
    }
}

/* A sleepy end device, the coordinator its parent: each of its polls is told, with whether a
   frame was held for it. */
static void testSleeperPolls(void)
{
    static const uint8_t read[] = { 0x00, 0x31, 0x00, 0x05, 0x00 };
    DevProfile profile;
    const ZigbeeEvent *got;
    uint32_t from;

    Dev_IkeaRodret(&profile);

    if (!testSetUpDevice(&profile, TEST_SLEEPER_IEEE, 0, 1))
        return;

    got = testAwaitPoll(s_test.eventCount, 0, 2 * TEST_POLL_MS);
    CHECK(got && got->polled.networkAddress == s_test.plugAddress && got->polled.ieee == TEST_SLEEPER_IEEE,
          "the sleeper polls its parent, which tells of it, its addresses known");
    from = testZcl(31, 0x0000, read, sizeof(read));
    got = testAwaitPoll(from, 1, 2 * TEST_POLL_MS);
    CHECK(got && got->polled.networkAddress == s_test.plugAddress,
          "a frame held for it: the poll it is answered with says so");
    got = testAwait(from, ZIGBEE_EVENT_APS_DATA_INDICATION, 0x0000, TEST_ANSWER_WITHIN_MS);
    CHECK(got && got->indication.asduLength >= 6 && got->indication.asdu[5] == 0x00,
          "and the sleeper, given its frame, answers it");
}

static void testPlugTalks(void)
{
    if (!testSetUp(0))
        return;

    testAnswersDescriptors();
    testAnswersBasic();
    testSwitchesAndAnswers();
    testRefusesWhatItHasNot();
    testBindsAndReports();
    testComesBack();
    testRunFor(1000);
    CHECK(s_test.confirms == s_test.requestsTaken, "every request of the coordinator's was confirmed");
}

int main(void)
{
    testPlugTalks();
    testLinkKeys();
    testSleeperPolls();
    return Harness_Finish("sim.devices");
}
