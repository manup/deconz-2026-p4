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
   client; the OTA query answered as legacy's OTA plugin answers it without an image; Basic's
   attributes read, as legacy's basic.cpp answers them; Time's, as its time.cpp does, the
   year's DST found in either hemisphere; a keypad's IAS ACE commands, as its ias_ace.cpp
   answers them without an alarm system; the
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

#define TEST_2026 1767225600                 /* 2026-01-01T00:00:00Z */
#define TEST_JULY (TEST_2026 + 181 * 86400 + 43200) /* 2026-07-01T12:00:00Z */
#define TEST_J2000 946684800

static int64_t s_wallS = TEST_JULY;

static uint64_t testWallMs(void *context)
{
    (void)context;
    return (uint64_t)s_wallS * 1000u;
}

/* Europe/Berlin in 2026: CET, CEST from March 29 01:00 UTC to October 25 01:00 UTC */
static DcStatus testBerlin(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    *offsetS = 3600;

    if (utcS >= TEST_2026 + 87 * 86400 + 3600 && utcS < TEST_2026 + 297 * 86400 + 3600)
        *offsetS = 7200;

    return DC_OK;
}

/* Australia/Sydney in 2026: AEDT until April 5 16:00 UTC, from October 4 16:00 UTC */
static DcStatus testSydney(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    *offsetS = 39600;

    if (utcS >= TEST_2026 + 94 * 86400 + 57600 && utcS < TEST_2026 + 276 * 86400 + 57600)
        *offsetS = 36000;

    return DC_OK;
}

static DcStatus testTokyo(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    (void)utcS;
    *offsetS = 32400;
    return DC_OK;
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
    sink.wallMs = testWallMs;
    sink.utcOffset = testBerlin;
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

/* legacy's basic.cpp: each attribute asked, in its order; the TRADFRI remote's application
   version, Legrand's 0xF000; only client to server */
static void testBasic(void)
{
    static const uint8_t read[] = { 0x00, 0x60, 0x00, 0x00, 0x00, 0x04, 0x00, 0x05, 0x00, 0x07, 0x00, 0x00, 0x40,
                                    0x10, 0x00 };
    static const uint8_t answer[] = { 0x18, 0x60, 0x01,
                                      0x00, 0x00, 0x00, 0x20, 0x02,
                                      0x04, 0x00, 0x00, 0x42, 0x12, 'd', 'r', 'e', 's', 'd', 'e', 'n', ' ', 'e', 'l',
                                      'e', 'k', 't', 'r', 'o', 'n', 'i', 'k',
                                      0x05, 0x00, 0x00, 0x42, 0x09, 'C', 'o', 'n', 'B', 'e', 'e', ' ', 'I', 'I',
                                      0x07, 0x00, 0x00, 0x30, 0x04,
                                      0x00, 0x40, 0x00, 0x42, 0x05, '0', '.', '1', '.', '0',
                                      0x10, 0x00, 0x86 };
    static const uint8_t readVersion[] = { 0x00, 0x61, 0x00, 0x01, 0x00 };
    static const uint8_t version17[] = { 0x18, 0x61, 0x01, 0x01, 0x00, 0x00, 0x20, 0x11 };
    static const uint8_t legrand[] = { 0x04, 0x21, 0x10, 0x62, 0x00, 0x00, 0xf0 };
    static const uint8_t legrandAnswer[] = { 0x1c, 0x21, 0x10, 0x62, 0x01, 0x00, 0xf0, 0x00, 0x23, 0xd5, 0x00, 0x00, 0x00 };
    static const uint8_t notLegrand[] = { 0x00, 0x63, 0x00, 0x00, 0xf0 };
    static const uint8_t unsupported[] = { 0x18, 0x63, 0x01, 0x00, 0xf0, 0x86 };
    static const uint8_t fromServer[] = { 0x08, 0x64, 0x00, 0x00, 0x00 };
    static const uint8_t odd[] = { 0x00, 0x65, 0x00, 0x00 };
    const NetDataRequest *sent;
    ModelDevice *device;

    testInit();
    ZclServer_SetIdentity(&s_server, DC_STR("ConBee II"), DC_STR("0.1.0"));
    CHECK(testFrame(TEST_ADDRESS, 0x0000, read, sizeof(read), ZCL_CODEC_NOT_TAKEN, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x0000, answer, sizeof(answer)),
          "a Read Attributes of Basic: ZCL version 2, the manufacturer, the radio's name, DC, the program's version, "
          "an attribute it has not unsupported; its sequence number, server to client, no Default Response beside it");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, readVersion, sizeof(readVersion), ZCL_CODEC_NOT_TAKEN, &sent) &&
              sent->asduLength == 8 && sent->asdu[7] == 0x00,
          "the application version: 0");
    device = Model_ByAddress(&s_model, TEST_ADDRESS);

    if (device)
        device->model = Model_Name(&s_model, DC_STR("TRADFRI remote control"));

    CHECK(testFrame(TEST_ADDRESS, 0x0000, readVersion, sizeof(readVersion), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0000, version17, sizeof(version17)),
          "to a TRADFRI remote control 17, without which its buttons send no hold");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, legrand, sizeof(legrand), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0000, legrandAnswer, sizeof(legrandAnswer)),
          "Legrand's 0xF000, to its manufacturer code: 0x000000D5, its code in the answer");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, notLegrand, sizeof(notLegrand), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0000, unsupported, sizeof(unsupported)),
          "to anyone else unsupported");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, fromServer, sizeof(fromServer), ZCL_CODEC_NOT_TAKEN, &sent) &&
              sent->asdu[2] == 0x0b && sent->asdu[4] == 0x81,
          "a Read Attributes server to client, of a Basic client the coordinator does not have attributes of: "
          "UNSUP_COMMAND");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, odd, sizeof(odd), ZCL_CODEC_NOT_TAKEN, &sent) && sent->asdu[2] == 0x0b &&
              sent->asdu[4] == 0x80,
          "one of an odd length: MALFORMED_COMMAND");
}

