/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model and the device layer as the network's client in the sim, against the
   simulated devices of test/devices: a device joins, or comes back from what was kept, is
   interviewed and matched to its DDF, bound and configured as the DDF says, and then
   reported, read, written and commanded through its items, round after round and across
   restarts. The network's events are queued and handed to the model after each turn, as
   the actors' messages would be, so the model never calls back into Zigbee from its sink. */

#include <stdio.h>
#include <string.h>
#include "device.h"
#include "device_tag.h"
#include "harness.h"
#include "zdp_mgmt_lqi.h"
#include "model.h"
#include "zcl_server.h"
#include "ddf_commands.h"
#include "ddf_functions.h"
#include "rest_devices.h"
#include "rest_lights.h"
#include "ddf_scan.h"
#include "zigbee.h"
#include "sim.h"
#include "dev_ledvance_plug.h"
#include "dev_ikea_rodret.h"
#include "dev_heimgard_lock.h"
#include "model_db.h"
#include "zdp_spec.h"
#include "dc_mem.h"
#include "harness_atoms.h"
#include "harness_device.h"
#include "harness_rest.h"

#define TEST_CHANNEL 15
#define TEST_PAN_ID 0x4242
#define TEST_COORDINATOR_IEEE 0x00212EFFFF0A0B0Cu
#define TEST_PLUG_IEEE 0xF0D1B8FFFE000001u
#define TEST_ROUTER_IEEE 0x00212EFFFF0D0E0Fu
#define TEST_DIMMER_IEEE 0x000B57FFFE2A1B3Cu
#define TEST_LOCK_IEEE 0x00212EFFFF0C1D2Eu
#define TEST_OTHER_GROUP 0x1234
#define TEST_LEARNED_IEEE 0x00212EFFFF777777u
#define TEST_UNKNOWN_IEEE 0x00212EFFFF666666u
#define TEST_CHILD_IEEE 0x10BDA3FFFEB21360u
#define TEST_KEPT_IEEE 0x00212EFFFF555555u
#define TEST_LUMI_HT_IEEE 0x00158D0000A10001u
#define TEST_LUMI_WEATHER_IEEE 0x00158D0000A10002u
#define TEST_QUEUE_MAX 64
#define TEST_MODEL_EVENT_MAX 2048
#define TEST_REPORT_WITHIN_MS 3000
#define TEST_UP_WITHIN_MS 3000
#define TEST_JOIN_WITHIN_MS 60000
#define TEST_INTERVIEW_WITHIN_MS 20000
#define TEST_FAIL_WITHIN_MS 200000
#define TEST_BIND_WITHIN_MS 20000
/* who asked: the device layer's machine (device_tag.h), 0 an interview, 1 a binding round, 2 a
   read, 3 a request; 4 the round of neighbour tables; TEST_TAG_ANSWER a frame no one waits on */
#define TEST_TAG_NEIGHBORS 4
#define TEST_TAG_ANSWER 99

static uint32_t testTagKind(uint32_t tag)
{
    DeviceTagParts parts;
    ApsdeOwner owner = (ApsdeOwner)(tag >> 28);

    if (owner == APSDE_OWNER_MGMT_LQI)
        return TEST_TAG_NEIGHBORS;

    if (owner != APSDE_OWNER_DEVICE_MACHINE)
        return TEST_TAG_ANSWER;

    DeviceTag_Split(tag & APSDE_OWNER_TAG_MASK, &parts);
    return (uint32_t)parts.kind;
}

#define TEST_TAG_KIND(tag) testTagKind(tag)
#define TEST_HANDLED_MAX 16
#define TEST_HANDLED_WITHIN_MS 15000
#define TEST_LOCK_REPORT_WITHIN_MS 10000    /* the lock's least report interval, twice */

/* An event of the model or of the device layer, as the suite keeps them in one list:
   their types are numbered apart. */
typedef struct TestEvent
{
    int type;
    const ModelDevice *device;
    uint64_t ieee;
    const ModelResource *resource;
    const ModelItem *item;
    const BindRoundEntry *binding;
    BindRoundStray stray;
    uint32_t count;
} TestEvent;

static TestEvent testEventOfModel(const ModelEvent *event)
{
    TestEvent out;

    memset(&out, 0, sizeof(out));
    out.type = (int)event->type;
    out.device = event->device;
    out.ieee = event->ieee;
    out.resource = event->resource;
    out.item = event->item;
    return out;
}

static TestEvent testEventOfDevice(const DeviceEvent *event)
{
    TestEvent out;

    memset(&out, 0, sizeof(out));
    out.type = (int)event->type;
    out.device = event->device;
    out.ieee = event->ieee;
    out.resource = event->resource;
    out.item = event->item;
    out.binding = event->binding;
    out.stray = event->stray;
    out.count = event->count;
    return out;
}

typedef struct Test
{
    SimAir air;
    SimNode coordinator;
    SimNode plugNode;
    DevDevice plug;
    SimNode dimmerNode;
    DevDevice dimmer;
    int hasDimmer;
    SimNode lockNode;
    DevDevice lock;
    int hasLock;
    SimDevice router;
    Zigbee net;
    ZigbeeConfig config;
    Model model;
    Apsde apsde;
    Devices devices;
    ZdpMgmtLqi mgmtLqi;
    uint32_t nowMs;
    int hasPlug;
    int hasRouter;
    uint32_t queued;
    ZigbeeEvent queue[TEST_QUEUE_MAX];
    uint32_t queueDropped;
    uint32_t modelEventCount;
    TestEvent modelEvents[TEST_MODEL_EVENT_MAX];
    uint32_t requestsSent;
    uint32_t bindRequestsSent;
    uint32_t readRequestsSent;
    uint16_t sleeperAddress;        /* a kept sleeper's, whose requests are counted */
    uint32_t sleeperRequests;
    uint32_t changeRequestsSent;
    uint32_t neighborRequestsSent;
    uint32_t neighborConfirms;
    uint32_t answersSent;           /* to a device's frame: an OTA answer, a Default Response */
    ZigbeeApsDataRequest lastAnswer;
    ZclServer zclServer;            /* the coordinator answering devices, beside the device layer, as the core runs it */
    uint32_t zclServerEvents;
    uint32_t handledCount;          /* requests handled, each as its event told it */
    DeviceChange handled[TEST_HANDLED_MAX];
} Test;

static Test s_test;
static ApiWrite s_action;    /* a call's write, its answers */
#define TEST_DDF_ARENA_BYTES (8 * 1024 * 1024)

static DdfIndex s_ddf;
static DdfScan s_ddfScan;
static DdfReader s_ddfReader;
static DdfLoad s_ddfLoad;
static DdfGeneric s_ddfGeneric;
static Arena s_ddfArena;
ARENA_STORAGE(s_ddfStorage, TEST_DDF_ARENA_BYTES);
static int s_hasDdf;

/* An indication read as apsde reads it, given to the device layer. */
static ZclCodecHandling testDeviceIndication(const ZigbeeApsDataIndication *aps)
{
    ApsdeIndication indication;

    Apsde_ReadIndication(aps, &indication);
    return Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

static void testNetSink(void *context, const ZigbeeEvent *event)
{
    (void)context;

    if (s_test.queued == TEST_QUEUE_MAX)
    {
        s_test.queueDropped++;
        return;
    }

    s_test.queue[s_test.queued] = *event;
    s_test.queued++;
}

static DcStatus testModelRequest(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;

    if (TEST_TAG_KIND(request->tag) == 1)
        s_test.bindRequestsSent++;
    else if (TEST_TAG_KIND(request->tag) == 2)
        s_test.readRequestsSent++;
    else if (TEST_TAG_KIND(request->tag) == 3)
        s_test.changeRequestsSent++;
    else if (TEST_TAG_KIND(request->tag) == TEST_TAG_NEIGHBORS)
        s_test.neighborRequestsSent++;
    else if (TEST_TAG_KIND(request->tag) == TEST_TAG_ANSWER)
    {
        s_test.answersSent++;
        s_test.lastAnswer = *request;
    }
    else
        s_test.requestsSent++;

    if (s_test.sleeperAddress != 0 && request->dstAddress == s_test.sleeperAddress)
        s_test.sleeperRequests++;

    return Zigbee_ApsDataRequest(&s_test.net, request);
}

static void testKeepEvent(TestEvent event)
{
    if (s_test.modelEventCount < TEST_MODEL_EVENT_MAX)
    {
        s_test.modelEvents[s_test.modelEventCount] = event;
        s_test.modelEventCount++;
    }
}

static void testModelEvent(void *context, const ModelEvent *event)
{
    (void)context;
    testKeepEvent(testEventOfModel(event));
}

static void testDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;

    /* the request is forgotten once its event is told: what it was is kept here */
    if (event->type == DEVICE_EVENT_CHANGE_HANDLED && s_test.handledCount < TEST_HANDLED_MAX)
    {
        s_test.handled[s_test.handledCount] = *event->change;
        s_test.handledCount++;
    }

    testKeepEvent(testEventOfDevice(event));
}

static ZbStatus testEntropy(void *context, uint8_t *out, uint32_t len)
{
    Sim_Entropy(context, out, len);
    return ZB_OK;
}

/* The network's state as the core takes it: the round of neighbour tables while it is up,
   no request waited for while it is down. */
static void testOnState(const ZigbeeInfo *info)
{
    if (info->state == ZIGBEE_STATE_UP)
    {
        ZdpMgmtLqi_Start(&s_test.mgmtLqi, s_test.nowMs);
    }
    else
    {
        Apsde_OnNetworkDown(&s_test.apsde);
        ZdpMgmtLqi_Stop(&s_test.mgmtLqi);
    }

    Device_OnState(&s_test.devices, info, s_test.nowMs);
}

/* A confirm given to its owner, as the core routes it. */
static void testOnConfirm(const ZigbeeApsDataConfirm *confirm)
{
    uint32_t ownerTag;
    ApsdeOwner owner = Apsde_OnConfirm(&s_test.apsde, confirm, &ownerTag);

    if (owner == APSDE_OWNER_MGMT_LQI)
    {
        s_test.neighborConfirms++;
        ZdpMgmtLqi_OnConfirm(&s_test.mgmtLqi, ownerTag, confirm, s_test.nowMs);
    }
    else if (owner == APSDE_OWNER_DEVICE_MACHINE || owner == APSDE_OWNER_DEVICE)
    {
        Device_OnConfirm(&s_test.devices, owner, ownerTag, confirm, s_test.nowMs);
    }
}

/* What the core actor does with each network message. */
static void testDeliver(void)
{
    const ZigbeeEvent *event;
    uint32_t i;

    for (i = 0; i < s_test.queued; i++)
    {
        event = &s_test.queue[i];

        if (event->type == ZIGBEE_EVENT_STATE)
            testOnState(&event->info);
        else if (event->type == ZIGBEE_EVENT_DEVICE_ANNCE)
            Device_OnDeviceAnnce(&s_test.devices, &event->joined, s_test.nowMs);
        else if (event->type == ZIGBEE_EVENT_APS_DATA_INDICATION)
        {
            ApsdeIndication read;

            Apsde_ReadIndication(&event->indication, &read);
            ZdpMgmtLqi_OnIndication(&s_test.mgmtLqi, &read, s_test.nowMs);
            Device_OnIndication(&s_test.devices, &read, s_test.nowMs);
        }
        else if (event->type == ZIGBEE_EVENT_APS_DATA_CONFIRM)
        {
            testOnConfirm(&event->confirm);
        }
        else if (event->type == ZIGBEE_EVENT_LEFT)
            Device_OnLeft(&s_test.devices, &event->left, s_test.nowMs);
        else if (event->type == ZIGBEE_EVENT_ADDRESS)
            Device_OnAddress(&s_test.devices, &event->address);
        else if (event->type == ZIGBEE_EVENT_POLLED)
            Device_OnPolled(&s_test.devices, &event->polled, s_test.nowMs);
    }

    s_test.queued = 0;
}

static void testTurn(void)
{
    Sim_Pump(&s_test.air, s_test.nowMs);
    Sim_Cross(&s_test.air);
    Zigbee_Turn(&s_test.net, s_test.nowMs, 0);
    testDeliver();
    Device_Turn(&s_test.devices, s_test.nowMs);
    ZdpMgmtLqi_Turn(&s_test.mgmtLqi, s_test.nowMs);

    if (s_test.hasPlug)
        Dev_Turn(&s_test.plug, s_test.nowMs, 0);

    if (s_test.hasDimmer)
        Dev_Turn(&s_test.dimmer, s_test.nowMs, 0);

    if (s_test.hasLock)
        Dev_Turn(&s_test.lock, s_test.nowMs, 0);

    if (s_test.hasRouter)
        Sim_TurnDevice(&s_test.router, s_test.nowMs);

    s_test.nowMs += SIM_TURN_MS;
}

static void testRunFor(uint32_t ms)
{
    uint32_t endMs = s_test.nowMs + ms;

    while (s_test.nowMs < endMs)
        testTurn();
}

static const TestEvent *testModelEventOf(int type, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < s_test.modelEventCount; i++)
    {
        if (s_test.modelEvents[i].type == type && s_test.modelEvents[i].ieee == ieee)
            return &s_test.modelEvents[i];
    }

    return 0;
}

static uint32_t testCount(int type)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < s_test.modelEventCount; i++)
    {
        if (s_test.modelEvents[i].type == type)
            count++;
    }

    return count;
}

static void testRunUntil(int type, uint64_t ieee, uint32_t withinMs)
{
    uint32_t endMs = s_test.nowMs + withinMs;

    while (s_test.nowMs < endMs && !testModelEventOf(type, ieee))
        testTurn();
}

static void testSetUp(void)
{
    ModelSink sink;
    DeviceSink deviceSink;
    ApsdeSink apsdeSink;

    memset(&s_test, 0, sizeof(s_test));
    Sim_InitAir(&s_test.air);
    Sim_InitNode(&s_test.coordinator, TEST_COORDINATOR_IEEE);
    Sim_AddNode(&s_test.air, &s_test.coordinator);
    Zigbee_Init(&s_test.net, testNetSink, 0);
    apsdeSink.dataRequest = testModelRequest;
    apsdeSink.context = 0;
    deviceSink.event = testDeviceEvent;
    deviceSink.context = 0;
    sink.event = testModelEvent;
    sink.context = 0;
    Model_Init(&s_test.model, &sink, Harness_Atoms());
    Apsde_Init(&s_test.apsde, &apsdeSink);
    Device_Init(&s_test.devices, &s_test.model, &s_test.apsde, &deviceSink);
    ZdpMgmtLqi_Init(&s_test.mgmtLqi, &s_test.model, &s_test.apsde);

    if (s_hasDdf)
        Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);

    Device_SetCommands(&s_test.devices, &s_ddfGeneric);


    s_test.config.radio = LoopbackRadio_Seam(&s_test.coordinator.radio);
    s_test.config.channel = TEST_CHANNEL;
    s_test.config.panId = TEST_PAN_ID;
    s_test.config.entropy = Sim_Entropy;
    s_test.config.permitSeconds = 200;
    memset(s_test.config.linkKeySeed, 0x5E, ZIGBEE_KEY_OCTETS);
    s_test.config.endpointCount = 1;
    s_test.config.endpoints[0].endpoint = MODEL_ENDPOINT;
    s_test.config.endpoints[0].profileId = 0x0104;
    s_test.config.endpoints[0].deviceId = 0x0005;
    s_test.config.endpoints[0].inputClusterCount = 1;
    s_test.config.endpoints[0].inputClusters[0] = 0x0000;
    s_test.nowMs = 100;

    Zigbee_Start(&s_test.net, &s_test.config, s_test.nowMs);

    while (s_test.nowMs < 100 + TEST_UP_WITHIN_MS && Zigbee_State(&s_test.net) != ZIGBEE_STATE_UP)
        testTurn();
}

static void testStartPlug(void)
{
    DevProfile profile;
    DevStart start;

    Dev_LedvancePlug(&profile);
    Sim_InitNode(&s_test.plugNode, TEST_PLUG_IEEE);
    Sim_AddNode(&s_test.air, &s_test.plugNode);
    memset(&start, 0, sizeof(start));
    start.radio = LoopbackRadio_Seam(&s_test.plugNode.radio);
    start.channelMask = (uint32_t)1 << TEST_CHANNEL;
    start.entropy = testEntropy;
    Dev_Start(&s_test.plug, &profile, &start);
    s_test.hasPlug = 1;
}

