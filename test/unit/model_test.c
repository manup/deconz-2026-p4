/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model: the table, the interviews it runs at once and those that wait, a
   device that leaves or moves in the middle, a sink that refuses, and the frames that
   are not the answer awaited. After each step the count of running interviews is
   checked against the devices themselves, since one that drifted would stop every
   later interview without a word. Then the resources of devices matched to a DDF: made
   from it, packed in the pools and released when a device leaves; and Attr.val of each
   ZCL type as legacy's script host gives it. */

#include <string.h>
#include "device.h"
#include "harness.h"
#include "model.h"
#include "device_parse.h"
#include "device_tag.h"
#include "dc_mem.h"
#include "harness_atoms.h"
#include "harness_device.h"
#include "harness_rest.h"
#include "rest_devices.h"
#include "rest_lights.h"
#include "api_write.h"
#include "ddf_items.h"
#include "ddf_commands.h"
#include "ddf_functions.h"
#include "model_uid.h"
#include "u_sstream.h"

#define TEST_REQUEST_MAX 256
#define TEST_EVENT_MAX 256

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

    Dc_memset(&out, 0, sizeof(out));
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

    Dc_memset(&out, 0, sizeof(out));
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
    Model model;
    Devices devices;
    uint32_t nowMs;
    int isRefusing;
    uint32_t requestCount;
    NetDataRequest requests[TEST_REQUEST_MAX];
    uint32_t eventCount;
    TestEvent events[TEST_EVENT_MAX];
} Test;

static Test s_test;

static DcStatus testRequest(void *context, const NetDataRequest *request)
{
    (void)context;

    if (s_test.isRefusing)
        return DC_ERR_NO_SPACE;

    if (s_test.requestCount < TEST_REQUEST_MAX)
    {
        s_test.requests[s_test.requestCount] = *request;
        s_test.requestCount++;
    }

    return DC_OK;
}

static void testKeepEvent(TestEvent event)
{
    if (s_test.eventCount < TEST_EVENT_MAX)
    {
        s_test.events[s_test.eventCount] = event;
        s_test.eventCount++;
    }
}

static void testEvent(void *context, const ModelEvent *event)
{
    (void)context;
    testKeepEvent(testEventOfModel(event));
}

static void testDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;
    testKeepEvent(testEventOfDevice(event));
}

static void testInit(void)
{
    ModelSink sink;
    DeviceSink deviceSink;

    Dc_memset(&s_test, 0, sizeof(s_test));
    deviceSink.request = testRequest;
    deviceSink.event = testDeviceEvent;
    deviceSink.context = 0;
    sink.event = testEvent;
    sink.context = 0;
    Model_Init(&s_test.model, &sink, Harness_Atoms());
    Device_Init(&s_test.devices, &s_test.model, &deviceSink);
    s_test.nowMs = 1000;
}

/* 1 when an event of type was told since index since */
static int testModelEventSince(uint32_t since, int type)
{
    uint32_t i;

    for (i = since; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == type)
            return 1;
    }

    return 0;
}

static uint64_t testIeee(uint32_t i)
{
    return 0x00212EFFFF000000u + i;
}

static uint16_t testAddress(uint32_t i)
{
    return (uint16_t)(0x1000 + i);
}

static void testAnnounce(uint32_t i)
{
    NetJoined joined;

    joined.ieee = testIeee(i);
    joined.networkAddress = testAddress(i);
    joined.capability = 0x8e;
    Device_OnJoined(&s_test.devices, &joined, s_test.nowMs);
}

/* The running count agrees with the devices: each one counted has a deadline armed, and no more than allowed. */
static int testRunningAgrees(void)
{
    uint32_t running = 0;
    uint32_t atMs;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (s_test.model.devices[i].isUsed && Interview_Deadline(&s_test.devices.states[i].interview, &atMs))
            running++;
    }

    return running == s_test.devices.running && running <= DEVICE_INTERVIEWS_AT_ONCE;
}

/* The last request sent to address, or 0. */
static const NetDataRequest *testLastTo(uint16_t address)
{
    uint32_t i = s_test.requestCount;

    while (i > 0)
    {
        i--;

        if (s_test.requests[i].dstAddress == address)
            return &s_test.requests[i];
    }

    return 0;
}

static void testConfirm(const NetDataRequest *request, NetConfirmStatus status)
{
    NetDataConfirm confirm;

    Dc_memset(&confirm, 0, sizeof(confirm));
    confirm.tag = request->tag;
    confirm.status = (uint8_t)status;
    Device_OnConfirm(&s_test.devices, &confirm, s_test.nowMs);
}

