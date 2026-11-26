/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zcl_server: the coordinator's endpoint as legacy's firmware declared it, server and
   client; the OTA query answered as legacy's OTA plugin answers it without an image; the
   Default Response sent to a device the model knows, counted by its status, its first
   told, and none to a sender it does not know. */

#include <string.h>
#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "model.h"
#include "zcl_server.h"

#define TEST_ADDRESS 0x3b31
#define TEST_SENT_MAX 8

static Model s_model;
static ZclServer s_server;
static NetDataRequest s_sent[TEST_SENT_MAX];
static uint32_t s_sentCount;
static uint32_t s_events;

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static DcStatus testSend(void *context, const ModelDevice *device, NetDataRequest *request)
{
    (void)context;
    (void)device;

    if (s_sentCount < TEST_SENT_MAX)
        s_sent[s_sentCount++] = *request;

    return DC_OK;
}

static void testEvent(void *context, const ZclServerEvent *event)
{
    (void)context;
    (void)event;
    s_events++;
}

static void testInit(void)
{
    ModelSink modelSink;
    ZclServerSink sink;
    ModelDevice *device;

    modelSink.event = testNoEvent;
    modelSink.context = 0;
    Model_Init(&s_model, &modelSink, Harness_Atoms());
    device = Model_Add(&s_model, 0x000B57FFFE13053Fu);

    if (device)
        device->networkAddress = TEST_ADDRESS;

    sink.send = testSend;
    sink.event = testEvent;
    sink.context = 0;
    ZclServer_Init(&s_server, &s_model, &sink);
    s_sentCount = 0;
    s_events = 0;
}

/* A frame from address of cluster to the coordinator's endpoint; 1 when something was sent back, the last in *out. */
static int testFrame(uint16_t address, uint16_t cluster, const uint8_t *asdu, uint32_t length, ZclCodecTaken taken,
                     const NetDataRequest **out)
{
    NetDataIndication indication;
    uint32_t before = s_sentCount;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.dstAddrMode = NET_ADDR_MODE_NWK;
    indication.dstEndpoint = ZCL_SERVER_ENDPOINT;
    indication.srcAddrMode = NET_ADDR_MODE_NWK;
    indication.srcAddress = address;
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = cluster;
    Dc_memcpy(indication.asdu, asdu, length);
    indication.asduLength = (uint16_t)length;
    ZclServer_OnIndication(&s_server, &indication, taken, 1000);
    *out = 0;

    if (s_sentCount > 0)
        *out = &s_sent[s_sentCount - 1];

    return s_sentCount > before;
}

static int testSentIs(const NetDataRequest *sent, uint16_t cluster, const uint8_t *asdu, uint32_t length)
{
    return sent && sent->clusterId == cluster && sent->dstAddress == TEST_ADDRESS && sent->dstEndpoint == 0x01 &&
           sent->srcEndpoint == ZCL_SERVER_ENDPOINT && sent->profileId == 0x0104 && sent->asduLength == length &&
           memcmp(sent->asdu, asdu, length) == 0;
}

static void testEndpoint(void)
{
    static const uint16_t servers[] = { 0x0000, 0x0006, 0x000a, 0x0019, 0x0501 };
    static const uint16_t clients[] = { 0x0001, 0x0020, 0x0500, 0x0502 };
    NetEndpoint endpoint;

    ZclServer_Endpoint(&endpoint);
    CHECK(endpoint.endpoint == 0x01 && endpoint.profileId == 0x0104 && endpoint.deviceId == 0x0005 &&
              endpoint.inputClusterCount == 5 && memcmp(endpoint.inputClusters, servers, sizeof(servers)) == 0 &&
              endpoint.outputClusterCount == 4 && memcmp(endpoint.outputClusters, clients, sizeof(clients)) == 0,
          "legacy's endpoint: the server of Basic, On/Off, Time, OTA and IAS ACE, the client of Power Configuration, "
          "Poll Control, IAS Zone and IAS WD");
    CHECK(ZclServer_IsServer(0x000a) && ZclServer_IsServer(0x0501) && !ZclServer_IsServer(0x0500) &&
              !ZclServer_IsServer(0x0201),
          "a server of Time and IAS ACE, of IAS Zone only the client, of Thermostat neither");
}