/* Time's attributes: the year's DST found by search, in either hemisphere, none where the
   zone has none; nothing known before 2000 or without a clock */
static void testTimeOf(void)
{
    ZclServerTime time;

    ZclServer_TimeOf(TEST_JULY, testBerlin, 0, &time);
    CHECK(time.time == TEST_JULY - TEST_J2000 && time.status == 0x0d && time.timeZone == 3600 &&
              time.dstStart == TEST_2026 + 87 * 86400 + 3600 - TEST_J2000 &&
              time.dstEnd == TEST_2026 + 297 * 86400 + 3600 - TEST_J2000 && time.dstShift == 3600 &&
              time.standardTime == time.time + 3600 && time.localTime == time.time + 7200 &&
              time.validUntil == time.time + 31104000u,
          "Berlin in July: since 2000, CET, the two changes to the second, an hour's shift, local in CEST");
    ZclServer_TimeOf(TEST_2026 + 10 * 86400, testBerlin, 0, &time);
    CHECK(time.localTime == time.standardTime && time.standardTime == time.time + 3600, "in January: CET");
    ZclServer_TimeOf(TEST_JULY, testSydney, 0, &time);
    CHECK(time.timeZone == 36000 && time.dstStart == TEST_2026 + 276 * 86400 + 57600 - TEST_J2000 &&
              time.dstEnd == TEST_2026 + 94 * 86400 + 57600 - TEST_J2000 && time.dstShift == 3600 &&
              time.localTime == time.time + 36000,
          "Sydney in July: AEST its standard though the year starts in AEDT, DST from October to April, "
          "not in it");
    ZclServer_TimeOf(TEST_2026 + 14 * 86400, testSydney, 0, &time);
    CHECK(time.localTime == time.time + 39600, "in January: AEDT");
    ZclServer_TimeOf(TEST_JULY, testTokyo, 0, &time);
    CHECK(time.timeZone == 32400 && time.dstStart == 0xffffffffu && time.dstEnd == 0xffffffffu &&
              time.dstShift == -1 && time.localTime == time.time + 32400,
          "Tokyo: no DST, local time its standard");
    ZclServer_TimeOf(TEST_JULY, 0, 0, &time);
    CHECK(time.timeZone == 0 && time.localTime == time.time, "a zone not known: UTC");
    ZclServer_TimeOf(0, testBerlin, 0, &time);
    CHECK(time.time == 0xffffffffu && time.status == 0 && time.localTime == 0xffffffffu,
          "no clock: nothing known, not the master");
}