static void testPlugIsInterviewed(void)
{
    const ModelDevice *device;
    const ZdpCodecSimpleDesc *simple;

    testSetUp();
    CHECK(Zigbee_State(&s_test.net) == ZIGBEE_STATE_UP, "the coordinator is up");
    testStartPlug();
    testRunUntil(MODEL_EVENT_ADDED, TEST_PLUG_IEEE, TEST_JOIN_WITHIN_MS);
    CHECK(testModelEventOf(MODEL_EVENT_ADDED, TEST_PLUG_IEEE) != 0, "the plug's announcement adds it to the model");

    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE, TEST_INTERVIEW_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(testModelEventOf(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE) != 0, "and it is interviewed");
    CHECK(device && device->networkAddress == s_test.plug.networkAddress, "the model holds it at its address");
    CHECK(device && device->hasNodeDesc && ZdpCodec_ManufacturerCode(device->nodeDesc) == DEV_PLUG_MANUFACTURER_CODE,
          "with its node descriptor, LEDVANCE's code in it");
    CHECK(device && device->endpointCount == 2 && device->endpoints[0] == 0x01 && device->endpoints[1] == 0xf2,
          "its endpoints 1 and 242");
    simple = 0;

    if (device)
        simple = &device->simple[0];

    CHECK(device && device->simpleCount == 2 && simple->deviceId == 0x010a && simple->inputCount == 10 &&
          simple->outputCount == 4 && device->simple[1].profileId == 0xa1e0,
          "both simple descriptors, the plug's and the Green Power proxy's");
    CHECK(device && device->basicEndpoint == 0x01, "Basic read on endpoint 1, the one that serves it");
    CHECK(device && strcmp(DcAtoms_Text(s_test.model.atoms, device->manufacturer).text, DEV_PLUG_MANUFACTURER) == 0 &&
          strcmp(DcAtoms_Text(s_test.model.atoms, device->model).text, DEV_PLUG_MODEL) == 0,
          "and the model knows it: LEDVANCE, PLUG EU EM T");
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.step == 5 && s_test.requestsSent == 5 && Device_StateOf(&s_test.devices, device)->interview.stale == 0,
          "each of its five questions asked once");
    CHECK(s_test.model.coordinator == TEST_COORDINATOR_IEEE, "the model knows the coordinator from the network's state");
    CHECK(s_test.devices.running == 0 && s_test.queueDropped == 0, "no interview is left running");
    CHECK(device && Device_StateOf(&s_test.devices, device)->isMatched && Device_StateOf(&s_test.devices, device)->ddf.hasChoice && !Device_StateOf(&s_test.devices, device)->ddf.isTentative &&
          strcmp(DdfIndex_Path(&s_ddf, Device_StateOf(&s_test.devices, device)->ddf.chosen), "ledvance/ledvance_plug_eu_em_t.json") == 0,
          "and what it told the model matches it to its own DDF, among the real ones");
    CHECK(device && Device_StateOf(&s_test.devices, device)->ddf.hasChoice &&
              DdfLoad_Compiled(&s_ddfLoad, Device_StateOf(&s_test.devices, device)->ddf.chosen) &&
              DdfLoad_Compiled(&s_ddfLoad, Device_StateOf(&s_test.devices, device)->ddf.chosen)->subDeviceCount == 3,
          "compiled as it joined: a smart plug, a consumption sensor and a power sensor");

    testRunFor(5000);
    CHECK(testCount(DEVICE_EVENT_INTERVIEWED) == 1, "nor started again");
}

static void testSend(uint16_t profileId, uint8_t endpoint, uint16_t clusterId, const uint8_t *asdu, uint32_t length)
{
    ZigbeeApsDataRequest request;

    memset(&request, 0, sizeof(request));
    request.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request.dstAddress = s_test.plug.networkAddress;
    request.dstEndpoint = endpoint;
    request.srcEndpoint = endpoint;
    request.profileId = profileId;
    request.clusterId = clusterId;
    memcpy(request.asdu, asdu, length);
    request.asduLength = (uint16_t)length;
    CHECK(Zigbee_ApsDataRequest(&s_test.net, &request) == DC_OK, "the network takes the test's request");
}

static uint32_t testItemEvents(int type, const char *name)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < s_test.modelEventCount; i++)
    {
        if (s_test.modelEvents[i].type == type && strcmp(DcAtoms_Text(s_test.model.atoms, s_test.modelEvents[i].item->def->name).text, name) == 0)
            count++;
    }

    return count;
}

/* attr/swversion set by its script, in any sub-device */
static uint32_t testVersionEvents(void)
{
    return testItemEvents(MODEL_EVENT_ITEM_SET, "attr/swversion") +
           testItemEvents(MODEL_EVENT_ITEM_CHANGED, "attr/swversion");
}

/* A frame from the plug as the network gives it, straight to the model. */
static void testIndication(uint8_t srcEndpoint, const uint8_t *asdu, uint32_t length)
{
    ZigbeeApsDataIndication indication;

    memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = s_test.plug.networkAddress;
    indication.srcEndpoint = srcEndpoint;
    indication.dstEndpoint = MODEL_ENDPOINT;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0006;
    memcpy(indication.asdu, asdu, length);
    indication.asduLength = (uint16_t)length;
    testDeviceIndication(&indication);
}

static void testZclServerEvent(void *context, const ZclServerEvent *event)
{
    (void)context;
    (void)event;
    s_test.zclServerEvents++;
}

/* zcl_server beside the device layer, as the core runs it */
static void testZclServer(void)
{
    ZclServerSink sink;

    Dc_memset(&sink, 0, sizeof(sink));
    sink.event = testZclServerEvent;
    sink.wallMs = 0;
    sink.utcOffset = 0;
    sink.context = 0;
    ZclServer_Init(&s_test.zclServer, &s_test.model, &s_test.apsde, &sink);
    s_test.zclServerEvents = 0;
}

/* A frame from the plug of a cluster, to an address mode, address and endpoint, through the
   device layer and zcl_server; 1 when one of them answered it, with *answer its frame. */
static int testFrameAnswered(uint16_t cluster, uint8_t dstAddrMode, uint16_t dstAddress, uint8_t dstEndpoint,
                             const uint8_t *asdu, uint32_t length, ZigbeeApsDataRequest *answer)
{
    ZigbeeApsDataIndication indication;
    ApsdeIndication read;
    uint32_t before = s_test.answersSent;

    memset(&indication, 0, sizeof(indication));
    indication.dstAddrMode = dstAddrMode;
    indication.dstAddress = dstAddress;
    indication.dstEndpoint = dstEndpoint;
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = s_test.plug.networkAddress;
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = cluster;
    memcpy(indication.asdu, asdu, length);
    indication.asduLength = (uint16_t)length;
    Apsde_ReadIndication(&indication, &read);
    ZclServer_OnIndication(&s_test.zclServer, &read, Device_OnIndication(&s_test.devices, &read, s_test.nowMs),
                           s_test.nowMs);
    *answer = s_test.lastAnswer;
    return s_test.answersSent != before;
}

static int testIsDefault(const ZigbeeApsDataRequest *answer, uint16_t cluster, const uint8_t *expected, uint32_t length)
{
    return answer->clusterId == cluster && answer->dstAddress == s_test.plug.networkAddress &&
           answer->dstEndpoint == 0x01 && answer->srcEndpoint == MODEL_ENDPOINT && answer->profileId == 0x0104 &&
           answer->asduLength == length && memcmp(answer->asdu, expected, length) == 0;
}

/* The Default Response (ZCL 2.5.12.2) to the plug's frames, as the interviewed plug sends
   them: SUCCESS to a report asking for one, none when it does not; UNSUP_COMMAND to a
   command no item takes, though it asks for none; UNSUPPORTED_CLUSTER to a read of
   Thermostat, which the coordinator's endpoint does not serve, and Basic's answer to one of
   Basic, which it does; none to a groupcast, a broadcast, a Default Response, nor to a Query
   Next Image Request, which its own answer answers; each status's first told. */
static void testDefaultResponses(void)
{
    static const uint8_t reportAsking[] = { 0x08, 0x50, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    static const uint8_t reportQuiet[] = { 0x18, 0x51, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    static const uint8_t success[] = { 0x10, 0x50, 0x0b, 0x0a, 0x00 };
    static const uint8_t strange[] = { 0x19, 0x52, 0x40 };
    static const uint8_t unsupported[] = { 0x10, 0x52, 0x0b, 0x40, 0x81 };
    static const uint8_t readThermostat[] = { 0x10, 0x53, 0x00, 0x00, 0x00 };
    static const uint8_t noCluster[] = { 0x18, 0x53, 0x0b, 0x00, 0xc3 };
    static const uint8_t readBasic[] = { 0x10, 0x54, 0x00, 0x00, 0x00 };
    static const uint8_t basicVersion[] = { 0x18, 0x54, 0x01, 0x00, 0x00, 0x00, 0x20, 0x02 };
    static const uint8_t defaultIn[] = { 0x08, 0x55, 0x0b, 0x01, 0x00 };
    static const uint8_t query[] = { 0x01, 0x56, 0x01, 0x00, 0x89, 0x11, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00 };
    static const uint8_t queryShort[] = { 0x01, 0x57, 0x01, 0x00, 0x89 };
    ZigbeeApsDataRequest answer;
    uint32_t told;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE, TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS);
    testZclServer();
    CHECK(testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, reportAsking, sizeof(reportAsking), &answer) &&
              testIsDefault(&answer, 0x0006, success, sizeof(success)),
          "a report asking for one: SUCCESS, client to server, its sequence number, to its endpoint");
    CHECK(!testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, reportQuiet, sizeof(reportQuiet), &answer),
          "one asking for none: none");
    CHECK(testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, strange, sizeof(strange), &answer) &&
              testIsDefault(&answer, 0x0006, unsupported, sizeof(unsupported)),
          "a command no item takes, asking for none: UNSUP_COMMAND, an error being always answered");
    CHECK(testFrameAnswered(0x0201, ZIGBEE_ADDR_MODE_IEEE, 0x0000, MODEL_ENDPOINT, readThermostat, sizeof(readThermostat),
                            &answer) &&
              testIsDefault(&answer, 0x0201, noCluster, sizeof(noCluster)),
          "a read of Thermostat, to the coordinator's IEEE address: UNSUPPORTED_CLUSTER, server to client");
    CHECK(testFrameAnswered(0x0000, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, readBasic, sizeof(readBasic), &answer) &&
              testIsDefault(&answer, 0x0000, basicVersion, sizeof(basicVersion)),
          "a read of Basic's ZCL version, which the coordinator serves: its Read Attributes Response, no Default Response");
    CHECK(!testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_GROUP, 0x4e20, MODEL_ENDPOINT, strange, sizeof(strange), &answer) &&
              !testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0xfffd, MODEL_ENDPOINT, strange, sizeof(strange), &answer) &&
              !testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0x0000, 0xff, strange, sizeof(strange), &answer) &&
              !testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0x0000, 0x02, strange, sizeof(strange), &answer),
          "none to a groupcast, a broadcast, an error to the broadcast endpoint, nor to an endpoint not the coordinator's");
    CHECK(testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0x0000, 0xff, reportAsking, sizeof(reportAsking), &answer),
          "a SUCCESS to the broadcast endpoint, which is unicast still");
    CHECK(!testFrameAnswered(0x0006, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, defaultIn, sizeof(defaultIn), &answer),
          "never to a Default Response");
    CHECK(testFrameAnswered(0x0019, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, query, sizeof(query), &answer) &&
              answer.clusterId == 0x0019 && answer.asdu[2] == 0x02 && s_test.answersSent > 0,
          "a Query Next Image Request: its own answer, Query Next Image Response, and no Default Response beside it");
    told = s_test.answersSent;
    (void)testFrameAnswered(0x0019, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, query, sizeof(query), &answer);
    CHECK(s_test.answersSent == told + 1, "one answer to each");
    CHECK(testFrameAnswered(0x0019, ZIGBEE_ADDR_MODE_NWK, 0x0000, MODEL_ENDPOINT, queryShort, sizeof(queryShort), &answer) &&
              answer.asdu[2] == 0x0b && answer.asdu[4] == 0x80,
          "one too short to answer: MALFORMED_COMMAND");
    CHECK(s_test.model.stats.defaultSuccess == 2 && s_test.model.stats.defaultUnsupported == 1 &&
              s_test.model.stats.defaultNoCluster == 1 && s_test.model.stats.defaultMalformed == 1,
          "each counted by its status");

    CHECK(s_test.zclServerEvents == 4, "the first of each status told, the others counted");
}

/* The plug's On/Off reports reach state/on through its DDF's parse function and script. */
static void testReportsReachItems(void)
{
    static const uint8_t toggle[] = { 0x11, 0x15, 0x02 };
    static const uint8_t reportOff[] = { 0x18, 0x40, 0x0a, 0x00, 0x00, 0x10, 0x00 };
    static const uint8_t reportOn[] = { 0x18, 0x41, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    static const uint8_t reportOffBySomeone[] = { 0x1c, 0x5f, 0x11, 0x41, 0x0a, 0x00, 0x00, 0x10, 0x00 };
    static const uint8_t readFailedThenOther[] = { 0x18, 0x42, 0x01, 0x00, 0x00, 0x86, 0x00, 0x40, 0x00, 0x10, 0x00 };
    static const uint8_t readOff[] = { 0x18, 0x43, 0x01, 0x00, 0x00, 0x00, 0x10, 0x00 };
    static const uint8_t readElectrical[] = { 0x00, 0x30, 0x00, 0x05, 0x05, 0x08, 0x05, 0x0b, 0x05, 0x05, 0x06 };
    static const uint8_t readSummation[] = { 0x00, 0x31, 0x00, 0x00, 0x00 };
    const ModelDevice *device;
    const ModelItem *on;
    const ModelItem *modelId;
    const ModelItem *voltage;
    const ModelItem *current;
    const ModelItem *power;
    const ModelItem *divisor;
    const ModelItem *consumption;
    const DevAttribute *plugOn;
    uint32_t changes;
    uint32_t runs;
    uint32_t reads;
    uint32_t versions;              /* attr/swversion set, then the version's answers: the plug's three sub-devices each have it */

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE, TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && testModelEventOf(MODEL_EVENT_RESOURCES, TEST_PLUG_IEEE) != 0 && device->resourceCount == 3,
          "the interviewed plug gets its DDF's resources: smart plug, power and consumption");
    on = 0;

    if (device)
        on = Model_ItemOf(&s_test.model, device, 0, "state/on");

    CHECK(on && on->type == MODEL_ITEM_BOOL && on->isSet && on->number == 0,
          "its state/on is a Bool, from the generic item, false by its default");
    modelId = 0;

    if (device)
        modelId = Model_ItemOf(&s_test.model, device, 2, "attr/modelid");

    CHECK(modelId && strcmp(DC_TEXT_GET(modelId->text).text, DEV_PLUG_MODEL) == 0 && s_test.model.stats.scriptRuns == 6,
          "the Basic answer that ends the interview sets attr/manufacturername and attr/modelid, in each sub-device");

    if (!device || !on)
        return;

    /* the model binds the plug's On/Off, metering and electrical measurement to the coordinator, as its DDF says */
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE, TEST_BIND_WITHIN_MS);
    CHECK(testModelEventOf(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE) != 0 && Device_StateOf(&s_test.devices, device)->bind.round == 1,
          "the interviewed plug's first binding round ends");
    CHECK(Device_StateOf(&s_test.devices, device)->bind.bindingCount == 3 && Device_StateOf(&s_test.devices, device)->bind.reportCount == 6 && testCount(DEVICE_EVENT_BOUND) == 3 &&
          s_test.model.stats.bindingsMade == 3, "its three unicast bindings are made");
    CHECK(Device_StateOf(&s_test.devices, device)->bind.mgmtBind == BIND_ROUND_MGMT_SUPPORTED, "after reading its binding table, which it serves");
    CHECK(s_test.model.stats.reportsConfigured == 6 && testCount(DEVICE_EVENT_REPORTING) == 3 &&
          s_test.plug.stats.configureFrames == 3 && s_test.plug.stats.configReads == 3,
          "the reports of each read back, not found, and configured: one On/Off, one metering, four electrical");
    plugOn = Dev_Attribute(&s_test.plug, DEV_PLUG_ENDPOINT, 0x0006, 0x0000);
    CHECK(plugOn && plugOn->isReported && plugOn->minSeconds == 1 && plugOn->maxSeconds == 300,
          "the plug reports On/Off every 1 to 300 s, as the DDF asks");
    CHECK(s_test.model.stats.bindingRoundsFailed == 0 && Device_StateOf(&s_test.devices, device)->bind.stale == 0 && s_test.queueDropped == 0,
          "without a failure or a stale answer");

    testRunFor(TEST_REPORT_WITHIN_MS);
    CHECK(plugOn && plugOn->value[0] == 1 && s_test.plug.stats.reports >= 1 && on->number == 1 &&
          testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/on") == 1,
          "the first report, on as the plug starts, changes state/on from its default to true");
    runs = s_test.model.stats.scriptRuns;
    reads = s_test.model.stats.readsAnswered;
    versions = testVersionEvents();

    testSend(0x0104, DEV_PLUG_ENDPOINT, 0x0006, toggle, sizeof(toggle));
    testRunFor(TEST_REPORT_WITHIN_MS);
    CHECK(plugOn && plugOn->value[0] == 0 && on->number == 0 && testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/on") == 2,
          "a Toggle's report, off, changes it to false");

    testSend(0x0104, DEV_PLUG_ENDPOINT, 0x0006, toggle, sizeof(toggle));
    testRunFor(TEST_REPORT_WITHIN_MS);
    CHECK(plugOn && plugOn->value[0] == 1 && on->number == 1 && testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/on") == 3,
          "and the next, on, back");
    versions = (testVersionEvents() - versions) / 3;
    CHECK(versions > 0 && s_test.model.stats.scriptErrors == 0 &&
              s_test.model.stats.scriptRuns ==
                  runs + 6 + (s_test.model.stats.readsAnswered - reads - versions) + 3 * versions,
          "each toggle's three reports, On/Off, current and power, ran their items' scripts once, without an error, "
          "each read answered meanwhile its item's, and the version's the attr/swversion of each sub-device");

    testIndication(DEV_PLUG_ENDPOINT, reportOn, sizeof(reportOn));
    CHECK(on->number == 1 && testItemEvents(MODEL_EVENT_ITEM_SET, "state/on") == 1 &&
          testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/on") == 3, "the same value again is set, not changed");

    changes = testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/on");
    runs = s_test.model.stats.scriptRuns;

    testIndication(0x02, reportOff, sizeof(reportOff));
    CHECK(on->number == 1, "a report from another endpoint than the sub-device's changes nothing");
    testIndication(DEV_PLUG_ENDPOINT, reportOffBySomeone, sizeof(reportOffBySomeone));
    CHECK(on->number == 1, "nor does one with a manufacturer code the item does not name");
    testIndication(DEV_PLUG_ENDPOINT, readFailedThenOther, sizeof(readFailedThenOther));
    CHECK(on->number == 1, "nor a Read Attributes Response whose OnOff failed, beside another attribute");
    CHECK(testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/on") == changes && s_test.model.stats.scriptRuns == runs,
          "and none of them ran the script, or told a change");
    testIndication(DEV_PLUG_ENDPOINT, readOff, sizeof(readOff));
    CHECK(on->number == 0 && testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/on") == changes + 1,
          "while one that read it off does");

    /* the power sub-device's items from one Read Attributes of the electrical measurement cluster */
    testSend(0x0104, DEV_PLUG_ENDPOINT, 0x0b04, readElectrical, sizeof(readElectrical));
    testSend(0x0104, DEV_PLUG_ENDPOINT, 0x0702, readSummation, sizeof(readSummation));
    testRunFor(TEST_REPORT_WITHIN_MS);
    /* the DDF's sub-devices in its order: the plug, consumption, power */
    voltage = Model_ItemOf(&s_test.model, device, 2, "state/voltage");
    current = Model_ItemOf(&s_test.model, device, 2, "state/current");
    power = Model_ItemOf(&s_test.model, device, 2, "state/power");
    divisor = Model_ItemOf(&s_test.model, device, 2, "state/power_divisor");
    consumption = Model_ItemOf(&s_test.model, device, 1, "state/consumption");

    CHECK(voltage && current && voltage->number == 230 && current->number == 21,
          "a Read Attributes of 0x0B04 sets state/voltage and state/current");
    CHECK(power && divisor && divisor->number == 10 && power->number == 0,
          "and state/power: the power script divides 40 by the divisor already reported, 10, and the divisor's own "
          "divides the power again, to 0 W, as deCONZ v2 does");
    CHECK(consumption && consumption->type == MODEL_ITEM_INTEGER64 && consumption->number == 1234,
          "a Read Attributes of metering sets the UInt64 state/consumption");
    CHECK(s_test.model.stats.scriptErrors == 0, "and no script failed");
}