/* legacy's OTA plugin without an image: no image available, abort to Busch-Jaeger's */
static void testOta(void)
{
    static const uint8_t query[] = { 0x01, 0x42, 0x01, 0x00, 0x7c, 0x11, 0x01, 0x00, 0x30, 0x96, 0x07, 0x23 };
    static const uint8_t queryWithHardware[] = { 0x01, 0x43, 0x01, 0x01, 0x7c, 0x11, 0x01, 0x00, 0x30, 0x96,
                                                 0x07, 0x23, 0x01, 0x00 };
    static const uint8_t queryBuschJaeger[] = { 0x01, 0x44, 0x01, 0x00, 0x2e, 0x11, 0x01, 0x00, 0x30, 0x96, 0x07, 0x23 };
    static const uint8_t queryShort[] = { 0x01, 0x45, 0x01, 0x00, 0x7c, 0x11 };
    static const uint8_t noImage[] = { 0x19, 0x42, 0x02, 0x98 };
    static const uint8_t noImageAgain[] = { 0x19, 0x43, 0x02, 0x98 };
    static const uint8_t abort[] = { 0x19, 0x44, 0x02, 0x95 };
    static const uint8_t malformed[] = { 0x18, 0x45, 0x0b, 0x01, 0x80 };
    const NetDataRequest *sent;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0019, query, sizeof(query), ZCL_CODEC_NOT_TAKEN, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x0019, noImage, sizeof(noImage)) && s_model.stats.otaQueries == 1,
          "a Query Next Image Request: no image available, its sequence number, and no Default Response beside it");
    CHECK(testFrame(TEST_ADDRESS, 0x0019, queryWithHardware, sizeof(queryWithHardware), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0019, noImageAgain, sizeof(noImageAgain)),
          "with a hardware version, the same");
    CHECK(testFrame(TEST_ADDRESS, 0x0019, queryBuschJaeger, sizeof(queryBuschJaeger), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0019, abort, sizeof(abort)),
          "Busch-Jaeger's: abort");
    CHECK(testFrame(TEST_ADDRESS, 0x0019, queryShort, sizeof(queryShort), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0019, malformed, sizeof(malformed)) && s_model.stats.defaultMalformed == 1,
          "one cut short: MALFORMED_COMMAND");
}

/* the Default Response, ZclCodec_DefaultStatus's: sent, counted, its first told */
static void testDefaults(void)
{
    static const uint8_t report[] = { 0x08, 0x50, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    static const uint8_t success[] = { 0x10, 0x50, 0x0b, 0x0a, 0x00 };
    static const uint8_t strange[] = { 0x19, 0x52, 0x40 };
    static const uint8_t unsupported[] = { 0x10, 0x52, 0x0b, 0x40, 0x81 };
    const NetDataRequest *sent;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0006, report, sizeof(report), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0006, success, sizeof(success)) && s_model.stats.defaultSuccess == 1 && s_events == 1,
          "a report asking for one: SUCCESS, told");
    CHECK(testFrame(TEST_ADDRESS, 0x0006, report, sizeof(report), ZCL_CODEC_NOT_TAKEN, &sent) &&
              s_model.stats.defaultSuccess == 2 && s_events == 1,
          "again: counted, not told again");
    CHECK(testFrame(TEST_ADDRESS, 0x0006, strange, sizeof(strange), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0006, unsupported, sizeof(unsupported)) && s_events == 2,
          "a command nothing took: UNSUP_COMMAND, its first told");
    CHECK(!testFrame(TEST_ADDRESS, 0x0006, strange, sizeof(strange), ZCL_CODEC_ANSWERED, &sent),
          "one answered otherwise: none");
    CHECK(!testFrame(0x1234, 0x0006, strange, sizeof(strange), ZCL_CODEC_NOT_TAKEN, &sent) &&
              s_model.stats.defaultNotSent == 1,
          "to a sender the model does not know: none, counted");
}

int main(void)
{
    testEndpoint();
    testOta();
    testDefaults();
    return Harness_Finish("unit.zcl_server");
}
