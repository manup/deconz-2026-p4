/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_keypad: a keypad added to alarm system 1 (code "1234"), its ZHAAncillaryControl
   sensor with state/panel, state/seconds_remaining and state/action. */

#include "harness.h"
#include "harness_atoms.h"
#include "dc_mem.h"
#include "model_uid.h"
#include "zcl_spec.h"
#include "core_keypad.h"

#define TEST_KEYPAD 0x00124B0002C3D4E5u
#define TEST_ITEMS 3
#define TEST_TEXT_MAX 32

static Apsde s_apsde;
static Model s_model;
static Devices s_devices;
static AlarmSystem s_alarm;
static ModelItemDef s_defs[TEST_ITEMS];
static ModelItemSpec s_specs[TEST_ITEMS];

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

/* a code's hash as the suite makes it: "H:" and the code */
static uint32_t testHash(void *context, DcStr code, char *out, uint32_t cap)
{
    (void)context;

    if (code.length + 2 > cap)
        return 0;

    out[0] = 'H';
    out[1] = ':';
    Dc_memcpy(out + 2, code.text, code.length);
    return code.length + 2;
}

static int testVerify(void *context, DcStr hash, DcStr code)
{
    (void)context;
    return hash.length == code.length + 2 && Dc_memcmp(hash.text + 2, code.text, code.length) == 0;
}

static void testSpec(uint32_t index, const char *name, const char *datatype)
{
    DcAtom atom = 0;

    (void)DcAtoms_Add(Harness_Atoms(), DcStr_Bounded(name, 40), &atom);
    ModelItem_Define(&s_defs[index], atom, datatype);
    s_specs[index].def = Model_DefineItem(&s_model, &s_defs[index]);
    s_specs[index].isPublic = 1;
    s_specs[index].refreshS = -1;
}

/* the keypad's sensor's item of name as text, "" when not set */
static const char *testText(const char *name)
{
    static char text[TEST_TEXT_MAX];
    const ModelDevice *keypad = Model_DeviceOf(&s_model, TEST_KEYPAD);
    const ModelItem *item = 0;
    uint32_t length = 0;

    if (keypad)
        item = Model_ItemOf(&s_model, keypad, 0, name);

    if (item && item->isSet)
        length = ModelItem_Text(item, text, sizeof(text) - 1);

    text[length] = '\0';
    return text;
}

static const ModelDevice *testInit(void)
{
    char uniqueId[MODEL_UID_MAX];
    ModelSink modelSink;
    DeviceSink deviceSink;
    ApsdeSink apsdeSink;
    AlarmSink alarmSink;
    ModelResourceSpec resource;
    ModelGroupList first;
    ModelDevice *keypad;
    DcAtom type = 0;

    modelSink.event = testNoModelEvent;
    modelSink.context = 0;
    Model_Init(&s_model, &modelSink, Harness_Atoms());
    apsdeSink.dataRequest = testNoRequest;
    apsdeSink.context = 0;
    Apsde_Init(&s_apsde, &apsdeSink);
    deviceSink.event = testNoDeviceEvent;
    deviceSink.context = 0;
    Device_Init(&s_devices, &s_model, &s_apsde, &deviceSink);
    Dc_memset(s_specs, 0, sizeof(s_specs));
    testSpec(0, "state/panel", "String");
    testSpec(1, "state/seconds_remaining", "UInt8");
    testSpec(2, "state/action", "String");
    (void)DcAtoms_Add(Harness_Atoms(), DC_STR("ZHAAncillaryControl"), &type);
    Dc_memset(&resource, 0, sizeof(resource));
    resource.type = type;
    resource.endpoint = 0x01;
    resource.hasCluster = 1;
    resource.cluster = ZCL_CLUSTER_IAS_ACE;
    resource.itemCount = TEST_ITEMS;
    resource.items = s_specs;
    keypad = Model_Add(&s_model, TEST_KEYPAD);
    CHECK(keypad && Model_MakeResources(&s_model, keypad, &resource, 1, 0, 1000, &first), "the keypad's sensor made");

    Dc_memset(&alarmSink, 0, sizeof(alarmSink));
    alarmSink.hash = testHash;
    alarmSink.verify = testVerify;
    Alarm_Init(&s_alarm, &alarmSink);
    Alarm_Start(&s_alarm, ALARM_START_NEW, 1000);
    CHECK(Alarm_SetCode(&s_alarm, DC_STR("1234")) == ALARM_REFUSED_NONE, "the alarm system's code set");
    ModelUid_SubDevice(TEST_KEYPAD, 0x01, 1, ZCL_CLUSTER_IAS_ACE, uniqueId);
    CHECK(Alarm_PutDevice(&s_alarm, DcStr_Bounded(uniqueId, sizeof(uniqueId)), TEST_KEYPAD, ALARM_FLAG_KEYPAD) ==
              ALARM_REFUSED_NONE,
          "the keypad added to alarm system 1");
    return keypad;
}