/* legacy's time.cpp: every attribute asked, in its order; only client to server */
static void testTime(void)
{
    static const uint8_t read[] = { 0x00, 0x70, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x07, 0x00, 0x0a, 0x00 };
    const NetDataRequest *sent;
    uint32_t t = TEST_JULY - TEST_J2000;
    uint32_t local = t + 7200;
    uint8_t answer[] = { 0x18, 0x70, 0x01,
                         0x00, 0x00, 0x00, 0xe2, 0, 0, 0, 0,
                         0x01, 0x00, 0x00, 0x18, 0x0d,
                         0x02, 0x00, 0x00, 0x2b, 0x10, 0x0e, 0x00, 0x00,
                         0x07, 0x00, 0x00, 0x23, 0, 0, 0, 0,
                         0x0a, 0x00, 0x86 };

    answer[7] = (uint8_t)t;
    answer[8] = (uint8_t)(t >> 8);
    answer[9] = (uint8_t)(t >> 16);
    answer[10] = (uint8_t)(t >> 24);
    answer[28] = (uint8_t)local;
    answer[29] = (uint8_t)(local >> 8);
    answer[30] = (uint8_t)(local >> 16);
    answer[31] = (uint8_t)(local >> 24);
    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x000a, read, sizeof(read), ZCL_CODEC_NOT_TAKEN, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x000a, answer, sizeof(answer)),
          "a Read Attributes of Time: the time UTC, master, the zone, local time, an attribute it has not "
          "unsupported; no Default Response beside it");
}

/* legacy's ias_ace.cpp without an alarm system, to a keypad alone */
static void testAce(void)
{
    static const uint8_t arm[] = { 0x01, 0x80, 0x00, 0x03, 0x04, '1', '2', '3', '4', 0x00 };
    static const uint8_t notReady[] = { 0x19, 0x80, 0x00, 0x05 };
    static const uint8_t armLong[] = { 0x01, 0x81, 0x00, 0x01, 0x09, '1', '2' };
    static const uint8_t invalidCode[] = { 0x19, 0x81, 0x00, 0x04 };
    static const uint8_t armMode[] = { 0x01, 0x82, 0x00, 0x07, 0x00 };
    static const uint8_t panel[] = { 0x01, 0x83, 0x07 };
    static const uint8_t panelStatus[] = { 0x19, 0x83, 0x05, 0x06, 0x00, 0x01, 0x00 };
    static const uint8_t panic[] = { 0x01, 0x84, 0x04 };
    static const uint8_t panicSuccess[] = { 0x18, 0x84, 0x0b, 0x04, 0x00 };
    static const uint8_t bypass[] = { 0x11, 0x85, 0x01, 0x00, 0x00 };
    static const uint8_t bypassUnsupported[] = { 0x18, 0x85, 0x0b, 0x01, 0x81 };
    const NetDataRequest *sent;
    ModelDevice *device;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0501, panel, sizeof(panel), ZCL_CODEC_NOT_TAKEN, &sent) && sent->asdu[2] == 0x0b &&
              sent->asdu[4] == 0x81,
          "from a device that is no keypad: not answered, UNSUP_COMMAND, where legacy drops it");
    device = Model_ByAddress(&s_model, TEST_ADDRESS);

    if (device)
    {
        s_model.resources[0].type = Model_Name(&s_model, DC_STR("ZHAAncillaryControl"));
        s_model.resources[0].endpoint = 0x01;
        device->firstResource = 0;
        device->resourceCount = 1;
    }

    CHECK(testFrame(TEST_ADDRESS, 0x0501, arm, sizeof(arm), ZCL_CODEC_NOT_TAKEN, &sent) && s_sentCount == 2 &&
              testSentIs(sent, 0x0501, notReady, sizeof(notReady)),
          "a keypad's Arm: not ready, as without an alarm system; server to client, its sequence number");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, armLong, sizeof(armLong), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0501, invalidCode, sizeof(invalidCode)),
          "a code longer than the frame: invalid code");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, armMode, sizeof(armMode), ZCL_CODEC_NOT_TAKEN, &sent) &&
              sent->asdu[2] == 0x0b && sent->asdu[4] == 0x80,
          "an arm mode that is none: MALFORMED_COMMAND, where legacy answers nothing");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, panel, sizeof(panel), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0501, panelStatus, sizeof(panelStatus)),
          "Get Panel Status: not ready, no seconds, the default sound, no alarm; its default response disabled, "
          "where legacy's asks for one");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, panic, sizeof(panic), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0501, panicSuccess, sizeof(panicSuccess)),
          "Panic, asking for one: taken, SUCCESS");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, bypass, sizeof(bypass), ZCL_CODEC_NOT_TAKEN, &sent) &&
              testSentIs(sent, 0x0501, bypassUnsupported, sizeof(bypassUnsupported)),
          "Bypass, though it asks for none: UNSUP_COMMAND, as legacy handles it not");
}

int main(void)
{
    testEndpoint();
    testOta();
    testDefaults();
    testBasic();
    testTimeOf();
    testTime();
    testAce();
    return Harness_Finish("unit.zcl_server");
}