/* A device profile answer to request, from address, with body after its header. */
static void testAnswerZdp(const NetDataRequest *request, uint16_t from, const uint8_t *body, uint32_t length)
{
    NetDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = from;
    indication.clusterId = (uint16_t)(request->clusterId | 0x8000);
    indication.asdu[0] = request->asdu[0];
    indication.asdu[1] = ZDP_STATUS_SUCCESS;
    indication.asdu[2] = (uint8_t)from;
    indication.asdu[3] = (uint8_t)(from >> 8);
    Dc_memcpy(indication.asdu + 4, body, length);
    indication.asduLength = (uint16_t)(4 + length);
    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

static const uint8_t s_nodeDesc[ZDP_CODEC_NODE_DESC_LEN] = { 0x01, 0x40, 0x8e, 0x89, 0x11, 0x4a, 0x94, 0x01, 0x00,
                                                         0x2a, 0x94, 0x01, 0x00 };
static const uint8_t s_noEndpoints[] = { 0x00 };
static const uint8_t s_oneEndpoint[] = { 0x01, 0x01 };
/* the length, then endpoint 1 on Home Automation serving Basic and nothing else */
static const uint8_t s_basicOnly[] = { 0x0a, 0x01, 0x04, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00 };

/* Device i's node descriptor and an empty endpoint list: its interview ends. */
static void testFinishWithoutEndpoints(uint32_t i)
{
    testAnswerZdp(testLastTo(testAddress(i)), testAddress(i), s_nodeDesc, sizeof(s_nodeDesc));
    testAnswerZdp(testLastTo(testAddress(i)), testAddress(i), s_noEndpoints, sizeof(s_noEndpoints));
}

static const ModelDevice *testDevice(uint32_t i)
{
    return Model_DeviceOf(&s_test.model, testIeee(i));
}

static void testAtOnceAndWaiting(void)
{
    uint32_t i;

    testInit();

    for (i = 0; i < 5; i++)
        testAnnounce(i);

    CHECK(s_test.devices.running == DEVICE_INTERVIEWS_AT_ONCE && s_test.requestCount == DEVICE_INTERVIEWS_AT_ONCE,
          "five announce: four are asked at once");
    CHECK(testDevice(4) && Device_StateOf(&s_test.devices, testDevice(4))->isWaiting && !testLastTo(testAddress(4)), "the fifth waits, unasked");
    CHECK(testRunningAgrees(), "and the running count agrees with the devices");

    testFinishWithoutEndpoints(0);
    CHECK(Device_StateOf(&s_test.devices, testDevice(0))->interview.state == INTERVIEW_DONE, "one interview ends");
    CHECK(testLastTo(testAddress(4)) && !Device_StateOf(&s_test.devices, testDevice(4))->isWaiting, "and the waiting device is asked in its place");
    CHECK(testRunningAgrees(), "the count still agrees");

    testAnnounce(5);
    CHECK(Device_StateOf(&s_test.devices, testDevice(5))->isWaiting, "a sixth waits");
    Device_OnLeft(&s_test.devices, &(NetLeft){ testAddress(1), testIeee(1), 0, 0 }, s_test.nowMs);
    CHECK(!testDevice(1) && testLastTo(testAddress(5)), "one that leaves in the middle frees its place for it");
    CHECK(testRunningAgrees(), "and the count agrees after a departure");

    Device_OnLeft(&s_test.devices, &(NetLeft){ testAddress(2), testIeee(2), 1, 0 }, s_test.nowMs);
    Device_OnLeft(&s_test.devices, &(NetLeft){ testAddress(3), testIeee(3), 0, 1 }, s_test.nowMs);
    CHECK(testDevice(2) && testDevice(3), "one that says it comes back, or a parent's report, removes nothing");
}

static void testMovedDevice(void)
{
    NetAddressChange moved;
    const NetDataRequest *asked;

    testInit();
    testAnnounce(0);
    asked = testLastTo(testAddress(0));
    moved.reason = NET_ADDRESS_CHANGED;
    moved.networkAddress = 0x7777;
    moved.ieee = testIeee(0);
    Device_OnAddress(&s_test.devices, &moved);
    testAnswerZdp(asked, 0x7777, s_nodeDesc, sizeof(s_nodeDesc));
    CHECK(testDevice(0)->hasNodeDesc && Device_StateOf(&s_test.devices, testDevice(0))->interview.state == INTERVIEW_ACTIVE_EP,
          "an answer from a device's new address is its answer");
    CHECK(testLastTo(0x7777) != 0, "and the next question goes there");

    testAnnounce(0);
    CHECK(testDevice(0)->networkAddress == testAddress(0) && Device_StateOf(&s_test.devices, testDevice(0))->interview.step == 2,
          "an announcement at yet another address moves it, and does not start over");
    CHECK(s_test.events[s_test.eventCount - 1].type == DEVICE_EVENT_ANNOUNCED, "it is told as announced again");
}

static void testTableFull(void)
{
    uint32_t i;

    testInit();

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
        testAnnounce(i);

    testAnnounce(MODEL_DEVICE_MAX);
    CHECK(!testDevice(MODEL_DEVICE_MAX) && s_test.model.stats.tableRefused == 1, "the 65th device is refused, counted");
    CHECK(s_test.events[s_test.eventCount - 1].type == MODEL_EVENT_TABLE_FULL &&
          s_test.events[s_test.eventCount - 1].ieee == testIeee(MODEL_DEVICE_MAX), "and told, by its address");
    CHECK(testRunningAgrees(), "the others still run as many at once as allowed");
}

/* A frame as the network gives it from address, its sender's IEEE address known to the network, or not (0). */
static void testHeardFrom(uint16_t address, uint64_t ieee)
{
    NetDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;

    if (ieee != 0)
        indication.srcAddrMode = NET_ADDR_MODE_IEEE;

    indication.srcAddress = address;
    indication.srcExtAddress = ieee;
    indication.srcEndpoint = 0x01;
    indication.dstEndpoint = MODEL_ENDPOINT;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0006;
    indication.asdu[0] = 0x18;
    indication.asdu[2] = 0x0a;
    indication.asduLength = 3;
    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

/* Legacy interviews a device its core learns of, not only one that announces: a device first heard. */
static void testHeardDevice(void)
{
    static const uint8_t sleeperDesc[ZDP_CODEC_NODE_DESC_LEN] = { 0x02, 0x40, 0x80, 0x89, 0x11, 0x4a, 0x94, 0x01, 0x00,
                                                              0x2a, 0x94, 0x01, 0x00 };
    NetInfo info;
    const NetDataRequest *asked;
    uint32_t i;

    testInit();
    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_UP;
    info.ieee = testIeee(99);
    Device_OnState(&s_test.devices, &info, s_test.nowMs);

    testHeardFrom(testAddress(0), 0);
    CHECK(!testDevice(0) && s_test.model.stats.indicationsUnknown == 1 && s_test.requestCount == 0,
          "a frame whose sender the network knows by no IEEE address is only counted");
    testHeardFrom(0x0000, testIeee(99));
    CHECK(s_test.model.stats.indicationsUnknown == 2 && s_test.model.stats.devicesHeard == 0,
          "nor is the coordinator's own taken for a device");

    testHeardFrom(testAddress(0), testIeee(0));
    asked = testLastTo(testAddress(0));
    CHECK(testDevice(0) && s_test.model.stats.devicesHeard == 1 && s_test.events[0].type == DEVICE_EVENT_HEARD,
          "one the network knows enters the table on its first frame, told as heard");
    CHECK(asked && asked->profileId == 0x0000 && asked->clusterId == 0x0002 && Device_StateOf(&s_test.devices, testDevice(0))->interview.state == INTERVIEW_NODE_DESC,
          "and is asked its node descriptor at once, as an announced one is");

    if (asked)
        testAnswerZdp(asked, testAddress(0), sleeperDesc, sizeof(sleeperDesc));

    CHECK(testDevice(0) && testDevice(0)->capability == 0x80 && Device_StateOf(&s_test.devices, testDevice(0))->interview.state == INTERVIEW_ACTIVE_EP,
          "its capability is its node descriptor's, receiver off: a sleeper");

    testHeardFrom(testAddress(0), testIeee(0));
    CHECK(s_test.model.stats.devicesHeard == 1 && Device_StateOf(&s_test.devices, testDevice(0))->interview.step == 2,
          "heard again mid-interview, nothing starts over");

    testAnnounce(1);
    testFinishWithoutEndpoints(1);
    testHeardFrom(0x5555, testIeee(1));
    CHECK(testDevice(1)->networkAddress == 0x5555 && s_test.events[s_test.eventCount - 1].type == MODEL_EVENT_ADDRESS &&
          s_test.model.stats.devicesHeard == 1, "a device of the table heard at another address is moved there");

    testAnnounce(2);

    for (i = 0; i < INTERVIEW_ATTEMPTS; i++)
        testConfirm(testLastTo(testAddress(2)), NET_CONFIRM_FAILED);

    CHECK(Device_StateOf(&s_test.devices, testDevice(2))->interview.state == INTERVIEW_FAILED, "a device none of whose requests went out fails");
    testHeardFrom(testAddress(2), 0);
    CHECK(Device_StateOf(&s_test.devices, testDevice(2))->interview.state == INTERVIEW_NODE_DESC && Device_StateOf(&s_test.devices, testDevice(2))->interview.attempts == 1,
          "heard afterwards, it is awake: its interview starts again, as legacy's does on an awake event");
    CHECK(testRunningAgrees(), "and the running count agrees");

    testInit();

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
        testAnnounce(i);

    testHeardFrom(0x6666, testIeee(MODEL_DEVICE_MAX));
    CHECK(s_test.model.stats.tableRefused == 1 && s_test.model.stats.indicationsUnknown == 1 &&
          s_test.devices.isNodeMissed, "with the table full, one heard is refused and counted, a node missed");
}

/* A child's poll, as the network gives it. */
static void testPolledBy(uint16_t address, uint64_t ieee)
{
    NetPolled polled;

    Dc_memset(&polled, 0, sizeof(polled));
    polled.networkAddress = address;
    polled.ieee = ieee;
    Device_OnPolled(&s_test.devices, &polled, s_test.nowMs);
}

/* How often a device's poll was told. */
static uint32_t testPolledTold(uint64_t ieee)
{
    uint32_t told = 0;
    uint32_t i;

    for (i = 0; i < s_test.eventCount; i++)
        if (s_test.events[i].type == DEVICE_EVENT_POLLED && s_test.events[i].ieee == ieee)
            told++;

    return told;
}

/* A poll is an awake: it starts what a frame starts, and adds a device as a frame adds one. */
static void testPolls(void)
{
    NetInfo info;
    uint32_t i;

    testInit();
    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_UP;
    info.ieee = testIeee(99);
    Device_OnState(&s_test.devices, &info, s_test.nowMs);

    testPolledBy(testAddress(0), 0);
    CHECK(!testDevice(0) && s_test.model.stats.pollsUnknown == 1 && s_test.requestCount == 0,
          "a poll from a child the network knows by no IEEE address is only counted");
    testPolledBy(testAddress(0), testIeee(0));
    CHECK(testDevice(0) && s_test.model.stats.devicesHeard == 1 && s_test.model.stats.polls == 1 &&
              Device_StateOf(&s_test.devices, testDevice(0))->interview.state == INTERVIEW_NODE_DESC && testDevice(0)->isHeard,
          "one it knows enters the table and is asked its node descriptor, as a frame's sender is");
    testPolledBy(testAddress(0), testIeee(0));
    CHECK(Device_StateOf(&s_test.devices, testDevice(0))->interview.step == 1 && s_test.model.stats.devicesHeard == 1,
          "polling again mid-interview, nothing starts over");
    CHECK(testPolledTold(testIeee(0)) == 1, "its first poll is told, the second only counted");

    testAnnounce(1);

    for (i = 0; i < INTERVIEW_ATTEMPTS; i++)
        testConfirm(testLastTo(testAddress(1)), NET_CONFIRM_FAILED);

    CHECK(Device_StateOf(&s_test.devices, testDevice(1))->interview.state == INTERVIEW_FAILED, "a device none of whose requests went out fails");
    testPolledBy(testAddress(1), 0);
    CHECK(Device_StateOf(&s_test.devices, testDevice(1))->interview.state == INTERVIEW_NODE_DESC && Device_StateOf(&s_test.devices, testDevice(1))->interview.attempts == 1 &&
              s_test.model.stats.polls == 3,
          "polling afterwards, it is awake: its interview starts again, the IEEE address not needed for one held");
    CHECK(testRunningAgrees(), "and the running count agrees");
}

static void testForeignFrames(void)
{
    NetDataConfirm confirm;
    NetDataIndication indication;
    const NetDataRequest *asked;
    const ModelDevice *device;

    testInit();
    Dc_memset(&confirm, 0, sizeof(confirm));
    confirm.tag = 0x0001;
    Device_OnConfirm(&s_test.devices, &confirm, s_test.nowMs);
    confirm.tag = (uint16_t)((MODEL_DEVICE_MAX + 1) << 9);
    Device_OnConfirm(&s_test.devices, &confirm, s_test.nowMs);
    CHECK(s_test.model.stats.confirmsUnmatched == 2, "a confirm naming no device's slot is counted, not taken");

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddress = 0x4321;
    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
    CHECK(s_test.model.stats.indicationsUnknown == 1, "a frame from a device it does not know is counted");

    /* to the Basic step: one endpoint, which serves Basic */
    testAnnounce(0);
    testAnswerZdp(testLastTo(testAddress(0)), testAddress(0), s_nodeDesc, sizeof(s_nodeDesc));
    testAnswerZdp(testLastTo(testAddress(0)), testAddress(0), s_oneEndpoint, sizeof(s_oneEndpoint));
    testAnswerZdp(testLastTo(testAddress(0)), testAddress(0), s_basicOnly, sizeof(s_basicOnly));
    device = testDevice(0);
    asked = testLastTo(testAddress(0));
    CHECK(Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_BASIC && asked->clusterId == 0x0000 && asked->profileId == 0x0104,
          "the interview reaches Basic");

    /* a device profile NWK_addr_req is cluster 0x0000 too, and may carry the step's number */
    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddress = testAddress(0);
    indication.profileId = 0x0000;
    indication.clusterId = 0x0000;
    indication.asdu[0] = asked->asdu[1];
    indication.asduLength = 10;
    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
    CHECK(Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_BASIC && Device_StateOf(&s_test.devices, device)->interview.attempts == 1 &&
          s_test.model.stats.answersMalformed == 0, "a device profile frame on cluster 0 is no answer to Basic");
    CHECK(s_test.model.stats.answersUnmatched == 1, "it is counted as unmatched");
}

static void testRefusingSink(void)
{
    const ModelDevice *device;
    uint32_t i;

    testInit();
    s_test.isRefusing = 1;
    testAnnounce(0);
    device = testDevice(0);
    CHECK(Device_StateOf(&s_test.devices, device)->interview.isWaitingToSend && Device_StateOf(&s_test.devices, device)->interview.attempts == 1 &&
          s_test.model.stats.requestsRefused == 1, "a request the sink cannot send waits, as a full network would");

    for (i = 0; i < 2 * INTERVIEW_ATTEMPTS; i++)
    {
        s_test.nowMs += INTERVIEW_BUSY_RETRY_MS;
        Device_Turn(&s_test.devices, s_test.nowMs);
    }

    CHECK(Device_StateOf(&s_test.devices, device)->interview.attempts == 1 && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_NODE_DESC,
          "however often it is refused, it costs no attempt");
    s_test.isRefusing = 0;
    s_test.nowMs += INTERVIEW_BUSY_RETRY_MS;
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(testLastTo(testAddress(0)) && testLastTo(testAddress(0))->clusterId == 0x0002,
          "and it is sent once the sink takes it");
    testConfirm(testLastTo(testAddress(0)), NET_CONFIRM_NO_SPACE);
    CHECK(Device_StateOf(&s_test.devices, device)->interview.isWaitingToSend && Device_StateOf(&s_test.devices, device)->interview.attempts == 1,
          "the network's full table costs nothing either");
    s_test.nowMs += INTERVIEW_BUSY_RETRY_MS;
    Device_Turn(&s_test.devices, s_test.nowMs);
    testConfirm(testLastTo(testAddress(0)), NET_CONFIRM_HELD);
    CHECK(Device_StateOf(&s_test.devices, device)->interview.isWaitingToSend && Device_StateOf(&s_test.devices, device)->interview.attempts == 1,
          "nor does a send the network held for a save");
    CHECK(testRunningAgrees(), "and the count agrees throughout");
}

static void testDeadlines(void)
{
    uint32_t atMs = 0;
    uint32_t i;

    testInit();
    CHECK(!Device_NextDeadline(&s_test.devices, s_test.nowMs, &atMs), "an idle model has no deadline");
    testAnnounce(0);
    s_test.nowMs += 500;
    testAnnounce(1);
    CHECK(Device_NextDeadline(&s_test.devices, s_test.nowMs, &atMs) && atMs == 1000 + INTERVIEW_CONFIRM_WITHIN_MS,
          "the earliest of two deadlines is the next");

    for (i = 0; i < INTERVIEW_ATTEMPTS; i++)
    {
        s_test.nowMs += INTERVIEW_CONFIRM_WITHIN_MS;
        Device_Turn(&s_test.devices, s_test.nowMs);
    }

    CHECK(Device_StateOf(&s_test.devices, testDevice(0))->interview.state == INTERVIEW_FAILED && Device_StateOf(&s_test.devices, testDevice(1))->interview.state == INTERVIEW_FAILED,
          "deadlines alone fail both, once their attempts are spent");
    CHECK(s_test.devices.running == 0 && testRunningAgrees(), "leaving no interview counted");
}

/* Two DDFs of one manufacturer, a plug with state/on and one with state/on beside its power. */
static const char s_ddfX1[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X1\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Smart plug\", \"restapi\": \"/lights\", \"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\"}]}]}";
static const char s_ddfX2[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X2\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Smart plug\", \"restapi\": \"/lights\", \"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\"}, {\"name\": \"state/power\"}], "
    "\"commands\": [{\"name\": \"on\", \"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0006\", \"cmd\": \"0x42\"}}, "
    "{\"name\": \"off\", \"disabled\": true}, {\"name\": \"vendor/reset\", \"description\": \"Its own.\", "
    "\"targets\": {\"state/power\": \"0\"}}, "
    "{\"name\": \"vendor/pulse\", \"description\": \"Its send sees its target.\", \"targets\": {\"state/on\": \"true\"}, "
    "\"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0006\", \"cmd\": \"0x42\", \"eval\": \"Item.val ? '01ff' : '00'\"}}, "
    "{\"name\": \"vendor/metered\", \"description\": \"Its send reads another item.\", "
    "\"targets\": {\"state/on\": \"true\"}, \"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0006\", "
    "\"cmd\": \"0x43\", \"eval\": \"R.item('state/power').val > 0 ? '01' : '00'\"}}]}]}";
/* generic commands: on and off by state/on, meter by the state/power it requires */
static const char s_commandOn[] =
    "{\"id\": \"on\", \"description\": \"On.\", \"params\": [], \"targets\": {\"state/on\": \"true\"}, "
    "\"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0006\", \"cmd\": \"0x01\"}}";
static const char s_commandOff[] =
    "{\"id\": \"off\", \"description\": \"Off.\", \"params\": [], \"targets\": {\"state/on\": \"false\"}, "
    "\"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0006\", \"cmd\": \"0x00\"}}";
static const char s_commandMeter[] =
    "{\"id\": \"meter\", \"description\": \"Meters.\", \"params\": [], \"targets\": {\"state/on\": \"true\"}, "
    "\"requires\": [\"state/power\"], \"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0b04\", \"cmd\": \"0x00\"}}";
static const char s_commandSiren[] =
    "{\"id\": \"siren\", \"description\": \"Warns.\", \"params\": [], \"requires\": [\"state/on\"], "
    "\"clusters\": [\"0x0502\"], \"send\": {\"fn\": \"zcl:cmd\", \"cl\": \"0x0502\", \"cmd\": \"0x00\"}}";
/* A third whose state/on names a command as well as its attribute: legacy's gate takes the command first. */
static const char s_ddfX3[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X3\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Smart plug\", \"restapi\": \"/lights\", \"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\", \"parse\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0006\", "
    "\"cmd\": \"0x0a\", \"at\": \"0x0000\", \"eval\": \"Item.val = Attr.val\"}}]}]}";
static const char s_genericOn[] =
    "{\"id\": \"state/on\", \"datatype\": \"Bool\", \"access\": \"RW\", \"public\": true, \"default\": false, "
    "\"parse\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0006\", \"at\": \"0x0000\", \"eval\": \"Item.val = Attr.val\"}}";
static const char s_genericPower[] =
    "{\"id\": \"state/power\", \"datatype\": \"Int16\", \"access\": \"R\", \"public\": true, \"default\": 0, "
    "\"parse\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0b04\", \"at\": \"0x050b\", \"eval\": \"Item.val = Attr.val\"}}";

static DdfIndex s_ddf;
static DdfGeneric s_generic;
static Arena s_ddfArena;
static cj_token s_tokens[512];
static DdfReader s_ddfReader;
static DdfLoad s_ddfLoad;
ARENA_STORAGE(s_ddfStorage, 256 * 1024);

/* The generic items and commands, and the device's own resource of the program's (harness_device.h). */
static void testSetCommands(void)
{
    CHECK(Harness_DeviceResource(&s_generic, &s_ddfArena, s_tokens, 512) == DC_OK && s_generic.deviceItemCount == 14,
          "the device's own resource is read, its fourteen items");
    Device_SetCommands(&s_test.devices, &s_generic);
}

static void testLoadDdf(void)
{
    static const char *const texts[] = { s_ddfX1, s_ddfX2, s_ddfX3 };
    static const char *const paths[] = { "m/x1.json", "m/x2.json", "m/x3.json" };
    DdfCompileReport report;
    const DdfDevice *device;
    uint32_t i;
    int isLoaded = 1;

    DdfIndex_Init(&s_ddf, Harness_Atoms());
    DdfGeneric_Init(&s_generic, Harness_Atoms());
    Arena_Init(&s_ddfArena, s_ddfStorage, sizeof(s_ddfStorage));
    DdfLoad_Init(&s_ddfLoad, &s_ddf, &s_generic, &s_ddfArena, &s_ddfReader, 0, 0);
    isLoaded = DdfGeneric_AddFile(&s_generic, s_genericOn, sizeof(s_genericOn) - 1, "generic/items/on.json", 0,
                                  &s_ddfArena, s_tokens, 512, &report) == DC_OK &&
               DdfGeneric_AddFile(&s_generic, s_genericPower, sizeof(s_genericPower) - 1, "generic/items/power.json", 0,
                                  &s_ddfArena, s_tokens, 512, &report) == DC_OK;

    for (i = 0; i < 3; i++)
    {
        device = 0;
        isLoaded = isLoaded && DdfIndex_AddFile(&s_ddf, texts[i], Dc_strnlen(texts[i], 4096), paths[i],
                                                DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
                   DdfLoad_CompileText(&s_ddfLoad, i, texts[i], Dc_strnlen(texts[i], 4096), &device) == DC_OK;
    }

    isLoaded = isLoaded &&
               DdfGeneric_AddCommandFile(&s_generic, s_commandOn, sizeof(s_commandOn) - 1, "generic/commands/on.json",
                                         0, &s_ddfArena, s_tokens, 512, &report) == DC_OK &&
               DdfGeneric_AddCommandFile(&s_generic, s_commandOff, sizeof(s_commandOff) - 1,
                                         "generic/commands/off.json", 0, &s_ddfArena, s_tokens, 512, &report) == DC_OK &&
               DdfGeneric_AddCommandFile(&s_generic, s_commandMeter, sizeof(s_commandMeter) - 1,
                                         "generic/commands/meter.json", 0, &s_ddfArena, s_tokens, 512, &report) == DC_OK &&
               DdfGeneric_AddCommandFile(&s_generic, s_commandSiren, sizeof(s_commandSiren) - 1,
                                         "generic/commands/siren.json", 0, &s_ddfArena, s_tokens, 512, &report) == DC_OK;
    CHECK(isLoaded && s_ddf.entryCount == 3, "three DDFs, their generic items and commands are read and compiled");
    testSetCommands();
}

static void testInterviewWith(uint32_t i, const char *manufacturer, const char *model, const uint8_t *simple,
                              uint32_t simpleLength);

/* Device i through its interview to Basic's answer: manufacturer and model as given. */
static void testInterviewNamed(uint32_t i, const char *manufacturer, const char *model)
{
    testInterviewWith(i, manufacturer, model, s_basicOnly, sizeof(s_basicOnly));
}

/* The same, endpoint 1's simple descriptor as given. */
static void testInterviewWith(uint32_t i, const char *manufacturer, const char *model, const uint8_t *simple,
                              uint32_t simpleLength)
{
    uint8_t basic[64] = { 0x18, 0x00, 0x01 };
    uint32_t length = 3;
    NetDataIndication indication;
    const NetDataRequest *asked;
    const char *names[2];
    uint32_t n;
    uint32_t k;

    names[0] = manufacturer;
    names[1] = model;

    for (k = 0; k < 2; k++)
    {
        n = Dc_strnlen(names[k], 16);
        basic[length] = (uint8_t)(0x04 + k);
        basic[length + 1] = 0x00;
        basic[length + 2] = 0x00;
        basic[length + 3] = 0x42;
        basic[length + 4] = (uint8_t)n;
        Dc_memcpy(basic + length + 5, names[k], n);
        length += 5 + n;
    }

    testAnnounce(i);
    testAnswerZdp(testLastTo(testAddress(i)), testAddress(i), s_nodeDesc, sizeof(s_nodeDesc));
    testAnswerZdp(testLastTo(testAddress(i)), testAddress(i), s_oneEndpoint, sizeof(s_oneEndpoint));
    testAnswerZdp(testLastTo(testAddress(i)), testAddress(i), simple, simpleLength);
    asked = testLastTo(testAddress(i));
    basic[1] = asked->asdu[1];
    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0000;
    Dc_memcpy(indication.asdu, basic, length);
    indication.asduLength = length;
    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

/* manufacturer M, model "X" digit */
static void testInterview(uint32_t i, char digit)
{
    char model[3] = { 'X', '0', '\0' };

    model[1] = digit;
    testInterviewNamed(i, "M", model);
}

static void testFrame(uint32_t i, uint8_t command, uint8_t on)
{
    uint8_t report[] = { 0x18, 0x10, 0x0a, 0x00, 0x00, 0x10, 0x00 };
    uint8_t read[] = { 0x18, 0x11, 0x01, 0x00, 0x00, 0x00, 0x10, 0x00 };
    NetDataIndication indication;

    report[6] = on;
    read[7] = on;
    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0006;
    Dc_memcpy(indication.asdu, report, sizeof(report));
    indication.asduLength = sizeof(report);

    if (command == 0x01)
    {
        Dc_memcpy(indication.asdu, read, sizeof(read));
        indication.asduLength = sizeof(read);
    }

    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

static void testReport(uint32_t i, uint8_t on)
{
    testFrame(i, 0x0a, on);
}

static int testIsOn(uint32_t i)
{
    const ModelItem *item = Model_ItemOf(&s_test.model, testDevice(i), 0, "state/on");

    return item && item->number != 0;
}

static void testResources(void)
{
    NetLeft left;
    const ModelDevice *a;
    const ModelDevice *b;
    const ModelDevice *c;

    testInit();
    testLoadDdf();
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testInterview(0, '1');
    testInterview(1, '2');
    testInterview(2, '1');
    a = testDevice(0);
    b = testDevice(1);
    c = testDevice(2);
    CHECK(a && b && c && a->resourceCount == 1 && b->resourceCount == 1 && c->resourceCount == 1 &&
          Device_StateOf(&s_test.devices, a)->ddfDevice == DdfLoad_Compiled(&s_ddfLoad, 0) &&
          Device_StateOf(&s_test.devices, b)->ddfDevice == DdfLoad_Compiled(&s_ddfLoad, 1),
          "each interviewed device gets the resources of its DDF");
    CHECK(s_test.model.resourceCount == 3 && s_test.model.itemCount == 4 && c->firstResource == 2 &&
          s_test.model.resources[2].firstItem == 3, "packed in the pools in the order they came");

    testReport(1, 1);
    testReport(2, 0);
    CHECK(!testIsOn(0) && testIsOn(1) && !testIsOn(2), "a report sets the item of its own device only");

    Dc_memset(&left, 0, sizeof(left));
    left.ieee = testIeee(0);
    left.networkAddress = testAddress(0);
    Device_OnLeft(&s_test.devices, &left, s_test.nowMs);
    CHECK(s_test.model.resourceCount == 2 && s_test.model.itemCount == 3 && b->firstResource == 0 &&
          c->firstResource == 1 && s_test.model.resources[1].firstItem == 2,
          "a device that leaves gives its resources back, and the later ones move down");
    CHECK(testIsOn(1) && !testIsOn(2) && Model_ItemOf(&s_test.model, b, 0, "state/power") != 0 &&
          Model_ItemOf(&s_test.model, c, 0, "state/power") == 0, "with their items and values");

    testReport(2, 1);
    testReport(1, 0);
    CHECK(!testIsOn(1) && testIsOn(2), "and reports still reach the right ones");
    CHECK(s_test.model.stats.scriptErrors == 0 && s_test.model.stats.scriptRuns == 4, "each report one run");

    testInterviewNamed(3, " M\t", "X2 \0");
    CHECK(testDevice(3) && Dc_streq(DcAtoms_Text(Harness_Atoms(), testDevice(3)->manufacturer).text, "M") &&
          Dc_streq(DcAtoms_Text(Harness_Atoms(), testDevice(3)->model).text, "X2") &&
          Device_StateOf(&s_test.devices, testDevice(3))->ddfDevice == DdfLoad_Compiled(&s_ddfLoad, 1),
          "a manufacturer and model padded with space are trimmed as legacy's attr/ items are, and match");
}

static int testIsCommand(const DdfCommand *command, const char *name)
{
    return Dc_streq(DcAtoms_Text(Harness_Atoms(), command->name).text, name);
}

/* The commands a sub-device is offered: the generic
   ones whose items it has; its DDF's entry changes one by the fields it gives, takes one
   away, or adds its own. */
static void testCommandLookup(void)
{
    DdfCommand command;
    ZdpSimpleDesc *simple;

    testInit();
    testLoadDdf();
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterview(0, '1');
    testInterview(1, '2');
    CHECK(Device_CommandAt(&s_test.devices, testDevice(0), 0, 0, &command) && testIsCommand(&command, "on") &&
          Device_CommandAt(&s_test.devices, testDevice(0), 0, 1, &command) && testIsCommand(&command, "off") &&
          !Device_CommandAt(&s_test.devices, testDevice(0), 0, 2, &command),
          "X1, state/on alone: on and off, not meter, which requires state/power");
    CHECK(Device_CommandAt(&s_test.devices, testDevice(1), 0, 0, &command) && testIsCommand(&command, "on") &&
          command.send.cmd == 0x42 && Dc_streq(command.description, "On.") && command.targetCount == 1,
          "X2: its on is the generic one with its DDF's send, the rest the generic's");
    CHECK(Device_CommandAt(&s_test.devices, testDevice(1), 0, 1, &command) && testIsCommand(&command, "meter") &&
          Device_CommandAt(&s_test.devices, testDevice(1), 0, 2, &command) && testIsCommand(&command, "vendor/reset") &&
          Dc_streq(command.description, "Its own.") && Device_CommandAt(&s_test.devices, testDevice(1), 0, 4, &command) &&
          testIsCommand(&command, "vendor/metered") && !Device_CommandAt(&s_test.devices, testDevice(1), 0, 5, &command),
          "then meter, which it has the items of, and its own; off it takes away");
    CHECK(!Device_CommandOf(&s_test.devices, testDevice(1), 0, DC_STR("off"), &command) &&
          Device_CommandOf(&s_test.devices, testDevice(0), 0, DC_STR("off"), &command) &&
          !Device_CommandOf(&s_test.devices, testDevice(0), 0, DC_STR("nothing"), &command) &&
          !Device_CommandOf(&s_test.devices, testDevice(0), 1, DC_STR("on"), &command), "and by name the same");

    simple = &Model_ByIeee(&s_test.model, testIeee(0))->simple[0];
    CHECK(testDevice(0)->simpleCount > 0 && simple->endpoint == s_test.model.resources[testDevice(0)->firstResource].endpoint &&
              !Device_CommandOf(&s_test.devices, testDevice(0), 0, DC_STR("siren"), &command),
          "siren, which requires IAS WD's server cluster: not offered while the endpoint has none");
    simple->inputClusters[simple->inputCount] = 0x0502;
    simple->inputCount++;
    CHECK(Device_CommandOf(&s_test.devices, testDevice(0), 0, DC_STR("siren"), &command) && command.clusterCount == 1,
          "offered once its endpoint serves it");
    simple->inputCount--;
}

/* A send's eval: its Item the command's first target at
   its value, as legacy's write function sees its item; another item by R.item(), refused
   while its value is not known. */
static void testCommandSend(void)
{
    const DeviceRequest *request;
    DeviceCommandIn command;
    DeviceRefusal refusal;
    uint32_t refused;
    uint32_t id;

    testInit();
    testLoadDdf();
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterview(0, '2');
    Dc_memset(&command, 0, sizeof(command));
    command.name = DC_STR("vendor/pulse");
    id = Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refusal, &refused);
    request = Device_RequestOf(&s_test.devices, id);
    CHECK(request && request->sendCount == 1 && request->sends[0].command == 0x42 && request->sends[0].length == 2 &&
          request->sends[0].payload[0] == 0x01 && request->sends[0].payload[1] == 0xff,
          "Item is its target, state/on at true: the payload 01ff");

    command.name = DC_STR("vendor/metered");
    CHECK(Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refusal, &refused) == 0 &&
          refusal == DEVICE_REFUSED_NOT_KNOWN, "R.item('state/power') not heard: refused, its value not known");
}

/* A light of state/on, state/bri and state/ct, for the built-in bri and ct commands. */
static const char s_ddfX8[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X8\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Color temperature light\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\"}, {\"name\": \"state/bri\"}, {\"name\": \"state/ct\"}]}]}";

/* The built-in item file of name into the suite's generic items. */
static int testBuiltInItem(const char *path)
{
    const HttpFile *file = HttpFiles_Find(DdfItemFiles(), DcStr_Bounded(path, 64));
    DdfCompileReport report;

    return file && DdfGeneric_AddFile(&s_generic, (const char *)file->octets, file->length, file->path, 0, &s_ddfArena,
                                      s_tokens, 512, &report) == DC_OK;
}

/* A door sensor of IAS Zone: its open alarm by alarm1, its tampered with the function and
   no mask, its low battery with no parse of its own; endpoint 1 serving Basic and IAS Zone. */
static const char s_ddfZone[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X9\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHAOpenClose\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0500\"], "
    "\"items\": [{\"name\": \"state/open\", \"parse\": {\"fn\": \"ias:zonestatus\", \"mask\": \"alarm1\"}}, "
    "{\"name\": \"state/tampered\", \"parse\": {\"fn\": \"ias:zonestatus\"}}, {\"name\": \"state/lowbattery\"}]}]}";
static const uint8_t s_doorSimple[] = { 0x0c, 0x01, 0x04, 0x01, 0x02, 0x04, 0x00, 0x02, 0x00, 0x00, 0x00, 0x05, 0x00 };

/* An IAS Zone frame from device i: a Zone Status Change Notification of status, or
   ZoneStatus reported when isReport. */
static void testZoneStatus(uint32_t i, int isReport, uint16_t status)
{
    uint8_t notification[] = { 0x19, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    uint8_t report[] = { 0x18, 0x21, 0x0a, 0x02, 0x00, 0x19, 0x00, 0x00 };
    NetDataIndication indication;

    notification[3] = (uint8_t)status;
    notification[4] = (uint8_t)(status >> 8);
    report[6] = (uint8_t)status;
    report[7] = (uint8_t)(status >> 8);
    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0500;
    Dc_memcpy(indication.asdu, notification, sizeof(notification));
    indication.asduLength = sizeof(notification);

    if (isReport)
    {
        Dc_memcpy(indication.asdu, report, sizeof(report));
        indication.asduLength = sizeof(report);
    }

    (void)Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

static int testZoneItem(uint32_t i, const char *name)
{
    const ModelItem *item = Model_ItemOf(&s_test.model, testDevice(i), 0, name);

    return item && item->isHeard && item->number != 0;
}

/* legacy's ias:zonestatus: each item true when a bit its mask names is set; the mask the
   DDF's, else its generic item's, where legacy chooses by the item's name */
static void testZoneStatusParse(void)
{
    const DdfDevice *ddf = 0;
    uint32_t first;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/state_open_item.json") && testBuiltInItem("/state_tampered_item.json") &&
               testBuiltInItem("/state_lowbattery_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfZone, sizeof(s_ddfZone) - 1, "m/x9.json", DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfZone, sizeof(s_ddfZone) - 1, &ddf) == DC_OK;
    CHECK(isLoaded && ddf && ddf->subDevices[0].itemCount == 3 &&
              Dc_streq(ddf->subDevices[0].items[1].parse.mask, "tamper") &&
              Dc_streq(ddf->subDevices[0].items[2].parse.mask, "battery"),
          "compiled: tampered without a mask takes its generic item's, low battery its generic parse");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "X9", s_doorSimple, sizeof(s_doorSimple));
    CHECK(testDevice(1) && testDevice(1)->resourceCount == 1, "the door sensor matched, one sub-device");

    testZoneStatus(1, 0, 0x0001);
    CHECK(testZoneItem(1, "state/open") && !testZoneItem(1, "state/tampered") && !testZoneItem(1, "state/lowbattery"),
          "a notification of alarm1: open, not tampered, the battery not low");
    testZoneStatus(1, 0, 0x000c);
    CHECK(!testZoneItem(1, "state/open") && testZoneItem(1, "state/tampered") && testZoneItem(1, "state/lowbattery"),
          "of tamper and battery: closed, tampered, low");
    testZoneStatus(1, 1, 0x0003);
    CHECK(testZoneItem(1, "state/open") && !testZoneItem(1, "state/tampered"),
          "ZoneStatus reported: alarm2 is not this item's, alarm1 is");
}

/* A remote whose button event is parsed from On/Off's commands with zcl:cmd: Toggle alone,
   then any command, its first payload octet read from ZclFrame. */
static const char s_ddfRemote[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"R1\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHASwitch\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0006\"], "
    "\"items\": [{\"name\": \"state/buttonevent\", \"parse\": {\"fn\": \"zcl:cmd\", \"ep\": 1, \"cl\": \"0x0006\", "
    "\"cmd\": \"0x02\", \"eval\": \"Item.val = 1002\"}}]}]}";
static const char s_ddfRemoteAny[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"R2\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHASwitch\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0006\"], "
    "\"items\": [{\"name\": \"state/buttonevent\", \"parse\": {\"fn\": \"zcl:cmd\", \"ep\": 1, \"cl\": \"0x0006\", "
    "\"cmd\": \"any\", \"eval\": \"Item.val = 2000 + ZclFrame.cmd * 10 + ZclFrame.at(0)\"}}]}]}";

/* A cluster command of On/Off from device i, client to server, with one payload octet. */
static void testOnOffCommand(uint32_t i, uint8_t command, uint8_t octet)
{
    NetDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0006;
    indication.asdu[0] = 0x01;
    indication.asdu[1] = 0x30;
    indication.asdu[2] = command;
    indication.asdu[3] = octet;
    indication.asduLength = 4;
    (void)Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

static int64_t testButtonEvent(uint32_t i)
{
    const ModelItem *item = Model_ItemOf(&s_test.model, testDevice(i), 0, "state/buttonevent");

    if (!item || !item->isHeard)
        return -1;

    return item->number;
}

/* legacy's parseZclAttribute, which parses zcl:cmd too: a frame of the function's command,
   or of any with "any", runs the eval with ZclFrame, no Attr */
static void testZclCommandParse(void)
{
    const DdfDevice *ddf = 0;
    const DdfDevice *ddfAny = 0;
    uint32_t first;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/state_buttonevent_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfRemote, sizeof(s_ddfRemote) - 1, "m/r1.json", DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfRemote, sizeof(s_ddfRemote) - 1, &ddf) == DC_OK &&
               DdfIndex_AddFile(&s_ddf, s_ddfRemoteAny, sizeof(s_ddfRemoteAny) - 1, "m/r2.json", DDF_LOCATION_SYSTEM, s_tokens, 512) ==
                   DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first + 1, s_ddfRemoteAny, sizeof(s_ddfRemoteAny) - 1, &ddfAny) == DC_OK;
    CHECK(isLoaded && ddf && ddfAny, "both remotes compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "R1", s_doorSimple, sizeof(s_doorSimple));
    testInterviewWith(2, "M", "R2", s_doorSimple, sizeof(s_doorSimple));
    CHECK(testDevice(1) && testDevice(1)->resourceCount == 1 && testDevice(2) && testDevice(2)->resourceCount == 1,
          "both matched");

    testOnOffCommand(1, 0x01, 0x00);
    CHECK(testButtonEvent(1) == -1, "On is not the function's command: not parsed");
    testOnOffCommand(1, 0x02, 0x00);
    CHECK(testButtonEvent(1) == 1002, "Toggle is: its eval ran");
    testOnOffCommand(2, 0x01, 0x07);
    CHECK(testButtonEvent(2) == 2017, "\"any\" command: ZclFrame's command and payload read");
}

/* A plug read and written with zcl:cmd, legacy's sendZclCommand: a cluster command of its
   own frame control, or legacy's, its payload the eval's hex text; a read answered by the
   command its parse takes, a write verified by it. */
static const char s_ddfQueried[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"Q1\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHAOpenClose\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0500\"], "
    "\"items\": [{\"name\": \"state/open\", "
    "\"read\": {\"fn\": \"zcl:cmd\", \"ep\": 1, \"cl\": \"0xfc00\", \"cmd\": \"0x03\", \"fc\": \"0x11\", "
    "\"eval\": \"'0a 0b'\"}, "
    "\"write\": {\"fn\": \"zcl:cmd\", \"ep\": 1, \"cl\": \"0xfc00\", \"cmd\": \"0x04\", "
    "\"eval\": \"Item.val ? '01' : '00'\"}, "
    "\"parse\": {\"fn\": \"zcl:cmd\", \"ep\": 1, \"cl\": \"0xfc00\", \"cmd\": \"0x02\", "
    "\"eval\": \"Item.val = ZclFrame.at(0) == 1\"}}]}]}";

/* The last request of cluster, or 0. */
static const NetDataRequest *testLastOf(uint16_t cluster)
{
    uint32_t i = s_test.requestCount;

    while (i > 0)
    {
        i--;

        if (s_test.requests[i].clusterId == cluster)
            return &s_test.requests[i];
    }

    return 0;
}

static void testZclCommandRead(void)
{
    static const uint8_t query[] = { 0x11, 0x00, 0x03, 0x0a, 0x0b };
    const NetDataRequest *read;
    const DdfDevice *ddf = 0;
    NetDataIndication answer;
    const ModelItem *open;
    const NetDataRequest *write;
    DeviceRefusal refusal;
    DeviceTarget target;
    ModelDevice *device;
    uint32_t refused;
    uint32_t id;
    NetInfo info;
    uint32_t answered;
    uint32_t i;
    uint32_t first;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/state_open_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfQueried, sizeof(s_ddfQueried) - 1, "m/q1.json", DDF_LOCATION_SYSTEM, s_tokens, 512) ==
                   DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfQueried, sizeof(s_ddfQueried) - 1, &ddf) == DC_OK;
    CHECK(isLoaded && ddf, "compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "Q1", s_doorSimple, sizeof(s_doorSimple));

    device = Model_ByIeee(&s_test.model, testIeee(1));

    if (device)
        device->capability |= MODEL_CAPABILITY_RX_ON;

    /* the interview's requests confirmed, as the network confirms them; the network up, the reads begin */
    for (i = 0; i < s_test.requestCount; i++)
        testConfirm(&s_test.requests[i], NET_CONFIRM_SUCCESS);

    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_UP;
    info.ieee = testIeee(99);
    Device_OnState(&s_test.devices, &info, s_test.nowMs);

    for (i = 0; i < 60 && !testLastOf(0xfc00); i++)
    {
        s_test.nowMs += 1000;
        Device_Turn(&s_test.devices, s_test.nowMs);
    }

    read = testLastOf(0xfc00);
    CHECK(read && read->dstEndpoint == 0x01 && read->asduLength == sizeof(query) && read->asdu[0] == query[0] &&
              read->asdu[2] == query[2] && read->asdu[3] == query[3] && read->asdu[4] == query[4],
          "sent: its cluster and command, its fc in place of legacy's, the eval's hex text the payload, a space skipped");

    if (!read)
        return;

    testConfirm(read, NET_CONFIRM_SUCCESS);
    answered = s_test.model.stats.readsAnswered;
    Dc_memset(&answer, 0, sizeof(answer));
    answer.srcAddrMode = NET_ADDR_MODE_NWK;
    answer.srcAddress = testAddress(1);
    answer.srcEndpoint = 0x01;
    answer.profileId = 0x0104;
    answer.clusterId = 0xfc00;
    answer.asdu[0] = 0x19;
    answer.asdu[1] = (uint8_t)(read->asdu[1] + 1);
    answer.asdu[2] = 0x02;
    answer.asdu[3] = 0x01;
    answer.asduLength = 4;
    (void)Device_OnIndication(&s_test.devices, &answer, s_test.nowMs);
    CHECK(s_test.model.stats.readsAnswered == answered, "a command of another sequence number answers no read");
    answer.asdu[1] = read->asdu[1];
    (void)Device_OnIndication(&s_test.devices, &answer, s_test.nowMs);
    open = Model_ItemOf(&s_test.model, testDevice(1), 0, "state/open");
    CHECK(s_test.model.stats.readsAnswered == answered + 1 && open && open->isHeard && open->number == 1,
          "its own, a cluster command server to client, answers it; its parse sets the item");

    target.name = DC_STR("state/open");
    target.value = Js_Bool(0);
    id = Device_Request(&s_test.devices, testIeee(1), 0, &target, 1, s_test.nowMs, &refusal, &refused);
    Device_Turn(&s_test.devices, s_test.nowMs);
    write = testLastOf(0xfc00);
    CHECK(id != 0 && write && write->asduLength == 4 && write->asdu[0] == 0x11 && write->asdu[2] == 0x04 &&
              write->asdu[3] == 0x00 && write->txOptions == 0,
          "written: legacy's control, a cluster command without a Default Response; the eval of Item at its "
          "target the payload; no APS acknowledgement, as legacy's ZCL_SendCommand asks none");

    if (!write)
        return;

    testConfirm(write, NET_CONFIRM_SUCCESS);
    answer.asdu[1] = (uint8_t)(write->asdu[1] + 7);
    answer.asdu[3] = 0x00;
    (void)Device_OnIndication(&s_test.devices, &answer, s_test.nowMs);
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(Device_RequestOf(&s_test.devices, id) == 0 && open->number == 0,
          "its parse hears the item at its target: the request done");
}

/* Requests of cluster and command sent so far. */
static uint32_t testCountOf(uint16_t cluster, uint8_t command)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < s_test.requestCount; i++)
    {
        if (s_test.requests[i].clusterId == cluster && s_test.requests[i].asduLength > 2 &&
            s_test.requests[i].asdu[2] == command)
            count++;
    }

    return count;
}

/* Requests the network held for a save of its own state and gave back unsent: a read
   is sent again with no attempt counted and its device not taken for quiet; a state
   change sends again, one copy, and no second while the network has it, so a release
   sends each once. */
static void testHeldForASave(void)
{
    const NetDataRequest *read;
    const NetDataRequest *write;
    const DdfDevice *ddf = 0;
    NetDataIndication answer;
    DeviceRefusal refusal;
    DeviceTarget target;
    ModelDevice *device;
    const ModelItem *open;
    uint32_t refused;
    uint32_t reads;
    uint32_t id;
    NetInfo info;
    uint32_t i;
    uint32_t first;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/state_open_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfQueried, sizeof(s_ddfQueried) - 1, "m/q1.json", DDF_LOCATION_SYSTEM, s_tokens, 512) ==
                   DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfQueried, sizeof(s_ddfQueried) - 1, &ddf) == DC_OK;
    CHECK(isLoaded && ddf, "compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "Q1", s_doorSimple, sizeof(s_doorSimple));
    device = Model_ByIeee(&s_test.model, testIeee(1));

    if (!device)
        return;

    device->capability |= MODEL_CAPABILITY_RX_ON;

    for (i = 0; i < s_test.requestCount; i++)
        testConfirm(&s_test.requests[i], NET_CONFIRM_SUCCESS);

    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_UP;
    info.ieee = testIeee(99);
    Device_OnState(&s_test.devices, &info, s_test.nowMs);

    for (i = 0; i < 60 && !testLastOf(0xfc00); i++)
    {
        s_test.nowMs += 1000;
        Device_Turn(&s_test.devices, s_test.nowMs);
    }

    read = testLastOf(0xfc00);
    CHECK(read != 0, "its item read");

    if (!read)
        return;

    for (i = 0; i < 2 * ITEM_READ_ATTEMPTS; i++)
    {
        reads = testCountOf(0xfc00, 0x03);
        s_test.nowMs += NET_HELD_TIMEOUT_MS;
        testConfirm(testLastOf(0xfc00), NET_CONFIRM_HELD);
        Device_Turn(&s_test.devices, s_test.nowMs);
        CHECK(testCountOf(0xfc00, 0x03) == reads, "a read held is not sent again at once");
        s_test.nowMs += ITEM_READ_ANSWER_RX_ON_MS;
        Device_Turn(&s_test.devices, s_test.nowMs);
        CHECK(testCountOf(0xfc00, 0x03) == reads + 1, "but once, after the answer's wait");
    }

    CHECK(Device_StateOf(&s_test.devices, device)->read.queue[0].attempts == 0 && !device->isUnreachable &&
              Device_StateOf(&s_test.devices, device)->read.quiet == 0,
          "held six times: no attempt counted, the device neither unreachable nor quiet");

    read = testLastOf(0xfc00);
    testConfirm(read, NET_CONFIRM_SUCCESS);
    Dc_memset(&answer, 0, sizeof(answer));
    answer.srcAddrMode = NET_ADDR_MODE_NWK;
    answer.srcAddress = testAddress(1);
    answer.srcEndpoint = 0x01;
    answer.profileId = 0x0104;
    answer.clusterId = 0xfc00;
    answer.asdu[0] = 0x19;
    answer.asdu[1] = read->asdu[1];
    answer.asdu[2] = 0x02;
    answer.asdu[3] = 0x01;
    answer.asduLength = 4;
    (void)Device_OnIndication(&s_test.devices, &answer, s_test.nowMs);
    open = Model_ItemOf(&s_test.model, testDevice(1), 0, "state/open");
    CHECK(open && open->isHeard && open->number == 1, "sent at last, it is answered");

    target.name = DC_STR("state/open");
    target.value = Js_Bool(0);
    id = Device_Request(&s_test.devices, testIeee(1), 0, &target, 1, s_test.nowMs, &refusal, &refused);
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(id != 0 && testCountOf(0xfc00, 0x04) == 1, "a state change writes once");
    s_test.nowMs += NET_HELD_TIMEOUT_MS;
    testConfirm(testLastOf(0xfc00), NET_CONFIRM_HELD);
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(testCountOf(0xfc00, 0x04) == 2, "held, it is given back unsent and written once more");

    write = testLastOf(0xfc00);
    s_test.nowMs += STATE_CHANGE_CONFIRM_WITHIN_MS - 1;
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(testCountOf(0xfc00, 0x04) == 2, "not again while the network has that one");

    /* released: the network sends it, the one copy */
    testConfirm(write, NET_CONFIRM_SUCCESS);
    answer.asdu[1] = (uint8_t)(write->asdu[1] + 7);
    answer.asdu[3] = 0x00;
    (void)Device_OnIndication(&s_test.devices, &answer, s_test.nowMs);
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(testCountOf(0xfc00, 0x04) == 2 && Device_RequestOf(&s_test.devices, id) == 0 && open->number == 0,
          "confirmed and heard at its target: done, the write sent once after the hold");
}

/* A Tuya plug, its on/off a datapoint parsed, read and written through the built-in function
   file: the file's frames, its scripts' payloads. */
static const char s_ddfTuya[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"T1\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Smart plug\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\", \"read\": {\"fn\": \"tuya\"}, "
    "\"write\": {\"fn\": \"tuya\", \"dpid\": 1, \"dt\": \"0x10\", \"eval\": \"Item.val\"}, "
    "\"parse\": {\"fn\": \"tuya\", \"dpid\": 1, \"eval\": \"Item.val = Attr.val\"}}]}]}";

/* A Tuya data report of datapoint 1, a bool of on, from device i. */
static void testTuyaReport(uint32_t i, uint8_t on)
{
    NetDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0xef00;
    indication.asdu[0] = 0x09;
    indication.asdu[1] = 0x40;
    indication.asdu[2] = 0x02;
    indication.asdu[3] = 0x00;
    indication.asdu[4] = 0x05;
    indication.asdu[5] = 0x01;
    indication.asdu[6] = 0x01;
    indication.asdu[7] = 0x00;
    indication.asdu[8] = 0x01;
    indication.asdu[9] = on;
    indication.asduLength = 10;
    (void)Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

static void testTuyaPlug(void)
{
    const NetDataRequest *sent;
    const DdfDevice *ddf = 0;
    const char *refusal = 0;
    const ModelItem *on;
    DeviceRefusal refused;
    DeviceTarget target;
    ModelDevice *device;
    uint32_t index;
    uint32_t first;
    uint32_t id;
    uint32_t i;
    NetInfo info;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/state_on_item.json") &&
               DdfFunctions_Load(&s_generic, &s_ddfArena, s_tokens, 512, &refusal) >= 2 && !refusal;
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfTuya, sizeof(s_ddfTuya) - 1, "m/t1.json", DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfTuya, sizeof(s_ddfTuya) - 1, &ddf) == DC_OK;
    CHECK(isLoaded && ddf, "the function files and the plug's DDF compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "T1", s_doorSimple, sizeof(s_doorSimple));
    device = Model_ByIeee(&s_test.model, testIeee(1));

    if (device)
        device->capability |= MODEL_CAPABILITY_RX_ON;

    for (i = 0; i < s_test.requestCount; i++)
        testConfirm(&s_test.requests[i], NET_CONFIRM_SUCCESS);

    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_UP;
    info.ieee = testIeee(99);
    Device_OnState(&s_test.devices, &info, s_test.nowMs);

    for (i = 0; i < 60 && !testLastOf(0xef00); i++)
    {
        s_test.nowMs += 1000;
        Device_Turn(&s_test.devices, s_test.nowMs);
    }

    sent = testLastOf(0xef00);
    CHECK(sent && sent->dstEndpoint == 0x01 && sent->asduLength == 3 && sent->asdu[0] == 0x11 && sent->asdu[2] == 0x03,
          "read: the file's frame, Tuya's data query to endpoint 1, no payload");

    if (sent)
        testConfirm(sent, NET_CONFIRM_SUCCESS);

    testTuyaReport(1, 1);
    on = Model_ItemOf(&s_test.model, testDevice(1), 0, "state/on");
    CHECK(on && on->isHeard && on->number == 1, "a report's datapoint 1 sets on through the file's parse script");

    target.name = DC_STR("state/on");
    target.value = Js_Bool(0);
    id = Device_Request(&s_test.devices, testIeee(1), 0, &target, 1, s_test.nowMs, &refused, &index);
    Device_Turn(&s_test.devices, s_test.nowMs);
    sent = testLastOf(0xef00);
    CHECK(id != 0 && sent && sent->asduLength == 10 && sent->asdu[0] == 0x11 && sent->asdu[2] == 0x00 &&
              sent->asdu[3] == 0x00 && sent->asdu[4] == sent->asdu[1] && sent->asdu[5] == 0x01 &&
              sent->asdu[6] == 0x01 && sent->asdu[8] == 0x01 && sent->asdu[9] == 0x00 &&
              sent->txOptions == NET_TX_OPTION_ACK && sent->dstEndpoint == 0x01,
          "written: the file's request frame, acknowledged, its payload the write script's of the item's eval: "
          "the frame's sequence number, datapoint 1, a bool of 1 octet, 0");

    if (!sent)
        return;

    testConfirm(sent, NET_CONFIRM_SUCCESS);
    testTuyaReport(1, 0);
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(Device_RequestOf(&s_test.devices, id) == 0 && on->number == 0, "its report at the target: the request done");
}

/* A device deleted: asked to leave by a ZDP
   Mgmt_Leave_req, then gone from the model, its resources given back; none of an IEEE
   address the model does not hold. */
static void testDeviceDeleted(void)
{
    const NetDataRequest *leave;
    uint16_t address;
    uint32_t resources;

    testInit();
    testLoadDdf();
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterview(1, '1');
    address = testAddress(1);
    resources = s_test.model.resourceCount;
    CHECK(testDevice(1) && testDevice(1)->resourceCount > 0, "a device with resources");
    CHECK(Device_Delete(&s_test.devices, testIeee(1), s_test.nowMs) == DC_OK, "deleted");
    leave = testLastTo(address);
    CHECK(leave && leave->profileId == 0x0000 && leave->clusterId == 0x0034 && leave->dstEndpoint == 0x00 &&
              leave->asduLength == 10 && leave->asdu[1] == (uint8_t)testIeee(1) && leave->asdu[9] == 0x00,
          "asked to leave: Mgmt_Leave_req, its IEEE address, no rejoin");
    CHECK(!Model_DeviceOf(&s_test.model, testIeee(1)) && s_test.model.resourceCount < resources,
          "gone from the model, its resources given back");
    CHECK(!Device_IsLearned(&s_test.devices, testIeee(1)), "and not kept as known: it is to join anew");
    CHECK(Device_Delete(&s_test.devices, testIeee(1), s_test.nowMs) == DC_ERR_NOT_FOUND,
          "deleted again: not found");
}

/* The built-in bri and ct (devices/generic/commands/): Move to Level with On/Off and Move to
   Color Temperature, their parameters little-endian after the level or the mired, the
   transition time legacy's 4 when none is given. */
static uint32_t s_lightRequest;

static int s_isLightBusy;               /* the light's request refused */

/* a rule's action asks the light's commands as the REST API's PUT does */
static uint32_t testActionLight(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands, uint32_t count,
                                DeviceRefusal *refusal)
{
    uint32_t refused;

    s_lightRequest = 0;
    *refusal = DEVICE_REFUSED_FULL;

    if (!s_isLightBusy)
        s_lightRequest = Device_RequestCommands(&s_test.devices, ieee, resource, commands, count, s_test.nowMs,
                                                refusal, &refused);

    return s_lightRequest;
}

static const ApiWriteSink s_actionSink = { .requestCommands = testActionLight };
static const ApiWriteInputs s_actionIn = { .state = { .model = &s_test.model, .devices = &s_test.devices },
                                             .sink = &s_actionSink };
static ApiWrite s_actionWrite;

/* PUT /lights/1/state's answer to body: its status, the JSON in s_lightRest.json. */
static const RestReads s_lightReads = { .state = &s_actionIn.state };
static HarnessRest s_lightRest = { .in = &s_actionIn, .reads = &s_lightReads, .get = HarnessRest_NoGet,
                                   .write = &s_actionWrite };

static uint16_t testPutStateAt(const char *path, const char *body)
{
    DcStr text;

    s_lightRequest = 0;
    (void)HarnessRest_Call(&s_lightRest, HTTP_METHOD_PUT, path, body, (uint32_t)Dc_strnlen(body, 256));

    if (JsonWrite_Finish(&s_lightRest.answer.json, &text) != DC_OK)
        s_lightRest.json[0] = '\0';

    return s_lightRest.answer.status;
}

/* PUT /lights/<its uniqueid>/state, as legacy's getLightNodeForId takes a uniqueid for an id */
static void testLightByUid(void)
{
    static const char body[] = "{\"on\": true}";
    char uid[MODEL_UID_MAX];
    char path[MODEL_UID_MAX + 16];
    ApiStateFound found;
    ApiPath apiPath;
    ApiRoute route;
    uint32_t length;

    ModelUid_SubDevice(testIeee(0), 0x01, 0, 0, uid);
    length = (uint32_t)Dc_strnlen(uid, sizeof(uid));
    Dc_memcpy(path, "/lights/", 8);
    Dc_memcpy(path + 8, uid, length);
    Dc_memcpy(path + 8 + length, "/state", 7);
    CHECK(testPutStateAt(path, body) == 200 && s_lightRequest != 0 && strstr(s_lightRest.json, uid) &&
              strstr(s_lightRest.json, "/state/on\":true"),
          "a light named by its uniqueid: its state set, answered at its uniqueid, as legacy writes the path's id");
    Dc_memset(&apiPath, 0, sizeof(apiPath));
    (void)ApiPath_Parse(DcStr_Make(path, 8 + length), &apiPath);
    ApiRoute_Of(&apiPath, HTTP_METHOD_GET, &route);
    CHECK(ApiState_Find(&s_actionIn.state, &route, &found) && found.id == 1 && found.object.device == testDevice(0),
          "and read by it: the light of id 1, whose id its GET writes");

    /* another device's: its first octet's second digit changed */
    uid[1] = (char)(uid[1] ^ 1);
    Dc_memcpy(path + 8, uid, length);
    CHECK(testPutStateAt(path, body) == 404 && s_lightRequest == 0 && strstr(s_lightRest.json, uid) &&
              !strstr(s_lightRest.json, "/state\""),
          "a uniqueid no light has: not available, at the light's address of it");
}

static uint16_t testPutState(const char *body)
{
    DcStr text;

    s_lightRequest = 0;
    (void)HarnessRest_Call(&s_lightRest, HTTP_METHOD_PUT, "/lights/1/state", body, (uint32_t)Dc_strnlen(body, 256));

    if (JsonWrite_Finish(&s_lightRest.answer.json, &text) != DC_OK)
        s_lightRest.json[0] = '\0';

    return s_lightRest.answer.status;
}
/* PUT /lights/<id>/state on X8, a light with the built-in bri and ct (rest_lights.h):
   legacy's checks and order of answers, its 255 254, transitiontime a parameter of bri, a
   colour temperature taken into the command's range, bri refused while the light is off. */
static void testLightState(void)
{
    const DeviceRequest *request;
    const ModelItem *on;

    CHECK(testPutState("{\"bri\": 100}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/bri\","
                                    "\"description\":\"parameter, bri, is not modifiable. Device is set to off.\","
                                    "\"type\":201}}]") && s_lightRequest == 0,
          "bri while the light is off: legacy's device off, nothing asked");

    CHECK(testPutState("{\"on\": true, \"bri\": 99.6, \"transitiontime\": 9.5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/on\":true}},"
                                    "{\"success\":{\"/lights/1/state/bri\":100}}]") &&
              Device_RequestOf(&s_test.devices, s_lightRequest) &&
              Device_RequestOf(&s_test.devices, s_lightRequest)->sends[1].payload[1] == 10,
          "a fraction rounded, as legacy's toUInt rounds a double with qRound64: bri 100, 1 s");
    CHECK(testPutState("{\"on\": true, \"bri_inc\": -10.5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/on\":true}},"
                                    "{\"success\":{\"/lights/1/state/bri\":89}}]"),
          "a negative half away from zero, as Qt 6's qRound64: -11 from the 100 just asked for");
    CHECK(testPutState("{\"transitiontime\": 20, \"bri\": 255, \"on\": true}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/on\":true}},"
                                    "{\"success\":{\"/lights/1/state/bri\":254}}]"),
          "on and bri: on first, 255 as 254");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->sendCount == 2 && request->sends[0].cluster == 0x0006 &&
              request->sends[1].cluster == 0x0008 && request->sends[1].payload[0] == 254 &&
              request->sends[1].payload[1] == 20 && request->sends[1].payload[2] == 0,
          "one request: On, then Move to Level to 254 over 2 s");

    CHECK(testPutState("{\"on\": true, \"bri\": 300}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/bri\","
                                    "\"description\":\"invalid value, 300, for parameter, bri\",\"type\":7}},"
                                    "{\"success\":{\"/lights/1/state/on\":true}}]"),
          "a brightness past 255 its error, on run all the same");

    CHECK(testPutState("{\"ct\": 600}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/ct\","
                                    "\"description\":\"parameter, ct, is not modifiable. Device is set to off.\","
                                    "\"type\":201}}]") && s_lightRequest == 0,
          "ct while the light is off: legacy's device off, nothing asked");

    CHECK(testPutState("{\"on\": false, \"bri\": 100, \"transitiontime\": 5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/bri\","
                                    "\"description\":\"parameter, bri, is not modifiable. Device is set to off.\","
                                    "\"type\":201}},{\"success\":{\"/lights/1/state/on\":false}}]"),
          "off already: bri's device off in its place, then the off, as legacy's");

    on = Model_ItemOf(&s_test.model, testDevice(0), 0, "state/on");
    CHECK(on && ModelItem_SetText(&s_test.model.items[on - s_test.model.items], DC_STR("true")) != MODEL_ITEM_REFUSED,
          "the light reported on");
    CHECK(testPutState("{\"ct\": 600}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/ct\":500}}]"),
          "a colour temperature past the command's range taken to its end");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->sendCount == 1 && request->sends[0].cluster == 0x0300 &&
              request->sends[0].payload[0] == 0xf4 && request->sends[0].payload[1] == 0x01,
          "Move to Color Temperature to 500");
    CHECK(testPutState("{\"on\": false, \"bri\": 100, \"transitiontime\": 5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/on\":false}}]"),
          "on false with bri and transitiontime: off alone, no bri answer, as legacy's");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->sendCount == 1 && request->sends[0].cluster == 0x0006 && request->sends[0].command == 0x00,
          "Off");

    CHECK(testPutState("{\"transitiontime\": 5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state\",\"description\":\"missing "
                                    "parameter to set light state\",\"type\":5}}]"),
          "transitiontime alone: missing parameter");
    CHECK(testPutState("{\"on\": ") == 400 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state\",\"description\":\"body "
                                    "contains invalid JSON\",\"type\":2}}]"),
          "no JSON: invalid JSON, 400");
    CHECK(testPutState("{\"colormode\": \"ct\", \"hue\": 5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/colormode\",\"description\":"
                                    "\"parameter, colormode, not available\",\"type\":6}},{\"error\":{\"address\":"
                                    "\"/lights/1/state/hue\",\"description\":\"parameter, hue, not available\","
                                    "\"type\":6}},{\"error\":{\"address\":\"/lights/1/state\",\"description\":"
                                    "\"missing parameter to set light state\",\"type\":5}}]"),
          "keys without a command: each not available, then missing parameter");
    s_isLightBusy = 1;
    CHECK(testPutState("{\"on\": true, \"ct\": 300}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/on\",\"description\":"
                                    "\"Internal error, 951\",\"type\":901}},{\"error\":{\"address\":"
                                    "\"/lights/1/state/ct\",\"description\":\"Internal error, 951\",\"type\":901}}]"),
          "the request refused: each key's bridge busy");
    CHECK(testPutState("{\"on\": true, \"bri_inc\": 10, \"ct_inc\": 5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/on\",\"description\":"
                                    "\"Internal error, 951\",\"type\":901}},{\"error\":{\"address\":"
                                    "\"/lights/1/state/bri_inc\",\"description\":\"Internal error, 951\",\"type\":901}},"
                                    "{\"error\":{\"address\":\"/lights/1/state/ct_inc\",\"description\":"
                                    "\"Internal error, 951\",\"type\":901}}]"),
          "a step's bridge busy at its own key, not at the brightness its success gives, as legacy's");
    s_isLightBusy = 0;
    testLightByUid();

    CHECK(ApiWrite_Action(&s_actionWrite, &s_actionIn,
                         DC_STR("/api/rule/lights/1/state"), DC_STR("PUT"), DC_STR("{\"on\": true}")) &&
              s_lightRequest != 0 && Device_RequestOf(&s_test.devices, s_lightRequest)->sends[0].cluster == 0x0006,
          "a rule's action on the light: its commands asked through api_write, as a client's PUT");

    s_test.model.devices[testDevice(0) - s_test.model.devices].isUnreachable = 1;
    CHECK(testPutState("{\"on\": true}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state\",\"description\":\"resource, "
                                    "/lights/1/state, is not modifiable. Device is not reachable.\",\"type\":202}}]") &&
              s_lightRequest == 0,
          "a light not reachable: legacy's not reachable, nothing asked");
    s_lightRequest = 0;
    CHECK(ApiWrite_Action(&s_actionWrite, &s_actionIn, DC_STR("/lights/1/state"),
                         DC_STR("PUT"), DC_STR("{\"on\": true}")) &&
              s_lightRequest == 0,
          "and a rule's action on it answered 200 all the same, as legacy's: the rule's next action runs");
    s_test.model.devices[testDevice(0) - s_test.model.devices].isUnreachable = 0;
}

/* a parameter of no range kept within its datatype, refused before its value is cast */
static void testParamBounds(void)
{
    static const double outside[] = { 65536, -1, 1e300, 0.5 };
    DeviceCommandIn command;
    DeviceTarget params[2];
    DeviceRefusal refused = DEVICE_REFUSED_NONE;
    uint32_t bad = 0;
    int isEach = 1;
    uint32_t i;

    Dc_memset(&command, 0, sizeof(command));
    params[0].name = DC_STR("bri");
    params[0].value = Js_Number(100);
    params[1].name = DC_STR("transitiontime");
    command.name = DC_STR("bri");
    command.params = params;
    command.paramCount = 2;

    for (i = 0; i < sizeof(outside) / sizeof(outside[0]); i++)
    {
        params[1].value = Js_Number(outside[i]);
        isEach = isEach &&
                 Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refused, &bad) == 0 &&
                 refused == DEVICE_REFUSED_NO_PARAM;
    }

    params[1].value = Js_Number(1.0 / 0.0);
    isEach = isEach && Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refused, &bad) == 0;
    params[1].value = Js_Number(65535);
    CHECK(isEach && Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refused, &bad) != 0,
          "a UInt16 past 65535, below 0, a huge, a half and an infinity refused, 65535 taken");
}

/* a group's commands: each a groupcast of the generic command's frame, made with the first member
   offered it, one none is offered left out; a member's item read at its next visit when asked */
static void testGroupCommands(void)
{
    DeviceCommandIn commands[2];
    DeviceTarget params[2];
    const NetDataRequest *sent;
    DeviceGroupMember member = { testIeee(0), 0 };
    DeviceGroupMember members[3];
    uint32_t before = s_test.requestCount;
    uint32_t bad = 9;

    Dc_memset(commands, 0, sizeof(commands));
    params[0].name = DC_STR("bri");
    params[0].value = Js_Number(100);
    params[1].name = DC_STR("transitiontime");
    params[1].value = Js_Number(10);
    commands[0].name = DC_STR("on");
    commands[1].name = DC_STR("bri/on");
    commands[1].params = params;
    commands[1].paramCount = 2;
    CHECK(Device_RequestGroup(&s_test.devices, 0x0005, &member, 1, commands, 2, &bad) == DEVICE_REFUSED_NONE &&
              s_test.requestCount == before + 2,
          "on and bri to group 5: two requests");
    sent = &s_test.requests[before + 1];
    CHECK(sent->dstAddrMode == NET_ADDR_MODE_GROUP && sent->dstAddress == 0x0005 && sent->dstEndpoint == 0xff &&
              sent->clusterId == 0x0008 && sent->asdu[2] == 0x04 && sent->asdu[3] == 100 && sent->asdu[4] == 10 &&
              sent->asdu[5] == 0,
          "a groupcast of Move to Level with On/Off, its payload from the parameters");
    CHECK(s_test.requests[before].dstAddrMode == NET_ADDR_MODE_GROUP && s_test.requests[before].clusterId == 0x0006 &&
              s_test.requests[before].asdu[2] == 0x01,
          "On first, in the order asked");

    params[0].value = Js_Number(300);
    commands[1].paramCount = 1;
    before = s_test.requestCount;
    CHECK(Device_RequestGroup(&s_test.devices, 0x0005, &member, 1, commands, 2, &bad) == DEVICE_REFUSED_NO_PARAM &&
              bad == 1 && s_test.requestCount == before,
          "a parameter out of range: refused, the index told, nothing sent");
    commands[0].name = DC_STR("nothing");
    CHECK(Device_RequestGroup(&s_test.devices, 0x0005, &member, 1, commands, 1, &bad) == DEVICE_REFUSED_NO_COMMAND,
          "a name that is no generic command: refused");

    params[0].value = Js_Number(100);
    commands[0].name = DC_STR("xy");
    before = s_test.requestCount;
    CHECK(Device_RequestGroup(&s_test.devices, 0x0005, &member, 1, commands, 2, &bad) == DEVICE_REFUSED_NONE &&
              s_test.requestCount == before + 1 && s_test.requests[before].clusterId == 0x0008,
          "xy, which no member is offered: left out, the others sent");
    CHECK(Device_RequestGroup(&s_test.devices, 0x0005, &member, 1, commands, 1, &bad) == DEVICE_REFUSED_NONE &&
              s_test.requestCount == before + 1,
          "none offered: nothing sent, as no light would act on it");

    members[0].ieee = testIeee(1);
    members[0].resource = 0;
    members[1].ieee = testIeee(0);
    members[1].resource = 9;
    members[2] = member;
    commands[0].name = DC_STR("on");
    before = s_test.requestCount;
    CHECK(Device_RequestGroup(&s_test.devices, 0x0005, members, 3, commands, 1, &bad) == DEVICE_REFUSED_NONE &&
              s_test.requestCount == before + 1 && s_test.requests[before].clusterId == 0x0006 &&
              s_test.requests[before].tag == DeviceTag_Answer(Model_IndexOf(&s_test.model, testDevice(0))),
          "a member not offered the command, and one of no such sub-device, passed over: the bulb's frame and tag");
    member.ieee = 0x1234;
    CHECK(Device_RequestGroup(&s_test.devices, 0x0005, &member, 1, commands, 1, &bad) == DEVICE_REFUSED_NO_DEVICE,
          "no member a device: no device");

    CHECK(Device_ReadNow(&s_test.devices, testIeee(0), 0, "state/bri") &&
              Device_ItemOfConst(&s_test.devices, Model_ItemOf(&s_test.model, testDevice(0), 0, "state/bri"))->isReadForced,
          "state/bri read at the next visit");
    CHECK(!Device_ReadNow(&s_test.devices, testIeee(0), 0, "state/none"), "an item the light has not: none");
}

static void testLevelCommands(void)
{
    const DeviceRequest *request;
    const char *refusal = 0;
    const DdfDevice *ddf = 0;
    DeviceCommandIn command;
    DeviceTarget params[2];
    DeviceRefusal refused;
    uint32_t bad;
    uint32_t id;

    testInit();
    testLoadDdf();
    CHECK(testBuiltInItem("/state_bri_item.json") && testBuiltInItem("/state_ct_item.json") &&
              DdfCommands_Load(&s_generic, &s_ddfArena, s_tokens, 512, &refusal) == 26 && !refusal &&
              DdfIndex_AddFile(&s_ddf, s_ddfX8, sizeof(s_ddfX8) - 1, "m/x8.json", DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfX8, sizeof(s_ddfX8) - 1, &ddf) == DC_OK,
          "a light and the built-in commands read");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewNamed(0, "M", "X8");

    Dc_memset(&command, 0, sizeof(command));
    params[0].name = DC_STR("bri");
    params[0].value = Js_Number(200);
    command.name = DC_STR("bri");
    command.params = params;
    command.paramCount = 1;
    id = Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refused, &bad);
    request = Device_RequestOf(&s_test.devices, id);
    CHECK(request && request->sendCount == 1 && request->sends[0].cluster == 0x0008 &&
              request->sends[0].command == 0x00 && request->sends[0].length == 3 && request->sends[0].payload[0] == 200 &&
              request->sends[0].payload[1] == 4 && request->sends[0].payload[2] == 0 && request->count == 1,
          "bri 200: Move to Level to 200 over 0.4 s, as legacy's light: the light not switched on");
    command.name = DC_STR("bri/on");
    id = Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refused, &bad);
    request = Device_RequestOf(&s_test.devices, id);
    CHECK(request && request->sendCount == 1 && request->sends[0].command == 0x04 && request->count == 2,
          "bri/on: Move to Level with On/Off, its targets the brightness and on");

    params[0].name = DC_STR("ct");
    params[0].value = Js_Number(370);
    params[1].name = DC_STR("transitiontime");
    params[1].value = Js_Number(300);
    command.name = DC_STR("ct");
    command.paramCount = 2;
    id = Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refused, &bad);
    request = Device_RequestOf(&s_test.devices, id);
    CHECK(request && request->sendCount == 1 && request->sends[0].cluster == 0x0300 &&
              request->sends[0].command == 0x0a && request->sends[0].length == 4 &&
              request->sends[0].payload[0] == 0x72 && request->sends[0].payload[1] == 0x01 &&
              request->sends[0].payload[2] == 0x2c && request->sends[0].payload[3] == 0x01,
          "ct 370 over 30 s: Move to Color Temperature, both little-endian");

    params[0].name = DC_STR("bri");
    params[0].value = Js_Number(255);
    command.name = DC_STR("bri");
    command.paramCount = 1;
    CHECK(Device_RequestCommands(&s_test.devices, testIeee(0), 0, &command, 1, s_test.nowMs, &refused, &bad) == 0 &&
              refused == DEVICE_REFUSED_NO_PARAM,
          "a brightness past 254 refused, its parameter's range");

    testParamBounds();
    testGroupCommands();
    testLightState();
}

/* A colour light: xy, hue and saturation, the colour loop, colour temperature in a range, alert. */
static const char s_ddfX10[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X10\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Extended color light\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\"}, {\"name\": \"state/bri\"}, {\"name\": \"state/ct\"}, "
    "{\"name\": \"state/x\"}, {\"name\": \"state/y\"}, {\"name\": \"state/hue\"}, {\"name\": \"state/sat\"}, "
    "{\"name\": \"state/effect\"}, {\"name\": \"state/colormode\"}, {\"name\": \"state/alert\"}, "
    "{\"name\": \"cap/color/capabilities\", \"static\": 31}, {\"name\": \"cap/color/ct/min\", \"static\": 153}, "
    "{\"name\": \"cap/color/ct/max\", \"static\": 454}, {\"name\": \"config/color/execute_if_off\"}, "
    "{\"name\": \"cap/bri/move_with_onoff\", \"static\": false}, {\"name\": \"cap/on/off_with_effect\", \"static\": false}]}]}";

/* A window covering and a siren: endpoint 1 serving Window Covering, and IAS WD; each has an item
   of the other's commands, which only the endpoint's clusters keep from it. */
static const char s_ddfCovering[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X12\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Window covering device\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/open\"}, {\"name\": \"state/lift\"}, {\"name\": \"state/tilt\"}, "
    "{\"name\": \"state/alert\"}]}]}";
static const char s_ddfSiren[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X11\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Warning device\", \"restapi\": \"/lights\", "
    "\"uuid\": [\"$address.ext\", \"0x01\"], \"items\": [{\"name\": \"state/alert\"}, {\"name\": \"state/open\"}]}]}";
static const uint8_t s_coveringSimple[] = { 0x0c, 0x01, 0x04, 0x01, 0x02, 0x02, 0x00, 0x02, 0x00, 0x00, 0x02, 0x01, 0x00 };
static const uint8_t s_sirenSimple[] = { 0x0c, 0x01, 0x04, 0x01, 0x03, 0x04, 0x00, 0x02, 0x00, 0x00, 0x02, 0x05, 0x00 };

/* the command of name with up to two parameters asked of device i: its request, 0 when refused */
static const DeviceRequest *testCommandOf(uint32_t i, const char *name, const char *param, double value,
                                          const char *param2, double value2)
{
    DeviceCommandIn command;
    DeviceTarget params[2];
    DeviceRefusal refused;
    uint32_t bad;

    Dc_memset(&command, 0, sizeof(command));
    Dc_memset(params, 0, sizeof(params));
    command.name = DcStr_Bounded(name, 16);
    command.params = params;

    if (param)
    {
        params[0].name = DcStr_Bounded(param, 16);
        params[0].value = Js_Number(value);
        command.paramCount = 1;
    }

    if (param2)
    {
        params[1].name = DcStr_Bounded(param2, 16);
        params[1].value = Js_Number(value2);
        command.paramCount = 2;
    }
    return Device_RequestOf(&s_test.devices, Device_RequestCommands(&s_test.devices, testIeee(i), 0, &command, 1,
                                                                    s_test.nowMs, &refused, &bad));
}

/* A covering's commands, Window Covering's, and a siren's Start Warning, as deCONZ v2 sends them;
   the siren's only to a sub-device whose endpoint serves IAS WD */
static void testCoveringCommands(void)
{
    const DdfDevice *ddf = 0;
    const DeviceRequest *request;
    DdfCommand offered;
    const char *refusal = 0;

    testInit();
    testLoadDdf();
    CHECK(testBuiltInItem("/state_open_item.json") && testBuiltInItem("/state_lift_item.json") &&
              testBuiltInItem("/state_tilt_item.json") && testBuiltInItem("/state_alert_item.json") &&
              DdfCommands_Load(&s_generic, &s_ddfArena, s_tokens, 512, &refusal) == 26 && !refusal &&
              DdfIndex_AddFile(&s_ddf, s_ddfCovering, sizeof(s_ddfCovering) - 1, "m/x12.json", DDF_LOCATION_SYSTEM,
                               s_tokens, 512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfCovering, sizeof(s_ddfCovering) - 1, &ddf) ==
                  DC_OK &&
              DdfIndex_AddFile(&s_ddf, s_ddfSiren, sizeof(s_ddfSiren) - 1, "m/x11.json", DDF_LOCATION_SYSTEM, s_tokens,
                               512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfSiren, sizeof(s_ddfSiren) - 1, &ddf) == DC_OK,
          "a covering, a siren and the built-in commands read");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(0, "M", "X12", s_coveringSimple, sizeof(s_coveringSimple));
    testInterviewWith(1, "M", "X11", s_sirenSimple, sizeof(s_sirenSimple));

    request = testCommandOf(0, "open", 0, 0, 0, 0);
    CHECK(request && request->sendCount == 1 && request->sends[0].cluster == 0x0102 && request->sends[0].command == 0x00 &&
              request->sends[0].length == 0,
          "open: Up/Open");
    request = testCommandOf(0, "close", 0, 0, 0, 0);
    CHECK(request && request->sends[0].command == 0x01, "close: Down/Close");
    request = testCommandOf(0, "lift/stop", 0, 0, 0, 0);
    CHECK(request && request->sends[0].command == 0x02, "lift/stop: Stop");
    request = testCommandOf(0, "lift", "lift", 40, 0, 0);
    CHECK(request && request->sends[0].command == 0x05 && request->sends[0].length == 1 &&
              request->sends[0].payload[0] == 40,
          "lift 40: Go To Lift Percentage");
    request = testCommandOf(0, "tilt", "tilt", 70, 0, 0);
    CHECK(request && request->sends[0].command == 0x08 && request->sends[0].payload[0] == 70,
          "tilt 70: Go To Tilt Percentage");
    CHECK(!testCommandOf(0, "lift", "lift", 101, 0, 0), "a lift past 100 refused, its range");
    request = testCommandOf(1, "warning", "options", 0x17, "duration", 300);
    CHECK(request && request->sends[0].cluster == 0x0502 && request->sends[0].command == 0x00 &&
              request->sends[0].length == 5 && request->sends[0].payload[0] == 0x17 &&
              request->sends[0].payload[1] == 0x2c && request->sends[0].payload[2] == 0x01 &&
              request->sends[0].payload[3] == 0x0a && request->sends[0].payload[4] == 0x00,
          "warning: Start Warning, its options, 300 s, deCONZ v2's strobe duty 10 and level 0");
    CHECK(!Device_CommandOf(&s_test.devices, testDevice(0), 0, DC_STR("warning"), &offered) &&
              !Device_CommandOf(&s_test.devices, testDevice(1), 0, DC_STR("open"), &offered),
          "the covering offered no warning, the siren no covering's command: neither endpoint serves the other's "
          "cluster");
}

/* A door lock: config/lock from Lock State as both of deCONZ v2's lock DDFs parse it, true when
   locked; endpoint 1 serving Door Lock, or Basic alone. */
static const char s_ddfLock[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X15\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHADoorLock\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0101\"], "
    "\"items\": [{\"name\": \"config/lock\", "
    "\"read\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0101\", \"at\": \"0x0000\"}, "
    "\"parse\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0101\", \"at\": \"0x0000\", "
    "\"eval\": \"Item.val = Attr.val == 1\"}}]}]}";
static const uint8_t s_lockSimple[] = { 0x0c, 0x01, 0x04, 0x01, 0x0a, 0x00, 0x00, 0x02, 0x00, 0x00, 0x01, 0x01, 0x00 };

/* device i's report of Lock State, enum8 */
static void testLockReport(uint32_t i, uint8_t lockState)
{
    static const uint8_t report[] = { 0x18, 0x20, 0x0a, 0x00, 0x00, 0x30 };
    NetDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0101;
    Dc_memcpy(indication.asdu, report, sizeof(report));
    indication.asdu[sizeof(report)] = lockState;
    indication.asduLength = sizeof(report) + 1;
    (void)Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

/* device 0's answer to request when it reads Lock State: lockState */
static void testLockReadAnswer(const NetDataRequest *request, uint8_t lockState)
{
    NetDataIndication indication;

    if (request->clusterId != 0x0101 || (request->asdu[0] & 0x01) != 0 || request->asdu[2] != 0x00)
        return;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(0);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0101;
    indication.asdu[0] = 0x18;
    indication.asdu[1] = request->asdu[1];
    indication.asdu[2] = 0x01;
    indication.asdu[6] = 0x30;
    indication.asdu[7] = lockState;
    indication.asduLength = 8;
    (void)Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

/* device 0's Door Lock commands sent from request index first on, each confirmed: their count, the
   last in *last */
static uint32_t testLockFrames(uint32_t first, NetDataRequest *last)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = first; i < s_test.requestCount; i++)
    {
        if (s_test.requests[i].clusterId == 0x0101 && (s_test.requests[i].asdu[0] & 0x01) != 0)
        {
            *last = s_test.requests[i];
            count++;
        }
    }

    return count;
}

/* A door lock's lock and unlock, Door Lock's Lock Door and Unlock Door sent once as deCONZ v2 sends
   them, config/lock following Lock State as the lock reports it; offered only where Door Lock is
   served. */
static void testLockCommands(void)
{
    const DdfDevice *ddf = 0;
    const DeviceRequest *request;
    NetDataRequest sent;
    const ModelItem *lock;
    ModelDevice *device;
    DdfCommand offered;
    NetInfo info;
    const char *refusal = 0;
    char path[32];
    U_SStream ss;
    uint16_t restId;
    uint32_t confirmed;
    uint32_t first;
    uint32_t id = 0;
    uint32_t i;

    testInit();
    testLoadDdf();
    CHECK(testBuiltInItem("/config_lock_item.json") &&
              DdfCommands_Load(&s_generic, &s_ddfArena, s_tokens, 512, &refusal) == 26 && !refusal &&
              DdfIndex_AddFile(&s_ddf, s_ddfLock, sizeof(s_ddfLock) - 1, "m/x15.json", DDF_LOCATION_SYSTEM, s_tokens,
                               512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfLock, sizeof(s_ddfLock) - 1, &ddf) == DC_OK,
          "a door lock and the built-in commands read");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(0, "M", "X15", s_lockSimple, sizeof(s_lockSimple));
    testInterviewWith(1, "M", "X15", s_basicOnly, sizeof(s_basicOnly));
    device = Model_ByIeee(&s_test.model, testIeee(0));

    if (device)
        device->capability |= MODEL_CAPABILITY_RX_ON;

    for (i = 0; i < s_test.requestCount; i++)
        testConfirm(&s_test.requests[i], NET_CONFIRM_SUCCESS);

    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_UP;
    info.ieee = testIeee(99);
    Device_OnState(&s_test.devices, &info, s_test.nowMs);
    first = s_test.requestCount;

    request = testCommandOf(0, "lock", 0, 0, 0, 0);
    CHECK(request && request->sendCount == 1 && request->sends[0].cluster == 0x0101 &&
              request->sends[0].command == 0x00 && request->sends[0].length == 0 && request->count == 0,
          "lock: Lock Door, no payload, no target");

    if (request)
        id = request->id;

    Device_Turn(&s_test.devices, s_test.nowMs);
    Dc_memset(&sent, 0, sizeof(sent));
    CHECK(testLockFrames(first, &sent) == 1 && sent.asduLength == 3 && sent.asdu[0] == 0x11 &&
              sent.asdu[2] == 0x00 && sent.dstEndpoint == 0x01,
          "sent as a cluster command to the lock, no default response asked for");
    testConfirm(&sent, NET_CONFIRM_SUCCESS);
    CHECK(id != 0 && Device_RequestOf(&s_test.devices, id) == 0, "done once its frame is confirmed, as deCONZ v2's task");

    /* jammed: the bolt stops short and the lock says not fully locked */
    testLockReport(0, 0x00);
    confirmed = s_test.requestCount;

    for (i = 0; i < 200; i++)
    {
        s_test.nowMs += 1000;
        Device_Turn(&s_test.devices, s_test.nowMs);

        for (; confirmed < s_test.requestCount; confirmed++)
        {
            testConfirm(&s_test.requests[confirmed], NET_CONFIRM_SUCCESS);
            testLockReadAnswer(&s_test.requests[confirmed], 0x00);
        }
    }

    lock = Model_ItemOf(&s_test.model, testDevice(0), 0, "config/lock");
    CHECK(testLockFrames(first, &sent) == 1 && lock && lock->number == 0,
          "a lock left not fully locked, read so too: config/lock false as it reports, Lock Door never sent again");
    testLockReport(0, 0x01);
    CHECK(lock && lock->number == 1, "locked by hand: config/lock true as it reports");

    first = s_test.requestCount;
    request = testCommandOf(0, "unlock", 0, 0, 0, 0);
    CHECK(request && request->sends[0].cluster == 0x0101 && request->sends[0].command == 0x01 &&
              request->sends[0].length == 0 && request->count == 0,
          "unlock: Unlock Door, no target");
    Device_Turn(&s_test.devices, s_test.nowMs);
    CHECK(testLockFrames(first, &sent) == 1 && sent.asduLength == 3 && sent.asdu[0] == 0x11 &&
              sent.asdu[2] == 0x01 && sent.dstEndpoint == 0x01,
          "its frame on air: a cluster command, no default response asked for, Unlock Door");
    CHECK(!Device_CommandOf(&s_test.devices, testDevice(1), 0, DC_STR("lock"), &offered) &&
              !Device_CommandOf(&s_test.devices, testDevice(1), 0, DC_STR("unlock"), &offered),
          "a lock whose endpoint serves no Door Lock offered neither");

    restId = s_test.model.resources[testDevice(1)->firstResource].restId;
    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_str(&ss, "/sensors/");
    U_sstream_put_ulonglong(&ss, restId);
    U_sstream_put_str(&ss, "/config");
    first = s_test.requestCount;
    CHECK(restId != 0 && testPutStateAt(path, "{\"lock\": true}") == 200 &&
              strstr(s_lightRest.json, "\"description\":\"Could not set attribute\",\"type\":608") != 0 &&
              testLockFrames(first, &sent) == 0,
          "its PUT of lock refused by the device layer, as it is offered no lock: 608, nothing sent");
}

/* A switch of three buttons, its events in no order, one of button 10; endpoint 1 a client of
   On/Off. */
static const char s_ddfSwitch[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X13\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHASwitch\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0006\"], "
    "\"buttonevents\": {\"2002\": {}, \"1002\": {}, \"10002\": {}, \"1001\": {}, \"2011\": {}}, "
    "\"items\": [{\"name\": \"state/buttonevent\"}]}]}";
static const uint8_t s_switchSimple[] = { 0x0c, 0x01, 0x04, 0x01, 0x20, 0x08, 0x00, 0x01, 0x00, 0x00, 0x01, 0x06, 0x00 };
/* the same switch, its DDF listing no buttonevents */
static const char s_ddfPlainSwitch[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"X14\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHASwitch\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0006\"], \"items\": [{\"name\": \"state/buttonevent\"}]}]}";

/* introspect of device i's sub-device of uniqueid suffix, item, as text in s_introspect; 0 for a 404 */
static char s_introspect[1024];

static int testIntrospect(uint32_t i, const char *suffix, const char *item)
{
    char uniqueId[MODEL_UID_MAX + 8];
    char mac[MODEL_UID_MAC_MAX];
    JsonWrite out;
    DcStr text;
    U_SStream ss;

    ModelUid_Mac(testDevice(i)->ieee, mac);
    U_sstream_init(&ss, uniqueId, sizeof(uniqueId));
    U_sstream_put_str(&ss, mac);
    U_sstream_put_str(&ss, suffix);
    JsonWrite_Init(&out, s_introspect, sizeof(s_introspect));

    if (!RestDevices_Introspect(&s_test.model, &s_test.devices, DcStr_Make(uniqueId, U_sstream_pos(&ss)),
                                DcStr_Bounded(item, 64), &out) ||
        JsonWrite_Finish(&out, &text) != DC_OK)
        return 0;

    s_introspect[text.length] = '\0';
    return 1;
}

/* GET …/<item>/introspect, deCONZ v2's: a switch's buttons and values from its DDF's buttonevents,
   in a QMap's order, its keys' text ordered; another item its type, and the range of deCONZ v2's
   built-in descriptor alone; a sub-device or an item not known, and a light's, a 404 */
static void testIntrospects(void)
{
    const DdfDevice *ddf = 0;
    const char *refusal = 0;

    testInit();
    testLoadDdf();
    CHECK(testBuiltInItem("/state_buttonevent_item.json") && testBuiltInItem("/config_battery_item.json") &&
              testBuiltInItem("/state_bri_item.json") && testBuiltInItem("/config_offset_item.json") &&
              testBuiltInItem("/attr_lastseen_item.json") && testBuiltInItem("/attr_name_item.json") &&
              testBuiltInItem("/state_open_item.json") && testBuiltInItem("/state_lift_item.json") &&
              testBuiltInItem("/state_tilt_item.json") && testBuiltInItem("/state_alert_item.json") &&
              DdfCommands_Load(&s_generic, &s_ddfArena, s_tokens, 512, &refusal) == 26 && !refusal &&
              DdfIndex_AddFile(&s_ddf, s_ddfSwitch, sizeof(s_ddfSwitch) - 1, "m/x13.json", DDF_LOCATION_SYSTEM,
                               s_tokens, 512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfSwitch, sizeof(s_ddfSwitch) - 1, &ddf) == DC_OK &&
              DdfIndex_AddFile(&s_ddf, s_ddfCovering, sizeof(s_ddfCovering) - 1, "m/x12.json", DDF_LOCATION_SYSTEM,
                               s_tokens, 512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfCovering, sizeof(s_ddfCovering) - 1, &ddf) ==
                  DC_OK &&
              DdfIndex_AddFile(&s_ddf, s_ddfPlainSwitch, sizeof(s_ddfPlainSwitch) - 1, "m/x14.json", DDF_LOCATION_SYSTEM,
                               s_tokens, 512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfPlainSwitch, sizeof(s_ddfPlainSwitch) - 1, &ddf) ==
                  DC_OK,
          "a switch with buttonevents, one without and a covering read");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(0, "M", "X13", s_switchSimple, sizeof(s_switchSimple));
    testInterviewWith(1, "M", "X12", s_coveringSimple, sizeof(s_coveringSimple));
    testInterviewWith(2, "M", "X14", s_switchSimple, sizeof(s_switchSimple));

    CHECK(testIntrospect(0, "-01-0006", "state/buttonevent") &&
              Dc_streq(s_introspect, "{\"buttons\":{\"1\":{\"name\":\"Button 1\"},\"10\":{\"name\":\"Button 10\"},"
                                     "\"2\":{\"name\":\"Button 2\"}},\"type\":\"int32\",\"values\":{"
                                     "\"10002\":{\"action\":\"SHORT_RELEASE\",\"button\":10},"
                                     "\"1001\":{\"action\":\"HOLD\",\"button\":1},"
                                     "\"1002\":{\"action\":\"SHORT_RELEASE\",\"button\":1},"
                                     "\"2002\":{\"action\":\"SHORT_RELEASE\",\"button\":2},"
                                     "\"2011\":{\"action\":\"UNKNOWN\",\"button\":2}}}"),
          "state/buttonevent: each button named by its number, each event its button and action, keys in text order");
    CHECK(testIntrospect(0, "-01-0006", "config/battery") &&
              Dc_streq(s_introspect, "{\"maxval\":100,\"minval\":0,\"type\":\"uint8\"}"),
          "an item with a range: its bounds and type, an item of no other sub-device as deCONZ v2 takes any known");
    CHECK(testIntrospect(0, "-01-0006", "state/bri") && Dc_streq(s_introspect, "{\"type\":\"uint8\"}") &&
              testIntrospect(0, "-01-0006", "config/offset") &&
              Dc_streq(s_introspect, "{\"maxval\":32767,\"minval\":-32768,\"type\":\"int16\"}"),
          "the range of deCONZ v2's built-in descriptor alone: none of bri's item file, offset's negative one");
    CHECK(testIntrospect(0, "-01-0006", "attr/lastseen") && Dc_streq(s_introspect, "{\"type\":\"time\"}") &&
              testIntrospect(0, "-01-0006", "attr/name") && Dc_streq(s_introspect, "{\"type\":\"string\"}"),
          "a timestamp's type time, a string's string");
    CHECK(testIntrospect(2, "-01-0006", "state/buttonevent") && Dc_streq(s_introspect, "{\"type\":\"int32\"}"),
          "a switch whose DDF lists no buttonevents: its type alone");
    CHECK(!testIntrospect(0, "-01-0006", "state/nothing") && !testIntrospect(0, "-02-0006", "state/buttonevent") &&
              !testIntrospect(1, "-01", "state/lift"),
          "an item not known, a sub-device not known, or a light's, which deCONZ v2 finds none of: a 404");
}

/* the colour light's item of name set to text, heard from it */
static void testColorItem(const char *name, const char *text)
{
    const ModelItem *item = Model_ItemOf(&s_test.model, testDevice(0), 0, name);
    ModelItem *set;

    if (!item)
        return;

    set = &s_test.model.items[item - s_test.model.items];
    (void)ModelItem_SetText(set, DcStr_Bounded(text, 32));
    set->isHeard = 1;
}

/* the open request's send at index: its cluster, command and payload as legacy's QDataStream writes it */
static int testColorSend(uint32_t index, uint16_t cluster, uint8_t command, const uint8_t *payload, uint32_t length)
{
    const DeviceRequest *request = Device_RequestOf(&s_test.devices, s_lightRequest);

    return request && index < request->sendCount && request->sends[index].cluster == cluster &&
           request->sends[index].command == command && request->sends[index].length == length &&
           Dc_memcmp(request->sends[index].payload, payload, length) == 0;
}

static void testColorState(void)
{
    static const uint8_t xy[] = { 0x7d, 0x4c, 0x99, 0x59, 0x04, 0x00 };       /* 0.2988, 0.35 of 65535 cut; 4 */
    static const uint8_t xyEnd[] = { 0xff, 0xfe, 0x01, 0x00, 0x0a, 0x00 };    /* 0.9961 cut to 65279; 0.00001 to 1 */
    static const uint8_t hue[] = { 0x10, 0x27, 0x00, 0x04, 0x00 };           /* 10000, shortest, 4 */
    static const uint8_t sat[] = { 0xfe, 0x04, 0x00 };                       /* 255 as 254 */
    static const uint8_t hs[] = { 0x27, 0x80, 0x04, 0x00 };                  /* 10000 / 256, 128 */
    static const uint8_t loopOn[] = { 0x07, 0x02, 0x01, 0x2c, 0x00, 0x00, 0x00 };   /* speed 300 of 8 bits: 44 */
    static const uint8_t loopOff[] = { 0x07, 0x00, 0x01, 0x19, 0x00, 0x00, 0x00 };
    static const uint8_t briUp[] = { 0x00, 0x32, 0x0a, 0x00 };               /* up 50 over 1 s */
    static const uint8_t briDown[] = { 0x01, 0xfe, 0x04, 0x00 };             /* -255 as down 254 */
    static const uint8_t ctDown[] = { 0x03, 0xc8, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t select[] = { 0x02, 0x00 };
    static const uint8_t breathe[] = { 0x01, 0x00 };
    const DeviceRequest *request;

    testColorItem("config/color/execute_if_off", "false");
    CHECK(testPutState("{\"xy\": [0.3, 0.3]}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/xy\","
                                    "\"description\":\"parameter, xy, is not modifiable. Device is set to off.\","
                                    "\"type\":201}}]") && s_lightRequest == 0,
          "a colour while the light is off: legacy's device off, nothing asked");
    testColorItem("config/color/execute_if_off", "true");
    CHECK(testPutState("{\"xy\": [0.2988, 0.35]}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/xy\":[0.2988,0.35]}}]") &&
              testColorSend(0, 0x0300, 0x07, xy, sizeof(xy)),
          "with config/color/execute_if_off: Move to Color, x and y of 65535 cut, legacy's 4 tenths");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->count == 1, "verified by state/colormode alone, as a light takes a point into its gamut");
    testColorItem("config/color/execute_if_off", "false");

    testColorItem("state/on", "true");
    CHECK(testPutState("{\"xy\": [1, 0.00001], \"transitiontime\": 10}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/xy\":[0.9961,0.00001]}}]") &&
              testColorSend(0, 0x0300, 0x07, xyEnd, sizeof(xyEnd)),
          "x past 0.9961 taken to it and to 65279 at most, a y of 0 to 1");
    CHECK(testPutState("{\"xy\": [1.2, 0.3]}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/xy\",\"description\":"
                                    "\"invalid value, [1.2,0.3], for parameter, xy\",\"type\":7}}]") &&
              s_lightRequest == 0,
          "an x past 1: legacy's own error of the pair");
    CHECK(testPutState("{\"xy\": [0.3]}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/xy\",\"description\":"
                                    "\"invalid value, , for parameter, xy\",\"type\":7}}]"),
          "no pair: invalid value, of a list's empty text");

    CHECK(testPutState("{\"hue\": 10000}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/hue\":10000}}]") &&
              testColorSend(0, 0x0300, 0x40, hue, sizeof(hue)),
          "hue alone: Enhanced Move to Hue, the shortest way");
    CHECK(testPutState("{\"sat\": 255}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/sat\":254}}]") &&
              testColorSend(0, 0x0300, 0x03, sat, sizeof(sat)),
          "sat alone: Move to Saturation, 255 as 254");
    CHECK(testPutState("{\"sat\": 128, \"hue\": 10000}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/hue\":10000}},"
                                    "{\"success\":{\"/lights/1/state/sat\":128}}]") &&
              testColorSend(0, 0x0300, 0x06, hs, sizeof(hs)),
          "both: Move to Hue and Saturation of the hue's upper eight bits, as legacy's");

    CHECK(testPutState("{\"effect\": \"colorloop\", \"colorloopspeed\": 300}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/effect\":\"colorloop\"}}]") &&
              testColorSend(0, 0x0300, 0x44, loopOn, sizeof(loopOn)),
          "the colour loop: Color Loop Set from the current hue upwards, legacy's speed of eight bits");
    testColorItem("state/effect", "colorloop");
    CHECK(testPutState("{\"ct\": 300}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/ct\",\"description\":"
                                    "\"parameter, ct, is not modifiable. Colorloop is active.\",\"type\":8}}]"),
          "a colour while the loop runs: legacy's not modifiable");
    CHECK(testPutState("{\"effect\": \"none\", \"ct\": 300}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/effect\":\"none\"}},"
                                    "{\"success\":{\"/lights/1/state/ct\":300}}]") &&
              testColorSend(0, 0x0300, 0x44, loopOff, sizeof(loopOff)) && testColorSend(1, 0x0300, 0x0a,
                                                                                    (const uint8_t *)"\x2c\x01\x04\x00", 4),
          "effect none first: the loop stopped, then the colour temperature");
    CHECK(testPutState("{\"on\": false}") == 200 && testColorSend(0, 0x0300, 0x44, loopOff, sizeof(loopOff)) &&
              testColorSend(1, 0x0006, 0x00, 0, 0),
          "off while the loop runs: the loop stopped first, as legacy's");
    testColorItem("state/effect", "none");
    testColorItem("cap/color/capabilities", "8");
    CHECK(testPutState("{\"effect\": \"colorloop\", \"on\": false}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/effect\",\"description\":"
                                    "\"Internal error, 951\",\"type\":901}},"
                                    "{\"success\":{\"/lights/1/state/on\":false}}]") &&
              testColorSend(0, 0x0006, 0x00, 0, 0),
          "a loop a light cannot run, then off: its busy, the Off");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->sendCount == 1, "no loop to stop before it, as legacy's flag is set only by a loop sent");
    testColorItem("cap/color/capabilities", "31");

    testColorItem("state/on", "false");
    testColorItem("cap/bri/move_with_onoff", "true");
    testColorItem("cap/on/off_with_effect", "true");
    CHECK(testPutState("{\"on\": true, \"bri\": 100}") == 200 &&
              testColorSend(0, 0x0008, 0x04, (const uint8_t *)"\x02\x00\x00", 3) &&
              testColorSend(1, 0x0008, 0x00, (const uint8_t *)"\x64\x04\x00", 3),
          "on and bri of a light off that moves with on/off: on at 2 at once, then the brightness, as legacy's");
    CHECK(testPutState("{\"on\": false}") == 200 && testColorSend(0, 0x0006, 0x40, (const uint8_t *)"\x00\x00", 2),
          "off of one that switches off with an effect: Off with Effect, effect 0 variant 0");
    testColorItem("state/on", "true");
    CHECK(testPutState("{\"on\": true, \"bri\": 100}") == 200 && testColorSend(0, 0x0006, 0x01, 0, 0),
          "on and bri of one already on: On, as legacy's");
    testColorItem("cap/bri/move_with_onoff", "false");
    testColorItem("cap/on/off_with_effect", "false");
    CHECK(testPutState("{\"colorloopspeed\": 5}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state\",\"description\":"
                                    "\"missing parameter, effect, for parameter, colorloopspeed\",\"type\":5}},"
                                    "{\"error\":{\"address\":\"/lights/1/state\",\"description\":"
                                    "\"missing parameter to set light state\",\"type\":5}}]"),
          "colorloopspeed without the loop: legacy's two missing parameters");

    testColorItem("state/bri", "100");
    CHECK(testPutState("{\"bri_inc\": 50, \"transitiontime\": 10}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/bri\":150}}]") &&
              testColorSend(0, 0x0008, 0x02, briUp, sizeof(briUp)),
          "bri_inc: Step up, its success the brightness it gives, at state/bri as legacy's");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->count == 0 && request->sendCount == 1,
          "nothing to verify, as legacy's step: a step sent again would step again from where the light is");
    CHECK(testPutState("{\"bri_inc\": -255}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/bri\":0}}]") &&
              testColorSend(0, 0x0008, 0x02, briDown, sizeof(briDown)),
          "-255 as -254, the success legacy's 0, the step down");
    testColorItem("state/bri", "1");
    CHECK(testPutState("{\"bri_inc\": -100, \"wrap\": true}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/bri\":155}}]"),
          "wrap: from 1, below 1 round to the top, as legacy's");
    CHECK(testPutState("{\"bri_inc\": 0}") == 200 && testColorSend(0, 0x0008, 0x03, 0, 0),
          "bri_inc 0: Stop");
    CHECK(testPutState("{\"wrap\": true}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state\",\"description\":"
                                    "\"missing parameter, bri_inc, for parameter, wrap\",\"type\":5}},"
                                    "{\"error\":{\"address\":\"/lights/1/state\",\"description\":"
                                    "\"missing parameter to set light state\",\"type\":5}}]"),
          "wrap alone: legacy's missing bri_inc");

    testColorItem("state/ct", "250");
    CHECK(testPutState("{\"ct_inc\": -200}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/ct\":153}}]") &&
              testColorSend(0, 0x0300, 0x4c, ctDown, sizeof(ctDown)),
          "ct_inc: Step Color Temperature down from the 300 the open request is to give, the success "
          "within the light's range");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->count == 0, "nothing to verify");
    CHECK(testPutState("{\"ct_inc\": 0}") == 200 && testColorSend(0, 0x0300, 0x47, 0, 0), "ct_inc 0: Stop Move Step");

    CHECK(testPutState("{\"alert\": \"select\"}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/alert\":\"select\"}}]") &&
              testColorSend(0, 0x0003, 0x00, select, sizeof(select)),
          "alert select: an Identify of 2 s");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->count == 0 && request->sendCount == 1, "a request of its frame alone");
    CHECK(testPutState("{\"alert\": \"breathe\"}") == 200 && testColorSend(0, 0x0003, 0x40, breathe, sizeof(breathe)),
          "breathe: Trigger Effect 1");
    CHECK(testPutState("{\"alert\": \"flash\"}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"error\":{\"address\":\"/lights/1/state/alert\",\"description\":"
                                    "\"invalid value, flash, for parameter, alert\",\"type\":7}}]"),
          "an alert legacy has not: invalid value");

    CHECK(testPutState("{\"hue\": 1000, \"transitiontime\": 100}") == 200, "a hue over 10 s");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && request->change.moveMs == 11000 && request->change.stateTimeoutMs == STATE_CHANGE_STATE_MS,
          "its targets judged once the transition is over, a second after it; a read back waited for as long as legacy's");
    CHECK(testPutState("{\"hue\": 2000, \"transitiontime\": 30000}") == 200, "a hue over 50 min");
    request = Device_RequestOf(&s_test.devices, s_lightRequest);
    CHECK(request && (int32_t)(request->change.endMs - s_test.nowMs) == 2 * 3001000 + STATE_CHANGE_TIMEOUT_MS,
          "the change's timeout as much longer as two transitions, so a move sent again is judged too");
}

/* the network's turns until the light's open frames are out, each confirmed */
static uint32_t s_colorConfirmed;   /* the frame log's entries confirmed */

static void testColorSendAll(void)
{
    uint32_t i;

    for (i = 0; i < 16; i++)
    {
        s_test.nowMs += 10;
        Device_Turn(&s_test.devices, s_test.nowMs);

        /* a confirm sends the next frame at once */
        while (s_colorConfirmed < s_test.requestCount)
        {
            testConfirm(&s_test.requests[s_colorConfirmed], NET_CONFIRM_SUCCESS);
            s_colorConfirmed++;
        }
    }
}

/* the frames of cluster and command sent since the frame log's entry from */
static uint32_t testColorSentSince(uint32_t from, uint16_t cluster, uint8_t command)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = from; i < s_test.requestCount; i++)
    {
        if (s_test.requests[i].clusterId == cluster && s_test.requests[i].asdu[2] == command)
            count++;
    }

    return count;
}

