/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zcl_server: the coordinator's endpoint as deCONZ v2's firmware declared it, server and
   client; the OTA query answered as deCONZ v2's OTA plugin answers it without an image; Basic's
   attributes read, as deCONZ v2's Basic server answers them; Time's, as its Time server does,
   the year's DST found in either hemisphere; a keypad's IAS ACE commands, as its IAS ACE server
   answers them without an alarm system; IAS Zone as its CIE, the Enroll Request answered and
   the enrolment walked as deCONZ v2's CIE walks it; the Default Response sent to a device the
   model knows, counted by its status, its first told, and none to a sender it does not know. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "model.h"
#include "zcl_server.h"
#include "js_parse.h"

#define TEST_ADDRESS 0x3b31
#define TEST_SENT_MAX 8

static Model s_model;
static ZclServer s_server;
static ZigbeeApsDataRequest s_sent[TEST_SENT_MAX];
static uint32_t s_sentCount;
static uint32_t s_events;
static Apsde s_apsde;

static void testNoEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static DcStatus testSend(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;

    if (s_sentCount < TEST_SENT_MAX)
    {
        s_sent[s_sentCount] = *request;
        s_sentCount++;
    }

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

/* a quirk naming only what a check needs: by its manufacturer code, by its manufacturer and model */
static DdfQuirks s_quirks;

static void testQuirks(void)
{
    DdfQuirk *ota = &s_quirks.quirks[0];
    DdfQuirk *remote = &s_quirks.quirks[1];
    DdfQuirk *vendor = &s_quirks.quirks[2];

    Dc_memset(&s_quirks, 0, sizeof(s_quirks));
    s_quirks.count = 3;
    ota->hasManufacturerCode = 1;
    ota->manufacturerCode = 0x112e;
    ota->hasOtaStatus = 1;
    ota->otaStatus = ZCL_STATUS_ABORT;
    remote->manufacturer = Model_Name(&s_model, DC_STR("IKEA of Sweden"));
    remote->model = Model_Name(&s_model, DC_STR("TRADFRI remote control"));
    remote->answerCount = 1;
    remote->answers[0].cluster = ZCL_CLUSTER_BASIC;
    remote->answers[0].attribute = ZCL_ATTR_BASIC_APPLICATION_VERSION;
    remote->answers[0].type = ZCL_TYPE_UINT8;
    remote->answers[0].length = 1;
    remote->answers[0].value[0] = 17;
    vendor->manufacturer = Model_Name(&s_model, DC_STR("Legrand"));
    vendor->answerCount = 1;
    vendor->answers[0].cluster = ZCL_CLUSTER_BASIC;
    vendor->answers[0].attribute = 0xf000;
    vendor->answers[0].manufacturerCode = 0x1021;
    vendor->answers[0].type = ZCL_TYPE_UINT32;
    vendor->answers[0].length = 4;
    vendor->answers[0].value[0] = 0xd5;
    ZclServer_SetQuirks(&s_server, &s_quirks);
}

static uint8_t s_replyStorage[8192];
static Arena s_replyArena;

/* A frame's quirk: command 0x24 of cluster 0xEF00 answered with the request's
   second octet, then the zone's offset at now in hours, from Param's local and utc. */
static void testFrameQuirk(void)
{
    static const char source[] =
        "ZclFrame.at(1).toString(16).padStart(2, '0') + ((Param.local - Param.utc) / 3600).toString(16).padStart(2, '0')";
    DdfQuirk *sync = &s_quirks.quirks[s_quirks.count];
    JsError error;

    Arena_Init(&s_replyArena, s_replyStorage, sizeof(s_replyStorage));
    Dc_memset(sync, 0, sizeof(*sync));
    sync->hasFrame = 1;
    sync->frameCluster = 0xef00;
    sync->frameCommand = 0x24;
    sync->replyCommand = 0x24;
    sync->replyControl = 0x11;
    (void)Js_Compile(source, sizeof(source) - 1, &s_replyArena, &sync->reply, &error);
    s_quirks.count++;
}

static void testInit(void)
{
    ModelSink modelSink;
    ZclServerSink sink;
    ApsdeSink apsdeSink;
    ModelDevice *device;

    modelSink.event = testNoEvent;
    modelSink.context = 0;
    Dc_memset(&sink, 0, sizeof(sink));
    Model_Init(&s_model, &modelSink, Harness_Atoms());
    device = Model_Add(&s_model, 0x000B57FFFE13053Fu);

    if (device)
        device->networkAddress = TEST_ADDRESS;

    sink.event = testEvent;
    sink.wallMs = testWallMs;
    sink.utcOffset = testBerlin;
    sink.context = 0;
    apsdeSink.dataRequest = testSend;
    apsdeSink.context = 0;
    Apsde_Init(&s_apsde, &apsdeSink);
    ZclServer_Init(&s_server, &s_model, &s_apsde, &sink);
    s_sentCount = 0;
    s_events = 0;
    s_apsde.zclSequence = 0x3f;
}

/* A frame from address of cluster to the coordinator's endpoint; 1 when something was sent back, the last in *out. */
static int testFrame(uint16_t address, uint16_t cluster, const uint8_t *asdu, uint32_t length, ZclCodecHandling handling,
                     const ZigbeeApsDataRequest **out)
{
    ZigbeeApsDataIndication indication;
    ApsdeIndication read;
    uint32_t before = s_sentCount;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.dstEndpoint = ZCL_SERVER_ENDPOINT;
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = address;
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    indication.clusterId = cluster;
    Dc_memcpy(indication.asdu, asdu, length);
    indication.asduLength = (uint16_t)length;
    Apsde_ReadIndication(&indication, &read);
    ZclServer_OnIndication(&s_server, &read, handling, 1000);
    *out = 0;

    if (s_sentCount > 0)
        *out = &s_sent[s_sentCount - 1];

    return s_sentCount > before;
}

static int testSentIs(const ZigbeeApsDataRequest *sent, uint16_t cluster, const uint8_t *asdu, uint32_t length)
{
    return sent && sent->clusterId == cluster && sent->dstAddress == TEST_ADDRESS && sent->dstEndpoint == 0x01 &&
           sent->srcEndpoint == ZCL_SERVER_ENDPOINT && sent->profileId == 0x0104 && sent->asduLength == length &&
           Dc_memcmp(sent->asdu, asdu, length) == 0;
}

static void testEndpoint(void)
{
    static const uint16_t servers[] = { 0x0000, 0x0006, 0x000a, 0x0019, 0x0501 };
    static const uint16_t clients[] = { 0x0001, 0x0020, 0x0500, 0x0502 };
    ZigbeeSimpleDesc endpoint;

    ZclServer_Endpoint(&endpoint);
    CHECK(endpoint.endpoint == 0x01 && endpoint.profileId == 0x0104 && endpoint.deviceId == 0x0005 &&
              endpoint.inputClusterCount == 5 && Dc_memcmp(endpoint.inputClusters, servers, sizeof(servers)) == 0 &&
              endpoint.outputClusterCount == 4 && Dc_memcmp(endpoint.outputClusters, clients, sizeof(clients)) == 0,
          "deCONZ v2's endpoint: the server of Basic, On/Off, Time, OTA and IAS ACE, the client of "
          "Power Configuration, Poll Control, IAS Zone and IAS WD");
    CHECK(ZclServer_IsServer(0x000a) && ZclServer_IsServer(0x0501) && !ZclServer_IsServer(0x0500) &&
              !ZclServer_IsServer(0x0201),
          "a server of Time and IAS ACE, of IAS Zone only the client, of Thermostat neither");
}

/* deCONZ v2's Tuya time sync, as a quirk of the frame answers it: whatever took it, to its endpoint, no Default
   Response beside it; another command of the cluster not */
static void testQuirkReply(void)
{
    static const uint8_t request[] = { 0x09, 0x51, 0x24, 0x00, 0x2a };
    static const uint8_t answer[] = { 0x11, 0x40, 0x24, 0x2a, 0x01 };
    static const uint8_t other[] = { 0x19, 0x52, 0x25, 0x00, 0x2a };
    const ZigbeeApsDataRequest *sent;

    testInit();
    testQuirks();
    testFrameQuirk();
    s_wallS = 1767225600 + 10 * 86400;      /* January 2026: CET, an hour ahead */
    CHECK(testFrame(TEST_ADDRESS, 0xef00, request, sizeof(request), ZCL_CODEC_PROCESSED, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0xef00, answer, sizeof(answer)) && sent->dstEndpoint == 0x01,
          "the reply script's payload, the quirk's command and frame control, the zone's offset given, nothing else");
    CHECK(!testFrame(TEST_ADDRESS, 0xef00, other, sizeof(other), ZCL_CODEC_PROCESSED, &sent) && s_sentCount == 1,
          "another command of the cluster, taken: nothing");
    s_wallS = TEST_JULY;
}

/* deCONZ v2's OTA plugin without an image: no image available, or the status a device's quirk names */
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
    static const uint8_t queryAbort[] = { 0x01, 0x46, 0x01, 0x00, 0x2e, 0x11, 0x01, 0x00, 0x30, 0x96, 0x07, 0x23 };
    static const uint8_t noImageQuirk[] = { 0x19, 0x46, 0x02, 0x98 };
    ModelDevice *device;
    static const uint8_t malformed[] = { 0x18, 0x45, 0x0b, 0x01, 0x80 };
    const ZigbeeApsDataRequest *sent;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0019, query, sizeof(query), ZCL_CODEC_NOT_PROCESSED, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x0019, noImage, sizeof(noImage)) && s_model.stats.otaQueries == 1,
          "a Query Next Image Request: no image available, its sequence number, and no Default Response beside it");
    CHECK(testFrame(TEST_ADDRESS, 0x0019, queryWithHardware, sizeof(queryWithHardware), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0019, noImageAgain, sizeof(noImageAgain)),
          "with a hardware version, the same");
    device = Model_ByAddress(&s_model, TEST_ADDRESS);
    testQuirks();
    CHECK(testFrame(TEST_ADDRESS, 0x0019, queryAbort, sizeof(queryAbort), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0019, noImageQuirk, sizeof(noImageQuirk)),
          "a device another quirk is of, or none: no image available");

    if (device)
    {
        device->hasNodeDesc = 1;
        device->nodeDesc[3] = 0x2e;
        device->nodeDesc[4] = 0x11;
    }

    CHECK(testFrame(TEST_ADDRESS, 0x0019, queryBuschJaeger, sizeof(queryBuschJaeger), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0019, abort, sizeof(abort)),
          "one whose quirk, by its node descriptor's manufacturer code, names ABORT: abort");

    if (device)
        device->hasNodeDesc = 0;

    CHECK(testFrame(TEST_ADDRESS, 0x0019, queryShort, sizeof(queryShort), ZCL_CODEC_NOT_PROCESSED, &sent) &&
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
    const ZigbeeApsDataRequest *sent;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0006, report, sizeof(report), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0006, success, sizeof(success)) && s_model.stats.defaultSuccess == 1 && s_events == 1,
          "a report asking for one: SUCCESS, told");
    CHECK(testFrame(TEST_ADDRESS, 0x0006, report, sizeof(report), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              s_model.stats.defaultSuccess == 2 && s_events == 1,
          "again: counted, not told again");
    CHECK(testFrame(TEST_ADDRESS, 0x0006, strange, sizeof(strange), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0006, unsupported, sizeof(unsupported)) && s_events == 2,
          "a command nothing took: UNSUP_COMMAND, its first told");
    CHECK(!testFrame(TEST_ADDRESS, 0x0006, strange, sizeof(strange), ZCL_CODEC_RESPONDED, &sent),
          "one answered otherwise: none");
    CHECK(!testFrame(0x1234, 0x0006, strange, sizeof(strange), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              s_model.stats.defaultNotSent == 1,
          "to a sender the model does not know: none, counted");
}

/* deCONZ v2's Basic server: each attribute asked, in its order; an attribute a device's quirk
   answers; only client to server */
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
    const ZigbeeApsDataRequest *sent;
    ModelDevice *device;

    testInit();
    ZclServer_SetIdentity(&s_server, DC_STR("ConBee II"), DC_STR("0.1.0"));
    CHECK(testFrame(TEST_ADDRESS, 0x0000, read, sizeof(read), ZCL_CODEC_NOT_PROCESSED, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x0000, answer, sizeof(answer)),
          "a Read Attributes of Basic: ZCL version 2, the manufacturer, the radio's name, DC, the program's version, "
          "an attribute it has not unsupported; its sequence number, server to client, no Default Response beside it");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, readVersion, sizeof(readVersion), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              sent->asduLength == 8 && sent->asdu[7] == 0x00,
          "the application version: 0");
    device = Model_ByAddress(&s_model, TEST_ADDRESS);
    testQuirks();

    if (device)
    {
        device->manufacturer = Model_Name(&s_model, DC_STR("IKEA of Sweden"));
        device->model = Model_Name(&s_model, DC_STR("TRADFRI remote control"));
    }

    CHECK(testFrame(TEST_ADDRESS, 0x0000, readVersion, sizeof(readVersion), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0000, version17, sizeof(version17)),
          "the application version a device's quirk answers, by its manufacturer and model: 17");

    if (device)
    {
        device->manufacturer = Model_Name(&s_model, DC_STR("legrand"));
        device->model = Model_Name(&s_model, DC_STR("Contactor"));
    }

    CHECK(testFrame(TEST_ADDRESS, 0x0000, legrand, sizeof(legrand), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0000, legrandAnswer, sizeof(legrandAnswer)),
          "a manufacturer's attribute its quirk answers, to the read of its code: 0x000000D5, the code in the answer");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, notLegrand, sizeof(notLegrand), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0000, unsupported, sizeof(unsupported)),
          "the same attribute read without the manufacturer's code: unsupported");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, fromServer, sizeof(fromServer), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              sent->asdu[2] == 0x0b && sent->asdu[4] == 0x81,
          "a Read Attributes server to client, of a Basic client the coordinator does not have attributes of: "
          "UNSUP_COMMAND");
    CHECK(testFrame(TEST_ADDRESS, 0x0000, odd, sizeof(odd), ZCL_CODEC_NOT_PROCESSED, &sent) && sent->asdu[2] == 0x0b &&
              sent->asdu[4] == 0x80,
          "one of an odd length: MALFORMED_COMMAND");
}