/* An hour on, the next round finds the bindings in the table and the reports as configured. */
static void testBindingsHourLater(void)
{
    const ModelDevice *device;
    uint32_t configureFrames;
    uint32_t configReads;
    uint32_t sent;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && Device_StateOf(&s_test.devices, device)->bind.round == 1, "the first round is done");

    if (!device)
        return;

    configureFrames = s_test.plug.stats.configureFrames;
    configReads = s_test.plug.stats.configReads;
    sent = s_test.bindRequestsSent;
    testRunFor(BIND_ROUND_CHECK_MS - TEST_BIND_WITHIN_MS);
    CHECK(Device_StateOf(&s_test.devices, device)->bind.round == 1 && s_test.bindRequestsSent == sent, "nothing is asked before the hour is up");
    testRunFor(2 * TEST_BIND_WITHIN_MS);
    CHECK(Device_StateOf(&s_test.devices, device)->bind.round == 2 && testCount(DEVICE_EVENT_BINDINGS_CHECKED) == 2, "then the second round ends");
    CHECK(s_test.model.stats.bindingsMade == 3 && testCount(DEVICE_EVENT_BOUND) == 3,
          "the table read holds the three bindings, so none is made again");
    CHECK(s_test.plug.stats.configReads == configReads + 1 && s_test.model.stats.reportsVerified == 6,
          "On/Off's report is read back as the DDF has it, and with it every report configured in the first round "
          "counts as checked, as deCONZ v2's busy mark has it: the others are not read for another hour");
    CHECK(s_test.plug.stats.configureFrames == configureFrames && s_test.model.stats.reportsConfigured == 6,
          "none is configured again");
    CHECK(s_test.bindRequestsSent == sent + 2 && s_test.model.stats.bindingRoundsFailed == 0,
          "two requests in all: the table and one read");
}

/* A Bind_req from the test, of the plug's On/Off to dst's endpoint. */
static void testBindPlug(uint64_t dst, uint8_t dstEndpoint)
{
    uint8_t bind[22];
    uint32_t i;

    bind[0] = 0x70;

    for (i = 0; i < 8; i++)
    {
        bind[1 + i] = (uint8_t)(TEST_PLUG_IEEE >> (8 * i));
        bind[13 + i] = (uint8_t)(dst >> (8 * i));
    }

    bind[9] = DEV_PLUG_ENDPOINT;
    bind[10] = 0x06;
    bind[11] = 0x00;
    bind[12] = ZDP_ADDR_MODE_IEEE;
    bind[21] = dstEndpoint;
    testSend(ZDP_PROFILE, 0x00, ZDP_BIND_REQ, bind, sizeof(bind));
    testRunFor(1000);
}

/* A binding to the coordinator that the DDF no longer names, as one an updated DDF
   left behind, is removed in the next round; one to another device is not touched. */
static void testStrayRemoved(void)
{
    const ModelDevice *device;
    const TestEvent *unbound;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && Device_StateOf(&s_test.devices, device)->bind.round == 1 && s_test.model.stats.bindingsRemoved == 0,
          "the first round finds nothing to remove");

    if (!device)
        return;

    /* On/Off to the coordinator's endpoint 2, as a DDF that said dst.ep 2 before would have made it */
    testBindPlug(TEST_COORDINATOR_IEEE, 0x02);
    testBindPlug(TEST_ROUTER_IEEE, 0x01);
    testRunUntil(DEVICE_EVENT_UNBOUND, TEST_PLUG_IEEE, BIND_ROUND_CHECK_MS + TEST_BIND_WITHIN_MS);
    unbound = testModelEventOf(DEVICE_EVENT_UNBOUND, TEST_PLUG_IEEE);
    CHECK(unbound && unbound->stray.clusterId == 0x0006 && unbound->stray.srcEndpoint == 0x01 &&
          unbound->stray.dstEndpoint == 0x02, "the next round unbinds On/Off to the coordinator's endpoint 2");
    testRunFor(TEST_BIND_WITHIN_MS);
    CHECK(s_test.model.stats.bindingsRemoved == 1 && testCount(DEVICE_EVENT_UNBOUND) == 1 &&
          s_test.model.stats.unbindsRefused == 0, "that one only: the binding to another device stays");
    CHECK(Device_StateOf(&s_test.devices, device)->bind.strayCount == 0 && Device_StateOf(&s_test.devices, device)->bind.isTableWhole && Device_StateOf(&s_test.devices, device)->bind.state == BIND_ROUND_READY,
          "the round after it reads the table again and finds no stray");
    CHECK(s_test.model.stats.bindingsMade == 3 && s_test.model.stats.bindingRoundsFailed == 0,
          "while the DDF's own bindings stand, none made again");
}

/* The plug back from its saved state, as devsim runs it on air: its bindings and address
   map are not in the state, so the announcement's round binds it again; its reports
   reach the coordinator at once. */
static void testRestoredPlugReports(void)
{
    static Zb_State state;
    const ModelDevice *device;
    const ModelItem *voltage;
    DevProfile profile;
    DevStart start;
    uint32_t made;
    uint32_t endMs;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    CHECK(Zb_StackCapture(&s_test.plug.stack, 1, &state) == ZB_OK, "the bound plug's network is captured");
    Dev_Stop(&s_test.plug);
    endMs = s_test.nowMs + 1000;

    while (s_test.nowMs < endMs && !s_test.plug.isStopped)
        testTurn();

    s_test.hasPlug = 0;
    testRunFor(5000);
    made = s_test.model.stats.bindingsMade;
    Dev_LedvancePlug(&profile);
    Sim_InitNode(&s_test.plugNode, TEST_PLUG_IEEE);
    memset(&start, 0, sizeof(start));
    start.radio = LoopbackRadio_Seam(&s_test.plugNode.radio);
    start.channelMask = (uint32_t)1 << TEST_CHANNEL;
    start.entropy = testEntropy;
    start.state = &state;
    start.channel = TEST_CHANNEL;
    start.announceAfterRestore = 1;
    CHECK(Dev_Start(&s_test.plug, &profile, &start) == DC_OK, "it starts again from its state");
    s_test.hasPlug = 1;
    testRunFor(TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && testCount(DEVICE_EVENT_ANNOUNCED) == 1 && testCount(DEVICE_EVENT_BINDINGS_CHECKED) == 2,
          "its announcement starts a round, which ends");
    CHECK(s_test.model.stats.bindingsMade == made + 3, "and binds it again: its table did not survive the restore");
    voltage = 0;

    if (device)
        voltage = Model_ItemOf(&s_test.model, device, 2, "state/voltage");

    /* the restore maps the trust centre the state names, so its bindings resolve at once */
    CHECK(s_test.plug.stats.reports == 6 && s_test.plug.stats.sendsFailed == 0 && voltage && voltage->number == 230,
          "the reports the configure sets off after the restore all reach the items: 230 V");
}

/* A round the plug does not answer fails, is told once, and is tried again until one is done. */
static void testBindingsRetried(void)
{
    const ModelDevice *device;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE, TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && BindRound_IsRunning(&Device_StateOf(&s_test.devices, device)->bind), "the first round starts with the interview's end");

    if (!device)
        return;

    /* deaf for a while: the table's request goes unanswered */
    s_test.hasPlug = 0;
    testRunFor(4 * BIND_ROUND_TICK_MS);
    s_test.hasPlug = 1;
    CHECK(s_test.model.stats.bindingRoundsFailed >= 1 && testCount(DEVICE_EVENT_BINDINGS_FAILED) == 1,
          "the rounds fail, and the first failure is told, once");
    CHECK(Device_StateOf(&s_test.devices, device)->bind.round == 0 && s_test.model.stats.bindingsMade == 0, "nothing is bound yet");
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE, TEST_BIND_WITHIN_MS + BIND_ROUND_TICK_MS);
    CHECK(Device_StateOf(&s_test.devices, device)->bind.round == 1 && s_test.model.stats.bindingsMade == 3 && s_test.model.stats.reportsConfigured == 6,
          "the plug heard again, the next try makes every binding and report");
    CHECK(Device_StateOf(&s_test.devices, device)->bindFailures == 0, "and the count of failures starts over");
}

/* Answers about reporting matched no stricter than deCONZ v2 matches them. A plug that
   answers both from its other endpoint, and a read of its configuration with a sequence
   number of its own, is bound and configured, and an hour later read back as it was. */
static void testQuirkyReportingAnswers(void)
{
    const ModelDevice *device;
    uint32_t configureFrames;

    testSetUp();
    testStartPlug();
    s_test.plug.quirks.reportingEndpoint = 0xf2;
    s_test.plug.quirks.readSequenceOffset = 0x40;
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && Device_StateOf(&s_test.devices, device)->bind.round == 1 && s_test.model.stats.bindingRoundsFailed == 0,
          "the first round ends and none fails, though every answer about reporting comes from endpoint 242");
    CHECK(s_test.model.stats.bindingsMade == 3 && s_test.model.stats.reportsConfigured == 6,
          "the three bindings made and the six reports configured");

    if (!device)
        return;

    configureFrames = s_test.plug.stats.configureFrames;
    testRunFor(BIND_ROUND_CHECK_MS + TEST_BIND_WITHIN_MS);
    CHECK(Device_StateOf(&s_test.devices, device)->bind.round == 2 && s_test.model.stats.reportsVerified == 6 &&
          s_test.plug.stats.configureFrames == configureFrames && s_test.model.stats.bindingRoundsFailed == 0,
          "an hour later the read-back, its sequence number not the one asked, finds them as configured");
}

/* A device that answers Read Reporting Configuration with UNSUP_GENERAL_COMMAND has its
   reports configured all the same, each round. */
static void testReportingReadRefused(void)
{
    const ModelDevice *device;
    uint32_t configureFrames;

    testSetUp();
    testStartPlug();
    s_test.plug.quirks.refusesReportingRead = 1;
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && Device_StateOf(&s_test.devices, device)->bind.round == 1 && s_test.model.stats.bindingRoundsFailed == 0 &&
          s_test.model.stats.reportsConfigured == 6 && s_test.plug.stats.configReads == 0,
          "every read of the configuration refused, the six reports are configured, and the round ends");

    if (!device)
        return;

    configureFrames = s_test.plug.stats.configureFrames;
    testRunFor(BIND_ROUND_CHECK_MS + TEST_BIND_WITHIN_MS);
    CHECK(Device_StateOf(&s_test.devices, device)->bind.round == 2 && s_test.plug.stats.configureFrames == configureFrames + 3 &&
          s_test.model.stats.bindingRoundsFailed == 0,
          "and configured again an hour later, one frame a binding, as nothing can be read back");
}

/* A device that answers Configure Reporting with a Default Response of its status: the
   status is taken and the round ends. */
static void testConfiguredByDefaultResponse(void)
{
    const ModelDevice *device;

    testSetUp();
    testStartPlug();
    s_test.plug.quirks.configuresByDefaultResponse = 1;
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && Device_StateOf(&s_test.devices, device)->bind.round == 1 && s_test.model.stats.bindingRoundsFailed == 0 &&
          s_test.model.stats.reportsConfigured == 6 && s_test.plug.stats.configureFrames == 3,
          "each Configure Reporting answered by a Default Response of SUCCESS: the six reports configured, the round "
          "ended");
}

static uint64_t s_wallMs;             /* the wall clock a new run's model is given; 0: none */

/* The model of a run started anew, as p4 starts: the kept devices first, then the network's state. */
static void testNewRun(const ModelDbDevice *kept, uint32_t count)
{
    ModelSink sink;
    DeviceSink deviceSink;
    ApsdeSink apsdeSink;
    ZigbeeInfo info;

    apsdeSink.dataRequest = testModelRequest;
    apsdeSink.context = 0;
    deviceSink.event = testDeviceEvent;
    deviceSink.context = 0;
    sink.event = testModelEvent;
    sink.context = 0;
    Model_Init(&s_test.model, &sink, Harness_Atoms());
    Apsde_Init(&s_test.apsde, &apsdeSink);
    Device_Init(&s_test.devices, &s_test.model, &s_test.apsde, &deviceSink);
    ZdpMgmtLqi_Init(&s_test.mgmtLqi, &s_test.model, &s_test.apsde);
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    Device_SetCommands(&s_test.devices, &s_ddfGeneric);
    Model_SetWallClock(&s_test.model, s_wallMs);
    s_test.modelEventCount = 0;
    Device_Restore(&s_test.devices, kept, count, s_test.nowMs);
    memset(&info, 0, sizeof(info));
    info.state = ZIGBEE_STATE_UP;
    info.ieee = TEST_COORDINATOR_IEEE;
    testOnState(&info);
}

/* The bound plug kept in deCONZ v2's tables, through SQL as the store writes and reads them. */
static void testKeepPlug(ModelDbDevice *out)
{
    static ModelDbLoaded kept;
    const ModelDevice *device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    ModelDbDevice written;
    SqlDb *db = 0;

    Dc_memset(out, 0, sizeof(*out));
    CHECK(device && Model_ToDbDevice(&s_test.model, device, &written) && written.subCount == 3,
          "the interviewed plug is to be kept with its three sub-devices");
    written.isPinned = 1;               /* put on the map by its user */
    written.pinX = -240;
    written.pinY = 75;
    CHECK(Sql_Init() == DC_OK && Sql_Open(":memory:", &db) == DC_OK && ModelDb_Write(db, &written) == DC_OK &&
          ModelDb_Read(db, &kept) == DC_OK && kept.count == 1, "written to deCONZ v2's tables and read back");

    if (db)
        Sql_Close(db);

    if (kept.count == 1)
        *out = kept.devices[0];
}

/* A restart: the plug known from what was kept, its resources made without a question, and
   the first round, every report read back, finding them as the last run left them. */
static void testKeptPlugRestarts(void)
{
    ModelDbDevice kept;
    const ModelDevice *device;
    uint32_t configureFrames;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    testKeepPlug(&kept);
    CHECK(Dc_streq(DC_TEXT_GET(kept.model).text, "PLUG EU EM T") && kept.simpleCount == 2, "kept with its names and both descriptors");
    configureFrames = s_test.plug.stats.configureFrames;
    s_test.requestsSent = 0;
    s_test.bindRequestsSent = 0;
    testNewRun(&kept, 1);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device && device->isKept && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_DONE && device->resourceCount == 3 &&
          testModelEventOf(MODEL_EVENT_RESTORED, TEST_PLUG_IEEE) != 0,
          "the new run knows the plug before it is heard: matched, its three sub-devices made");
    CHECK(device && device->isPinned && device->pinX == -240 && device->pinY == 75 &&
              Model_ToDbDevice(&s_test.model, device, &kept) && kept.isPinned && kept.pinX == -240 && kept.pinY == 75,
          "in its place on the map, kept so again");
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE, TEST_BIND_WITHIN_MS);
    CHECK(s_test.requestsSent == 0 && s_test.model.stats.bindingRoundsDone == 1 && device && Device_StateOf(&s_test.devices, device)->bind.round == 1,
          "no question of an interview; its first round is done");
    CHECK(s_test.model.stats.bindingsMade == 0 && s_test.model.stats.reportsVerified == 6 &&
          s_test.plug.stats.configureFrames == configureFrames,
          "the table holds its three bindings and every report reads back as configured: nothing is made again");
}

