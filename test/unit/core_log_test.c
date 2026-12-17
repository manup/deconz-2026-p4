/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_log: the line each event makes, read without writing it: a sensor deleted alone,
   a device unreachable after DEVICE_UNREACHABLE_AFTER + 1 failed requests, a delete making none, a
   first poll, a refused request with its targets' statuses. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "core_log.h"

#define TEST_PLUG 0x00124B0001A2B3C4u

static Apsde s_apsde;
static struct
{
    Model model;
    Devices devices;
    DcLogLine line;
} s_test;

static void testNoModelEvent(void *context, const ModelEvent *event)
{
    (void)context;
    (void)event;
}

static void testNoDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;
    (void)event;
}

static DcStatus testNoRequest(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;
    (void)request;
    return DC_OK;
}

static const ModelDevice *testInit(void)
{
    ModelSink modelSink = { .event = testNoModelEvent, .context = 0 };
    ApsdeSink apsdeSink = { .dataRequest = testNoRequest, .context = 0 };
    DeviceSink deviceSink = { .event = testNoDeviceEvent, .context = 0 };
    ModelDbDevice kept;

    Dc_memset(&s_test, 0, sizeof(s_test));
    Model_Init(&s_test.model, &modelSink, Harness_Atoms());
    Apsde_Init(&s_apsde, &apsdeSink);
    Device_Init(&s_test.devices, &s_test.model, &s_apsde, &deviceSink);
    Dc_memset(&kept, 0, sizeof(kept));
    kept.ieee = TEST_PLUG;
    kept.networkAddress = 0x1234;
    Device_Restore(&s_test.devices, &kept, 1, 1000);
    return Model_DeviceOf(&s_test.model, TEST_PLUG);
}

static int testLineHas(const char *text)
{
    DcStr line = DcStr_Make(s_test.line.text, U_sstream_pos(&s_test.line.ss));
    uint32_t length = DcStr_Bounded(text, DC_LOG_TEXT_MAX).length;
    uint32_t i;

    for (i = 0; i + length <= line.length; i++)
    {
        if (Dc_memcmp(line.text + i, text, length) == 0)
            return 1;
    }

    return 0;
}

static void testModelEvents(void)
{
    const ModelDevice *plug = testInit();
    ModelResource resource;
    ModelEvent event;

    Dc_memset(&resource, 0, sizeof(resource));
    resource.restId = 7;
    Dc_memset(&event, 0, sizeof(event));
    event.device = plug;
    event.ieee = TEST_PLUG;
    event.resource = &resource;
    event.type = MODEL_EVENT_HIDDEN;
    CHECK(CoreLogLine_ModelEvent(&s_test.line, &s_test.devices, &event) &&
              testLineHas("sensor 7 of device 0x00124B0001A2B3C4 at 0x1234 deleted alone"),
          "a sensor deleted alone: its id and its device");

    event.type = MODEL_EVENT_UNREACHABLE;
    CHECK(CoreLogLine_ModelEvent(&s_test.line, &s_test.devices, &event) && s_test.line.level == DC_LOG_LEVEL_WARN &&
              testLineHas(" not reachable: 17 requests failed in a row"),
          "unreachable: a warning, the count DEVICE_UNREACHABLE_AFTER + 1");

    event.type = MODEL_EVENT_DELETED;
    CHECK(!CoreLogLine_ModelEvent(&s_test.line, &s_test.devices, &event),
          "a delete makes no line of its own: the delete's own line tells it");
}

static void testDeviceEvents(void)
{
    const ModelDevice *plug = testInit();
    DeviceChange request;
    DeviceEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.device = plug;
    event.type = DEVICE_EVENT_POLLED;
    CHECK(CoreLogLine_DeviceEvent(&s_test.line, &s_test.devices, &event) &&
              testLineHas(" polled for the first time in this run"),
          "a first poll");

    Dc_memset(&request, 0, sizeof(request));
    request.id = 12;
    request.stateChange.result = STATE_CHANGE_REFUSED;
    request.stateChange.targetCount = 2;
    request.stateChange.targets[1].status = 0x86;
    request.stateChange.writesSent = 1;
    event.type = DEVICE_EVENT_CHANGE_HANDLED;
    event.change = &request;
    CHECK(CoreLogLine_DeviceEvent(&s_test.line, &s_test.devices, &event) && s_test.line.level == DC_LOG_LEVEL_WARN &&
              testLineHas(" request 12 refused status 0x86, sends 0, writes 1, reads 0"),
          "a refused request: a warning, the status of the target that has one");
}

int main(void)
{
    testModelEvents();
    testDeviceEvents();
    return Harness_Finish("unit.core_log");
}