static ModelValue testTextValue(const char *text)
{
    ModelValue value;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = DcStr_Bounded(text, 16);
    return value;
}

int main(void)
{
    const ModelDevice *keypad = testInit();
    ModelValue marker;
    uint8_t answer;

    if (!keypad)
        return Harness_Finish("unit.core_keypad");

    CoreKeypad_ShowPanel(&s_devices, &s_alarm);
    CHECK(Dc_streq(testText("state/panel"), "disarmed") && Dc_streq(testText("state/seconds_remaining"), "0"),
          "CoreKeypad_ShowPanel sets state/panel \"disarmed\" and state/seconds_remaining 0");
    CHECK(CoreKeypad_Arm(&s_devices, &s_alarm, keypad, 0x01, ZCL_IAS_ACE_ARM_MODE_ARM_ALL_ZONES, DC_STR("12"), 0, 2000) ==
              ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE,
          "an Arm whose code arrived cut is answered as an invalid code");
    CHECK(DcStr_EqualText(Alarm_ArmResponseName(ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE),
                          testText("state/action")),
          "and that answer's name set as state/action");
    answer = CoreKeypad_Arm(&s_devices, &s_alarm, keypad, 0x01, ZCL_IAS_ACE_ARM_MODE_ARM_ALL_ZONES, DC_STR("1234"), 1, 2000);
    CHECK(answer != ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE &&
              DcStr_EqualText(Alarm_ArmResponseName(answer), testText("state/action")),
          "an Arm with the system's code goes to Alarm_KeypadArm; its answer's name set as state/action");
    CoreKeypad_ShowPanel(&s_devices, &s_alarm);
    CHECK(!Dc_streq(testText("state/panel"), "disarmed"), "CoreKeypad_ShowPanel then shows the armed panel status");
    CoreKeypad_Trigger(&s_devices, &s_alarm, keypad, 0x01, ZCL_CMD_IAS_ACE_EMERGENCY, 3000);
    CHECK(Dc_streq(testText("state/action"), "emergency"), "Emergency sets state/action \"emergency\"");
    CoreKeypad_Trigger(&s_devices, &s_alarm, keypad, 0x01, ZCL_CMD_IAS_ACE_PANIC, 3000);
    CHECK(Dc_streq(testText("state/action"), "panic"), "Panic sets state/action \"panic\"");
    CoreKeypad_Trigger(&s_devices, &s_alarm, keypad, 0x01, ZCL_CMD_IAS_ACE_FIRE, 3000);
    CHECK(Dc_streq(testText("state/action"), "fire"), "Fire sets state/action \"fire\"");
    CoreKeypad_Trigger(&s_devices, &s_alarm, keypad, 0x01, ZCL_CMD_IAS_ACE_BYPASS, 3000);
    CHECK(Dc_streq(testText("state/action"), "fire"), "Bypass, none of the three: state/action unchanged");
    CoreKeypad_Trigger(&s_devices, &s_alarm, keypad, 0x02, ZCL_CMD_IAS_ACE_PANIC, 3000);
    CHECK(Dc_streq(testText("state/action"), "fire"), "Panic from an endpoint with no sensor: state/action unchanged");
    CHECK(CoreKeypad_Arm(&s_devices, &s_alarm, keypad, 0x01, ZCL_IAS_ACE_ARM_MODE_MAX + 1, DC_STR("1234"), 1, 4000) ==
              ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM,
          "an arm mode the Cluster Library does not name: not ready");
    CHECK(Alarm_RemoveDevice(&s_alarm, TEST_KEYPAD) &&
              CoreKeypad_Arm(&s_devices, &s_alarm, keypad, 0x01, ZCL_IAS_ACE_ARM_MODE_DISARM, DC_STR("1234"), 1, 4000) ==
                  ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM,
          "a keypad no longer in the alarm system: not ready");
    marker = testTextValue("removed");
    (void)Device_SetItemNamed(&s_devices, TEST_KEYPAD, 0, "state/panel", &marker);
    CoreKeypad_ShowPanel(&s_devices, &s_alarm);
    CHECK(Dc_streq(testText("state/panel"), "removed"), "a removed keypad's state/panel no longer set");
    return Harness_Finish("unit.core_keypad");
}