/* every cluster has Read Attributes: a server declared that gives none answers each unsupported */
static void testServerWithoutAttributes(void)
{
    static const uint8_t readOnOff[] = { 0x00, 0x66, 0x00, 0x00, 0x00, 0x00, 0x40 };
    static const uint8_t unsupported[] = { 0x18, 0x66, 0x01, 0x00, 0x00, 0x86, 0x00, 0x40, 0x86 };
    static const uint8_t readThermostat[] = { 0x00, 0x67, 0x00, 0x00, 0x00 };
    const ZigbeeApsDataRequest *sent;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0006, readOnOff, sizeof(readOnOff), ZCL_CODEC_NOT_PROCESSED, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x0006, unsupported, sizeof(unsupported)),
          "a read of the coordinator's On/Off: its Read Attributes Response, each attribute unsupported");
    CHECK(testFrame(TEST_ADDRESS, 0x0201, readThermostat, sizeof(readThermostat), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              sent->asdu[2] == 0x0b && sent->asdu[4] == 0xc3,
          "of a cluster it does not serve: UNSUPPORTED_CLUSTER");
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

/* deCONZ v2's Time server: every attribute asked, in its order; only client to server */
static void testTime(void)
{
    static const uint8_t read[] = { 0x00, 0x70, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x07, 0x00, 0x0a, 0x00 };
    const ZigbeeApsDataRequest *sent;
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
    CHECK(testFrame(TEST_ADDRESS, 0x000a, read, sizeof(read), ZCL_CODEC_NOT_PROCESSED, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x000a, answer, sizeof(answer)),
          "a Read Attributes of Time: the time UTC, master, the zone, local time, an attribute it has not "
          "unsupported; no Default Response beside it");

    /* later the same day, the zone's transitions not searched again: the same answer, the time on */
    s_wallS = TEST_JULY + 3600;
    t += 3600;
    local += 3600;
    answer[7] = (uint8_t)t;
    answer[8] = (uint8_t)(t >> 8);
    answer[9] = (uint8_t)(t >> 16);
    answer[10] = (uint8_t)(t >> 24);
    answer[28] = (uint8_t)local;
    answer[29] = (uint8_t)(local >> 8);
    answer[30] = (uint8_t)(local >> 16);
    answer[31] = (uint8_t)(local >> 24);
    CHECK(testFrame(TEST_ADDRESS, 0x000a, read, sizeof(read), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x000a, answer, sizeof(answer)) && s_server.timeDay == (TEST_JULY / 86400),
          "an hour on, from the day's zone: the time and local time an hour on");
    s_wallS = TEST_JULY;
}

/* deCONZ v2's IAS ACE server without an alarm system, to a keypad alone */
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
    const ZigbeeApsDataRequest *sent;
    ModelDevice *device;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0501, panel, sizeof(panel), ZCL_CODEC_NOT_PROCESSED, &sent) && sent->asdu[2] == 0x0b &&
              sent->asdu[4] == 0x81,
          "from a device that is no keypad: not answered, UNSUP_COMMAND, where deCONZ v2 drops it");
    device = Model_ByAddress(&s_model, TEST_ADDRESS);

    if (device)
    {
        s_model.resources[0].type = Model_Name(&s_model, DC_STR("ZHAAncillaryControl"));
        s_model.resources[0].endpoint = 0x01;
        device->firstResource = 0;
        device->resourceCount = 1;
    }

    CHECK(testFrame(TEST_ADDRESS, 0x0501, arm, sizeof(arm), ZCL_CODEC_NOT_PROCESSED, &sent) && s_sentCount == 2 &&
              testSentIs(sent, 0x0501, notReady, sizeof(notReady)),
          "a keypad's Arm: not ready, as without an alarm system; server to client, its sequence number");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, armLong, sizeof(armLong), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0501, invalidCode, sizeof(invalidCode)),
          "a code longer than the frame: invalid code");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, armMode, sizeof(armMode), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              sent->asdu[2] == 0x0b && sent->asdu[4] == 0x80,
          "an arm mode that is none: MALFORMED_COMMAND, where deCONZ v2 answers nothing");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, panel, sizeof(panel), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0501, panelStatus, sizeof(panelStatus)),
          "Get Panel Status: not ready, no seconds, the default sound, no alarm; its default response disabled, "
          "where deCONZ v2's asks for one");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, panic, sizeof(panic), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0501, panicSuccess, sizeof(panicSuccess)),
          "Panic, asking for one: handling, SUCCESS");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, bypass, sizeof(bypass), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0501, bypassUnsupported, sizeof(bypassUnsupported)),
          "Bypass, though it asks for none: UNSUP_COMMAND, as deCONZ v2 handles it not");
}