/* The model's item of the device by its name, in whichever sub-device holds it first. */
static const ModelItem *testItemOf(const ModelDevice *device, const char *name)
{
    const ModelItem *item = 0;
    uint32_t r;

    for (r = 0; device && !item && r < device->resourceCount; r++)
        item = Model_ItemOf(&s_test.model, device, r, name);

    return item;
}

/* A restart, as deCONZ v2's device tick reads a device: the kept plug's items, none heard
   in the new run, are read once the network has been up 8 s; the attribute it has not is
   not read again; nothing is read again before its interval. Then it falls silent: its
   reads rest longer after each visit that nothing answered, so what is sent to it stays
   bounded; heard again, the rest is over. */
static void testKeptPlugRead(void)
{
    static const uint8_t toggle[] = { 0x11, 0x16, 0x02 };
    ModelDbDevice kept;
    const ModelDevice *device;
    const ModelItem *voltage;
    const ModelItem *divisor;
    DevAttribute *hidden;
    uint32_t reads;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    testKeepPlug(&kept);

    /* a plug whose firmware lacks the power divisor: its read is answered unsupported */
    hidden = Dev_Attribute(&s_test.plug, DEV_PLUG_ENDPOINT, 0x0b04, 0x0605);

    if (hidden)
        hidden->id = 0xfffe;

    s_test.readRequestsSent = 0;
    testNewRun(&kept, 1);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    voltage = testItemOf(device, "state/voltage");
    divisor = testItemOf(device, "state/power_divisor");
    CHECK(voltage && !voltage->isHeard && divisor, "kept: its voltage not heard in the new run");

    testRunFor(DEVICE_READ_BOOT_MS - 100);
    CHECK(s_test.readRequestsSent == 0, "nothing read before the network has been up 8 s");
    testRunFor(10000);
    CHECK(s_test.model.stats.readsSent > 0 && s_test.model.stats.readsAnswered > 0 && voltage && voltage->isHeard &&
          voltage->number == 230, "then its items are read (the plug says 230 V), and the voltage comes from the plug's answer");
    CHECK(divisor && Device_ItemOfConst(&s_test.devices, divisor)->isUnsupported && s_test.model.stats.attributesUnsupported == 1,
          "the power divisor, an attribute the plug has not, is marked and not read again");
    CHECK(s_test.model.stats.readsGivenUp == 0 && device && !device->isUnreachable, "every read answered");

    reads = s_test.model.stats.readsSent;
    testRunFor(60000);
    CHECK(s_test.model.stats.readsSent == reads, "a minute on, nothing is due again: its intervals are 360 s and more");

    /* silent for two hours: its reads go out without an APS acknowledgement, so the network
       confirms them; only the rest after each quiet visit bounds them */
    s_test.hasPlug = 0;
    testRunFor(2u * 3600u * 1000u);
    CHECK(device && Device_StateOf(&s_test.devices, device)->read.quiet >= 10 && s_test.model.stats.readsSent - reads <= 3 * 13,
          "silent: each visit ends with its first item, the rests double, and two hours cost it 39 reads at most");

    s_test.hasPlug = 1;
    testSend(0x0104, DEV_PLUG_ENDPOINT, 0x0006, toggle, sizeof(toggle));
    testRunFor(TEST_REPORT_WITHIN_MS);
    CHECK(device && Device_StateOf(&s_test.devices, device)->read.quiet == 0, "its report heard: the rest is over");

    if (hidden)
        hidden->id = 0x0605;
}

static uint32_t testStoreItems(const ModelDevice *device, int isFlush, ModelDbItems *out)
{
    ModelItemsDue due;
    uint32_t count = Model_CopyItemsDue(&s_test.model, device, isFlush, out, &due);

    Model_ItemsStored(&s_test.model, out, &due);
    return count;
}

/* Its items kept as deCONZ v2 keeps them, through SQL: the next run has their values from the
   start, and reads none of them before its refresh interval, as deCONZ v2's tick does. */
static void testKeptPlugItems(void)
{
    static ModelDbLoaded kept;
    static ModelDbItems items;
    ModelDbDevice written;
    const ModelDevice *device;
    const ModelItem *voltage;
    uint32_t stored = 0;
    SqlDb *db = 0;

    testSetUp();
    s_wallMs = (uint64_t)1794800000 * 1000u;
    Model_SetWallClock(&s_test.model, s_wallMs);
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    testRunFor(DEVICE_READ_BOOT_MS + 10000);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    voltage = testItemOf(device, "state/voltage");
    CHECK(voltage && voltage->isHeard && voltage->number == 230 && voltage->isStoreDue, "the plug's items read, due to be kept");

    if (device)
        stored = testStoreItems(device, 1, &items);

    CHECK(device && Model_ToDbDevice(&s_test.model, device, &written) && stored > 0 && Sql_Init() == DC_OK &&
          Sql_Open(":memory:", &db) == DC_OK && ModelDb_Write(db, &written) == DC_OK &&
          ModelDb_WriteItems(db, &items) == DC_OK && ModelDb_Read(db, &kept) == DC_OK && kept.count == 1 &&
          kept.devices[0].itemCount == stored, "kept with its items, each a row, and read back");

    if (db)
        Sql_Close(db);

    s_wallMs += 60000;
    s_test.readRequestsSent = 0;
    testNewRun(kept.devices, kept.count);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    voltage = testItemOf(device, "state/voltage");
    CHECK(voltage && voltage->number == 230 && voltage->isRestored &&
              s_test.model.stats.itemsRestored == stored + kept.devices[0].ownCount && kept.devices[0].ownCount > 0,
          "the new run has the voltage from the start, kept a minute ago, and the device's own rows");
    testRunFor(DEVICE_READ_BOOT_MS + 10000);
    CHECK(s_test.readRequestsSent == 0 && s_test.model.stats.readsSent == 0,
          "none of its items is read: each was set within its refresh interval");
    s_wallMs = 0;
}

/* A child's poll from address, as the network gives it, straight to the model. */
static void testPolledBy(uint16_t address)
{
    ZigbeePolled polled;

    memset(&polled, 0, sizeof(polled));
    polled.networkAddress = address;
    Device_OnPolled(&s_test.devices, &polled, s_test.nowMs);
}

/* A kept device that left, and five more: their rounds fail and are tried again for good, as
   deCONZ v2's are, without keeping the plug's from its end; a kept sleeper is asked nothing
   until it is heard, or polls. */
static void testKeptDevicesThatAreGone(void)
{
    ModelDbDevice kept[8];
    const ModelDevice *device;
    const ModelDevice *sleeper;
    uint32_t i;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    testKeepPlug(&kept[0]);

    for (i = 1; i < 8; i++)
    {
        kept[i] = kept[0];
        kept[i].ieee = 0x00212EFFFF990000u + i;
        kept[i].networkAddress = (uint16_t)(0x2200 + i);
    }

    /* the last a sleeper: its node descriptor's receiver off when idle */
    kept[7].nodeDesc[2] = (uint8_t)(kept[7].nodeDesc[2] & ~MODEL_CAPABILITY_RX_ON);
    s_test.sleeperAddress = kept[7].networkAddress;
    testNewRun(kept, 8);
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE, 3 * BIND_ROUND_CONFIRM_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    sleeper = Model_DeviceOf(&s_test.model, kept[7].ieee);
    CHECK(device && Device_StateOf(&s_test.devices, device)->bind.round == 1 && s_test.model.stats.devicesRestored == 8,
          "eight kept, six of them gone: the plug's first round is done all the same");
    testRunFor(2 * BIND_ROUND_CONFIRM_WITHIN_MS);
    CHECK(s_test.model.stats.bindingRoundsFailed >= 6 && testCount(DEVICE_EVENT_BINDINGS_FAILED) == 6,
          "the gone ones' rounds fail, each told once, and are tried again");
    CHECK(sleeper && Device_StateOf(&s_test.devices, sleeper)->bind.isWaitingOnAwake && s_test.sleeperRequests == 0,
          "the kept sleeper, not heard in this run, is asked nothing: its round waits until it is");
    testPolledBy(kept[7].networkAddress);
    CHECK(sleeper && sleeper->isHeard && !Device_StateOf(&s_test.devices, sleeper)->bind.isWaitingOnAwake &&
          (Device_StateOf(&s_test.devices, sleeper)->bind.isAwake || BindRound_IsRunning(&Device_StateOf(&s_test.devices, sleeper)->bind)),
          "it polls, so it is awake, as deCONZ v2 takes a MAC Data Request: its round waits no more, started, or "
          "awake until a round's place is free");
    testRunFor(2 * BIND_ROUND_CONFIRM_WITHIN_MS);
    CHECK(s_test.sleeperRequests > 0, "and is asked once a round's place is free");
}

/* A new run that keeps nothing hears the bound plug, which does not announce: the network knows it
   as its child, so the model takes it on its first frame and interviews it, as deCONZ v2 does a device
   its core knows; then matches it and binds it. */
static void testHeardPlugInterviewed(void)
{
    static const uint8_t on[] = { 0x01, 0x42, 0x01 };
    const ModelDevice *device;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    testNewRun(0, 0);
    CHECK(!Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE), "the new run knows no device");

    /* switched on, the plug answers and reports through its binding */
    testSend(0x0104, 0x01, 0x0006, on, sizeof(on));
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE, TEST_REPORT_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(testModelEventOf(DEVICE_EVENT_HEARD, TEST_PLUG_IEEE) != 0 && testCount(MODEL_EVENT_ADDED) == 0 &&
          s_test.model.stats.devicesHeard == 1, "its first frame adds it, told as heard, with no announcement");
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_DONE && device->networkAddress == s_test.plug.networkAddress &&
          device->capability == device->nodeDesc[2] && (device->capability & MODEL_CAPABILITY_RX_ON) != 0,
          "and it is interviewed at its address; its capability, receiver on, from its node descriptor");
    CHECK(device && Device_StateOf(&s_test.devices, device)->isMatched && device->resourceCount == 3, "matched, its three sub-devices made");
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE, TEST_BIND_WITHIN_MS);
    CHECK(testModelEventOf(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE) != 0 && s_test.model.stats.bindingsMade == 0,
          "and its round finds the bindings the last run made");
}

/* A frame from a kept sleeper at address, as the network gives it, straight to the model. */
static void testHeardFromSleeper(uint16_t address)
{
    static const uint8_t report[] = { 0x18, 0x01, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    ZigbeeApsDataIndication indication;

    memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = address;
    indication.srcEndpoint = 0x01;
    indication.dstEndpoint = MODEL_ENDPOINT;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0006;
    memcpy(indication.asdu, report, sizeof(report));
    indication.asduLength = (uint16_t)sizeof(report);
    testDeviceIndication(&indication);
}

/* A kept plug without the names a match needs, as deCONZ v2 keeps a device whose Basic was never read:
   the new run asks it once the network is up, receiver on; a kept sleeper without them waits. */
static void testKeptWithoutNames(void)
{
    ModelDbDevice kept[2];
    const ModelDevice *device;
    const ModelDevice *sleeper;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    testKeepPlug(&kept[0]);
    (void)DC_TEXT_SET(kept[0].manufacturer, DC_STR(""));
    (void)DC_TEXT_SET(kept[0].model, DC_STR(""));
    kept[1] = kept[0];
    kept[1].ieee = TEST_KEPT_IEEE;
    kept[1].networkAddress = 0x2299;
    kept[1].nodeDesc[2] = (uint8_t)(kept[1].nodeDesc[2] & ~MODEL_CAPABILITY_RX_ON);
    s_test.sleeperAddress = kept[1].networkAddress;
    s_test.requestsSent = 0;
    testNewRun(kept, 2);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(s_test.model.stats.devicesRestoredPart == 2 && device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_NODE_DESC &&
          s_test.requestsSent == 1, "both kept without names; the plug is asked as the network comes up, before it is heard");
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE, TEST_INTERVIEW_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    sleeper = Model_DeviceOf(&s_test.model, TEST_KEPT_IEEE);
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_DONE && s_test.requestsSent > 0 &&
          strcmp(DcAtoms_Text(s_test.model.atoms, device->model).text, "PLUG EU EM T") == 0,
          "the plug, receiver on, is interviewed without announcing, and has its names again");
    CHECK(device && Device_StateOf(&s_test.devices, device)->isMatched && device->resourceCount == 3, "and is matched");
    CHECK(sleeper && Device_StateOf(&s_test.devices, sleeper)->interview.state == INTERVIEW_IDLE && s_test.sleeperRequests == 0,
          "the sleeper, not heard, is asked nothing");
    testHeardFromSleeper(kept[1].networkAddress);
    CHECK(sleeper && Device_StateOf(&s_test.devices, sleeper)->interview.state == INTERVIEW_NODE_DESC && s_test.sleeperRequests == 1,
          "heard, it is awake: asked its node descriptor then");
}

static void testStartDimmer(void)
{
    DevProfile profile;
    DevStart start;

    Dev_IkeaRodret(&profile);
    Sim_InitNode(&s_test.dimmerNode, TEST_DIMMER_IEEE);
    Sim_AddNode(&s_test.air, &s_test.dimmerNode);
    memset(&start, 0, sizeof(start));
    start.radio = LoopbackRadio_Seam(&s_test.dimmerNode.radio);
    start.channelMask = (uint32_t)1 << TEST_CHANNEL;
    start.entropy = testEntropy;
    Dev_Start(&s_test.dimmer, &profile, &start);
    s_test.hasDimmer = 1;
}

/* A Bind_req from the test, of the dimmer's Level to a group of the test's choice. */
static void testBindDimmerToGroup(uint16_t group)
{
    ZigbeeApsDataRequest request;
    uint32_t i;

    memset(&request, 0, sizeof(request));
    request.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request.dstAddress = s_test.dimmer.networkAddress;
    request.clusterId = ZDP_BIND_REQ;
    request.asdu[0] = 0x71;

    for (i = 0; i < 8; i++)
        request.asdu[1 + i] = (uint8_t)(TEST_DIMMER_IEEE >> (8 * i));

    request.asdu[9] = DEV_RODRET_ENDPOINT;
    request.asdu[10] = 0x08;
    request.asdu[11] = 0x00;
    request.asdu[12] = ZDP_ADDR_MODE_GROUP;
    request.asdu[13] = (uint8_t)group;
    request.asdu[14] = (uint8_t)(group >> 8);
    request.asduLength = 15;
    CHECK(Zigbee_ApsDataRequest(&s_test.net, &request) == DC_OK, "the network takes the test's Bind_req");
    testRunFor(1000);
}

static const ModelItem *testConfigGroup(const ModelDevice *device)
{
    return Model_ItemOf(&s_test.model, device, 0, "config/group");
}

/* A Xiaomi sensor kept from an earlier run: a sleepy end device of three endpoints, Basic on the first. */
static void testKeepLumi(ModelDbDevice *kept, uint64_t ieee, uint16_t address, const char *model)
{
    static const uint16_t clusters[3] = { 0x0402, 0x0405, 0x0403 };
    uint32_t i;

    memset(kept, 0, sizeof(*kept));
    kept->ieee = ieee;
    kept->networkAddress = address;
    kept->hasNodeDesc = 1;
    kept->nodeDesc[0] = 0x02;               /* an end device */
    kept->nodeDesc[2] = 0x80;               /* its receiver off when idle */
    kept->nodeDesc[3] = 0x37;               /* LUMI's manufacturer code, 0x1037 */
    kept->nodeDesc[4] = 0x10;
    kept->simpleCount = 3;

    for (i = 0; i < 3; i++)
    {
        kept->simple[i].endpoint = (uint8_t)(i + 1);
        kept->simple[i].profileId = 0x0104;
        kept->simple[i].deviceId = 0x5f01;
        kept->simple[i].inputCount = 2;
        kept->simple[i].inputClusters[0] = 0x0003;
        kept->simple[i].inputClusters[1] = clusters[i];
    }

    kept->simple[0].inputClusters[0] = 0x0000;
    (void)DC_TEXT_SET(kept->manufacturer, DC_STR("LUMI"));
    (void)DC_TEXT_SET(kept->model, DcStr_Bounded(model, MODEL_DB_NAME_MAX));
}

/* A ZCL frame from address's endpoint, as the network gives it, straight to the model. */
static void testFrameFrom(uint16_t address, uint8_t srcEndpoint, uint16_t clusterId, const uint8_t *asdu, uint32_t length)
{
    ZigbeeApsDataIndication indication;

    memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = address;
    indication.srcEndpoint = srcEndpoint;
    indication.dstEndpoint = MODEL_ENDPOINT;
    indication.profileId = 0x0104;
    indication.clusterId = clusterId;
    memcpy(indication.asdu, asdu, length);
    indication.asduLength = (uint16_t)length;
    testDeviceIndication(&indication);
}

static int64_t testNumberOf(const ModelDevice *device, uint32_t resource, const char *name)
{
    const ModelItem *item = 0;

    if (device)
        item = Model_ItemOf(&s_test.model, device, resource, name);

    if (!item)
        return -1;

    return item->number;
}

/* The hourly special report of a Xiaomi sensor, which comes with its poll, reaches its items through
   xiaomi:special as deCONZ v2's parseXiaomiSpecial takes it: whatever its manufacturer code, from
   any endpoint where the DDF names none, its tag found in whichever special attribute it is. */
