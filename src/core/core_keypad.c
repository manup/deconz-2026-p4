/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_keypad.h"
#include "dc_mem.h"
#include "zcl_spec.h"

/* a bound on the names set as text: Alarm_PanelName's, Alarm_ArmResponseName's and the alarm
   commands', the longest "already_disarmed" */
#define CORE_KEYPAD_NAME_MAX 24

static ModelValue coreKeypadText(const char *text)
{
    ModelValue value;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = DcStr_Bounded(text, CORE_KEYPAD_NAME_MAX);
    return value;
}

void CoreKeypad_ShowPanel(Devices *devices, const AlarmSystem *alarm)
{
    const Model *model = devices->model;
    const AlarmDevice *keypad;
    ModelRestObject object;
    ModelValue panel = coreKeypadText(Alarm_PanelName(Alarm_Panel(alarm)));
    ModelValue seconds;
    uint16_t id;
    uint32_t i;

    Dc_memset(&seconds, 0, sizeof(seconds));
    seconds.kind = MODEL_VALUE_NUMBER;
    seconds.number = Alarm_SecondsShown(alarm);

    for (i = 0; i < ALARM_DEVICES_MAX; i++)
    {
        keypad = &alarm->devices[i];

        if (keypad->ieee == 0 || keypad->isDeleted || (keypad->flags & ALARM_FLAG_KEYPAD) == 0)
            continue;

        id = Model_RestIdOf(model, MODEL_REST_KIND_SENSORS, DcStr_Make(keypad->uniqueId, keypad->uniqueIdLength));

        if (id == 0 || !Model_SensorOf(model, id, &object) || !object.device)
            continue;

        (void)Device_SetItemNamed(devices, object.device->ieee, object.resource, "state/panel", &panel);
        (void)Device_SetItemNamed(devices, object.device->ieee, object.resource, "state/seconds_remaining", &seconds);
    }
}

/* text set as state/action of each of the device's sensors on endpoint */
static void coreKeypadAction(Devices *devices, const ModelDevice *device, uint8_t endpoint, const char *text)
{
    const ModelResource *resource;
    ModelValue value = coreKeypadText(text);
    uint32_t i;

    for (i = 0; i < device->resourceCount && device->firstResource + i < MODEL_RESOURCE_MAX; i++)
    {
        resource = &devices->model->resources[device->firstResource + i];

        if (resource->endpoint == endpoint && !resource->isLight)
            (void)Device_SetItemNamed(devices, device->ieee, i, "state/action", &value);
    }
}

uint8_t CoreKeypad_Arm(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                       uint8_t mode, DcStr code, int isWhole, uint32_t nowMs)
{
    uint8_t answer = ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE;

    if (isWhole)
        answer = Alarm_KeypadArm(alarm, device->ieee, (AlarmMode)mode, code, nowMs);

    coreKeypadAction(devices, device, endpoint, Alarm_ArmResponseName(answer));
    return answer;
}

void CoreKeypad_Trigger(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                      uint8_t command, uint32_t nowMs)
{
    const char *name;

    if (command == ZCL_CMD_IAS_ACE_EMERGENCY)
        name = "emergency";
    else if (command == ZCL_CMD_IAS_ACE_FIRE)
        name = "fire";
    else if (command == ZCL_CMD_IAS_ACE_PANIC)
        name = "panic";
    else
        return;

    coreKeypadAction(devices, device, endpoint, name);
    Alarm_Trigger(alarm, device->ieee, nowMs);
}