/* the alarm system's stand-in: its keypad's arm answered "armed away" for code 1234, its panel in
   alarm; what it was told */
static uint8_t s_aceMode;
static char s_aceCode[8];
static uint8_t s_aceAlarm;

static uint8_t testAceArm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t mode, DcStr code,
                          int isWhole)
{
    (void)context;
    (void)device;
    (void)endpoint;
    s_aceMode = mode;
    Dc_memset(s_aceCode, 0, sizeof(s_aceCode));

    if (isWhole && code.length < sizeof(s_aceCode))
        Dc_memcpy(s_aceCode, code.text, code.length);

    if (!isWhole || !Dc_streq(s_aceCode, "1234"))
        return ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE;

    return mode;
}

static int testAcePanel(void *context, const ModelDevice *device, uint8_t *status, uint8_t *seconds)
{
    (void)context;
    (void)device;
    *status = ZCL_IAS_ACE_PANEL_STATUS_IN_ALARM;
    *seconds = 0;
    return 1;
}

static void testAceAlarm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t command)
{
    (void)context;
    (void)device;
    (void)endpoint;
    s_aceAlarm = command;
}

/* deCONZ v2's IAS ACE server with an alarm system, by the sink */
static void testAceSystem(void)
{
    static const uint8_t arm[] = { 0x01, 0x90, 0x00, 0x03, 0x04, '1', '2', '3', '4', 0x00 };
    static const uint8_t armed[] = { 0x19, 0x90, 0x00, 0x03 };
    static const uint8_t wrong[] = { 0x01, 0x91, 0x00, 0x00, 0x04, '0', '0', '0', '0', 0x00 };
    static const uint8_t invalidCode[] = { 0x19, 0x91, 0x00, 0x04 };
    static const uint8_t panel[] = { 0x01, 0x92, 0x07 };
    static const uint8_t inAlarm[] = { 0x19, 0x92, 0x05, 0x07, 0x00, 0x01, 0x03 };
    static const uint8_t fire[] = { 0x11, 0x93, 0x03 };
    const ZigbeeApsDataRequest *sent;
    ModelDevice *device;

    testInit();
    s_server.sink.aceArm = testAceArm;
    s_server.sink.acePanel = testAcePanel;
    s_server.sink.aceAlarm = testAceAlarm;
    device = Model_ByAddress(&s_model, TEST_ADDRESS);

    if (device)
    {
        s_model.resources[0].type = Model_Name(&s_model, DC_STR("ZHAAncillaryControl"));
        s_model.resources[0].endpoint = 0x01;
        device->firstResource = 0;
        device->resourceCount = 1;
    }

    CHECK(testFrame(TEST_ADDRESS, 0x0501, arm, sizeof(arm), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0501, armed, sizeof(armed)) && s_aceMode == 3 && Dc_streq(s_aceCode, "1234"),
          "an Arm away of its code: the system's answer, all zones armed");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, wrong, sizeof(wrong), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0501, invalidCode, sizeof(invalidCode)),
          "a disarm of another code: invalid code");
    CHECK(testFrame(TEST_ADDRESS, 0x0501, panel, sizeof(panel), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0501, inAlarm, sizeof(inAlarm)),
          "Get Panel Status in alarm: in alarm, the default sound, an emergency");
    s_sentCount = 0;
    CHECK(!testFrame(TEST_ADDRESS, 0x0501, fire, sizeof(fire), ZCL_CODEC_NOT_PROCESSED, &sent) && s_aceAlarm == 0x03,
          "Fire: told the system, taken unanswered");
}