static void testXiaomiSpecialReports(void)
{
    /* lumi.sensor_ht's report: 0xff01, a character string of tagged elements; 2850 mV, 20.50 °C, 67.19 % */
    static const uint8_t report[] = { 0x18, 0x01, 0x0a, 0x01, 0xff, 0x42, 0x1f,
                                      0x01, 0x21, 0x22, 0x0b, 0x04, 0x21, 0xa8, 0x13, 0x05, 0x21, 0x08, 0x00,
                                      0x06, 0x24, 0x01, 0x00, 0x00, 0x00, 0x00, 0x64, 0x29, 0x02, 0x08,
                                      0x65, 0x21, 0x3f, 0x1a, 0x0a, 0x21, 0x00, 0x00 };
    /* the same in a Write Attributes, laid out as a report: no report, nothing taken */
    static const uint8_t write[] = { 0x18, 0x02, 0x02, 0x01, 0xff, 0x42, 0x04, 0x01, 0x21, 0xd1, 0x0b };
    /* 0x00f7, an octet string, on Lumi's own cluster with LUMI's code: 2790 mV */
    static const uint8_t lumiReport[] = { 0x1c, 0x5f, 0x11, 0x03, 0x0a, 0xf7, 0x00, 0x41, 0x04, 0x01, 0x21, 0xe6, 0x0a };
    ModelDbDevice kept[2];
    const ModelDevice *ht;
    const ModelDevice *weather;
    uint32_t runs;

    testSetUp();
    testKeepLumi(&kept[0], TEST_LUMI_HT_IEEE, 0x9ce6, "lumi.sensor_ht");
    testKeepLumi(&kept[1], TEST_LUMI_WEATHER_IEEE, 0x9ce7, "lumi.weather");
    testNewRun(kept, 2);
    ht = Model_DeviceOf(&s_test.model, TEST_LUMI_HT_IEEE);
    weather = Model_DeviceOf(&s_test.model, TEST_LUMI_WEATHER_IEEE);
    CHECK(ht && ht->resourceCount == 2 && weather && weather->resourceCount == 3 &&
              testNumberOf(ht, 0, "config/battery") == 0,
          "both kept sensors are matched to their DDFs and given their resources");

    testFrameFrom(0x9ce6, 0x01, 0x0000, report, sizeof(report));
    CHECK(testNumberOf(ht, 0, "config/battery") == 50 && testNumberOf(ht, 1, "config/battery") == 50 &&
              testItemEvents(MODEL_EVENT_ITEM_CHANGED, "config/battery") == 2,
          "lumi.sensor_ht's report sets both sub-devices' battery from tag 1 through xiaomi_battery.js");
    testFrameFrom(0x9ce6, 0x02, 0x0000, report, sizeof(report));
    CHECK(testItemEvents(MODEL_EVENT_ITEM_SET, "config/battery") == 2,
          "its DDF names no endpoint: the same report from another one is taken too");

    testFrameFrom(0x9ce7, 0x01, 0x0000, report, sizeof(report));
    CHECK(testNumberOf(weather, 0, "state/temperature") == 2050 && testNumberOf(weather, 1, "state/humidity") == 6719 &&
              testNumberOf(weather, 0, "config/battery") == 50,
          "lumi.weather's, its DDF naming LUMI's code, is taken without one: tags 0x64, 0x65 and 1");
    runs = s_test.model.stats.scriptRuns;
    testFrameFrom(0x9ce7, 0x02, 0x0000, report, sizeof(report));
    CHECK(s_test.model.stats.scriptRuns == runs, "its DDF names endpoint 1: a report from 2 is not");
    testFrameFrom(0x9ce7, 0x01, 0x0000, write, sizeof(write));
    testFrameFrom(0x9ce7, 0x01, 0x0001, report, sizeof(report));
    CHECK(s_test.model.stats.scriptRuns == runs, "nor another command, nor a report of another cluster");
    testFrameFrom(0x9ce7, 0x01, 0xfcc0, lumiReport, sizeof(lumiReport));
    CHECK(testNumberOf(weather, 0, "config/battery") == 30 && testNumberOf(weather, 0, "state/temperature") == 2050,
          "a 0x00f7 report on Lumi's cluster gives tag 1 to an item that names 0xff01, as the walk takes any");
}

/* The dimmer's config/group allocated as deCONZ v2 allocates it, its On/Off and Level
   bound to that group, its battery to the coordinator. */
static void testDimmerBoundToGroup(void)
{
    const ModelDevice *device;
    const ModelItem *configGroup;
    const TestEvent *bound;

    testSetUp();
    testStartDimmer();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_DIMMER_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_DIMMER_IEEE);
    configGroup = 0;

    if (device)
        configGroup = testConfigGroup(device);

    CHECK(device && device->resourceCount == 1 && configGroup && strcmp(DC_TEXT_GET(configGroup->text).text, "20000") == 0 &&
          s_test.model.groups.count == 1 && s_test.model.groups.groups[0].address == 20000 &&
          strcmp(DC_TEXT_GET(s_test.model.groups.groups[0].uniqueId).text, "00:0b:57:ff:fe:2a:1b:3c") == 0,
          "the dimmer is matched; its config/group's auto becomes group 20000, of its own uniqueid");
    bound = testModelEventOf(DEVICE_EVENT_BOUND, TEST_DIMMER_IEEE);
    CHECK(bound && bound->binding->isGroupcast && bound->binding->group == 20000 &&
          s_test.model.stats.bindingsMade == 3 && s_test.model.stats.reportsConfigured == 1 &&
          s_test.model.stats.bindingRoundsFailed == 0,
          "On/Off and Level are bound to group 20000, the battery to the coordinator, and its report configured");
}

/* A restart keeps the group: the dimmer's config/group and group come back from deCONZ v2's
   tables, nothing is bound again; a binding of Level to another group is removed; a kept
   config/group whose group is gone has it made again at its id. */
static void testDimmerGroupKept(void)
{
    static ModelDbLoaded kept;
    ModelDbDevice written;
    const ModelDevice *device;
    const TestEvent *unbound;
    const ModelItem *configGroup;
    SqlDb *db = 0;
    uint32_t made;

    testSetUp();
    testStartDimmer();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_DIMMER_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_DIMMER_IEEE);
    CHECK(device && Model_ToDbDevice(&s_test.model, device, &written) && written.groupCount == 1 &&
          strcmp(DC_TEXT_GET(written.subs[0].configGroup).text, "20000") == 0, "the dimmer is kept with its config/group and its group");
    CHECK(Sql_Init() == DC_OK && Sql_Open(":memory:", &db) == DC_OK && ModelDb_Write(db, &written) == DC_OK &&
          ModelDb_Read(db, &kept) == DC_OK && kept.count == 1 && kept.groupCount == 1,
          "through deCONZ v2's tables");
    testBindDimmerToGroup(TEST_OTHER_GROUP);
    made = s_test.model.stats.bindingsMade;

    testNewRun(0, 0);
    Model_RestoreGroups(&s_test.model, kept.groups, kept.groupCount);
    Device_Restore(&s_test.devices, kept.devices, kept.count, s_test.nowMs);
    s_test.model.stats.bindingsMade = 0;
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_DIMMER_IEEE, TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_DIMMER_IEEE);
    configGroup = 0;

    if (device)
        configGroup = testConfigGroup(device);

    CHECK(configGroup && strcmp(DC_TEXT_GET(configGroup->text).text, "20000") == 0 && s_test.model.groups.count == 1,
          "the new run takes its config/group as kept: no group allocated");
    unbound = testModelEventOf(DEVICE_EVENT_UNBOUND, TEST_DIMMER_IEEE);
    CHECK(s_test.model.stats.bindingsMade == 0 && unbound && unbound->stray.dstMode == ZDP_ADDR_MODE_GROUP &&
          unbound->stray.clusterId == 0x0008 && unbound->stray.group == TEST_OTHER_GROUP && made > 0,
          "its bindings found in its table, none made again; Level's binding to another group removed");

    /* a kept id whose group row is gone, as when a user deleted it in deCONZ v2: made again at that id */
    if (db)
        Sql_Close(db);

    (void)DC_TEXT_SET(kept.devices[0].subs[0].configGroup, DC_STR("20007"));
    testNewRun(0, 0);
    Device_Restore(&s_test.devices, kept.devices, kept.count, s_test.nowMs);
    CHECK(s_test.model.groups.count == 1 && s_test.model.groups.groups[0].address == 20007,
          "a kept config/group whose group is missing has the group made again at its id, 20007, not at a new one");
}

static void testLearn(uint64_t ieee, uint16_t networkAddress)
{
    ZigbeeAddressChange address;

    memset(&address, 0, sizeof(address));
    address.ieee = ieee;
    address.networkAddress = networkAddress;
    address.reason = ZIGBEE_ADDRESS_LEARNED;
    Device_OnAddress(&s_test.devices, &address);
}

/* deCONZ v2's removal of a binding to a device its core does not know. With every node
   known, the plug's binding to an IEEE the network never saw is removed; its bindings to
   a router that joined, to a kept device that left, to a node whose address the network
   learnt and to a child only the network's state names stay. Once more addresses were
   learnt than the model keeps, no binding is taken for one to nobody. */
static void testUnknownDeviceRemoved(void)
{
    static const uint64_t s_child = TEST_CHILD_IEEE;
    ModelDbDevice kept;
    const TestEvent *unbound;
    ZigbeeLeft left;
    uint32_t removed;
    uint32_t i;

    testSetUp();
    testStartPlug();
    Sim_StartRouter(&s_test.router, &s_test.air, TEST_ROUTER_IEEE, TEST_CHANNEL);
    s_test.hasRouter = 1;
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_ROUTER_IEEE, TEST_JOIN_WITHIN_MS);
    CHECK(Model_DeviceOf(&s_test.model, TEST_ROUTER_IEEE) != 0, "the router that joined is a device of the model");
    /* a device known only from what was kept, so never a learnt address */
    testKeepPlug(&kept);
    kept.ieee = TEST_KEPT_IEEE;
    kept.networkAddress = 0x2abc;
    Device_Restore(&s_test.devices, &kept, 1, s_test.nowMs);
    Device_KnowAllNodes(&s_test.devices);
    testLearn(TEST_LEARNED_IEEE, 0x3333);
    Device_RestoreNodes(&s_test.devices, &s_child, 1);
    testBindPlug(TEST_ROUTER_IEEE, 0x01);
    testBindPlug(TEST_LEARNED_IEEE, 0x01);
    testBindPlug(TEST_CHILD_IEEE, 0x01);
    testBindPlug(TEST_KEPT_IEEE, 0x01);
    testBindPlug(TEST_UNKNOWN_IEEE, 0x01);

    /* the kept device leaves for good: a binding to it is kept for the rest of the run */
    memset(&left, 0, sizeof(left));
    left.ieee = TEST_KEPT_IEEE;
    Device_OnLeft(&s_test.devices, &left, s_test.nowMs);
    CHECK(Model_DeviceOf(&s_test.model, TEST_KEPT_IEEE) == 0, "the kept device has left the model's table");
    testRunUntil(DEVICE_EVENT_UNBOUND, TEST_PLUG_IEEE, BIND_ROUND_CHECK_MS + TEST_BIND_WITHIN_MS);
    testRunFor(TEST_BIND_WITHIN_MS);
    unbound = testModelEventOf(DEVICE_EVENT_UNBOUND, TEST_PLUG_IEEE);
    CHECK(unbound && unbound->stray.dstIeee == TEST_UNKNOWN_IEEE && s_test.model.stats.bindingsRemoved == 1 &&
          testCount(DEVICE_EVENT_UNBOUND) == 1,
          "the next round removes the binding to the device nobody knows, and only that one: those to the router, "
          "to a kept device that left, to a learnt address and to a child only the network's state names stay");

    /* more learnt addresses than the model keeps: a node might be missed, so none is removed */
    for (i = 0; i <= DEVICE_LEARNED_MAX; i++)
        testLearn(0x00212EFFFF880000u + i, (uint16_t)(0x4000 + i));

    removed = s_test.model.stats.bindingsRemoved;
    testBindPlug(TEST_UNKNOWN_IEEE, 0x01);
    testRunFor(BIND_ROUND_CHECK_MS + TEST_BIND_WITHIN_MS);
    CHECK(s_test.devices.isNodeMissed && s_test.model.stats.bindingsRemoved == removed &&
          s_test.model.stats.bindingRoundsDone >= 3, "with a node maybe missed, the next round removes nothing");
}

static void testRouterWithoutEndpoints(void)
{
    const ModelDevice *device;

    testSetUp();
    Sim_StartRouter(&s_test.router, &s_test.air, TEST_ROUTER_IEEE, TEST_CHANNEL);
    s_test.hasRouter = 1;
    testRunUntil(MODEL_EVENT_ADDED, TEST_ROUTER_IEEE, TEST_JOIN_WITHIN_MS);
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_ROUTER_IEEE, TEST_INTERVIEW_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_ROUTER_IEEE);
    CHECK(testModelEventOf(DEVICE_EVENT_INTERVIEWED, TEST_ROUTER_IEEE) != 0,
          "a router with no endpoints of its own is interviewed too");
    CHECK(device && device->endpointCount == 0 && device->basicEndpoint == 0 && device->manufacturer == 0,
          "and ends without Basic: there is no endpoint to ask");
    CHECK(device && !Device_StateOf(&s_test.devices, device)->isMatched, "a device that names no manufacturer and model is not matched");
}

/* The neighbour of owner's table at ieee; 0: none. */
static const ModelNeighbor *testNeighborOf(uint16_t owner, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < s_test.model.neighbors.count; i++)
    {
        if (s_test.model.neighbors.entries[i].owner == owner && s_test.model.neighbors.entries[i].ieee == ieee)
            return &s_test.model.neighbors.entries[i];
    }

    return 0;
}

/* The neighbour tables' round against real stacks: the coordinator's own table by its
   loopback, then the plug's, a router, over the air; each holds the other; a silent one's
   read fails and keeps the table before. */
static void testNeighborsRead(void)
{
    const ModelNeighbor *child;
    const ModelNeighbor *parent;
    const ModelDevice *device;
    uint16_t plug;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_INTERVIEWED, TEST_PLUG_IEEE, TEST_INTERVIEW_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(device != 0 && s_test.neighborRequestsSent == 0, "the plug interviewed; no table asked yet");

    if (!device)
        return;

    plug = (uint16_t)Model_IndexOf(&s_test.model, device);
    testRunFor(ZDP_MGMT_LQI_FIRST_MS);
    child = testNeighborOf(MODEL_NEIGHBOR_COORDINATOR, TEST_PLUG_IEEE);
    CHECK(child && child->networkAddress == device->networkAddress && child->deviceType == 1 &&
              child->relationship == 2 && child->lqi > 0,
          "the coordinator's table, read by its loopback: the plug, a router, a sibling as R23's mesh has it");
    CHECK(testNeighborOf(plug, TEST_COORDINATOR_IEEE) == 0, "the plug's not yet: one table a minute");

    testRunFor(ZDP_MGMT_LQI_EVERY_MS + 2000);
    parent = testNeighborOf(plug, TEST_COORDINATOR_IEEE);
    CHECK(parent && parent->networkAddress == 0x0000 && parent->deviceType == 0 && parent->relationship == 2,
          "then the plug's, over the air: the coordinator, a sibling");
    CHECK(s_test.mgmtLqi.tablesRead == 2 && s_test.mgmtLqi.tablesFailed == 0 &&
              s_test.neighborRequestsSent == 2,
          "two tables, a page each, nothing failed");
    CHECK(s_test.model.stats.indicationsUnknown == 0 && s_test.model.stats.confirmsUnmatched == 0,
          "the coordinator's answer from its own address, and every confirm, taken");

    testRunFor(ZDP_MGMT_LQI_EVERY_MS);
    CHECK(s_test.mgmtLqi.tablesRead == 3 && testNeighborOf(MODEL_NEIGHBOR_COORDINATOR, TEST_PLUG_IEEE),
          "and round again: the coordinator's once more");
    CHECK(s_test.apsde.requestsOut == 0 && s_test.neighborConfirms == s_test.neighborRequestsSent &&
              s_test.neighborRequestsSent == 3,
          "each of the round's requests confirmed, the loopback's too: none left out");

    /* the plug silent: its read fails, the table read before it kept */
    s_test.hasPlug = 0;
    testRunFor(ZDP_MGMT_LQI_EVERY_MS + ZDP_MGMT_LQI_ANSWER_MS);
    CHECK(s_test.mgmtLqi.tablesFailed == 1 && !s_test.mgmtLqi.isReading &&
              testNeighborOf(plug, TEST_COORDINATOR_IEEE) != 0,
          "a router silent: its read fails, the table before kept");
}

/* The plug's sub-device holding name, by its index among the device's. */
static uint32_t testResourceOf(const ModelDevice *device, const char *name)
{
    uint32_t r;

    for (r = 0; device && r < device->resourceCount; r++)
    {
        if (Model_ItemOf(&s_test.model, device, r, name))
            return r;
    }

    return 0;
}

/* The request of id as its event told it; 0 while it is open. */
static const DeviceChange *testHandled(uint32_t id)
{
    uint32_t i;

    for (i = 0; i < s_test.handledCount; i++)
    {
        if (s_test.handled[i].id == id)
            return &s_test.handled[i];
    }

    return 0;
}

static void testRunUntilHandled(uint32_t id, uint32_t withinMs)
{
    uint32_t endMs = s_test.nowMs + withinMs;

    while (s_test.nowMs < endMs && !testHandled(id))
        testTurn();
}

static uint32_t testRequest(const char *name, double value, DeviceRefusal *refusal)
{
    const ModelDevice *device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    DeviceTarget target;
    uint32_t refused;

    target.name = DcStr_Bounded(name, 64);
    target.value = Js_Number(value);
    return Device_Change(&s_test.devices, TEST_PLUG_IEEE, testResourceOf(device, "config/on/startup"), &target, 1,
                         s_test.nowMs, refusal, &refused);
}