/* Two requests that move the same state. The earlier, seeing its target undone, would send
   again over the later: once its frames are out it gives way; before that they still go, in
   order as legacy's tasks, but it verifies nothing. */
static void testColorOverlap(void)
{
    ModelDevice *device = Model_ByIeee(&s_test.model, testIeee(0));
    const DeviceRequest *request;
    NetInfo info;
    uint32_t first;
    uint32_t from;
    uint32_t i;

    if (device)
        device->capability |= MODEL_CAPABILITY_RX_ON;

    for (i = 0; i < s_test.requestCount; i++)
        testConfirm(&s_test.requests[i], NET_CONFIRM_SUCCESS);

    s_colorConfirmed = s_test.requestCount;

    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_UP;
    info.ieee = testIeee(99);
    Device_OnState(&s_test.devices, &info, s_test.nowMs);
    testColorItem("state/on", "true");
    testColorItem("state/bri", "100");
    testColorSendAll();
    from = s_test.requestCount;
    CHECK(testPutState("{\"bri_inc\": 20}") == 200 && s_lightRequest != 0, "a step of the brightness");
    first = s_lightRequest;
    CHECK(testPutState("{\"bri_inc\": 20}") == 200 && s_lightRequest != 0 && Device_RequestOf(&s_test.devices, first),
          "a second at once: the first, not yet out, still open");
    testColorSendAll();
    CHECK(testColorSentSince(from, 0x0008, 0x02) == 2 && !Device_RequestOf(&s_test.devices, first) &&
              !Device_RequestOf(&s_test.devices, s_lightRequest),
          "both steps sent, as legacy's two tasks, each done once confirmed");

    from = s_test.requestCount;
    CHECK(testPutState("{\"bri\": 200}") == 200 && s_lightRequest != 0, "a move of the brightness");
    first = s_lightRequest;
    CHECK(testPutState("{\"bri_inc\": 20}") == 200 &&
              Dc_streq(s_lightRest.json, "[{\"success\":{\"/lights/1/state/bri\":220}}]"),
          "then a step before the move is out: from the 200 the move is to give");
    request = Device_RequestOf(&s_test.devices, first);
    CHECK(request && request->count == 0 && request->sendCount == 1,
          "the move still to be sent or confirmed, its targets given up: the step would undo them");
    testColorSendAll();
    CHECK(testColorSentSince(from, 0x0008, 0x00) == 1 && testColorSentSince(from, 0x0008, 0x02) == 1 &&
              !Device_RequestOf(&s_test.devices, first),
          "the move then the step, both done once confirmed");

    CHECK(testPutState("{\"bri\": 50, \"transitiontime\": 100}") == 200 && s_lightRequest != 0, "a slow move");
    first = s_lightRequest;
    testColorSendAll();
    CHECK(Device_RequestOf(&s_test.devices, first), "sent, its target waited for");
    CHECK(testPutState("{\"bri_inc\": 0}") == 200 && !Device_RequestOf(&s_test.devices, first),
          "then a stop: the move, out, gives way, so it is not sent again over the stop");

    CHECK(testPutState("{\"xy\": [0.4, 0.4]}") == 200 && s_lightRequest != 0, "a colour by xy");
    first = s_lightRequest;
    testColorSendAll();
    CHECK(testPutState("{\"ct\": 300}") == 200 && s_lightRequest != 0 && !Device_RequestOf(&s_test.devices, first),
          "then a colour temperature, of the same cluster: the xy, out, gives way, its colormode not sent for again");

    CHECK(testPutState("{\"ct\": 400}") == 200 && s_lightRequest != 0, "a colour temperature");
    first = s_lightRequest;
    CHECK(testPutState("{\"xy\": [0.3, 0.3]}") == 200 && s_lightRequest != 0, "then xy before it is out");
    request = Device_RequestOf(&s_test.devices, first);
    CHECK(request && request->count == 0, "the colour temperature verifies nothing more, so it does not undo the xy");
    testColorSendAll();

    CHECK(testPutState("{\"alert\": \"select\"}") == 200 && s_lightRequest != 0, "an identify");
    first = s_lightRequest;
    CHECK(testPutState("{\"ct\": 350}") == 200 && Device_RequestOf(&s_test.devices, first),
          "a colour temperature beside it: nothing shared, both open");
    testColorSendAll();

    from = s_test.model.stats.requestConfirmsLate;
    CHECK(testPutState("{\"ct\": 300}") == 200 && s_test.requestCount > s_colorConfirmed &&
              Device_Cancel(&s_test.devices, s_lightRequest, s_test.nowMs) == DC_OK,
          "a colour temperature cancelled while its frame is out");
    testColorSendAll();
    CHECK(s_test.model.stats.requestConfirmsLate == from + 1, "its confirm, late, counted and dropped");
}