#define TEST_COORDINATOR 0x00212EFFFF0E212Eu

/* The device a zone: endpoint 1 serving IAS Zone; the coordinator known. */
static ModelDevice *testZoneDevice(void)
{
    ModelDevice *device = Model_ByAddress(&s_model, TEST_ADDRESS);

    s_model.coordinator = TEST_COORDINATOR;

    if (device)
    {
        device->simpleCount = 1;
        device->simple[0].endpoint = 0x01;
        device->simple[0].inputCount = 1;
        device->simple[0].inputClusters[0] = 0x0500;
    }

    return device;
}

/* A zone's read answered: ZoneState and the CIE address, its octets little-endian. */
static void testZoneAnswer(uint8_t sequence, uint8_t zoneState, uint64_t cie)
{
    uint8_t read[] = { 0x18, 0x00, 0x01, 0x00, 0x00, 0x00, 0x30, 0x00, 0x10, 0x00, 0x00, 0xf0,
                       0, 0, 0, 0, 0, 0, 0, 0 };
    const ZigbeeApsDataRequest *sent;
    uint32_t i;

    read[1] = sequence;
    read[7] = zoneState;

    for (i = 0; i < 8; i++)
        read[12 + i] = (uint8_t)(cie >> (8 * i));

    (void)testFrame(TEST_ADDRESS, 0x0500, read, sizeof(read), ZCL_CODEC_NOT_PROCESSED, &sent);
}