/* A frame of cluster from the plug's endpoint, as the network gives it, straight to the model. */
static void testFrameOf(uint16_t cluster, const uint8_t *asdu, uint32_t length)
{
    ZigbeeApsDataIndication indication;

    memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = s_test.plug.networkAddress;
    indication.srcEndpoint = DEV_PLUG_ENDPOINT;
    indication.dstEndpoint = MODEL_ENDPOINT;
    indication.profileId = 0x0104;
    indication.clusterId = cluster;
    memcpy(indication.asdu, asdu, length);
    indication.asduLength = (uint16_t)length;
    testDeviceIndication(&indication);
}

/* How many of the rows are of name, with value. */
static uint32_t testKeptIs(const ModelDbItems *items, const char *name, const char *value)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < items->count; i++)
    {
        if (strcmp(DC_TEXT_GET(items->items[i].name).text, name) == 0 &&
            strcmp(DC_TEXT_GET(items->items[i].value).text, value) == 0)
            count++;
    }

    return count;
}

/* The device's own rows of name and value one save writes. */
static uint32_t testOwnIs(const ModelDbItems *items, const char *name, const char *value)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < items->ownCount; i++)
    {
        if (strcmp(DC_TEXT_GET(items->own[i].name).text, name) == 0 &&
            strcmp(DC_TEXT_GET(items->own[i].value).text, value) == 0)
            count++;
    }

    return count;
}

static int testTimeIs(const ModelItem *item, int64_t epochMs)
{
    return item && item->isSet && item->number == epochMs;
}

/* The plug's time items stamped with the wall clock on the events their item files name:
   attr/lastseen on a frame, at most once a minute; state/lastupdated on a frame that sets
   a state/ item of its sub-device, every such frame; attr/lastannounced on a Device_annce,
   on every sub-device. GET /devices shows lastseen and lastannounced at its top, in their
   formats. */
static void testPlugStamped(void)
{
    static const uint8_t voltage[] = { 0x18, 0x50, 0x0a, 0x05, 0x05, 0x21, 0xe6, 0x00 };
    static const uint8_t on[] = { 0x18, 0x51, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    static char json[16384];
    static ModelDbItems items;
    const int64_t wallMs = 1794800000000LL;
    const ModelDevice *device;
    const ModelItem *seen;
    const ModelItem *updated;
    const ModelItem *switchUpdated;
    const ModelItem *announced;
    ZigbeeDeviceAnnce joined;
    JsonWrite out;
    DcStr text;

    testSetUp();
    Model_SetWallClock(&s_test.model, (uint64_t)wallMs);
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    seen = 0;
    updated = 0;
    switchUpdated = 0;
    announced = 0;

    if (device)
    {
        seen = Model_Value(&s_test.model, Model_ItemOf(&s_test.model, device, 2, "attr/lastseen"));
        updated = Model_ItemOf(&s_test.model, device, 2, "state/lastupdated");
        switchUpdated = Model_ItemOf(&s_test.model, device, 0, "state/lastupdated");
        announced = Model_Value(&s_test.model, Model_ItemOf(&s_test.model, device, 0, "attr/lastannounced"));
    }

    CHECK(seen && seen->type == MODEL_ITEM_TIME && seen->def->stamp == MODEL_STAMP_HEARD &&
              seen->def->stampIntervalS == 60 && testTimeIs(seen, wallMs),
          "the plug's frames stamp its lastseen with the wall clock, the device's own, which its sub-devices read");
    CHECK(announced && !announced->isSet && !switchUpdated,
          "its announcement came before it had items, and its switch has no lastupdated");

    Model_SetWallClock(&s_test.model, (uint64_t)wallMs + 30000u);
    testFrameOf(0x0b04, voltage, sizeof(voltage));
    CHECK(testTimeIs(updated, wallMs + 30000) && testTimeIs(seen, wallMs),
          "a report of its voltage stamps the power sensor's lastupdated; lastseen not within its minute");
    testFrameOf(0x0b04, voltage, sizeof(voltage));
    CHECK(testTimeIs(updated, wallMs + 30000), "the same value again stamps it too, at the same time");

    Model_SetWallClock(&s_test.model, (uint64_t)wallMs + 61000u);
    testFrameOf(0x0006, on, sizeof(on));
    CHECK(testTimeIs(seen, wallMs + 61000) && testTimeIs(updated, wallMs + 30000),
          "a minute on, lastseen again; an On/Off report stamps no other sub-device's lastupdated");

    Model_SetWallClock(&s_test.model, (uint64_t)wallMs + 90000u);
    memset(&joined, 0, sizeof(joined));
    joined.ieee = TEST_PLUG_IEEE;
    joined.networkAddress = s_test.plug.networkAddress;

    if (device)
        joined.capability = device->capability;

    Device_OnDeviceAnnce(&s_test.devices, &joined, s_test.nowMs);
    CHECK(testTimeIs(announced, wallMs + 90000) && device &&
              testTimeIs(Model_Value(&s_test.model, Model_ItemOf(&s_test.model, device, 1, "attr/lastannounced")),
                         wallMs + 90000) &&
              testTimeIs(Model_Value(&s_test.model, Model_ItemOf(&s_test.model, device, 2, "attr/lastannounced")),
                         wallMs + 90000),
          "its Device_annce stamps the device's lastannounced, which every sub-device reads");

    JsonWrite_Init(&out, json, sizeof(json));
    CHECK(device && RestDevices_Device(&s_test.model, device, s_test.nowMs, (uint64_t)wallMs + 90000u, &out) &&
              JsonWrite_Finish(&out, &text) == DC_OK &&
              strstr(json, "\"lastannounced\":\"2026-11-16T03:34:50Z\",\"lastseen\":\"2026-11-16T03:34Z\"") != 0,
          "GET /devices: lastannounced to the second and lastseen to the minute, UTC with Z, as deCONZ v2 writes them");

    CHECK(device && testStoreItems(device, 0, &items) > 0 &&
              testKeptIs(&items, "attr/lastannounced", "2026-11-16T03:34:50Z") == 0 &&
              testOwnIs(&items, "attr/lastannounced", "2026-11-16T03:34:50Z") == 1 &&
              testKeptIs(&items, "state/lastupdated", "2026-11-16T03:33:50.000") == 1 &&
              testKeptIs(&items, "attr/lastseen", "2026-11-16T03:34Z") == 0 &&
              testOwnIs(&items, "attr/lastseen", "2026-11-16T03:34Z") == 1,
          "kept in their formats: lastupdated due; lastannounced and lastseen the device's own rows, none per "
          "sub-device");

    Model_SetWallClock(&s_test.model, (uint64_t)wallMs + 200000u);
    testFrameOf(0x0006, on, sizeof(on));
    CHECK(device && testStoreItems(device, 0, &items) == 0 &&
              items.ownCount == 0 &&
              testStoreItems(device, 1, &items) == 0 &&
              testOwnIs(&items, "attr/lastseen", "2026-11-16T03:36Z") == 1,
          "a lastseen stamped alone is not kept on its own, as deCONZ v2's is not, but at the stop, the device's row");
}

/* A request: the plug's StartUpOnOff written as deCONZ v2 writes a DDF item, its generic
   write function's, and seen to get there: no report comes of it, so it is read back after
   the state timeout; handled, it is told once and forgotten. What is refused at once, what
   the plug refuses, one that gives way to a later one of the same item, one cancelled, and
   one to a plug gone silent. */
static void testPlugWritten(void)
{
    const ModelDevice *device;
    const DeviceChange *handled;
    const ModelItem *startup;
    DevAttribute *attribute;
    DeviceRefusal refusal;
    DeviceTarget target;
    ZigbeeInfo info;
    ZigbeeLeft left;
    uint32_t refused;
    uint32_t first;
    uint32_t id;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    startup = testItemOf(device, "config/on/startup");
    attribute = Dev_Attribute(&s_test.plug, DEV_PLUG_ENDPOINT, 0x0006, 0x4003);
    CHECK(startup && attribute && attribute->value[0] == 0xff, "the plug's StartUpOnOff is 0xff, its previous state");

    id = testRequest("config/on/startup", 0, &refusal);
    CHECK(id != 0 && refusal == DEVICE_REFUSED_NONE && Device_ChangeOf(&s_test.devices, id) != 0,
          "a request to switch it off at start-up: given an id, open");
    CHECK(s_test.changeRequestsSent == 1, "its write sent at once");
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && attribute && attribute->value[0] == 0x00 &&
          s_test.plug.stats.writes == 1, "the plug takes the write, and the request is finished");
    CHECK(handled && handled->stateChange.writesSent == 1 && handled->stateChange.reads == 1 && startup && startup->isHeard &&
          startup->number == 0, "verified by a read after 5 s, the item now the plug's 0");
    CHECK(Device_ChangeOf(&s_test.devices, id) == 0 && s_test.handledCount == 1, "told once, then forgotten");

    CHECK(testRequest("state/on", 1, &refusal) == 0 && refusal == DEVICE_REFUSED_NOT_WRITABLE,
          "state/on has no write function: refused at once");
    CHECK(testRequest("config/nothing", 1, &refusal) == 0 && refusal == DEVICE_REFUSED_NO_ITEM, "nor an item it has not");
    CHECK(testRequest("config/on/startup", 300, &refusal) == 0 && refusal == DEVICE_REFUSED_INVALID_VALUE,
          "nor a value its enum8 cannot hold");
    target.name = DC_STR("config/on/startup");
    target.value = Js_Number(1);
    CHECK(Device_Change(&s_test.devices, TEST_PLUG_IEEE, 9, &target, 1, s_test.nowMs, &refusal, &refused) == 0 &&
          refusal == DEVICE_REFUSED_NO_RESOURCE &&
          Device_Change(&s_test.devices, TEST_UNKNOWN_IEEE, 0, &target, 1, s_test.nowMs, &refusal, &refused) == 0 &&
          refusal == DEVICE_REFUSED_NO_DEVICE, "nor a sub-device or a device it has not");
    CHECK(s_test.model.stats.requestsInvalid == 5 && s_test.changeRequestsSent == 2, "each counted, nothing sent");

    /* every slot taken, by requests of a device the table has not, which are never turned */
    for (first = 0; first < DEVICE_CHANGE_MAX; first++)
    {
        s_test.devices.changes[first].id = 0x7fff0000u + first;
        s_test.devices.changes[first].device = MODEL_DEVICE_MAX - 1;
    }

    CHECK(testRequest("config/on/startup", 1, &refusal) == 0 && refusal == DEVICE_REFUSED_FULL &&
          s_test.changeRequestsSent == 2, "32 open: one more refused at once");
    memset(s_test.devices.changes, 0, sizeof(s_test.devices.changes));

    /* the network down while the write is out: sent again once it is up; the first
       write's confirm, when it comes, is no longer waited for */
    id = testRequest("config/on/startup", 1, &refusal);
    memset(&info, 0, sizeof(info));
    info.state = ZIGBEE_STATE_LOST;
    testOnState(&info);
    handled = Device_ChangeOf(&s_test.devices, id);
    CHECK(handled && handled->stateChange.state == STATE_CHANGE_CALL && device && Device_StateOf(&s_test.devices, device)->changeSending == 0,
          "the network lost: its write not waited for, to be written again");
    testRunFor(2000);
    CHECK(Device_ChangeOf(&s_test.devices, id) && s_test.changeRequestsSent == 3, "and nothing sent while it is down");
    info.state = ZIGBEE_STATE_UP;
    info.ieee = TEST_COORDINATOR_IEEE;
    testOnState(&info);
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->stateChange.writesSent == 2 &&
          attribute && attribute->value[0] == 0x01, "up again: written again, and finished");

    s_test.plug.quirks.refusesWrite = 1;
    s_test.plug.quirks.refusedAttribute = 0x4003;
    id = testRequest("config/on/startup", 1, &refusal);
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_REFUSED && handled->stateChange.targets[0].status == 0x87 &&
          handled->stateChange.writesSent == 1, "a write the plug answers INVALID_VALUE: refused at its answer, not written again");
    s_test.plug.quirks.refusesWrite = 0;

    first = testRequest("config/on/startup", 1, &refusal);
    id = testRequest("config/on/startup", 0xff, &refusal);
    handled = testHandled(first);
    CHECK(first != 0 && id > first && handled && handled->stateChange.result == STATE_CHANGE_REPLACED,
          "a second request of the same item: the first gives way");
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && attribute && attribute->value[0] == 0xff,
          "the second is written and finished");

    s_test.hasPlug = 0;
    id = testRequest("config/on/startup", 1, &refusal);
    testRunFor(1000);
    CHECK(Device_ChangeOf(&s_test.devices, id) != 0 && Device_Cancel(&s_test.devices, id, s_test.nowMs) == DC_OK,
          "the plug silent: its request open, then cancelled");
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_CANCELLED && Device_ChangeOf(&s_test.devices, id) == 0 &&
          Device_Cancel(&s_test.devices, id, s_test.nowMs) == DC_ERR_NOT_FOUND, "told cancelled, and not to be cancelled again");

    id = testRequest("config/on/startup", 1, &refusal);
    testRunFor(STATE_CHANGE_TIMEOUT_MS - 2000);
    CHECK(Device_ChangeOf(&s_test.devices, id) != 0, "another to the silent plug: open for the change's 180 s");
    testRunUntilHandled(id, 4000);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FAILED, "then failed");
    CHECK(handled && handled->stateChange.writesSent <= DEVICE_UNREACHABLE_AFTER + 1 && device && device->isUnreachable,
          "its writes bounded: once its confirms failed 16 times in a row it is unreachable, and not sent to");
    CHECK(s_test.model.stats.requestsFinished == 3 && s_test.model.stats.requestsFailed == 2 &&
          s_test.model.stats.requestsCancelled == 1 && s_test.model.stats.requestsReplaced == 1,
          "three finished, two failed (refused and silent), one cancelled, one replaced");

    /* the plug leaves: its requests end with it */
    id = testRequest("config/on/startup", 0, &refusal);
    memset(&left, 0, sizeof(left));
    left.ieee = TEST_PLUG_IEEE;
    Device_OnLeft(&s_test.devices, &left, s_test.nowMs);
    handled = testHandled(id);
    CHECK(id != 0 && handled && handled->stateChange.result == STATE_CHANGE_GONE && Device_ChangeOf(&s_test.devices, id) == 0,
          "the plug gone: its open request ends gone, and is forgotten");
    s_test.hasPlug = 1;
}

/* GET …/commands of the switch, and GET /devices/requests/<id> of one open
   (src/rest/rest_devices.h): by name in a QMap's order, and the request's state. */
static void testCommandsJson(const ModelDevice *device)
{
    static char json[8192];
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, json, sizeof(json));
    RestDevices_Commands(&s_test.devices, device, testResourceOf(device, "state/on"), &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK &&
          strcmp(json, "{\"identify\":{\"description\":\"Identifies for a time, or stops identifying.\","
                       "\"from\":\"generic\",\"params\":{\"time\":{\"datatype\":\"UInt16\"}},\"targets\":[]},"
                       "\"identify/effect\":{\"description\":\"Shows an effect of the Identify cluster.\","
                       "\"from\":\"generic\",\"params\":{\"effect\":{\"datatype\":\"UInt8\"}},\"targets\":[]},"
                       "\"off\":{\"description\":\"Switches it off.\",\"from\":\"generic\",\"params\":{},"
                       "\"targets\":[\"state/on\"]},\"on\":{\"description\":\"Switches it on.\",\"from\":\"generic\","
                       "\"params\":{},\"targets\":[\"state/on\"]},\"toggle\":{\"description\":\"Switches it to the "
                       "other of on and off.\",\"from\":\"generic\",\"params\":{},\"targets\":[\"state/on\"]}}") == 0,
          "the switch's commands listed, each its description, where it comes from, its parameters and targets");
}

static void testRequestJson(uint32_t id)
{
    static char json[2048];
    char expected[256];
    const DeviceChange *request = Device_ChangeOf(&s_test.devices, id);
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, json, sizeof(json));
    CHECK(request != 0, "the request open");

    if (!request)
        return;

    RestDevices_Request(&s_test.model, request, &out);
    snprintf(expected, sizeof(expected),
             "{\"id\":%u,\"state\":\"sending\",\"targets\":[{\"item\":\"state/on\",\"value\":false,"
             "\"verified\":\"unknown\"}]}", id);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strcmp(json, expected) == 0,
          "its id, its state, sending, and its target not verified yet");
}

/* Its handled event, for the requests' WebSocket (RestDevices_Handled): deCONZ v2's event keys
   in their order, its result and its target, verified, and its sub-device's uniqueid. */
static void testHandledJson(const ModelDevice *device, const DeviceChange *handled)
{
    static char json[2048];
    char expected[320];
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, json, sizeof(json));
    CHECK(handled != 0, "the request handled");

    if (!handled)
        return;

    RestDevices_Handled(&s_test.model, device, handled, &out);
    snprintf(expected, sizeof(expected),
             "{\"e\":\"handled\",\"id\":%u,\"r\":\"requests\",\"result\":\"finished\",\"t\":\"event\","
             "\"targets\":[{\"item\":\"state/on\",\"value\":false,\"verified\":\"synced\"}],"
             "\"uniqueid\":\"f0:d1:b8:ff:fe:00:00:01-01\"}", handled->id);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK && strcmp(json, expected) == 0,
          "its handled event: finished, its target synced, its sub-device named");
}