static void testColorCommands(void)
{
    static const char *const items[] = { "/state_on_item.json", "/state_bri_item.json", "/state_ct_item.json",
                                         "/state_x_item.json", "/state_y_item.json", "/state_hue_item.json",
                                         "/state_sat_item.json", "/state_effect_item.json",
                                         "/state_colormode_item.json", "/state_alert_item.json",
                                         "/cap_color_capabilities_item.json", "/cap_color_ct_min_item.json",
                                         "/cap_color_ct_max_item.json", "/config_color_execute_if_off_item.json",
                                         "/cap_bri_move_with_onoff_item.json", "/cap_on_off_with_effect_item.json" };
    const char *refusal = 0;
    const DdfDevice *ddf = 0;
    uint32_t loaded = 0;
    uint32_t i;

    testInit();
    testLoadDdf();

    for (i = 0; i < sizeof(items) / sizeof(items[0]); i++)
        loaded += (uint32_t)testBuiltInItem(items[i]);

    CHECK(loaded == sizeof(items) / sizeof(items[0]) &&
              DdfCommands_Load(&s_generic, &s_ddfArena, s_tokens, 512, &refusal) == 26 && !refusal &&
              DdfIndex_AddFile(&s_ddf, s_ddfX10, sizeof(s_ddfX10) - 1, "m/x10.json", DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
              DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfX10, sizeof(s_ddfX10) - 1, &ddf) == DC_OK,
          "a colour light and the built-in commands read");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewNamed(0, "M", "X10");
    testColorState();
    testColorOverlap();
}