static int testIsZoneRead(const ZigbeeApsDataRequest *sent)
{
    static const uint8_t attributes[] = { 0x00, 0x00, 0x01, 0x00, 0x10, 0x00 };

    return sent && sent->clusterId == 0x0500 && sent->dstEndpoint == 0x01 && sent->asduLength == 9 &&
           sent->asdu[0] == 0x10 && sent->asdu[2] == 0x00 && Dc_memcmp(sent->asdu + 3, attributes, 6) == 0;
}

static int testIsEnrollResponse(const ZigbeeApsDataRequest *sent, uint8_t sequence)
{
    return sent && sent->clusterId == 0x0500 && sent->asduLength == 5 && sent->asdu[0] == 0x11 &&
           sent->asdu[1] == sequence && sent->asdu[2] == 0x00 && sent->asdu[3] == 0x00 && sent->asdu[4] == 100;
}

/* deCONZ v2's IAS Zone CIE: the Enroll Request answered; the enrolment as its
   checkIasEnrollmentStatus walks it, on the zone's frames and the caller's calls alone */
static void testZone(void)
{
    static const uint8_t enrollRequest[] = { 0x09, 0x30, 0x01, 0x15, 0x00, 0x7c, 0x11 };
    static const uint8_t writeAnswer[] = { 0x18, 0x00, 0x04, 0x00 };
    static const uint8_t statusChange[] = { 0x09, 0x31, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00 };
    static const uint8_t success[] = { 0x10, 0x31, 0x0b, 0x00, 0x00 };
    static const uint8_t toServer[] = { 0x11, 0x32, 0x00, 0x00, 0x64 };
    const ZigbeeApsDataRequest *sent;
    const ZclServerZone *zone;
    ModelDevice *device;
    uint32_t before;
    uint32_t i;

    testInit();
    device = testZoneDevice();
    zone = &s_server.zones[0];
    CHECK(testFrame(TEST_ADDRESS, 0x0500, enrollRequest, sizeof(enrollRequest), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              s_sentCount == 2 && testIsEnrollResponse(&s_sent[0], 0x30) && testIsZoneRead(&s_sent[1]),
          "an Enroll Request: the Enroll Response at once, its sequence number, success, zone 100, no Default "
          "Response beside it; and the enrolment begun, the zone's attributes read");
    CHECK(zone->state == ZCL_SERVER_ZONE_WAIT_READ &&
              zone->pending == (ZCL_SERVER_ZONE_PENDING_CIE | ZCL_SERVER_ZONE_PENDING_ENROLL),
          "waiting for the read, the CIE address and the enrolment both due");

    testZoneAnswer(s_sent[1].asdu[1], 0, 0);
    sent = &s_sent[s_sentCount - 1];
    CHECK(zone->state == ZCL_SERVER_ZONE_WAIT_WRITE && sent->asdu[2] == 0x02 && sent->asduLength == 14 &&
              sent->asdu[3] == 0x10 && sent->asdu[4] == 0x00 && sent->asdu[5] == 0xf0 && sent->asdu[6] == 0x2e &&
              sent->asdu[13] == 0x00,
          "no address, not enrolled: the coordinator's IEEE address written to the CIE address");
    (void)testFrame(TEST_ADDRESS, 0x0500, writeAnswer, sizeof(writeAnswer), ZCL_CODEC_NOT_PROCESSED, &sent);
    CHECK(zone->state == ZCL_SERVER_ZONE_WAIT_READ && testIsZoneRead(&s_sent[s_sentCount - 1]),
          "its Write Attributes Response: read again");
    testZoneAnswer(s_sent[s_sentCount - 1].asdu[1], 0, TEST_COORDINATOR);
    CHECK(zone->state == ZCL_SERVER_ZONE_DELAY_ENROLL && zone->pending == ZCL_SERVER_ZONE_PENDING_ENROLL,
          "the address the coordinator's, not enrolled: an Enroll Response due");
    before = s_sentCount;
    ZclServer_Enroll(&s_server, device, 1000 + 4000);
    CHECK(s_sentCount == before, "not before 5 s");
    ZclServer_Enroll(&s_server, device, 1000 + 5001);
    CHECK(s_sentCount == before + 1 && testIsEnrollResponse(&s_sent[before], s_apsde.zclSequence) &&
              zone->state == ZCL_SERVER_ZONE_WAIT_ENROLL,
          "then the Enroll Response unasked, a sequence number of its own");
    ZclServer_Enroll(&s_server, device, 1000 + 7002);
    CHECK(s_sentCount == before + 1 && zone->state == ZCL_SERVER_ZONE_READ, "2 s on, to be read again");
    ZclServer_Enroll(&s_server, device, 1000 + 7003);
    CHECK(zone->state == ZCL_SERVER_ZONE_WAIT_READ && testIsZoneRead(&s_sent[s_sentCount - 1]),
          "read when next called");
    testZoneAnswer(s_sent[s_sentCount - 1].asdu[1], 1, TEST_COORDINATOR);
    CHECK(zone->state == ZCL_SERVER_ZONE_ENROLLED && zone->pending == 0, "enrolled, the address set: enrolled");
    before = s_sentCount;
    ZclServer_Enroll(&s_server, device, 60000);
    CHECK(s_sentCount == before, "and nothing more asked");

    CHECK(testFrame(TEST_ADDRESS, 0x0500, statusChange, sizeof(statusChange), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              testSentIs(sent, 0x0500, success, sizeof(success)),
          "a Status Change Notification asking for one, no item taking it: taken by the CIE, SUCCESS");
    CHECK(testFrame(TEST_ADDRESS, 0x0500, toServer, sizeof(toServer), ZCL_CODEC_NOT_PROCESSED, &sent) &&
              sent->asdu[2] == 0x0b && sent->asdu[4] == 0xc3,
          "a frame client to server: to an IAS Zone server the coordinator is not, UNSUPPORTED_CLUSTER");

    testInit();
    device = testZoneDevice();
    zone = &s_server.zones[0];
    ZclServer_Enroll(&s_server, device, 1000);
    testZoneAnswer(s_sent[s_sentCount - 1].asdu[1], 0, 0x00212EFFFF000001u);
    CHECK(zone->state == ZCL_SERVER_ZONE_DELAY_ENROLL, "another coordinator's address not overwritten, as deCONZ v2's");
    testInit();
    device = testZoneDevice();
    zone = &s_server.zones[0];
    ZclServer_Enroll(&s_server, device, 1000);
    ZclServer_Enroll(&s_server, device, 1000 + 8001);
    before = s_sentCount;
    ZclServer_Enroll(&s_server, device, 1000 + 8002);
    CHECK(zone->state == ZCL_SERVER_ZONE_WAIT_READ && s_sentCount == before + 1, "a read unanswered 8 s: begun again");

    testInit();

    for (i = 0; i < 3; i++)
        ZclServer_Enroll(&s_server, Model_ByAddress(&s_model, TEST_ADDRESS), 1000 + i);

    CHECK(s_sentCount == 0 && s_server.zones[0].state == ZCL_SERVER_ZONE_INIT, "a device serving no IAS Zone: left be");
}

/* a Check-in answered with a Check-in Response that starts no fast poll */
static void testPollControl(void)
{
    static const uint8_t checkIn[] = { 0x09, 0x90, 0x00 };
    static const uint8_t noFastPoll[] = { 0x11, 0x90, 0x00, 0x00, 0x00, 0x00 };
    const ZigbeeApsDataRequest *sent;

    testInit();
    CHECK(testFrame(TEST_ADDRESS, 0x0020, checkIn, sizeof(checkIn), ZCL_CODEC_NOT_PROCESSED, &sent) && s_sentCount == 1 &&
              testSentIs(sent, 0x0020, noFastPoll, sizeof(noFastPoll)),
          "a Check-in: its Check-in Response, client to server, no fast poll, no Default Response beside it");
}

int main(void)
{
    testEndpoint();
    testOta();
    testQuirkReply();
    testDefaults();
    testBasic();
    testServerWithoutAttributes();
    testTimeOf();
    testTime();
    testAce();
    testAceSystem();
    testZone();
    testPollControl();
    return Harness_Finish("unit.zcl_server");
}
