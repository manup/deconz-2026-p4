/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Frames from a device with resources, its endpoint, cluster and octets the input's: the
   model made once, its items and counters as they were made before each input (a frame
   changes nothing else of it), the device interviewed and given the resources of a DDF whose
   items parse On/Off, a signed and a string attribute, the frame alone, and a cluster
   command, each through a script, one of which reads another item through R.item().
   Three inputs in four damage a real frame for one of them at places and with octets the
   input gives, so that replay reaches the scripts; the rest are any octets.

   Held: the resources stay as they were made; every item keeps a value of its type (a
   bool 0 or 1, a string terminated within its room); each run's scratch is rewound;
   and every item event names an item of the device. */

#include <string.h>
#include "device.h"
#include "dc_mem.h"
#include "fuzz.h"
#include "model.h"

#define FUZZ_PARSE_ADDRESS 0x1234
#define FUZZ_PARSE_IEEE 0x00212EFFFF001234u

static Apsde s_apsde;
static const char s_ddf[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": \"M\", \"modelid\": \"F\", \"status\": \"Gold\", "
    "\"subdevices\": [{\"type\": \"Smart plug\", \"restapi\": \"/lights\", \"uuid\": [\"$address.ext\", \"0x01\"], "
    "\"items\": [{\"name\": \"state/on\"}, "
    "{\"name\": \"state/power\", \"parse\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0b04\", \"at\": [\"0x050b\", \"0x0505\"], "
    "\"eval\": \"if (Attr.id == 0x0505) { Item.val = Attr.val >> 1 } else { Item.val = Attr.val + R.item('state/on').val }\"}}, "
    "{\"name\": \"attr/swversion\", \"parse\": {\"fn\": \"zcl:attr\", \"ep\": 255, \"cl\": \"0x0000\", \"at\": \"0x4000\", "
    "\"eval\": \"Item.val = String(Attr.val).slice(0, 8) + '_' + ZclFrame.payloadSize\"}}, "
    "{\"name\": \"state/x\", \"parse\": {\"fn\": \"zcl:attr\", \"cl\": \"0xfc00\", \"mf\": \"0x115f\", "
    "\"eval\": \"var s = ''; for (var i = 0; i < ZclFrame.payloadSize && i < 6; i++) { s += ZclFrame.at(i).toString(16) } Item.val = s\"}}, "
    "{\"name\": \"state/buttonevent\", \"parse\": {\"fn\": \"zcl:attr\", \"ep\": 1, \"cl\": \"0x0006\", \"cmd\": \"0x02\", "
    "\"eval\": \"Item.val = 1002 + ZclFrame.cmd + SrcEp\"}}]}]}";

static const char *const s_generic[] = {
    ("{\"id\": \"state/on\", \"datatype\": \"Bool\", \"access\": \"RW\", \"public\": true, \"default\": false, "
     "\"parse\": {\"fn\": \"zcl:attr\", \"ep\": 0, \"cl\": \"0x0006\", \"at\": \"0x0000\", \"eval\": \"Item.val = Attr.val\"}}"),
    "{\"id\": \"state/power\", \"datatype\": \"Int16\", \"access\": \"R\", \"public\": true, \"default\": 0}",
    "{\"id\": \"attr/swversion\", \"datatype\": \"String\", \"access\": \"R\", \"public\": true}",
    "{\"id\": \"state/x\", \"datatype\": \"String\", \"access\": \"R\", \"public\": true}",
    "{\"id\": \"state/buttonevent\", \"datatype\": \"UInt32\", \"access\": \"R\", \"public\": true}"
};

static const uint8_t s_nodeDesc[ZDP_CODEC_NODE_DESC_LEN] = { 0x01, 0x40, 0x8e, 0x89, 0x11, 0x4a, 0x94, 0x01, 0x00,
                                                         0x2a, 0x94, 0x01, 0x00 };
static const uint8_t s_oneEndpoint[] = { 0x01, 0x01 };
static const uint8_t s_basicOnly[] = { 0x0a, 0x01, 0x04, 0x01, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00 };

typedef struct FuzzFrame
{
    uint16_t clusterId;
    uint8_t length;
    uint8_t asdu[16];
} FuzzFrame;

static const FuzzFrame s_frames[] = {
    { 0x0006, 7, { 0x18, 0x01, 0x0a, 0x00, 0x00, 0x10, 0x01 } },
    { 0x0b04, 15, { 0x18, 0x02, 0x01, 0x0b, 0x05, 0x00, 0x29, 0x64, 0x00, 0x05, 0x05, 0x00, 0x21, 0x10, 0x00 } },
    { 0x0000, 13, { 0x18, 0x03, 0x01, 0x00, 0x40, 0x00, 0x42, 0x05, '1', '.', '2', '.', '3' } },
    { 0xfc00, 9, { 0x1d, 0x5f, 0x11, 0x04, 0x07, 0xaa, 0xbb, 0xcc, 0xdd } },
    { 0x0006, 3, { 0x11, 0x05, 0x02 } }
};

static Model s_model;
static Devices s_devices;
static ZigbeeApsDataRequest s_last;
static DdfIndex s_ddfIndex;
static DdfGeneric s_genericItems;
static Arena s_arena;
static cj_token s_tokens[512];
static DdfReader s_reader;
static DdfLoad s_ddfLoad;
ARENA_STORAGE(s_storage, 128 * 1024);
static int s_isLoaded;
static ModelItem s_madeItems[8];
static ModelStats s_madeStats;
static int s_isEventBad;

static void fuzzIndication(const ZigbeeApsDataIndication *aps)
{
    ApsdeIndication indication;

    Apsde_ReadIndication(aps, &indication);
    (void)Device_OnIndication(&s_devices, &indication, 0);
}

static DcStatus fuzzRequest(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;
    s_last = *request;
    return DC_OK;
}

static void fuzzEvent(void *context, const ModelEvent *event)
{
    const ModelDevice *device = event->device;

    (void)context;

    if (event->type != MODEL_EVENT_ITEM_SET && event->type != MODEL_EVENT_ITEM_CHANGED)
        return;

    if (!event->item || event->item < &s_model.items[0] || event->item >= &s_model.items[s_model.itemCount] ||
        !device || device->resourceCount == 0 ||
        event->item < &s_model.items[s_model.resources[device->firstResource].firstItem])
        s_isEventBad = 1;
}

static struct DcAtoms *s_atoms;             /* made once, with the DDF */

static void fuzzLoad(void)
{
    DdfCompileReport report;
    const DdfDevice *device = 0;
    uint32_t i;

    s_atoms = Fuzz_Atoms();
    DdfIndex_Init(&s_ddfIndex, s_atoms);
    DdfGeneric_Init(&s_genericItems, s_atoms);
    Arena_Init(&s_arena, s_storage, sizeof(s_storage));

    for (i = 0; i < sizeof(s_generic) / sizeof(s_generic[0]); i++)
        FUZZ_REQUIRE(DdfGeneric_AddFile(&s_genericItems, s_generic[i], (uint32_t)strlen(s_generic[i]), "generic/items/x.json",
                                        0, &s_arena, s_tokens, 512, &report) == DC_OK);

    FUZZ_REQUIRE(DdfIndex_AddFile(&s_ddfIndex, s_ddf, sizeof(s_ddf) - 1, "m/f.json", DDF_LOCATION_SYSTEM, s_tokens, 512) == DC_OK);
    DdfLoad_Init(&s_ddfLoad, &s_ddfIndex, &s_genericItems, &s_arena, &s_reader, 0, 0);
    FUZZ_REQUIRE(DdfLoad_CompileText(&s_ddfLoad, 0, s_ddf, sizeof(s_ddf) - 1, &device) == DC_OK);
    s_isLoaded = 1;
}

static void fuzzAnswerZdp(const uint8_t *body, uint32_t length)
{
    ZigbeeApsDataIndication indication;

    memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = FUZZ_PARSE_ADDRESS;
    indication.clusterId = (uint16_t)(s_last.clusterId | 0x8000);
    indication.asdu[0] = s_last.asdu[0];
    indication.asdu[2] = (uint8_t)FUZZ_PARSE_ADDRESS;
    indication.asdu[3] = (uint8_t)(FUZZ_PARSE_ADDRESS >> 8);
    memcpy(indication.asdu + 4, body, length);
    indication.asduLength = (uint16_t)(4 + length);
    fuzzIndication(&indication);
}

/* A fresh model with the device interviewed: manufacturer M, model F. */
static const ModelDevice *fuzzDevice(void)
{
    uint8_t basic[] = { 0x18, 0x00, 0x01, 0x04, 0x00, 0x00, 0x42, 0x01, 'M', 0x05, 0x00, 0x00, 0x42, 0x01, 'F' };
    ZigbeeApsDataIndication indication;
    ZigbeeDeviceAnnce joined;
    ModelSink sink;
    DeviceSink deviceSink;
    ApsdeSink apsdeSink;

    apsdeSink.dataRequest = fuzzRequest;
    apsdeSink.context = 0;
    deviceSink.event = 0;
    deviceSink.context = 0;
    sink.event = fuzzEvent;
    sink.context = 0;
    Model_Init(&s_model, &sink, s_atoms);
    Apsde_Init(&s_apsde, &apsdeSink);
    Device_Init(&s_devices, &s_model, &s_apsde, &deviceSink);
    Device_SetDdf(&s_devices, &s_ddfLoad, DDF_STATUS_DEFAULT);
    joined.ieee = FUZZ_PARSE_IEEE;
    joined.networkAddress = FUZZ_PARSE_ADDRESS;
    joined.capability = 0x8e;
    Device_OnDeviceAnnce(&s_devices, &joined, 0);
    fuzzAnswerZdp(s_nodeDesc, sizeof(s_nodeDesc));
    fuzzAnswerZdp(s_oneEndpoint, sizeof(s_oneEndpoint));
    fuzzAnswerZdp(s_basicOnly, sizeof(s_basicOnly));
    basic[1] = s_last.asdu[1];
    memset(&indication, 0, sizeof(indication));
    indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.srcAddress = FUZZ_PARSE_ADDRESS;
    indication.srcEndpoint = 0x01;
    indication.profileId = 0x0104;
    memcpy(indication.asdu, basic, sizeof(basic));
    indication.asduLength = sizeof(basic);
    fuzzIndication(&indication);
    return Model_DeviceOf(&s_model, FUZZ_PARSE_IEEE);
}

static void fuzzCheckItems(void)
{
    const ModelItem *item;
    uint32_t i;

    FUZZ_REQUIRE(s_model.resourceCount == 1 && s_model.itemCount == 5);

    for (i = 0; i < s_model.itemCount; i++)
    {
        item = &s_model.items[i];

        if (item->type == MODEL_ITEM_BOOL)
            FUZZ_REQUIRE(item->number == 0 || item->number == 1);

        if (item->type == MODEL_ITEM_STRING)
            FUZZ_REQUIRE(DC_TEXT_GET(item->text).length < MODEL_ITEM_TEXT_MAX &&
                         DC_TEXT_GET(item->text).text[DC_TEXT_GET(item->text).length] == '\0');

        /* a 32-bit int, as deCONZ v2's toInt keeps; state/power has no range in deCONZ v2's table */
        if (item->type == MODEL_ITEM_INTEGER)
            FUZZ_REQUIRE(item->number >= INT32_MIN && item->number <= INT32_MAX);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const uint16_t clusters[] = { 0x0006, 0x0b04, 0x0000, 0xfc00 };
    ZigbeeApsDataIndication indication;
    const ModelDevice *device;
    const FuzzFrame *frame;
    FuzzInput in;
    uint32_t edits;
    uint32_t frames;
    uint32_t i;
    uint32_t j;
    uint8_t pick;

    if (!s_isLoaded)
    {
        fuzzLoad();
        device = fuzzDevice();
        FUZZ_REQUIRE(device && device->resourceCount == 1 && s_model.itemCount <= 8);
        memcpy(s_madeItems, s_model.items, sizeof(s_madeItems));
        s_madeStats = s_model.stats;
    }

    memcpy(s_model.items, s_madeItems, sizeof(s_madeItems));
    s_model.stats = s_madeStats;
    device = Model_DeviceOf(&s_model, FUZZ_PARSE_IEEE);
    FUZZ_REQUIRE(device && device->resourceCount == 1);
    s_isEventBad = 0;
    Fuzz_Begin(&in, data, size);
    frames = 1 + Fuzz_Byte(&in) % 4;

    for (i = 0; i < frames; i++)
    {
        memset(&indication, 0, sizeof(indication));
        pick = Fuzz_Byte(&in);
        indication.srcAddrMode = ZIGBEE_ADDR_MODE_NWK;
        indication.srcAddress = FUZZ_PARSE_ADDRESS;
        indication.srcEndpoint = (uint8_t)(1 + (pick & 0x01));
        indication.profileId = 0x0104;
        indication.clusterId = clusters[(pick >> 1) % 4];

        if ((pick >> 3) % 4 != 0)
        {
            frame = &s_frames[(pick >> 5) % (sizeof(s_frames) / sizeof(s_frames[0]))];
            indication.clusterId = frame->clusterId;
            indication.asduLength = frame->length;
            memcpy(indication.asdu, frame->asdu, frame->length);
            edits = Fuzz_Byte(&in) % 4;

            for (j = 0; j < edits; j++)
                indication.asdu[Fuzz_Byte(&in) % frame->length] = Fuzz_Byte(&in);
        }
        else
        {
            indication.asduLength = (uint16_t)(Fuzz_Byte(&in) % 48);

            for (j = 0; j < indication.asduLength; j++)
                indication.asdu[j] = Fuzz_Byte(&in);
        }

        fuzzIndication(&indication);
        FUZZ_REQUIRE(s_devices.scratch.used == 0);
    }

    fuzzCheckItems();
    FUZZ_REQUIRE(!s_isEventBad);
    return 0;
}