static const char s_policyFirst[] = "{\"ddf_policy\":\"latest_prefer_stable\",\"lastannounced\":";

/* The plug as GET /devices/<uniqueid> gives it (src/rest/rest_devices.h), its state/on heard
   off just now: deCONZ v2's shape, its keys in deCONZ v2's order, which the writer holds. */
static void testDeviceJson(const ModelDevice *device)
{
    static char json[16384];
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, json, sizeof(json));
    CHECK(RestDevices_Device(&s_test.model, device, s_test.nowMs, 1763640896999u, &out) &&
          JsonWrite_Finish(&out, &text) == DC_OK, "GET /devices/<uniqueid>: the plug, its keys in deCONZ v2's order");
    CHECK(strstr(json, "\"manufacturername\":\"LEDVANCE\",\"modelid\":\"PLUG EU EM T\"") &&
          strstr(json, "\"uniqueid\":\"f0:d1:b8:ff:fe:00:00:01\"}") &&
          strstr(json, "\"type\":\"Smart plug\",\"uniqueid\":\"f0:d1:b8:ff:fe:00:00:01-01\"") &&
          strstr(json, "\"uniqueid\":\"f0:d1:b8:ff:fe:00:00:01-01-0702\"") &&
          strstr(json, "\"uniqueid\":\"f0:d1:b8:ff:fe:00:00:01-01-0b04\""),
          "its names at the top, its three sub-devices by their type and uniqueid");
    CHECK(strncmp(json, s_policyFirst, sizeof(s_policyFirst) - 1) == 0,
          "the device's own ddf_policy first, as deCONZ v2's QMap orders it, its item file's default");
    CHECK(strstr(json, "\"on\":{\"lastupdated\":\"2025-11-20T12:14:56Z\",\"value\":false}") != 0,
          "state/on as {lastupdated, value}, heard just now by the wall clock");
    CHECK(strstr(json, "\"startup\"") == 0 && strstr(json, "\"id\"") == 0,
          "no item of three parts (config/on/startup), nor attr/id, as deCONZ v2 leaves them out");
}

static void testLightJson(const ModelDevice *device)
{
    static char json[16384];
    JsonWrite out;
    DcStr text;
    uint32_t resource = 0;

    JsonWrite_Init(&out, json, sizeof(json));
    CHECK(Model_ByRestId(&s_test.model, MODEL_REST_KIND_LIGHTS, 1, &resource) == device && resource == 0,
          "the plug's switch is light 1, its two meters no lights");
    CHECK(!Model_ByRestId(&s_test.model, MODEL_REST_KIND_GROUPS, 1, &resource), "a group's id names no device");
    RestLights_List(&s_test.model, &out);
    CHECK(JsonWrite_Finish(&out, &text) == DC_OK &&
          strncmp(json, "{\"1\":{\"capabilities\":{\"alerts\":[\"none\",\"select\",\"lselect\"]},\"config\":{\"groups\":[]",
                  70) == 0,
          "GET /lights: the plug by its id, its members in deCONZ v2's order");
    CHECK(strstr(json, "\"hascolor\":false") && strstr(json, "\"manufacturername\":\"LEDVANCE\",\"modelid\":\"PLUG EU EM T\"") &&
          strstr(json, "\"state\":{\"alert\":\"none\",\"on\":false") &&
          strstr(json, "\"type\":\"Smart plug\",\"uniqueid\":\"f0:d1:b8:ff:fe:00:00:01-01\"}}"),
          "its names the device's own, its state with deCONZ v2's alert, its type and uniqueid the sub-device's");
    CHECK(strstr(json, "-0702") == 0 && strstr(json, "-0b04") == 0, "its meters are sensors, not lights");
}

static uint32_t s_commandRequest;

static uint32_t testCommandRequest(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                                   uint32_t count, DeviceRefusal *refusal, uint32_t *refused)
{
    (void)context;
    s_commandRequest = Device_ChangeByCommands(&s_test.devices, ieee, resource, commands, count, s_test.nowMs,
                                              refusal, refused);
    return s_commandRequest;
}

static const ApiWriteSink s_commandSink = { .requestCommands = testCommandRequest };

/* PUT /lights/<id>/state's answer to body, its JSON in s_commandRest.json; its status. */
static const ApiWriteInputs s_commandIn = { .state = { .model = &s_test.model, .devices = &s_test.devices },
                                              .sink = &s_commandSink };
static const RestReads s_commandReads = { .state = &s_commandIn.state };
static HarnessRest s_commandRest = { .in = &s_commandIn, .reads = &s_commandReads, .get = HarnessRest_NoGet,
                                     .write = &s_action };

static uint16_t testLightState(uint16_t id, const char *body)
{
    char path[64];
    DcStr text;

    snprintf(path, sizeof(path), "/lights/%u/state", (unsigned)id);
    s_commandRequest = 0;
    (void)HarnessRest_Call(&s_commandRest, HTTP_METHOD_PUT, path, body, (uint32_t)strlen(body));

    if (JsonWrite_Finish(&s_commandRest.answer.json, &text) != DC_OK)
        s_commandRest.json[0] = '\0';

    return s_commandRest.answer.status;
}
/* PUT /lights/1/state on the plug, as deCONZ v2's setLightState answers it. */
static void testPlugLightState(const DevAttribute *onOff)
{
    const DeviceChange *handled;

    CHECK(testLightState(1, "{\"on\": false, \"transitiontime\": 5}") == 200 &&
          strcmp(s_commandRest.json, "[{\"success\":{\"/lights/1/state/on\":false}}]") == 0 && s_commandRequest != 0,
          "on false: off asked for, its success; transitiontime no parameter of off");
    testRunUntilHandled(s_commandRequest, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(s_commandRequest);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && onOff && onOff->value[0] == 0,
          "and the plug is off");

    CHECK(testLightState(1, "{\"on\": true, \"xy\": [0.3, 0.3]}") == 200 &&
          strcmp(s_commandRest.json, "[{\"error\":{\"address\":\"/lights/1/state/xy\","
                                   "\"description\":\"parameter, xy, not available\",\"type\":6}},"
                                   "{\"success\":{\"/lights/1/state/on\":true}}]") == 0 && s_commandRequest != 0,
          "a key without a command: its error first, the good one run all the same");
    testRunUntilHandled(s_commandRequest, TEST_HANDLED_WITHIN_MS);

    CHECK(testLightState(1, "{\"alert\": \"select\"}") == 200 &&
          strcmp(s_commandRest.json, "[{\"success\":{\"/lights/1/state/alert\":\"select\"}}]") == 0 &&
              s_commandRequest != 0,
          "alert select: an identify of 2 s, deCONZ v2's success");
    testRunUntilHandled(s_commandRequest, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(s_commandRequest);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->count == 0 &&
              handled->sendCount == 1 && handled->sends[0].cluster == 0x0003 && handled->sends[0].payload[0] == 2,
          "nothing to hear of it: finished once its frame is confirmed");

    CHECK(testLightState(1, "{\"on\": \"yes\", \"bri\": 100}") == 200 &&
          strcmp(s_commandRest.json, "[{\"error\":{\"address\":\"/lights/1/state/bri\","
                                   "\"description\":\"parameter, bri, not available\",\"type\":6}},"
                                   "{\"error\":{\"address\":\"/lights/1/state/on\","
                                   "\"description\":\"invalid value, yes, for parameter, on\",\"type\":7}}]") == 0 &&
              s_commandRequest == 0,
          "errors in the keys' order; on a key it knows, so no missing parameter, as deCONZ v2's; no request");
    CHECK(testLightState(1, "{\"transitiontime\": 5}") == 200 &&
          strcmp(s_commandRest.json, "[{\"error\":{\"address\":\"/lights/1/state\","
                                   "\"description\":\"missing parameter to set light state\",\"type\":5}}]") == 0,
          "nothing to set: missing parameter");
    CHECK(testLightState(1, "[1]") == 400 &&
          strcmp(s_commandRest.json, "[{\"error\":{\"address\":\"/lights/1/state\",\"description\":\"body contains "
                                   "invalid JSON\",\"type\":2}}]") == 0,
          "a body that is no object: invalid JSON");
    CHECK(testLightState(9, "{\"on\": true}") == 404 &&
          strstr(s_commandRest.json, "{\"address\":\"/lights/9\",\"description\":\"resource, /lights/9, not available\"") != 0,
          "a light not known: deCONZ v2's not available, of the light's address");
}

static uint32_t testCommands(const DeviceCommandIn *commands, uint32_t count, DeviceRefusal *refusal)
{
    const ModelDevice *device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    uint32_t refused;

    return Device_ChangeByCommands(&s_test.devices, TEST_PLUG_IEEE, testResourceOf(device, "state/on"), commands, count,
                                 s_test.nowMs, refusal, &refused);
}

static uint32_t testCommand(const char *name, DeviceRefusal *refusal)
{
    DeviceCommandIn command;

    memset(&command, 0, sizeof(command));
    command.name = DcStr_Bounded(name, 64);
    return testCommands(&command, 1, refusal);
}

/* Commands, the program's own on, off and toggle: offered to the plug's switch by the item
   they set, to its sensors not; each its On/Off frame, seen to take by the plug's report;
   two in one request sent in order; one unknown, or a parameter none has, refused at once.
   A toggle's target is the item as it is to be: two at once leave the plug where it was,
   the second not sent again, and after a restart, before the plug is heard, a toggle is
   refused, its value not known. */
static void testPlugCommanded(void)
{
    static const uint8_t stale[] = { 0x18, 0x40, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    DeviceCommandIn commands[2];
    DeviceTarget param;
    ModelDbDevice kept;
    const ModelDevice *device;
    const DeviceChange *handled;
    DevAttribute *onOff;
    DeviceRefusal refusal;
    DdfCommand command;
    uint32_t first;
    uint32_t id;

    testSetUp();
    testStartPlug();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_PLUG_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    onOff = Dev_Attribute(&s_test.plug, DEV_PLUG_ENDPOINT, 0x0006, 0x0000);
    CHECK(Device_CommandAt(&s_test.devices, device, testResourceOf(device, "state/on"), 0, &command) &&
          Dc_streq(DcAtoms_Text(Harness_Atoms(), command.name).text, "identify") &&
          Device_CommandAt(&s_test.devices, device, testResourceOf(device, "state/on"), 2, &command) &&
          Dc_streq(DcAtoms_Text(Harness_Atoms(), command.name).text, "off") &&
          Device_CommandAt(&s_test.devices, device, testResourceOf(device, "state/on"), 4, &command) &&
          Dc_streq(DcAtoms_Text(Harness_Atoms(), command.name).text, "toggle") &&
          !Device_CommandAt(&s_test.devices, device, testResourceOf(device, "state/on"), 5, &command),
          "the switch is offered identify, identify/effect, off, on and toggle, in the order of their files: "
          "its alert asks for the two identifies");
    CHECK(!Device_CommandAt(&s_test.devices, device, testResourceOf(device, "state/power"), 0, &command) &&
          !Device_CommandOf(&s_test.devices, device, testResourceOf(device, "state/power"), DC_STR("on"), &command),
          "its power sensor, which has no state/on, none");
    testCommandsJson(device);

    id = testCommand("off", &refusal);
    CHECK(id != 0 && refusal == DEVICE_REFUSED_NONE, "off: asked for");
    testRequestJson(id);
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->stateChange.sendsSent == 1 &&
          handled->stateChange.writesSent == 0 && onOff && onOff->value[0] == 0, "its frame switches the plug off, finished");
    testHandledJson(device, handled);
    testDeviceJson(device);
    testLightJson(device);

    memset(commands, 0, sizeof(commands));
    commands[0].name = DC_STR("off");
    commands[1].name = DC_STR("on");
    id = testCommands(commands, 2, &refusal);
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->sendCount == 2 &&
          handled->count == 1 && handled->targets[0].number == 1 && onOff && onOff->value[0] == 1,
          "off and on in one request: both sent in order, one target, on, and on it ends");

    CHECK(testCommand("dance", &refusal) == 0 && refusal == DEVICE_REFUSED_NO_COMMAND, "a command not offered: refused");
    param.name = DC_STR("bri");
    param.value = Js_Number(1);
    commands[0].name = DC_STR("on");
    commands[0].paramCount = 1;
    commands[0].params = &param;
    CHECK(testCommands(commands, 1, &refusal) == 0 && refusal == DEVICE_REFUSED_NO_PARAM,
          "a parameter it has not: refused");

    first = testCommand("toggle", &refusal);
    id = testCommand("toggle", &refusal);
    handled = testHandled(first);
    CHECK(first != 0 && id != 0 && handled && handled->stateChange.result == STATE_CHANGE_REPLACED &&
          handled->targets[0].number == 0, "a toggle of the plug on is to switch it off; a second gives way to it");
    handled = Device_ChangeOf(&s_test.devices, id);
    CHECK(handled && handled->targets[0].number == 1, "the second, from off as the first left it to be, switches it on");
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->stateChange.sendsSent == 1 && onOff &&
          onOff->value[0] == 1, "both sent, the plug is where it was, and the second was not sent again");

    testPlugLightState(onOff);

    /* its report of the switch lost, and a stale one of the old value heard: read back
       before the toggle is sent again, which would undo it */
    if (onOff)
        onOff->isReported = 0;

    id = testCommand("toggle", &refusal);
    testRunFor(1000);
    testIndication(DEV_PLUG_ENDPOINT, stale, sizeof(stale));
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->stateChange.sendsSent == 1 &&
          handled->stateChange.reads >= 1 && onOff && onOff->value[0] == 0,
          "a stale report of on after a toggle to off: read back, found off, not toggled again");

    if (onOff)
        onOff->isReported = 1;

    /* a restart: the plug kept, its state not heard in the new run */
    testKeepPlug(&kept);
    testNewRun(&kept, 1);
    CHECK(testCommand("toggle", &refusal) == 0 && refusal == DEVICE_REFUSED_NOT_KNOWN,
          "before the plug is heard, a toggle is refused: what it is to switch from is not known");
    id = testCommand("on", &refusal);
    CHECK(id != 0, "on asks nothing of it: taken");
    testRunUntilHandled(id, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(id);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED, "and finished");
}

static void testQuietDeviceFails(void)
{
    const ModelDevice *device;

    testSetUp();
    testStartPlug();
    testRunUntil(MODEL_EVENT_ADDED, TEST_PLUG_IEEE, TEST_JOIN_WITHIN_MS);

    /* gone before it answers anything */
    s_test.hasPlug = 0;
    testRunUntil(DEVICE_EVENT_INTERVIEW_FAILED, TEST_PLUG_IEEE, TEST_FAIL_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_PLUG_IEEE);
    CHECK(testModelEventOf(DEVICE_EVENT_INTERVIEW_FAILED, TEST_PLUG_IEEE) != 0,
          "a device that falls silent fails its interview");
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_FAILED && Device_StateOf(&s_test.devices, device)->interview.attempts == INTERVIEW_ATTEMPTS,
          "once its attempts are spent, on the step it stopped at");
    CHECK(s_test.devices.running == 0, "and holds no interview slot afterwards");
    CHECK(testCount(DEVICE_EVENT_INTERVIEWED) == 0, "it was never taken as interviewed");
}

/* An SNZB-03 kept as deCONZ v2 keeps one: an end device on endpoint 1 serving Basic and, when
   isIas, IAS Zone; its zone type as zcl_values gives it, 0 for none. */
static void testKeepSnzb03(ModelDbDevice *kept, uint64_t ieee, int isIas, uint16_t zoneType)
{
    memset(kept, 0, sizeof(*kept));
    kept->ieee = ieee;
    kept->networkAddress = (uint16_t)(0x2000 + (ieee & 0xff));
    kept->hasNodeDesc = 1;
    kept->nodeDesc[0] = 0x02;
    kept->nodeDesc[2] = 0x80;
    kept->simpleCount = 1;
    kept->simple[0].endpoint = 0x01;
    kept->simple[0].profileId = 0x0104;
    kept->simple[0].deviceId = 0x0402;
    kept->simple[0].inputCount = 1;
    kept->simple[0].inputClusters[0] = 0x0000;

    if (isIas)
    {
        kept->simple[0].inputCount = 2;
        kept->simple[0].inputClusters[1] = 0x0500;
    }

    kept->zoneType = zoneType;
    (void)DC_TEXT_SET(kept->manufacturer, DC_STR("eWeLink"));
    (void)DC_TEXT_SET(kept->model, DC_STR("SNZB-03"));
}

static const char *testChosen(uint64_t ieee)
{
    const ModelDevice *device = Model_DeviceOf(&s_test.model, ieee);

    if (!device || !Device_StateOf(&s_test.devices, device)->ddf.hasChoice)
        return "";

    return DdfIndex_Path(&s_ddf, Device_StateOf(&s_test.devices, device)->ddf.chosen);
}

/* The SNZB-03's two DDFs of deCONZ v2's, told apart by attr/zonetype alone: the device's own
   item, which deCONZ v2 has when it serves IAS Zone or a zone type is kept, 0 until one is. */