/* legacy's setParseFunction: an item that names a command takes its first frame only with
   that command, and from then on any frame of its cluster, manufacturer code and endpoint. */
static void testLatch(void)
{
    const ModelItem *on;

    testInit();
    testLoadDdf();
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testInterview(0, '3');
    on = Model_ItemOf(&s_test.model, testDevice(0), 0, "state/on");
    CHECK(on && !Device_ItemOfConst(&s_test.devices, on)->isParseReady, "an item's parse function starts unlatched");
    CHECK(on && on->isSet && !on->isHeard, "its default set, nothing heard from the device");

    testFrame(0, 0x01, 1);
    CHECK(on && on->number == 0 && !Device_ItemOfConst(&s_test.devices, on)->isParseReady && s_test.model.stats.scriptRuns == 0,
          "a Read Attributes Response, not its command, does not pass the first gate");
    testFrame(0, 0x0a, 1);
    CHECK(on && on->number == 1 && Device_ItemOfConst(&s_test.devices, on)->isParseReady && s_test.model.stats.scriptRuns == 1,
          "a Report, its command, does: the script runs and the function is latched");
    CHECK(on && on->isHeard, "the value the device's");
    testFrame(0, 0x01, 0);
    CHECK(on && on->number == 0 && s_test.model.stats.scriptRuns == 2,
          "and then a Read Attributes Response is taken as well, as legacy's latched function takes it");
}

/* Attr.val, legacy's DJS_GetAttributeValue: every unsigned width a number, the signed of
   40 bits and the others legacy does not list given none, 56 and 64 bits a decimal string. */