static void testMatchedByZoneType(void)
{
    ModelDbDevice kept[4];
    const ModelDevice *device;
    DdfMatch match;

    if (!s_hasDdf)
        return;

    testSetUp();
    testKeepSnzb03(&kept[0], 0x00124B0000000001u, 1, 0x000d);
    testKeepSnzb03(&kept[1], 0x00124B0000000002u, 1, 0x002a);
    testKeepSnzb03(&kept[2], 0x00124B0000000003u, 1, 0);
    testKeepSnzb03(&kept[3], 0x00124B0000000004u, 0, 0);
    DdfIndex_Match(&s_ddf, "eWeLink", "SNZB-03", DDF_STATUS_DEFAULT, &match);
    CHECK(match.count == 2 && !DdfLoad_Compiled(&s_ddfLoad, match.candidates[0]) &&
              !DdfLoad_Compiled(&s_ddfLoad, match.candidates[1]),
          "no SNZB-03 has been heard yet: neither of its DDFs is compiled");
    testNewRun(kept, 4);
    CHECK(DdfLoad_Compiled(&s_ddfLoad, match.candidates[0]) && DdfLoad_Compiled(&s_ddfLoad, match.candidates[1]),
          "the kept ones' restore compiles both, to evaluate their matchexprs");
    CHECK(strcmp(testChosen(0x00124B0000000001u), "sonoff/snzb-03_motion_sensor.json") == 0,
          "a zone type 0x000d kept: the motion sensor's DDF");
    CHECK(strcmp(testChosen(0x00124B0000000002u), "sonoff/snzb-03_water_leak_sensor.json") == 0,
          "0x002a: the water leak sensor's");
    device = Model_DeviceOf(&s_test.model, 0x00124B0000000003u);
    CHECK(device && Device_StateOf(&s_test.devices, device)->isMatched && !Device_StateOf(&s_test.devices, device)->ddf.hasChoice && Device_StateOf(&s_test.devices, device)->ddf.scriptsFalse == 2 &&
          device->resourceCount == 0, "none kept: its zone type is 0, so neither, as in deCONZ v2, and no resources");
    device = Model_DeviceOf(&s_test.model, 0x00124B0000000004u);
    CHECK(device && !Device_StateOf(&s_test.devices, device)->ddf.hasChoice && Device_StateOf(&s_test.devices, device)->ddf.scriptsFalse == 2 && s_test.model.stats.matchExprErrors == 2,
          "one that serves no IAS Zone has no attr/zonetype: both matchexprs throw");
    device = Model_DeviceOf(&s_test.model, 0x00124B0000000001u);
    CHECK(device && device->resourceCount > 0, "the motion sensor gets its DDF's resources");
}

static void testStartLock(void)
{
    DevProfile profile;
    DevStart start;

    Dev_HeimgardLock(&profile);
    Sim_InitNode(&s_test.lockNode, TEST_LOCK_IEEE);
    Sim_AddNode(&s_test.air, &s_test.lockNode);
    memset(&start, 0, sizeof(start));
    start.radio = LoopbackRadio_Seam(&s_test.lockNode.radio);
    start.channelMask = (uint32_t)1 << TEST_CHANNEL;
    start.entropy = testEntropy;
    Dev_Start(&s_test.lock, &profile, &start);
    s_test.hasLock = 1;
}

/* The lock's config/lock at value, as its report sets it, or TEST_LOCK_REPORT_WITHIN_MS gone. */
static void testRunUntilLock(const ModelItem *lock, int64_t value)
{
    uint32_t endMs = s_test.nowMs + TEST_LOCK_REPORT_WITHIN_MS;

    while (lock && s_test.nowMs < endMs && lock->number != value)
        testTurn();
}

/* PUT /sensors/<id>/config's answer to body, its JSON in s_commandRest.json; its status. */
static uint16_t testSensorConfig(uint16_t id, const char *body)
{
    char path[64];
    DcStr text;

    snprintf(path, sizeof(path), "/sensors/%u/config", (unsigned)id);
    s_commandRequest = 0;
    (void)HarnessRest_Call(&s_commandRest, HTTP_METHOD_PUT, path, body, (uint32_t)strlen(body));

    if (JsonWrite_Finish(&s_commandRest.answer.json, &text) != DC_OK)
        s_commandRest.json[0] = '\0';

    return s_commandRest.answer.status;
}

/* A door lock's config/lock, which its DDF parses from Lock State and writes none of, as
   deCONZ v2 sets it: PUT …/config's lock true sends Lock Door once, done once it is confirmed,
   config/lock true once the lock reports Lock State locked; false Unlock Door; a value of no
   bool sends nothing. */
static void testLockCommanded(void)
{
    char expected[96];
    const ModelDevice *device;
    const DeviceChange *handled;
    const DevAttribute *lockState;
    const ModelItem *lock;
    uint32_t resource;
    uint16_t id = 0;

    if (!s_hasDdf)
        return;

    testSetUp();
    testStartLock();
    testRunUntil(DEVICE_EVENT_BINDINGS_CHECKED, TEST_LOCK_IEEE,
                 TEST_JOIN_WITHIN_MS + TEST_INTERVIEW_WITHIN_MS + TEST_BIND_WITHIN_MS);
    device = Model_DeviceOf(&s_test.model, TEST_LOCK_IEEE);
    resource = testResourceOf(device, "config/lock");
    lock = Model_ItemOf(&s_test.model, device, resource, "config/lock");
    lockState = Dev_Attribute(&s_test.lock, DEV_LOCK_ENDPOINT, DEV_CLUSTER_DOOR_LOCK, DEV_ATTR_LOCK_STATE);

    if (device && lock)
        id = s_test.model.resources[device->firstResource + resource].restId;

    CHECK(strcmp(testChosen(TEST_LOCK_IEEE), "wattle/hc-slm-1_doorlock.json") == 0 && lock && id != 0 &&
              testModelEventOf(DEVICE_EVENT_BINDINGS_CHECKED, TEST_LOCK_IEEE) != 0,
          "the lock matched to its DDF, a sensor with config/lock, its Lock State bound and reported");

    snprintf(expected, sizeof(expected), "[{\"success\":{\"/sensors/%u/config/lock\":true}}]", (unsigned)id);
    CHECK(testSensorConfig(id, "{\"lock\": true}") == 200 && strcmp(s_commandRest.json, expected) == 0 &&
              s_commandRequest != 0,
          "lock true: its success at once, as deCONZ v2's, and a request of the command lock");
    testRunUntilHandled(s_commandRequest, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(s_commandRequest);
    testRunUntilLock(lock, 1);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->stateChange.sendsSent == 1 &&
              lockState && lockState->value[0] == DEV_LOCK_STATE_LOCKED && lock && lock->number == 1,
          "Lock Door sent once and done, it locks, and its report of Lock State sets config/lock true");

    snprintf(expected, sizeof(expected), "[{\"success\":{\"/sensors/%u/config/lock\":false}}]", (unsigned)id);
    CHECK(testSensorConfig(id, "{\"lock\": false}") == 200 && strcmp(s_commandRest.json, expected) == 0 &&
              s_commandRequest != 0,
          "lock false: the command unlock");
    testRunUntilHandled(s_commandRequest, TEST_HANDLED_WITHIN_MS);
    handled = testHandled(s_commandRequest);
    testRunUntilLock(lock, 0);
    CHECK(handled && handled->stateChange.result == STATE_CHANGE_FINISHED && handled->stateChange.sendsSent == 1 && lockState &&
              lockState->value[0] == DEV_LOCK_STATE_UNLOCKED && lock && lock->number == 0,
          "Unlock Door unlocks it, config/lock false as reported");

    CHECK(testSensorConfig(id, "{\"lock\": 1}") == 200 && strstr(s_commandRest.json, "\"type\":7") != 0 &&
              s_commandRequest == 0,
          "a lock of no bool: invalid value, nothing sent");
}

#define TEST_MOTION_IEEE 0x588E81FFFE000001u
#define TEST_MOTION_ADDRESS 0x3a01

/* Nedis' motion sensor kept, a sleeper of IAS Zone on endpoint 1; its state/presence kept true
   in a row of a minute ago when isKeptTrue */
static void testKeepMotion(ModelDbDevice *kept, ModelDbItem *row, int isKeptTrue)
{
    memset(kept, 0, sizeof(*kept));
    kept->ieee = TEST_MOTION_IEEE;
    kept->networkAddress = TEST_MOTION_ADDRESS;
    kept->hasNodeDesc = 1;
    kept->nodeDesc[0] = 0x02;
    kept->nodeDesc[2] = 0x80;
    kept->simpleCount = 1;
    kept->simple[0].endpoint = 0x01;
    kept->simple[0].profileId = 0x0104;
    kept->simple[0].deviceId = 0x0402;
    kept->simple[0].inputCount = 3;
    kept->simple[0].inputClusters[0] = 0x0000;
    kept->simple[0].inputClusters[1] = 0x0001;
    kept->simple[0].inputClusters[2] = 0x0500;
    (void)DC_TEXT_SET(kept->manufacturer, DC_STR("_TZ3000_nss8amz9"));
    (void)DC_TEXT_SET(kept->model, DC_STR("TS0202"));

    if (!isKeptTrue)
        return;

    memset(row, 0, sizeof(*row));
    row->endpoint = 0x01;
    row->hasCluster = 1;
    row->cluster = 0x0500;
    row->timestampS = (int64_t)(s_wallMs / 1000u) - 60;
    (void)DC_TEXT_SET(row->name, DC_STR("state/presence"));
    (void)DC_TEXT_SET(row->value, DC_STR("true"));
    kept->items = row;
    kept->itemCount = 1;
}

/* the motion sensor's Zone Status Change Notification of status */
static void testMotionZone(uint16_t status)
{
    uint8_t notification[] = { 0x19, 0x30, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00 };

    notification[3] = (uint8_t)status;
    notification[4] = (uint8_t)(status >> 8);
    testFrameFrom(TEST_MOTION_ADDRESS, 0x01, 0x0500, notification, sizeof(notification));
}

/* a client's value of the device's sub-device's item of name, through the device layer's setter */
static ModelItemResult testClientSets(uint64_t ieee, uint32_t resource, const char *name, int64_t number)
{
    ModelDevice *device = Model_ByIeee(&s_test.model, ieee);
    ModelValue value;

    if (!device || resource >= device->resourceCount || !Model_ItemOf(&s_test.model, device, resource, name))
        return MODEL_ITEM_REFUSED;

    memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_NUMBER;
    value.number = (double)number;
    return Device_SetItem(&s_test.devices, device, &s_test.model.resources[device->firstResource + resource],
                          (ModelItem *)Model_ItemOf(&s_test.model, device, resource, name), &value);
}

/* A motion sensor that only ever reports its presence true, Nedis' ZBSM10WT, whose DDF keeps a
   duration of 120 s and writes none: false again 120 s after its last true, as deCONZ v2's
   durationDue sets it, lastupdated stamped; never with a duration of 0. Its presence kept true
   is not read back, its item file keeping none, so nothing is left to set back after a restart. */
static void testPresenceBackToFalse(void)
{
    static ModelDbDevice kept;
    static ModelDbItem row;
    const ModelDevice *device;
    const ModelItem *presence;
    const ModelItem *lastupdated;
    uint32_t changed;

    if (!s_hasDdf)
        return;

    testSetUp();
    s_wallMs = (uint64_t)1794800000 * 1000u;
    testKeepMotion(&kept, &row, 1);
    testNewRun(&kept, 1);
    device = Model_DeviceOf(&s_test.model, TEST_MOTION_IEEE);
    presence = testItemOf(device, "state/presence");
    lastupdated = testItemOf(device, "state/lastupdated");
    CHECK(device && presence && lastupdated && testNumberOf(device, 0, "config/duration") == 120,
          "the kept motion sensor is matched to its DDF, its duration the DDF's 120 s");

    if (!presence || !lastupdated)
        return;

    CHECK(presence->number == 0 && !presence->isRestored, "its presence kept true is not read back: none to set back");

    testMotionZone(0x0001);
    CHECK(presence->number == 1 && lastupdated->number == (int64_t)s_wallMs, "a report of presence: true, stamped");
    testRunFor(60000);
    testMotionZone(0x0001);
    testRunFor(119000);
    changed = testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/presence");
    CHECK(presence->number == 1, "true again a minute on: still true 119 s after it");
    testRunFor(2000);
    CHECK(presence->number == 0 && testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/presence") == changed + 1,
          "120 s after the last true it is false, told as changed");

    CHECK(testClientSets(TEST_MOTION_IEEE, 0, "config/duration", 0) == MODEL_ITEM_CHANGED, "a client sets its duration 0");
    testMotionZone(0x0001);
    testRunFor(200000);
    CHECK(presence->number == 1, "a duration of 0: still true 200 s on");
    s_wallMs = 0;
}

/* lumi.weather's offsets, which its DDF writes to no device: each moves its sub-device's
   temperature or humidity at once, as deCONZ v2's REST does, the humidity held at 100 %; the
   next report has the offset added by the DDF's parse. */
static void testOffsetMovesAtOnce(void)
{
    static const uint8_t report[] = { 0x18, 0x01, 0x0a, 0x01, 0xff, 0x42, 0x1f,
                                      0x01, 0x21, 0x22, 0x0b, 0x04, 0x21, 0xa8, 0x13, 0x05, 0x21, 0x08, 0x00,
                                      0x06, 0x24, 0x01, 0x00, 0x00, 0x00, 0x00, 0x64, 0x29, 0x02, 0x08,
                                      0x65, 0x21, 0x3f, 0x1a, 0x0a, 0x21, 0x00, 0x00 };
    ModelDbDevice kept;
    const ModelDevice *weather;
    uint32_t changed;

    if (!s_hasDdf)
        return;

    testSetUp();
    testKeepLumi(&kept, TEST_LUMI_WEATHER_IEEE, 0x9ce7, "lumi.weather");
    testNewRun(&kept, 1);
    weather = Model_DeviceOf(&s_test.model, TEST_LUMI_WEATHER_IEEE);
    testFrameFrom(0x9ce7, 0x01, 0x0000, report, sizeof(report));
    CHECK(testNumberOf(weather, 0, "state/temperature") == 2050 && testNumberOf(weather, 1, "state/humidity") == 6719,
          "lumi.weather reports 20.50 °C and 67.19 %");

    changed = testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/temperature");
    CHECK(testClientSets(TEST_LUMI_WEATHER_IEEE, 0, "config/offset", 100) == MODEL_ITEM_CHANGED &&
              testNumberOf(weather, 0, "state/temperature") == 2150 &&
              testItemEvents(MODEL_EVENT_ITEM_CHANGED, "state/temperature") == changed + 1 &&
              testNumberOf(weather, 1, "state/humidity") == 6719,
          "the temperature's offset of 1 °C moves it at once, told; the humidity, another sub-device's, stays");
    CHECK(testClientSets(TEST_LUMI_WEATHER_IEEE, 1, "config/offset", 5000) == MODEL_ITEM_CHANGED &&
              testNumberOf(weather, 1, "state/humidity") == 10000,
          "the humidity's of 50 % moves it to 100 % and no further");
    testFrameFrom(0x9ce7, 0x01, 0x0000, report, sizeof(report));
    CHECK(testNumberOf(weather, 0, "state/temperature") == 2150, "the next report has the offset added by its parse");
}

int main(int argc, char **argv)
{
    const char *refusal = 0;

    CHECK(argc == 2, "the suite is given the DDF fixtures' directory");
    DdfIndex_Init(&s_ddf, Harness_Atoms());
    DdfGeneric_Init(&s_ddfGeneric, Harness_Atoms());
    Arena_Init(&s_ddfArena, s_ddfStorage, TEST_DDF_ARENA_BYTES);
    DdfScan_Init(&s_ddfScan, &s_ddfReader);
    CHECK(DdfCommands_Load(&s_ddfGeneric, &s_ddfArena, s_ddfReader.tokens, DDF_TOKEN_MAX, &refusal) == 26 && !refusal,
          "the program's commands are read as it builds them in");
    CHECK(DdfFunctions_Load(&s_ddfGeneric, &s_ddfArena, s_ddfReader.tokens, DDF_TOKEN_MAX, &refusal) >= 1 && !refusal,
          "and its function files, xiaomi:special's among them");
    s_hasDdf = argc == 2 && DdfScan_Constants(&s_ddfScan, &s_ddf, argv[1]) == DC_OK &&
               DdfScan_Items(&s_ddfScan, &s_ddfGeneric, &s_ddfArena, argv[1]) == DC_OK &&
               DdfScan_Directory(&s_ddfScan, &s_ddf, argv[1], DDF_LOCATION_SYSTEM) == DC_OK;
    CHECK(Harness_DeviceResource(&s_ddfGeneric, &s_ddfArena, s_ddfReader.tokens, DDF_TOKEN_MAX) == DC_OK,
          "and the device's own resource, of the program's");
    DdfLoad_Init(&s_ddfLoad, &s_ddf, &s_ddfGeneric, &s_ddfArena, &s_ddfReader, argv[1], 0);
    CHECK(s_ddfLoad.triedCount == 0, "the DDFs indexed, none compiled before a device asks");
    testPlugIsInterviewed();
    testReportsReachItems();
    testDefaultResponses();
    testBindingsHourLater();
    testStrayRemoved();
    testRestoredPlugReports();
    testBindingsRetried();
    testQuirkyReportingAnswers();
    testReportingReadRefused();
    testConfiguredByDefaultResponse();
    testKeptPlugRestarts();
    testKeptPlugRead();
    testKeptPlugItems();
    testPlugWritten();
    testPlugStamped();
    testPlugCommanded();
    testKeptDevicesThatAreGone();
    testHeardPlugInterviewed();
    testKeptWithoutNames();
    testXiaomiSpecialReports();
    testDimmerBoundToGroup();
    testDimmerGroupKept();
    testUnknownDeviceRemoved();
    testRouterWithoutEndpoints();
    testNeighborsRead();
    testQuietDeviceFails();
    testMatchedByZoneType();
    testLockCommanded();
    testPresenceBackToFalse();
    testOffsetMovesAtOnce();
    return Harness_Finish("sim.model");
}