static void testAttrValues(void)
{
    static const uint8_t u48[] = { 0x01, 0x02, 0x03, 0x04, 0x05, 0x06 };
    static const uint8_t s16[] = { 0x0c, 0xfe };
    static const uint8_t s24[] = { 0xff, 0xff, 0xff };
    static const uint8_t s64[] = { 0xfe, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    static const uint8_t s40[] = { 0x01, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t single[] = { 0x00, 0x00, 0xc0, 0x3f };
    static const uint8_t text[] = { 0x02, 'h', 'i' };
    static const uint8_t yes[] = { 0x02 };
    JsValue v;
    int isEach = 1;

    Arena_Reset(&s_test.devices.scratch);
    isEach = isEach && DeviceParse_AttrValue(0x25, u48, 6, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_NUMBER && v.number == 6618611909121.0;
    isEach = isEach && DeviceParse_AttrValue(0x29, s16, 2, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_NUMBER && v.number == -500;
    isEach = isEach && DeviceParse_AttrValue(0x2a, s24, 3, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_NUMBER && v.number == -1;
    isEach = isEach && DeviceParse_AttrValue(0x2f, s64, 8, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_STRING && v.length == 2 && Dc_memcmp(v.text, "-2", 2) == 0;
    isEach = isEach && DeviceParse_AttrValue(0x39, single, 4, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_NUMBER && v.number == 1.5;
    isEach = isEach && DeviceParse_AttrValue(0x42, text, 3, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_STRING && v.length == 2 && Dc_memcmp(v.text, "hi", 2) == 0;
    isEach = isEach && DeviceParse_AttrValue(0x41, text, 3, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_STRING && v.length == 2 && Dc_memcmp(v.text, "hi", 2) == 0;
    isEach = isEach && DeviceParse_AttrValue(0x10, yes, 1, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_BOOL && v.number == 1;
    isEach = isEach && DeviceParse_AttrValue(0x30, yes, 1, &s_test.devices.scratch, &v) == DC_OK &&
             v.type == JS_NUMBER && v.number == 2;
    CHECK(isEach, "the types legacy lists give what it gives");
    CHECK(DeviceParse_AttrValue(0x2c, s40, 5, &s_test.devices.scratch, &v) == DC_OK && v.type == JS_UNDEFINED,
          "those it does not list, whose text the deCONZ library makes, give none here, but an octet string");
}

/* Each device's frames: in as heard, out as the network confirms them, sent or failed. */
static void testFrameCounts(void)
{
    const NetDataRequest *asked;

    testInit();
    testAnnounce(0);
    asked = testLastTo(testAddress(0));
    CHECK(asked && testDevice(0)->framesOut == 0, "a request on its way is no frame out yet");
    testConfirm(asked, NET_CONFIRM_NO_SPACE);
    CHECK(testDevice(0)->framesOut == 0, "one the network had no room for, none either");
    testConfirm(asked, NET_CONFIRM_HELD);
    CHECK(testDevice(0)->framesOut == 0 && testDevice(0)->framesFailed == 0, "one it held for a save, none either");
    testConfirm(asked, NET_CONFIRM_SUCCESS);
    CHECK(testDevice(0)->framesOut == 1 && testDevice(0)->framesFailed == 0, "one confirmed: a frame out");
    testConfirm(asked, NET_CONFIRM_FAILED);
    testConfirm(asked, NET_CONFIRM_TIMEOUT);
    CHECK(testDevice(0)->framesOut == 3 && testDevice(0)->framesFailed == 2, "two that failed: out, and failed");

    testFinishWithoutEndpoints(0);
    CHECK(testDevice(0)->framesIn == 2, "its two answers: two frames in");
    testHeardFrom(0x7777, 0x00112233445566ull);
    CHECK(testDevice(0)->framesIn == 2, "another's frame is not its");
}

/* Legacy's idle state: more than 16 confirms failed in a row, of any request, and the
   device is not reachable, so not read; one that went well starts the count again; a
   frame from it makes it reachable. */
static uint32_t testEvents(int type)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < s_test.eventCount; i++)
        count += s_test.events[i].type == type;

    return count;
}

static void testReachable(void)
{
    const NetDataRequest *asked;
    uint32_t framesFailed;
    uint32_t failed;
    uint32_t i;

    testInit();
    testAnnounce(0);
    asked = testLastTo(testAddress(0));

    for (i = 0; asked && i < DEVICE_UNREACHABLE_AFTER; i++)
        testConfirm(asked, NET_CONFIRM_FAILED);

    testConfirm(asked, NET_CONFIRM_SUCCESS);

    for (i = 0; asked && i < DEVICE_UNREACHABLE_AFTER; i++)
    {
        if (i % 2)
            testConfirm(asked, NET_CONFIRM_FAILED);
        else
            testConfirm(asked, NET_CONFIRM_TIMEOUT);
    }

    CHECK(!testDevice(0)->isUnreachable && s_test.model.stats.devicesUnreachable == 0,
          "16 failed, one well, 16 failed: reachable");
    framesFailed = testDevice(0)->framesFailed;
    testConfirm(asked, NET_CONFIRM_NO_SPACE);
    CHECK(!testDevice(0)->isUnreachable, "one the network had no room for counts not");
    failed = Device_StateOf(&s_test.devices, testDevice(0))->confirmsFailed;
    testConfirm(asked, NET_CONFIRM_HELD);
    CHECK(!testDevice(0)->isUnreachable && Device_StateOf(&s_test.devices, testDevice(0))->confirmsFailed == failed &&
              testDevice(0)->framesFailed == framesFailed,
          "nor one it held unsent while its state could not be written: no failure in a row, no frame failed");
    testConfirm(asked, NET_CONFIRM_FAILED);
    CHECK(testDevice(0)->isUnreachable && s_test.model.stats.devicesUnreachable == 1 &&
          testEvents(MODEL_EVENT_UNREACHABLE) == 1, "the 17th in a row: not reachable, told once");
    testConfirm(asked, NET_CONFIRM_FAILED);
    CHECK(testEvents(MODEL_EVENT_UNREACHABLE) == 1, "and not told again");

    testReport(0, 1);
    CHECK(!testDevice(0)->isUnreachable && testEvents(MODEL_EVENT_REACHABLE) == 1, "a frame from it: reachable again");
}

/* The requests waiting for a confirm: counted as sent, down as confirmed, never below 0,
   and none once the network is down, which confirmed what it held. */
static void testRequestsOut(void)
{
    const NetDataRequest *asked;
    NetInfo info;

    testInit();
    testAnnounce(0);
    asked = testLastTo(testAddress(0));
    CHECK(asked && s_test.devices.requestsOut == 1, "an interview's first question: one out");
    testConfirm(asked, NET_CONFIRM_SUCCESS);
    testConfirm(asked, NET_CONFIRM_SUCCESS);
    CHECK(s_test.devices.requestsOut == 0, "confirmed, and a second confirm leaves none, not fewer");

    testAnnounce(1);
    CHECK(s_test.devices.requestsOut == 1, "another out");
    Dc_memset(&info, 0, sizeof(info));
    info.state = NET_STATE_LOST;
    Device_OnState(&s_test.devices, &info, s_test.nowMs);
    CHECK(s_test.devices.requestsOut == 0 && !s_test.devices.hasReadTick, "the network down: none waited for, no visits");
}

/* Five DDFs of one pair told apart by their matchexprs, as legacy's are (the 25 of its
   corpus read R.endpoints, R.hasCluster, attr/zonetype and attr/otaversion). */
#define TEST_PLUG \
    "\"subdevices\": [{\"type\": \"Smart plug\", \"restapi\": \"/lights\", " \
    "\"uuid\": [\"$address.ext\", \"0x01\"], \"items\": [{\"name\": \"state/on\"}]}]"
static const char *const s_matchDdfs[] = {
    "{\"manufacturername\": \"M\", \"modelid\": \"X4\", \"status\": \"Gold\", "
    "\"matchexpr\": \"R.item('attr/zonetype').val === 0\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X4\", \"status\": \"Gold\", "
    "\"matchexpr\": \"R.endpoints.length === 2\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X4\", \"status\": \"Gold\", "
    "\"matchexpr\": \"R.hasCluster(1, 0) && !R.hasCluster(1, 6) && R.endpoints.indexOf(1) === 0 && "
    "R.item('attr/otaversion').val === 0 && R.item('attr/extaddress').val === '9340351261179908' && "
    "R.item('attr/modelid').val === 'X4' && !R.item('cap/sleeper').val\", "
    TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X5\", \"status\": \"Gold\", "
    "\"matchexpr\": \"R.item('attr/zonetype').val === 0x002B\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X5\", \"status\": \"Gold\", "
    "\"matchexpr\": \"const v = R.item('attr/zonetype').val; v === 0x0028\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X5\", \"status\": \"Gold\", "
    "\"matchexpr\": \"var v = R.item('attr/otaversion').val; (v != 0 && v < 0x23079631);\", " TEST_PLUG "}",
    /* results that are no bool, as JavaScript's ToBoolean takes them */
    "{\"manufacturername\": \"M\", \"modelid\": \"X6\", \"status\": \"Gold\", "
    "\"matchexpr\": \"0.4\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X6\", \"status\": \"Gold\", "
    "\"matchexpr\": \"'false'\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X6\", \"status\": \"Gold\", "
    "\"matchexpr\": \"var v = 1;\", " TEST_PLUG "}",
};

static void testMatchExpr(void)
{
    ModelKeptDevice kept;
    const DdfDevice *ddf;
    const ModelDevice *device;
    uint32_t first;
    uint32_t i;
    int isLoaded = 1;

    testInit();
    testLoadDdf();
    first = s_ddf.entryCount;

    for (i = 0; i < sizeof(s_matchDdfs) / sizeof(s_matchDdfs[0]); i++)
    {
        ddf = 0;
        isLoaded = isLoaded &&
                   DdfIndex_AddFile(&s_ddf, s_matchDdfs[i], Dc_strnlen(s_matchDdfs[i], 4096), "m/x.json",
                                    DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
                   DdfLoad_CompileText(&s_ddfLoad, first + i, s_matchDdfs[i], Dc_strnlen(s_matchDdfs[i], 4096), &ddf) == DC_OK;
    }

    CHECK(isLoaded && s_ddf.entryCount == first + 9, "DDFs with matchexprs are read and compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);

    testInterview(4, '4');
    device = testDevice(4);
    CHECK(device && Device_StateOf(&s_test.devices, device)->ddf.hasChoice && Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 2 && Device_StateOf(&s_test.devices, device)->ddf.count == 1 &&
          Device_StateOf(&s_test.devices, device)->ddf.scriptsFalse == 2 && device->resourceCount == 1,
          "an interviewed device gets the DDF whose matchexpr is true of it, and its resources");
    CHECK(s_test.model.stats.matchExprRuns == 3 && s_test.model.stats.matchExprErrors == 1,
          "each matchexpr is run; attr/zonetype of a device that serves no IAS Zone throws, and is false");

    /* kept with a zone type and an OTA version, as legacy's zcl_values give them: no IAS Zone served */
    Dc_memset(&kept, 0, sizeof(kept));
    kept.ieee = testIeee(5);
    kept.networkAddress = testAddress(5);
    kept.hasNodeDesc = 1;
    Dc_memcpy(kept.nodeDesc, s_nodeDesc, sizeof(s_nodeDesc));
    kept.simpleCount = 1;
    kept.simple[0].endpoint = 0x01;
    kept.simple[0].profileId = 0x0104;
    kept.simple[0].inputCount = 1;
    kept.simple[0].inputClusters[0] = 0x0000;
    (void)DC_TEXT_SET(kept.manufacturer, DC_STR("M"));
    (void)DC_TEXT_SET(kept.model, DC_STR("X5"));
    kept.zoneType = 0x0028;
    kept.otaVersion = 0x23079630;
    Device_Restore(&s_test.devices, &kept, 1, s_test.nowMs);
    device = Model_DeviceOf(&s_test.model, testIeee(5));
    CHECK(device && Device_StateOf(&s_test.devices, device)->ddf.hasChoice && Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 4 && Device_StateOf(&s_test.devices, device)->ddf.count == 2 &&
          Device_StateOf(&s_test.devices, device)->ddf.scriptsFalse == 1, "a kept zone type is the device's item though it serves no IAS Zone, "
          "and of two true the first read is chosen");
    CHECK(s_test.model.stats.matchExprErrors == 1, "a kept device's matchexprs run without an error");

    testInterview(6, '6');
    device = testDevice(6);
    CHECK(device && Device_StateOf(&s_test.devices, device)->ddf.hasChoice && Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 6 && Device_StateOf(&s_test.devices, device)->ddf.scriptsFalse == 1,
          "0.4 and the text 'false' are true, undefined false: the first true is chosen");
}

/* A user's DDFs whose files cannot be read, a plain one and one of a matchexpr, beside the
   system's plain one, which is compiled. */
static const char *const s_refusedDdfs[] = {
    "{\"manufacturername\": \"M\", \"modelid\": \"X12\", \"status\": \"Gold\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X12\", \"status\": \"Gold\", \"matchexpr\": \"true\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X12\", \"status\": \"Gold\", " TEST_PLUG "}",
};

/* A DDF that cannot be compiled is left out of the match, chosen or not, and the next one
   taken. */
static void testRefusedGivesWay(void)
{
    static const DdfLocation locations[] = { DDF_LOCATION_USER, DDF_LOCATION_USER, DDF_LOCATION_SYSTEM };
    const DeviceState *state;
    const DdfDevice *ddf = 0;
    const ModelDevice *device;
    uint32_t first;
    uint32_t i;
    int isLoaded = 1;

    testInit();
    testLoadDdf();
    first = s_ddf.entryCount;

    for (i = 0; i < 3; i++)
        isLoaded = isLoaded && DdfIndex_AddFile(&s_ddf, s_refusedDdfs[i], Dc_strnlen(s_refusedDdfs[i], 4096),
                                                "m/x12.json", locations[i], s_tokens, 512) == DC_OK;

    isLoaded = isLoaded &&
               DdfLoad_CompileText(&s_ddfLoad, first, "{}", 2, &ddf) == DC_ERR_INVALID &&
               DdfLoad_CompileText(&s_ddfLoad, first + 2, s_refusedDdfs[2], Dc_strnlen(s_refusedDdfs[2], 4096), &ddf) == DC_OK;
    CHECK(isLoaded, "the user's plain DDF refused by the compile, its other not compiled, the system's compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);

    testInterviewNamed(0, "M", "X12");
    device = testDevice(0);
    CHECK(device != 0, "the device is interviewed");

    if (!device)
        return;

    state = Device_StateOf(&s_test.devices, device);
    CHECK(state->ddf.hasChoice && state->ddf.chosen == first + 2 && state->ddf.refused == 2 &&
              state->ddf.scriptsFalse == 0 && device->resourceCount == 1,
          "the user's would be chosen, but neither compiles: the system's is, and gives the resources");
    CHECK(DdfLoad_Entry(&s_ddfLoad, first)->state == DDF_LOAD_INVALID &&
              DdfLoad_Entry(&s_ddfLoad, first + 1)->state == DDF_LOAD_UNREADABLE,
          "the invalid one kept as it was, the other tried and kept as unreadable");
}

/* The FireAngel alarm's three DDFs as legacy's, told apart by the zone type, and the
   generic attr/zonetype whose read the interview takes. */
static const char *const s_zoneDdfs[] = {
    "{\"manufacturername\": \"M\", \"modelid\": \"X7\", \"status\": \"Gold\", \"matchexpr\": "
    "\"const v = R.item('attr/zonetype').val; (v != 0x0028 && v != 0x002B)\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X7\", \"status\": \"Gold\", "
    "\"matchexpr\": \"R.item('attr/zonetype').val === 0x0028\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X7\", \"status\": \"Gold\", "
    "\"matchexpr\": \"R.item('attr/zonetype').val === 0x002B\", " TEST_PLUG "}",
};
static const char s_genericZoneType[] =
    "{\"id\": \"attr/zonetype\", \"datatype\": \"UInt16\", \"access\": \"R\", \"public\": true, "
    "\"default\": 0, \"parse\": {\"fn\": \"zcl:attr\", \"ep\": 255, \"cl\": \"0x0500\", \"at\": \"0x0001\", "
    "\"eval\": \"Item.val = Attr.val\"}, \"read\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0500\", "
    "\"at\": \"0x0001\"}, \"refresh.interval\": 86400}";
/* endpoint 1 serving Basic and IAS Zone */
static const uint8_t s_basicIas[] = { 0x0c, 0x01, 0x04, 0x01, 0x02, 0x04, 0x00, 0x02, 0x00, 0x00, 0x00, 0x05, 0x00 };

/* The read before the match answered from endpoint 1: a zone type, or the attribute refused. */
static void testAnswerZoneType(uint32_t i, const NetDataRequest *asked, int isSupported, uint16_t zoneType)
{
    uint8_t value[] = { 0x18, 0x00, 0x01, 0x01, 0x00, 0x00, 0x31, 0x00, 0x00 };
    uint8_t refused[] = { 0x18, 0x00, 0x01, 0x01, 0x00, 0x86 };
    NetDataIndication indication;

    value[1] = asked->asdu[1];
    refused[1] = asked->asdu[1];
    value[7] = (uint8_t)zoneType;
    value[8] = (uint8_t)(zoneType >> 8);
    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0500;
    Dc_memcpy(indication.asdu, value, sizeof(value));
    indication.asduLength = sizeof(value);

    if (!isSupported)
    {
        Dc_memcpy(indication.asdu, refused, sizeof(refused));
        indication.asduLength = sizeof(refused);
    }

    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

/* What a matchexpr reads is read in the interview, before the match (the owner, 2026-11-23). */
static void testReadBeforeMatch(void)
{
    static ModelKeptDevice kept;
    DdfCompileReport report;
    const NetDataRequest *asked;
    const DdfDevice *ddf;
    const ModelDevice *device;
    uint32_t requests;
    uint32_t first;
    uint32_t i;
    int isLoaded;

    testInit();
    testLoadDdf();
    isLoaded = DdfGeneric_AddFile(&s_generic, s_genericZoneType, sizeof(s_genericZoneType) - 1,
                                  "generic/items/attr_zonetype_item.json", 0, &s_ddfArena, s_tokens, 512, &report) == DC_OK;
    first = s_ddf.entryCount;

    for (i = 0; i < 3; i++)
    {
        ddf = 0;
        isLoaded = isLoaded &&
                   DdfIndex_AddFile(&s_ddf, s_zoneDdfs[i], Dc_strnlen(s_zoneDdfs[i], 4096), "m/x7.json",
                                    DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
                   DdfLoad_CompileText(&s_ddfLoad, first + i, s_zoneDdfs[i], Dc_strnlen(s_zoneDdfs[i], 4096), &ddf) == DC_OK;
    }

    CHECK(isLoaded && ddf && ddf->matchItemCount == 1 &&
          Dc_streq(DcAtoms_Text(Harness_Atoms(), ddf->matchItems[0]).text, "attr/zonetype"),
          "the alarm's DDFs compiled, each naming the item its matchexpr reads");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();

    testInterview(1, '1');
    CHECK(testDevice(1) && Device_StateOf(&s_test.devices, testDevice(1))->interview.state == INTERVIEW_DONE && Device_StateOf(&s_test.devices, testDevice(1))->matchReadCount == 0,
          "a device none of whose DDFs has a matchexpr is asked nothing more after Basic");

    testInterviewWith(2, "M", "X7", s_basicIas, sizeof(s_basicIas));
    asked = testLastTo(testAddress(2));
    device = testDevice(2);
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_READ && asked && asked->clusterId == 0x0500 &&
          asked->dstEndpoint == 0x01 && asked->profileId == 0x0104 && asked->asduLength == 5 && asked->asdu[2] == 0x00 &&
          asked->asdu[3] == 0x01 && asked->asdu[4] == 0x00,
          "the alarm is asked its zone type after Basic, on the endpoint serving IAS Zone");
    CHECK(device && !Device_StateOf(&s_test.devices, device)->isMatched, "and is not matched before it answers");
    testConfirm(asked, NET_CONFIRM_SUCCESS);
    testAnswerZoneType(2, asked, 1, 0x0028);
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_DONE && Device_StateOf(&s_test.devices, device)->ddf.hasChoice &&
          Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 1 && device->zoneType == 0x0028 && device->zoneTypeEndpoint == 0x01 &&
          s_test.model.stats.matchReadsValued == 1,
          "answered 0x0028, the smoke alarm's DDF is chosen, not the generic one");
    CHECK(device && Model_Keep(&s_test.model, device, &kept) && kept.zoneType == 0x0028 && kept.zoneTypeEndpoint == 0x01,
          "the zone type read is kept with its endpoint");

    testInterviewWith(3, "M", "X7", s_basicIas, sizeof(s_basicIas));
    asked = testLastTo(testAddress(3));
    requests = s_test.requestCount;
    testAnswerZoneType(3, asked, 0, 0);
    device = testDevice(3);
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_DONE && Device_StateOf(&s_test.devices, device)->ddf.hasChoice && Device_StateOf(&s_test.devices, device)->ddf.chosen == first &&
          s_test.requestCount == requests,
          "the attribute refused is an answer: no attempt more, and the match sees 0, the generic DDF");

    testInterviewWith(4, "M", "X7", s_basicOnly, sizeof(s_basicOnly));
    device = testDevice(4);
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_DONE && Device_StateOf(&s_test.devices, device)->matchReadCount == 0 && !Device_StateOf(&s_test.devices, device)->ddf.hasChoice,
          "one serving no IAS Zone is not asked, and has no zone type to match by");

    /* kept, and the next run's model restores it */
    testInit();
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    kept.zoneTypeEndpoint = 0;
    Device_Restore(&s_test.devices, &kept, 1, s_test.nowMs);
    device = Model_DeviceOf(&s_test.model, testIeee(2));
    CHECK(device && Device_StateOf(&s_test.devices, device)->ddf.hasChoice && Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 1,
          "restored with the zone type kept, it is the smoke alarm again");
}

/* The TRADFRI on/off switch's two DDFs as legacy's, told apart by the OTA version. */
static const char *const s_otaDdfs[] = {
    "{\"manufacturername\": \"M\", \"modelid\": \"X8\", \"status\": \"Gold\", \"matchexpr\": "
    "\"var v = R.item('attr/otaversion').val; (v == 0 || v >= 0x23079631);\", " TEST_PLUG "}",
    "{\"manufacturername\": \"M\", \"modelid\": \"X8\", \"status\": \"Gold\", \"matchexpr\": "
    "\"var v = R.item('attr/otaversion').val; (v != 0 && v < 0x23079631);\", "
    "\"subdevices\": [{\"type\": \"Smart plug\", \"restapi\": \"/lights\", \"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\"}, {\"name\": \"config/group\", \"default\": \"auto\"}]}], "
    "\"bindings\": [{\"bind\": \"groupcast\", \"src.ep\": 1, \"cl\": \"0x0006\", \"config.group\": 0}]}",
};
static const char s_genericGroup[] =
    "{\"id\": \"config/group\", \"datatype\": \"String\", \"access\": \"RW\", \"public\": true}";

/* device i's config/group, "" when it has none */
static const char *testGroupOf(uint32_t i)
{
    const ModelItem *item = Model_ItemOf(&s_test.model, testDevice(i), 0, "config/group");

    if (!item || !item->isSet)
        return "";

    return (const char *)DC_TEXT_GET(item->text).text;
}

/* An OTA frame from device i's endpoint 1: a Query Next Image Request of payload length
   (9, or 11 with a hardware version) and manufacturer, or a Read Attributes Response of the
   file version. */
static void testOtaFrame(uint32_t i, int isQuery, uint32_t length, uint16_t manufacturer, uint32_t version)
{
    uint8_t query[] = { 0x01, 0x42, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    uint8_t read[] = { 0x18, 0x43, 0x01, 0x02, 0x00, 0x00, 0x23, 0x00, 0x00, 0x00, 0x00 };
    NetDataIndication indication;
    uint32_t k;

    query[4] = (uint8_t)manufacturer;
    query[5] = (uint8_t)(manufacturer >> 8);
    query[3] = (uint8_t)(length == 11);

    for (k = 0; k < 4; k++)
    {
        query[8 + k] = (uint8_t)(version >> (8 * k));
        read[7 + k] = (uint8_t)(version >> (8 * k));
    }

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = 0x0019;
    Dc_memcpy(indication.asdu, query, 3 + length);
    indication.asduLength = (uint16_t)(3 + length);

    if (!isQuery)
    {
        Dc_memcpy(indication.asdu, read, sizeof(read));
        indication.asduLength = sizeof(read);
    }

    Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

/* The OTA version from the device's own frames, as legacy's de_otau takes it, the query
   answered as its OTA plugin answers without an image, the DDF asked again on a change. */
static void testOtaVersion(void)
{
    DdfCompileReport report;
    NetDataConfirm confirm;
    const DdfDevice *ddf;
    const ModelDevice *device;
    uint32_t requests;
    uint32_t events;
    uint32_t first;
    uint32_t i;
    int isLoaded = 1;

    char group[MODEL_GROUP_TEXT_MAX];
    uint32_t groups;

    testInit();
    testLoadDdf();
    isLoaded = DdfGeneric_AddFile(&s_generic, s_genericGroup, sizeof(s_genericGroup) - 1,
                                  "generic/items/config_group_item.json", 0, &s_ddfArena, s_tokens, 512, &report) == DC_OK;
    first = s_ddf.entryCount;

    for (i = 0; i < 2; i++)
    {
        ddf = 0;
        isLoaded = isLoaded &&
                   DdfIndex_AddFile(&s_ddf, s_otaDdfs[i], Dc_strnlen(s_otaDdfs[i], 4096), "m/x8.json",
                                    DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
                   DdfLoad_CompileText(&s_ddfLoad, first + i, s_otaDdfs[i], Dc_strnlen(s_otaDdfs[i], 4096), &ddf) == DC_OK;
    }

    CHECK(isLoaded, "the switch's two DDFs are read and compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();

    testInterview(5, '8');
    device = testDevice(5);
    CHECK(device && Device_StateOf(&s_test.devices, device)->interview.state == INTERVIEW_DONE && Device_StateOf(&s_test.devices, device)->matchReadCount == 0 &&
          Device_StateOf(&s_test.devices, device)->ddf.chosen == first && device->resourceCount == 1,
          "its interview reads no OTA version: matched with 0, the newer firmware's DDF");

    testReport(5, 1);
    requests = s_test.requestCount;
    events = s_test.eventCount;
    testOtaFrame(5, 1, 9, 0x117c, 0x23079630);
    CHECK(s_test.requestCount == requests, "a Query Next Image Request is not the device layer's to answer, but zcl_server's");
    CHECK(device->otaVersion == 0x23079630 && device->otaVersionEndpoint == 0x01 && Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 1 &&
          device->resourceCount == 1 && s_test.model.stats.ddfsRematched == 1,
          "its version, older, gives the device the older firmware's DDF and its resources");
    CHECK(testModelEventSince(events, MODEL_EVENT_OTA_VERSION) && testModelEventSince(events, MODEL_EVENT_RESOURCES),
          "the version is told, to be kept, and the resources made again");
    CHECK(testIsOn(5) && Model_ItemOf(&s_test.model, device, 0, "state/on")->isRestored,
          "its state/on, heard on before, is carried to the new resources");

    Dc_memset(&confirm, 0, sizeof(confirm));
    confirm.tag = DeviceTag_Answer(Model_IndexOf(&s_test.model, device));
    confirm.status = NET_CONFIRM_SUCCESS;
    i = s_test.model.stats.confirmsUnmatched;
    Device_OnConfirm(&s_test.devices, &confirm, s_test.nowMs);
    CHECK(s_test.model.stats.confirmsUnmatched == i, "an answer's confirm is the device's, waited for by no machine");

    events = s_test.eventCount;
    testOtaFrame(5, 1, 11, 0x117c, 0x23079630);
    CHECK(!testModelEventSince(events, MODEL_EVENT_OTA_VERSION),
          "asked again with a hardware version: the same version is told once in a run");

    testOtaFrame(5, 0, 0, 0, 0x23079631);
    CHECK(device->otaVersion == 0x23079631 && Device_StateOf(&s_test.devices, device)->ddf.chosen == first && s_test.model.stats.ddfsRematched == 2,
          "a Read Attributes Response of the version is taken too");

    testOtaFrame(5, 1, 8, 0x117c, 0x23079630);
    CHECK(s_test.requestCount == requests && device->otaVersion == 0x23079631, "a query cut short is not taken");

    /* the older firmware's DDF binds to a group of its config/group: matched to it again, the same group */
    testOtaFrame(5, 0, 0, 0, 0x23079630);
    CHECK(Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 1 && testGroupOf(5)[0] != '\0', "the older firmware's DDF gives it a group");
    Dc_memcpy(group, testGroupOf(5), Dc_strnlen(testGroupOf(5), sizeof(group) - 1) + 1);
    groups = s_test.model.groups.count;
    testOtaFrame(5, 0, 0, 0, 0x23079631);
    CHECK(Device_StateOf(&s_test.devices, device)->ddf.chosen == first && testGroupOf(5)[0] == '\0', "the newer one's has none");
    testOtaFrame(5, 0, 0, 0, 0x23079630);
    CHECK(Device_StateOf(&s_test.devices, device)->ddf.chosen == first + 1 && Dc_streq(testGroupOf(5), group) && s_test.model.groups.count == groups,
          "matched to the older one again, it is given the group it had, and no other is made");
}

/* A plug with a state/ and a config/ item, both set by On/Off's attribute 0x0000. */
static const char s_ddfX9[] =
    "{\"manufacturername\": \"M\", \"modelid\": \"X9\", \"status\": \"Gold\", \"subdevices\": [{\"type\": "
    "\"Smart plug\", \"restapi\": \"/lights\", \"uuid\": [\"$address.ext\", \"0x01\"], \"items\": "
    "[{\"name\": \"state/on\"}, {\"name\": \"config/on\"}]}]}";
static const char s_genericConfigOn[] =
    "{\"id\": \"config/on\", \"datatype\": \"Bool\", \"access\": \"RW\", \"public\": true, \"default\": true, "
    "\"parse\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0006\", \"at\": \"0x0000\", \"eval\": \"Item.val = Attr.val\"}}";

#define TEST_WALL_S 1794800000

/* legacy's delay for a changed state/ item, as model_restore.c takes it: 30 minutes on
   Linux on ARM, else 10 */
#if defined(__linux__) && !defined(__x86_64__) && !defined(__i386__)
#define TEST_STORE_DELAY_S 1800
#else
#define TEST_STORE_DELAY_S 600
#endif
#define TEST_PAST_DELAY_S (TEST_STORE_DELAY_S + 100)   /* past the delay of a row 100 s before TEST_WALL_S */

/* device i, as the actor holds it */
static ModelDevice *testMutable(uint32_t i)
{
    return &s_test.model.devices[testDevice(i) - s_test.model.devices];
}

static void testKeptRow(ModelKeptItem *row, const char *name, const char *value, int64_t timestampS)
{
    Dc_memset(row, 0, sizeof(*row));
    row->endpoint = 0x01;
    row->timestampS = timestampS;
    (void)DC_TEXT_SET(row->name, DcStr_Bounded(name, MODEL_KEEP_ITEM_NAME_MAX));
    (void)DC_TEXT_SET(row->value, DcStr_Bounded(value, MODEL_KEEP_ITEM_VALUE_MAX));
}

/* Items kept in resource_items, as legacy keeps them: read back at the start as heard at
   their row's time, written when they change, a state/ item once its store delay passed. */
static void testItemsKept(void)
{
    static ModelKeptDevice kept;
    static ModelKeptItem rows[2];
    static ModelKeptItems out;
    DdfCompileReport report;
    const DdfDevice *ddf = 0;
    const ModelDevice *device;
    const ModelItem *on;
    const ModelItem *config;
    int isLoaded;

    testInit();
    testLoadDdf();
    isLoaded = DdfGeneric_AddFile(&s_generic, s_genericConfigOn, sizeof(s_genericConfigOn) - 1,
                                  "generic/items/config_on_item.json", 0, &s_ddfArena, s_tokens, 512, &report) == DC_OK &&
               DdfIndex_AddFile(&s_ddf, s_ddfX9, sizeof(s_ddfX9) - 1, "m/x9.json", DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, s_ddf.entryCount - 1, s_ddfX9, sizeof(s_ddfX9) - 1, &ddf) == DC_OK;
    CHECK(isLoaded, "a plug of a state/ and a config/ item");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    Model_SetWallClock(&s_test.model, (uint64_t)TEST_WALL_S * 1000u);

    Dc_memset(&kept, 0, sizeof(kept));
    kept.ieee = testIeee(0);
    kept.networkAddress = testAddress(0);
    kept.hasNodeDesc = 1;
    Dc_memcpy(kept.nodeDesc, s_nodeDesc, sizeof(s_nodeDesc));
    kept.simpleCount = 1;
    kept.simple[0].endpoint = 0x01;
    kept.simple[0].profileId = 0x0104;
    kept.simple[0].inputCount = 2;
    kept.simple[0].inputClusters[0] = 0x0000;
    kept.simple[0].inputClusters[1] = 0x0006;
    (void)DC_TEXT_SET(kept.manufacturer, DC_STR("M"));
    (void)DC_TEXT_SET(kept.model, DC_STR("X9"));
    testKeptRow(&rows[0], "state/on", "true", TEST_WALL_S - 100);
    testKeptRow(&rows[1], "config/on", "true", TEST_WALL_S - 1000);
    kept.items = rows;
    kept.itemCount = 2;
    Device_Restore(&s_test.devices, &kept, 1, s_test.nowMs);
    device = testDevice(0);
    on = Model_ItemOf(&s_test.model, device, 0, "state/on");
    config = Model_ItemOf(&s_test.model, device, 0, "config/on");
    CHECK(on && config && on->number == 1 && config->number == 1 && s_test.model.stats.itemsRestored == 2,
          "restored, each item has its kept value, given through the setter from its text");
    CHECK(on && on->isHeard && on->isRestored && on->heardAtMs == s_test.nowMs - 100000u && on->heardCount == 0,
          "heard at its row's time, as legacy's lastSet, though not in this run");
    CHECK(device && Model_StoreItems(&s_test.model, testMutable(0), 0, &out) == 0, "a restored item is not due to be kept");

    testReport(0, 0);
    CHECK(on && !on->isRestored && on->number == 0 && on->isStoreDue && config->isStoreDue,
          "a report changes both: each due");
    CHECK(Model_StoreItems(&s_test.model, testMutable(0), 0, &out) == 1 &&
          Dc_streq(DC_TEXT_GET(out.items[0].name).text, "config/on") &&
          Dc_streq(DC_TEXT_GET(out.items[0].value).text, "false") && out.items[0].timestampS == TEST_WALL_S &&
          out.ieee == testIeee(0) && out.items[0].endpoint == 0x01,
          "the config/ item kept at once; the state/ one 100 s after its row waits its delay");

    Model_SetWallClock(&s_test.model, (uint64_t)(TEST_WALL_S + TEST_PAST_DELAY_S) * 1000u);
    testReport(0, 1);
    CHECK(Model_StoreItems(&s_test.model, testMutable(0), 0, &out) == 2 &&
          Dc_streq(DC_TEXT_GET(out.items[0].name).text, "state/on") &&
          Dc_streq(DC_TEXT_GET(out.items[0].value).text, "true") && out.items[0].timestampS == TEST_WALL_S + TEST_PAST_DELAY_S,
          "changed again past its delay after its row, the state/ item is kept, at the time it changed");

    testReport(0, 0);
    CHECK(Model_StoreItems(&s_test.model, testMutable(0), 0, &out) == 1 && on->isStoreDue,
          "changed at once again it waits");
    CHECK(Model_StoreItems(&s_test.model, testMutable(0), 1, &out) == 1 &&
          Dc_streq(DC_TEXT_GET(out.items[0].value).text, "false") && !on->isStoreDue,
          "and is kept at the stop, its delay or not");
}

/* What is kept is what an item's file says: none of an item it
   says is not kept, none of one at a value it is not kept at, as legacy skips presence and
   attr/mode in scenes mode; names alone decide nothing. */
static void testKeepRules(void)
{
    ModelItemDef def;
    ModelItem item;
    DcAtom name = 0;

    testInit();
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("state/presence"), &name);
    ModelItem_Define(&def, name, "Bool");
    ModelItem_Init(&item, &def);
    CHECK(Model_IsKeptType(&s_test.model, &item), "a Bool whose file says nothing is kept, whatever its name");
    def.isNotKept = 1;
    CHECK(!Model_IsKeptType(&s_test.model, &item), "one whose file says keep false is not");

    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("attr/mode"), &name);
    ModelItem_Define(&def, name, "UInt32");
    def.keepExceptCount = 1;
    def.keepExcept[0] = 1;
    ModelItem_Init(&item, &def);
    item.number = 1;
    CHECK(!Model_IsKeptType(&s_test.model, &item), "one at a value its keep.except names is not");
    item.number = 2;
    CHECK(Model_IsKeptType(&s_test.model, &item), "at another it is");
}

/* Resources made from specs alone, as the device layer gives them: a default as text of a
   number read as a kept row's text, one its type does not take left unset. */
static void testSpecDefaults(void)
{
    ModelItemDef def;
    ModelItemSpec items[2];
    ModelResourceSpec spec;
    ModelGroupList first;
    ModelDevice *device;
    const ModelItemDef *defined;
    DcAtom name = 0;

    testInit();
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("config/sensitivity"), &name);
    ModelItem_Define(&def, name, "UInt8");
    defined = Model_DefineItem(&s_test.model, &def);
    CHECK(defined && Model_ItemDef(&s_test.model, name) == defined && defined->valueMax == 255,
          "an item defined is found by its name");
    Dc_memset(items, 0, sizeof(items));
    items[0].def = defined;
    items[0].defaultValue.kind = MODEL_VALUE_STRING;
    items[0].defaultValue.text = DC_STR("1");
    items[1].def = defined;
    items[1].defaultValue.kind = MODEL_VALUE_STRING;
    items[1].defaultValue.text = DC_STR("0xfeff");
    Dc_memset(&spec, 0, sizeof(spec));
    spec.endpoint = 0x01;
    spec.itemCount = 2;
    spec.items = items;
    device = Model_Add(&s_test.model, testIeee(0));
    CHECK(device && Model_MakeResources(&s_test.model, device, &spec, 1, 0, s_test.nowMs, &first) &&
          s_test.model.items[0].isSet && s_test.model.items[0].number == 1 && !s_test.model.items[1].isSet,
          "a DDF's \"1\" is 1, as legacy's setter took it; its \"0xfeff\" is no decimal, unset as in legacy");
}

/* A motion sensor of IAS Zone: its presence by alarm1, its vibration by alarm2, its duration the
   generic item's 60 s, written by no DDF. */
static const char s_ddfMotion[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"MS1\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHAPresence\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0500\"], "
    "\"items\": [{\"name\": \"state/presence\", \"parse\": {\"fn\": \"ias:zonestatus\", \"mask\": \"alarm1\"}}, "
    "{\"name\": \"state/vibration\", \"parse\": {\"fn\": \"ias:zonestatus\", \"mask\": \"alarm2\"}}, "
    "{\"name\": \"config/duration\"}, {\"name\": \"state/lastupdated\"}]}]}";
/* One whose script sets its presence first and its duration after it, from the same frame,
   as a motion sensor's On with Timed Off gives both. */
static const char s_ddfMotionScripted[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"MS2\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHAPresence\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0500\"], "
    "\"items\": [{\"name\": \"state/presence\", \"parse\": {\"fn\": \"zcl:cmd\", \"ep\": 1, \"cl\": \"0x0006\", "
    "\"cmd\": \"0x42\", \"eval\": \"Item.val = true; R.item('config/duration').val = ZclFrame.at(0)\"}}, "
    "{\"name\": \"config/duration\"}, {\"name\": \"state/lastupdated\"}]}]}";

/* device i's sub-device r's item of name, as a setter takes it; 0 for none */
static ModelItem *testItemAt(uint32_t i, uint32_t r, const char *name)
{
    const ModelDevice *device = testDevice(i);
    const ModelResource *resource;
    uint32_t k;

    if (!device || r >= device->resourceCount)
        return 0;

    resource = &s_test.model.resources[device->firstResource + r];

    for (k = 0; k < resource->itemCount; k++)
    {
        if (DcStr_EqualText(DcAtoms_Text(s_test.model.atoms, s_test.model.items[resource->firstItem + k].def->name),
                            name))
            return &s_test.model.items[resource->firstItem + k];
    }

    return 0;
}

/* device i's item of name, its own beside it */
static const ModelItem *testMotionItem(uint32_t i, const char *name)
{
    return Model_ItemOf(&s_test.model, testDevice(i), 0, name);
}

static const DeviceItem *testMotionOwn(uint32_t i, const char *name)
{
    return Device_ItemOfConst(&s_test.devices, testMotionItem(i, name));
}

/* 1 when an event of type of item was told since index since */
static int testItemEventSince(uint32_t since, int type, const ModelItem *item)
{
    uint32_t i;

    for (i = since; i < s_test.eventCount; i++)
    {
        if (s_test.events[i].type == type && s_test.events[i].item == item)
            return 1;
    }

    return 0;
}

/* The turn at s_test.nowMs + ms, the wall clock as far on. */
static void testTurnAfter(uint32_t ms)
{
    s_test.nowMs += ms;
    Model_SetWallClock(&s_test.model, s_test.model.wallMs + ms);
    Device_Turn(&s_test.devices, s_test.nowMs);
}

/* The motion sensors' generic items and DDFs, MS1 and MS2, compiled and offered, the wall clock set: 1. */
static int testMotionDdfs(void)
{
    const DdfDevice *ddf = 0;
    uint32_t first;
    int isLoaded;

    isLoaded = testBuiltInItem("/state_presence_item.json") && testBuiltInItem("/state_vibration_item.json") &&
               testBuiltInItem("/config_duration_item.json") && testBuiltInItem("/state_lastupdated_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfMotion, sizeof(s_ddfMotion) - 1, "m/ms1.json", DDF_LOCATION_SYSTEM,
                                s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfMotion, sizeof(s_ddfMotion) - 1, &ddf) == DC_OK &&
               DdfIndex_AddFile(&s_ddf, s_ddfMotionScripted, sizeof(s_ddfMotionScripted) - 1, "m/ms2.json",
                                DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first + 1, s_ddfMotionScripted, sizeof(s_ddfMotionScripted) - 1,
                                   &ddf) == DC_OK;
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    Model_SetWallClock(&s_test.model, (uint64_t)TEST_WALL_S * 1000u);
    return isLoaded;
}

/* device i of model kept, its sub-device's state/vibration "true" in a row ageS old */
static void testKeptMotion(ModelKeptDevice *kept, ModelKeptItem *row, uint32_t i, int64_t ageS)
{
    Dc_memset(kept, 0, sizeof(*kept));
    kept->ieee = testIeee(i);
    kept->networkAddress = testAddress(i);
    kept->hasNodeDesc = 1;
    Dc_memcpy(kept->nodeDesc, s_nodeDesc, sizeof(s_nodeDesc));
    kept->simpleCount = 1;
    kept->simple[0].endpoint = 0x01;
    kept->simple[0].profileId = 0x0104;
    kept->simple[0].inputCount = 2;
    kept->simple[0].inputClusters[0] = 0x0000;
    kept->simple[0].inputClusters[1] = 0x0500;
    (void)DC_TEXT_SET(kept->manufacturer, DC_STR("M"));
    (void)DC_TEXT_SET(kept->model, DC_STR("MS1"));
    testKeptRow(row, "state/vibration", "true", (int64_t)(s_test.model.wallMs / 1000u) - ageS);
    row->hasCluster = 1;
    row->cluster = 0x0500;
    kept->items = row;
    kept->itemCount = 1;
}

/* deCONZ v2's durationDue: a presence or a vibration set true by the device goes back to false
   config/duration seconds after it was last set true, as a report of false would set it, its
   lastupdated stamped and its event told; a duration of 0 never; a vibration given back true
   from zll.db a duration after it was given back, whatever its row's time. */
static void testDurationReset(void)
{
    static ModelKeptDevice kept[2];
    static ModelKeptItem rows[2];
    const ModelItem *presence;
    const ModelItem *vibration;
    const ModelItem *lastupdated;
    ModelItem *duration;
    ModelValue value;
    uint32_t atMs;
    uint32_t since;
    uint32_t setAtMs;

    testInit();
    CHECK(testMotionDdfs(), "two motion sensors' DDFs compiled with their generic items");
    testInterviewWith(1, "M", "MS1", s_doorSimple, sizeof(s_doorSimple));
    presence = testMotionItem(1, "state/presence");
    vibration = testMotionItem(1, "state/vibration");
    lastupdated = testMotionItem(1, "state/lastupdated");
    duration = testItemAt(1, 0, "config/duration");
    CHECK(presence && vibration && lastupdated && duration && duration->number == 60,
          "matched, its duration its generic item's default");

    if (!presence || !vibration || !lastupdated || !duration)
        return;

    testZoneStatus(1, 0, 0x0001);
    setAtMs = s_test.nowMs;
    CHECK(presence->number == 1 && testMotionOwn(1, "state/presence")->hasDurationDue &&
              testMotionOwn(1, "state/presence")->durationDueMs == setAtMs + 60000u &&
              Device_NextDeadline(&s_test.devices, s_test.nowMs, &atMs) && atMs == setAtMs + 60000u,
          "a presence set true is due back 60 s after, among the layer's deadlines");

    testTurnAfter(30000);
    testZoneStatus(1, 0, 0x0001);
    CHECK(testMotionOwn(1, "state/presence")->durationDueMs == setAtMs + 90000u,
          "true again, already true: due 60 s after this set, as deCONZ v2's lastSet");

    since = s_test.eventCount;
    testTurnAfter(30000);
    CHECK(presence->number == 1 && !testItemEventSince(since, MODEL_EVENT_ITEM_CHANGED, presence),
          "60 s after the first true it is still true");
    testTurnAfter(29999);
    CHECK(presence->number == 1, "and a millisecond before its due");
    testTurnAfter(1);
    CHECK(presence->number == 0 && testItemEventSince(since, MODEL_EVENT_ITEM_CHANGED, presence) &&
              presence->isHeard && presence->heardAtMs == s_test.nowMs && presence->isStoreDue &&
              !testMotionOwn(1, "state/presence")->hasDurationDue,
          "at its due it is false, told as changed, set as a report sets it");
    CHECK(lastupdated->number == (int64_t)s_test.model.wallMs && !testMotionOwn(1, "state/vibration")->hasDurationDue,
          "its lastupdated stamped then, and nothing more is due");

    since = s_test.eventCount;
    testZoneStatus(1, 0, 0x0002);
    CHECK(vibration->number == 1 && presence->number == 0 && testMotionOwn(1, "state/vibration")->hasDurationDue &&
              !testMotionOwn(1, "state/presence")->hasDurationDue,
          "a vibration set true is due back; a presence set false is not");
    testTurnAfter(60000);
    CHECK(vibration->number == 0 && testItemEventSince(since, MODEL_EVENT_ITEM_CHANGED, vibration),
          "the vibration back to false after the duration too, whatever the device");

    testZoneStatus(1, 0, 0x0001);
    testTurnAfter(10);
    testZoneStatus(1, 0, 0x0000);
    since = s_test.eventCount;
    testTurnAfter(60000);
    CHECK(presence->number == 0 && !testItemEventSince(since, MODEL_EVENT_ITEM_SET, presence) &&
              !testItemEventSince(since, MODEL_EVENT_ITEM_CHANGED, presence) &&
              !testMotionOwn(1, "state/presence")->hasDurationDue,
          "a presence the device set false before its due: nothing set at the due");

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_NUMBER;
    value.number = 0;
    CHECK(Device_SetItem(&s_test.devices, testMutable(1),
                         &s_test.model.resources[testDevice(1)->firstResource], duration, &value) == MODEL_ITEM_CHANGED,
          "a client sets its duration 0");
    testZoneStatus(1, 0, 0x0001);
    testTurnAfter(3600000);
    CHECK(presence->number == 1 && !testMotionOwn(1, "state/presence")->hasDurationDue,
          "a duration of 0: never set back");

    testInterviewWith(2, "M", "MS2", s_doorSimple, sizeof(s_doorSimple));
    testOnOffCommand(2, 0x42, 5);
    CHECK(testMotionItem(2, "state/presence") && testMotionItem(2, "state/presence")->number == 1 &&
              testMotionItem(2, "config/duration")->number == 5 &&
              testMotionOwn(2, "state/presence")->durationDueMs == s_test.nowMs + 5000u,
          "a script setting the duration after the presence: armed with the frame's duration, as deCONZ v2 "
          "arms it on the event after the parse");
    testTurnAfter(5000);
    CHECK(testMotionItem(2, "state/presence")->number == 0, "and back to false 5 s on");

    testKeptMotion(&kept[0], &rows[0], 3, 30);
    testKeptMotion(&kept[1], &rows[1], 4, 100);
    Device_Restore(&s_test.devices, kept, 2, s_test.nowMs);
    CHECK(testMotionItem(3, "state/vibration") && testMotionItem(3, "state/vibration")->isRestored &&
              testMotionItem(3, "state/vibration")->number == 1 && testMotionOwn(3, "state/vibration")->hasDurationDue &&
              testMotionOwn(3, "state/vibration")->durationDueMs == s_test.nowMs + 60000u &&
              testMotionItem(4, "state/vibration") && testMotionOwn(4, "state/vibration")->durationDueMs ==
                                                          s_test.nowMs + 60000u,
          "a vibration given back true is due back its duration after, its row 30 s old or 100 s");
    testTurnAfter(1);
    CHECK(testMotionItem(4, "state/vibration")->number == 1 && testMotionItem(3, "state/vibration")->number == 1,
          "neither is set back at the first turn, its row older than its duration or not");
    testTurnAfter(59998);
    CHECK(testMotionItem(3, "state/vibration")->number == 1, "nor a millisecond before its due");
    testTurnAfter(1);
    CHECK(testMotionItem(3, "state/vibration")->number == 0 && testMotionItem(4, "state/vibration")->number == 0,
          "both at their due");
}

/* A due stays with its item as the pools move: another device deleted before it, its items
   moved down, the due is still the presence's and comes at its time. */
static void testDurationMoved(void)
{
    const ModelItem *presence;
    uint32_t setAtMs;

    testInit();
    CHECK(testMotionDdfs(), "the motion sensors' DDFs compiled");
    testInterviewWith(1, "M", "MS1", s_doorSimple, sizeof(s_doorSimple));
    testInterviewWith(2, "M", "MS1", s_doorSimple, sizeof(s_doorSimple));
    testZoneStatus(1, 0, 0x0001);
    testTurnAfter(20000);
    testZoneStatus(2, 0, 0x0001);
    setAtMs = s_test.nowMs;
    CHECK(testMotionItem(2, "state/presence") && testMotionOwn(2, "state/presence")->durationDueMs == setAtMs + 60000u,
          "both present, the second due 20 s after the first");

    if (!testMotionItem(2, "state/presence"))
        return;

    CHECK(Device_Delete(&s_test.devices, testIeee(1), s_test.nowMs) == DC_OK && !testDevice(1) &&
              s_test.model.resources[testDevice(2)->firstResource].firstItem == 0,
          "the first deleted, the second's items moved to the pools' start");
    presence = testMotionItem(2, "state/presence");
    CHECK(presence->number == 1 && testMotionOwn(2, "state/presence")->hasDurationDue &&
              testMotionOwn(2, "state/presence")->durationDueMs == setAtMs + 60000u &&
              !testMotionOwn(2, "state/vibration")->hasDurationDue,
          "its due moved with its presence, none on another item");
    testTurnAfter(59999);
    CHECK(presence->number == 1, "true a millisecond before its due");
    testTurnAfter(1);
    CHECK(presence->number == 0, "false at it");
}

/* A due across the wrap of the millisecond clock: armed near its end, it comes on time after it. */
static void testDurationWraps(void)
{
    const ModelItem *presence;
    uint32_t atMs;

    testInit();
    s_test.nowMs = 0xffffffffu - 10000u;
    CHECK(testMotionDdfs(), "the motion sensors' DDFs compiled");
    testInterviewWith(1, "M", "MS1", s_doorSimple, sizeof(s_doorSimple));
    presence = testMotionItem(1, "state/presence");
    CHECK(presence != 0, "matched");

    if (!presence)
        return;

    testZoneStatus(1, 0, 0x0001);
    CHECK(testMotionOwn(1, "state/presence")->durationDueMs == 49999u &&
              Device_NextDeadline(&s_test.devices, s_test.nowMs, &atMs) && atMs == 49999u,
          "set true 10 s before the clock wraps: due 50 s after it, the layer's next deadline");
    testTurnAfter(20000);
    CHECK(presence->number == 1 && s_test.nowMs == 9999u, "true past the wrap");
    testTurnAfter(39999);
    CHECK(presence->number == 1, "and a millisecond before its due");
    testTurnAfter(1);
    CHECK(presence->number == 0, "false at it");
}

/* A temperature and humidity sensor whose offset no DDF writes: the generic items' parse adds it. */
static const char s_ddfClimate[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"TH1\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHATemperature\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0402\"], "
    "\"items\": [{\"name\": \"config/offset\"}, {\"name\": \"state/temperature\"}, {\"name\": \"state/humidity\"}]}]}";

/* An attribute's Report of an integer of two octets from device i's endpoint 1. */
static void testReport16(uint32_t i, uint16_t cluster, uint8_t type, uint16_t number)
{
    NetDataIndication indication;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = testAddress(i);
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = cluster;
    indication.asdu[0] = 0x18;
    indication.asdu[1] = 0x40;
    indication.asdu[2] = 0x0a;
    indication.asdu[5] = type;
    indication.asdu[6] = (uint8_t)number;
    indication.asdu[7] = (uint8_t)(number >> 8);
    indication.asduLength = 8;
    (void)Device_OnIndication(&s_test.devices, &indication, s_test.nowMs);
}

/* device i's climate sensor's item of name */
static const ModelItem *testClimateItem(uint32_t i, const char *name)
{
    return testItemAt(i, 0, name);
}

/* device i's climate sensor's offset set to number by a client, through the device layer's setter */
static ModelItemResult testOffsetOf(uint32_t i, int64_t number)
{
    ModelValue value;

    if (!testItemAt(i, 0, "config/offset"))
        return MODEL_ITEM_REFUSED;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_NUMBER;
    value.number = (double)number;
    return Device_SetItem(&s_test.devices, testMutable(i), &s_test.model.resources[testDevice(i)->firstResource],
                          testItemAt(i, 0, "config/offset"), &value);
}

static ModelItemResult testOffset(int64_t number)
{
    return testOffsetOf(1, number);
}

/* deCONZ v2's offset at once: a client's config/offset moves state/temperature and state/humidity
   by its difference as they stand, the humidity within its range, each told when it changed. */
static void testOffsetAtOnce(void)
{
    const DdfDevice *ddf = 0;
    const ModelItem *temperature;
    const ModelItem *humidity;
    uint32_t since;
    uint32_t first;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/config_offset_item.json") && testBuiltInItem("/state_temperature_item.json") &&
               testBuiltInItem("/state_humidity_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfClimate, sizeof(s_ddfClimate) - 1, "m/th1.json", DDF_LOCATION_SYSTEM,
                                s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfClimate, sizeof(s_ddfClimate) - 1, &ddf) == DC_OK;
    CHECK(isLoaded, "a climate sensor's DDF compiled with its generic items");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "TH1", s_doorSimple, sizeof(s_doorSimple));
    temperature = testClimateItem(1, "state/temperature");
    humidity = testClimateItem(1, "state/humidity");
    CHECK(temperature && humidity && testClimateItem(1, "config/offset"), "matched");

    if (!temperature || !humidity || !testClimateItem(1, "config/offset"))
        return;

    testReport16(1, 0x0402, 0x29, 2000);
    testReport16(1, 0x0405, 0x21, 5000);
    CHECK(temperature->number == 2000 && humidity->number == 5000, "reported as they are");

    since = s_test.eventCount;
    CHECK(testOffset(100) == MODEL_ITEM_CHANGED && temperature->number == 2100 && humidity->number == 5100 &&
              testItemEventSince(since, MODEL_EVENT_ITEM_CHANGED, temperature) &&
              testItemEventSince(since, MODEL_EVENT_ITEM_CHANGED, humidity) && temperature->isStoreDue,
          "an offset of 100 moves both at once, each told and to be kept");
    since = s_test.eventCount;
    CHECK(testOffset(100) == MODEL_ITEM_SET && temperature->number == 2100 &&
              !testItemEventSince(since, MODEL_EVENT_ITEM_SET, temperature),
          "the same offset again moves nothing");

    testReport16(1, 0x0405, 0x21, 9850);
    CHECK(temperature->number == 2100 && humidity->number == 9950, "a report has the offset added by its parse");
    CHECK(testOffset(300) == MODEL_ITEM_CHANGED && temperature->number == 2300 && humidity->number == 10000,
          "200 more: the humidity held at its range's top");
    CHECK(testOffset(-10000) == MODEL_ITEM_CHANGED && humidity->number == 0 && temperature->number == -8000,
          "10300 less: the humidity held at 0, the temperature below 0");

    testReport16(1, 0x0402, 0x29, 32000);
    since = s_test.eventCount;
    CHECK(temperature->number == 22000 && testOffset(12000) == MODEL_ITEM_CHANGED && temperature->number == 22000 &&
              humidity->number == 10000 && testItemEventSince(since, DEVICE_EVENT_MOVE_REFUSED, temperature) &&
              !testItemEventSince(since, MODEL_EVENT_ITEM_CHANGED, temperature),
          "a temperature moved past its datatype: refused, left as it was and told, where deCONZ v2 wraps it");
}

/* Two thermostats: one whose offset no DDF writes, one whose DDF writes it to the device. */
static const char s_ddfThermostat[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"TT1\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHAThermostat\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0201\"], "
    "\"items\": [{\"name\": \"config/offset\"}, {\"name\": \"state/temperature\"}]}]}";
static const char s_ddfThermostatWritten[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"TT2\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"ZHAThermostat\", \"restapi\": \"/sensors\", "
    "\"uuid\": [\"$address.ext\", \"0x01\", \"0x0201\"], "
    "\"items\": [{\"name\": \"config/offset\", \"write\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0201\", "
    "\"at\": \"0x0010\", \"dt\": \"0x28\", \"eval\": \"Item.val / 10\"}}, {\"name\": \"state/temperature\"}]}]}";

/* deCONZ v2 sends a ZHAThermostat's offset to a branch of its own, which moves no temperature at
   once, whether its DDF writes the offset or keeps it alone. */
static void testThermostatOffset(void)
{
    const DdfDevice *ddf = 0;
    uint32_t first;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/config_offset_item.json") && testBuiltInItem("/state_temperature_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfThermostat, sizeof(s_ddfThermostat) - 1, "m/tt1.json",
                                DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfThermostat, sizeof(s_ddfThermostat) - 1, &ddf) == DC_OK &&
               DdfIndex_AddFile(&s_ddf, s_ddfThermostatWritten, sizeof(s_ddfThermostatWritten) - 1, "m/tt2.json",
                                DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first + 1, s_ddfThermostatWritten, sizeof(s_ddfThermostatWritten) - 1,
                                   &ddf) == DC_OK;
    CHECK(isLoaded, "two thermostats' DDFs compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "TT1", s_doorSimple, sizeof(s_doorSimple));
    testInterviewWith(2, "M", "TT2", s_doorSimple, sizeof(s_doorSimple));
    CHECK(testClimateItem(1, "state/temperature") && testClimateItem(2, "state/temperature") &&
              !Device_IsItemWritten(&s_test.devices, testClimateItem(1, "config/offset")) &&
              Device_IsItemWritten(&s_test.devices, testClimateItem(2, "config/offset")),
          "matched: the first's offset kept alone, the second's written to the device");

    if (!testClimateItem(1, "state/temperature") || !testClimateItem(2, "state/temperature"))
        return;

    testReport16(1, 0x0402, 0x29, 2000);
    testReport16(2, 0x0402, 0x29, 2000);
    CHECK(testOffsetOf(1, 100) == MODEL_ITEM_CHANGED && testClimateItem(1, "state/temperature")->number == 2000,
          "a thermostat's offset kept alone moves no temperature");
    CHECK(testOffsetOf(2, 100) == MODEL_ITEM_CHANGED && testClimateItem(2, "state/temperature")->number == 2000,
          "nor one its DDF writes, set as the client's");
}

/* a sensor's item set as the core sets a client's, through the device layer's setter */
static ModelItemResult testSensorSetItem(uint64_t ieee, uint32_t resource, const char *name, const ModelValue *value)
{
    uint32_t i = (uint32_t)(ieee - testIeee(0));
    ModelItem *item = testItemAt(i, resource, name);

    if (!item)
        return MODEL_ITEM_REFUSED;

    return Device_SetItem(&s_test.devices, testMutable(i), &s_test.model.resources[testDevice(i)->firstResource + resource],
                          item, value);
}

/* a sensor's items asked of its device, as the core asks them */
static uint32_t testSensorRequest(uint64_t ieee, uint32_t resource, const DeviceTarget *targets, uint32_t count,
                                  DeviceRefusal *refusal)
{
    uint32_t refused;

    return Device_Request(&s_test.devices, ieee, resource, targets, count, s_test.nowMs, refusal, &refused);
}

static const ApiWriteSink s_sensorSink = { .setItem = testSensorSetItem, .requestItems = testSensorRequest };
static const ApiWriteInputs s_sensorIn = { .state = { .model = &s_test.model, .devices = &s_test.devices },
                                            .sink = &s_sensorSink };
static ApiWrite s_sensorWrite;
static const RestReads s_sensorReads = { .state = &s_sensorIn.state };
static HarnessRest s_sensorRest = { .in = &s_sensorIn, .reads = &s_sensorReads, .get = HarnessRest_NoGet,
                                    .write = &s_sensorWrite };

/* device i's sensor's config path, /sensors/<its id>/config, into out */
static const char *testConfigPath(uint32_t i, char *out, uint32_t size)
{
    U_SStream ss;

    U_sstream_init(&ss, out, size);
    U_sstream_put_str(&ss, "/sensors/");
    U_sstream_put_long(&ss, (long)s_test.model.resources[testDevice(i)->firstResource].restId);
    U_sstream_put_str(&ss, "/config");
    return out;
}

/* A client's offset through the REST API and a rule's action, as the core carries each: the climate
   sensor's temperature moved at once by either; the thermostat's, which its DDF writes, a request
   that moves nothing. */
static void testOffsetThroughApi(void)
{
    static const char body[] = "{\"offset\": 100}";
    const DdfDevice *ddf = 0;
    char path[32];
    char address[48];
    U_SStream ss;
    uint32_t first;
    int isLoaded;

    testInit();
    isLoaded = testBuiltInItem("/config_offset_item.json") && testBuiltInItem("/state_temperature_item.json") &&
               testBuiltInItem("/state_humidity_item.json");
    first = s_ddf.entryCount;
    isLoaded = isLoaded &&
               DdfIndex_AddFile(&s_ddf, s_ddfClimate, sizeof(s_ddfClimate) - 1, "m/th1.json", DDF_LOCATION_SYSTEM,
                                s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first, s_ddfClimate, sizeof(s_ddfClimate) - 1, &ddf) == DC_OK &&
               DdfIndex_AddFile(&s_ddf, s_ddfThermostatWritten, sizeof(s_ddfThermostatWritten) - 1, "m/tt2.json",
                                DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK &&
               DdfLoad_CompileText(&s_ddfLoad, first + 1, s_ddfThermostatWritten, sizeof(s_ddfThermostatWritten) - 1,
                                   &ddf) == DC_OK;
    CHECK(isLoaded, "a climate sensor's and a thermostat's DDFs compiled");
    Device_SetDdf(&s_test.devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    testSetCommands();
    testInterviewWith(1, "M", "TH1", s_doorSimple, sizeof(s_doorSimple));
    testInterviewWith(2, "M", "TT2", s_doorSimple, sizeof(s_doorSimple));
    CHECK(testClimateItem(1, "state/temperature") && testClimateItem(2, "state/temperature"), "matched");

    if (!testClimateItem(1, "state/temperature") || !testClimateItem(2, "state/temperature"))
        return;

    testReport16(1, 0x0402, 0x29, 2000);
    testReport16(2, 0x0402, 0x29, 2000);
    (void)HarnessRest_Call(&s_sensorRest, HTTP_METHOD_PUT, testConfigPath(1, path, sizeof(path)), body,
                           sizeof(body) - 1);
    CHECK(HarnessRest_Is(&s_sensorRest, 200, 0) && testClimateItem(1, "config/offset")->number == 100 &&
              testClimateItem(1, "state/temperature")->number == 2100,
          "PUT /sensors/<id>/config of the offset: success, the temperature moved at once");

    U_sstream_init(&ss, address, sizeof(address));
    U_sstream_put_str(&ss, "/api/KEY");
    U_sstream_put_str(&ss, testConfigPath(1, path, sizeof(path)));
    CHECK(ApiWrite_Action(&s_sensorWrite, &s_sensorIn, DcStr_Make(address, U_sstream_pos(&ss)), DC_STR("PUT"),
                          DC_STR("{\"offset\": 300}")) &&
              testClimateItem(1, "state/temperature")->number == 2300,
          "a rule's action of the same: 200 more");

    (void)HarnessRest_Call(&s_sensorRest, HTTP_METHOD_PUT, testConfigPath(2, path, sizeof(path)), body,
                           sizeof(body) - 1);
    CHECK(HarnessRest_Is(&s_sensorRest, 200, 0) && testClimateItem(2, "config/offset")->number == 0 &&
              testClimateItem(2, "state/temperature")->number == 2000,
          "the thermostat's, which its DDF writes: a request, nothing moved");
}

/* A light's and a sensor's legacy id and name as its resources are made (model_rest_id.h): a
   kept row's id and name; a new light the lowest id free and legacy's "<type> <id>"; a new
   sensor an id after the largest its rows hold, named without its type's "ZHA". */
/* device's sensor, REST id 5, found by its id and its uniqueid, and an item of it by name */
static void testSensorLookups(const ModelDevice *device)
{
    const ModelResource *sensor = &s_test.model.resources[device->firstResource + 2];
    const ModelResource *light = &s_test.model.resources[device->firstResource];
    char uid[MODEL_UID_MAX];
    char upper[MODEL_UID_MAX];
    char lightUid[MODEL_UID_MAX];
    ModelRestObject object;
    uint32_t resource;
    uint32_t i;

    ModelUid_SubDevice(device->ieee, sensor->endpoint, sensor->hasCluster, sensor->cluster, uid);
    ModelUid_SubDevice(device->ieee, light->endpoint, light->hasCluster, light->cluster, lightUid);

    for (i = 0; i < sizeof(uid); i++)
    {
        upper[i] = uid[i];

        if (uid[i] >= 'a' && uid[i] <= 'f')
            upper[i] = (char)(uid[i] - 'a' + 'A');
    }

    CHECK(Model_PathRestId(&s_test.model, MODEL_REST_KIND_SENSORS, DC_STR("5")) == 5 &&
              Model_PathRestId(&s_test.model, MODEL_REST_KIND_SENSORS, DC_STR("05")) == 0,
          "a sensor of a decimal id, no leading zero");
    CHECK(Model_PathRestId(&s_test.model, MODEL_REST_KIND_SENSORS, DcStr_Bounded(upper, sizeof(upper))) == 5 &&
              Model_HasSensorUid(&s_test.model, DcStr_Bounded(upper, sizeof(upper))) &&
              !Model_HasSensorUid(&s_test.model, DcStr_Bounded(lightUid, sizeof(lightUid))),
          "a sensor of its uniqueid, in either case; none of a light's");
    CHECK(Model_RestIdOf(&s_test.model, MODEL_REST_KIND_SENSORS, DcStr_Bounded(uid, sizeof(uid))) == 5 &&
              !Model_RestIdOf(&s_test.model, MODEL_REST_KIND_GROUPS, DcStr_Bounded(uid, sizeof(uid))) &&
              !Model_RestIdOf(&s_test.model, MODEL_REST_KIND_NONE, DcStr_Bounded(uid, sizeof(uid))) &&
              !Model_ByRestId(&s_test.model, MODEL_REST_KIND_NONE, 5, &resource) &&
              !Model_ByRestId(&s_test.model, MODEL_REST_KIND_GROUPS, 5, &resource) &&
              Model_ByRestId(&s_test.model, MODEL_REST_KIND_SENSORS, 5, &resource) == device,
          "a sensor's id and uniqueid of the sensors' kind; of no kind or the groups', none");
    CHECK(Model_SensorOf(&s_test.model, 5, &object) && object.device == device && !object.virtual &&
              Model_ObjectItem(&s_test.model, &object, "attr/name") &&
              !Model_ObjectItem(&s_test.model, &object, "config/none") && !Model_SensorOf(&s_test.model, 7, &object),
          "a device's sensor of its REST id and an item of it by name; none of a light's id");
}

static void testRestIds(void)
{
    ModelItemDef def;
    ModelItemSpec items[1];
    ModelResourceSpec specs[3];
    ModelRestIds kept;
    ModelRestIds sensors;
    ModelGroupList first;
    ModelDevice *device;
    const ModelItemDef *defined;
    const ModelItem *name;
    DcAtom atom = 0;
    DcAtom type = 0;
    DcAtom sensorType = 0;

    testInit();
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("attr/name"), &atom);
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("On/Off plug-in unit"), &type);
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("ZHATemperature"), &sensorType);
    ModelItem_Define(&def, atom, "String");
    defined = Model_DefineItem(&s_test.model, &def);
    Dc_memset(items, 0, sizeof(items));
    items[0].def = defined;
    Dc_memset(specs, 0, sizeof(specs));
    specs[0].type = type;
    specs[0].isLight = 1;
    specs[0].endpoint = 0x01;
    specs[0].itemCount = 1;
    specs[0].items = items;
    specs[1] = specs[0];
    specs[1].endpoint = 0x02;
    specs[2] = specs[0];
    specs[2].isLight = 0;
    specs[2].type = sensorType;
    specs[2].endpoint = 0x03;

    ModelRestIds_Init(&kept, MODEL_REST_ID_LOWEST_FREE);
    ModelRestIds_Use(&kept, 1);
    CHECK(ModelRestIds_Keep(&kept, testIeee(0), 0x01, 0, 0, 7, DC_STR("Desk")), "a row kept");
    ModelRestIds_Init(&sensors, MODEL_REST_ID_AFTER_LARGEST);
    ModelRestIds_Use(&sensors, 4);
    ModelRestIds_Use(&sensors, 1000);
    Model_RestoreRestIds(&s_test.model, &kept, &sensors);

    device = Model_Add(&s_test.model, testIeee(0));
    CHECK(device && Model_MakeResources(&s_test.model, device, specs, 3, 0, s_test.nowMs, &first), "made");
    CHECK(s_test.model.resources[device->firstResource].restId == 7, "the kept light its row's id");
    name = Model_ItemOf(&s_test.model, device, 0, "attr/name");
    CHECK(name && name->isSet && Dc_streq(DC_TEXT_GET(name->text).text, "Desk"), "and its name");
    CHECK(s_test.model.resources[device->firstResource + 1].restId == 2, "a new one the lowest id free, 1 a row's");
    name = Model_ItemOf(&s_test.model, device, 1, "attr/name");
    CHECK(name && Dc_streq(DC_TEXT_GET(name->text).text, "On/Off plug-in unit 2"), "named as legacy names it");
    CHECK(s_test.model.resources[device->firstResource + 2].restId == 5 &&
              !ModelRestIds_ById(&s_test.model.lights, 5) && ModelRestIds_ById(&s_test.model.sensors, 5),
          "a sensor its own id, after the largest a sensors row holds below 1000");
    name = Model_ItemOf(&s_test.model, device, 2, "attr/name");
    CHECK(name && Dc_streq(DC_TEXT_GET(name->text).text, "Temperature 5"), "named as legacy names a sensor");
    testSensorLookups(device);

    /* a client's rename (Device_SetItem): set, kept, told; the same again told as set */
    {
        ModelResource *sensor = &s_test.model.resources[device->firstResource + 2];
        ModelItem *item = &s_test.model.items[sensor->firstItem];
        ModelValue value;
        uint32_t since = s_test.eventCount;

        Dc_memset(&value, 0, sizeof(value));
        value.kind = MODEL_VALUE_STRING;
        value.text = DC_STR("Hall");
        item->isStoreDue = 0;
        CHECK(Device_SetItem(&s_test.devices, device, sensor, item, &value) == MODEL_ITEM_CHANGED &&
                  Dc_streq(DC_TEXT_GET(item->text).text, "Hall") && item->isStoreDue && !item->isHeard &&
                  testModelEventSince(since, MODEL_EVENT_ITEM_CHANGED),
              "a client's value set, to be kept, told as changed, not heard from the device");
        since = s_test.eventCount;
        CHECK(Device_SetItem(&s_test.devices, device, sensor, item, &value) == MODEL_ITEM_SET &&
                  testModelEventSince(since, MODEL_EVENT_ITEM_SET) && !testModelEventSince(since, MODEL_EVENT_ITEM_CHANGED),
              "the same again: told as set");
    }
}

int main(void)
{
    testAtOnceAndWaiting();
    testMovedDevice();
    testTableFull();
    testHeardDevice();
    testPolls();
    testForeignFrames();
    testRefusingSink();
    testDeadlines();
    testResources();
    testCommandLookup();
    testCommandSend();
    testLatch();
    testAttrValues();
    testFrameCounts();
    testReachable();
    testRequestsOut();
    testMatchExpr();
    testRefusedGivesWay();
    testReadBeforeMatch();
    testOtaVersion();
    testZoneStatusParse();
    testZclCommandParse();
    testZclCommandRead();
    testHeldForASave();
    testTuyaPlug();
    testDeviceDeleted();
    testItemsKept();
    testSpecDefaults();
    testKeepRules();
    testDurationReset();
    testDurationMoved();
    testDurationWraps();
    testOffsetAtOnce();
    testThermostatOffset();
    testOffsetThroughApi();
    testLevelCommands();
    testCoveringCommands();
    testLockCommands();
    testIntrospects();
    testColorCommands();
    testRestIds();
    return Harness_Finish("unit.model");
}
