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

static ModelValue coreKeypadText(DcStr text)
{
    ModelValue value;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = text;
    return value;
}

static void coreKeypadShowPanelOn(Devices *devices, const AlarmDevice *keypad, const ModelValue *panel,
                                  const ModelValue *seconds)
{
    const Model *model = devices->model;
    ModelRestObject object;
    uint16_t id = Model_RestIdOf(model, MODEL_REST_KIND_SENSORS, DcStr_Make(keypad->uniqueId, keypad->uniqueIdLength));

    if (id == 0)
        return;

    if (!Model_SensorOf(model, id, &object) || !object.device)
        return;

    (void)Device_SetItemNamed(devices, object.device->ieee, object.resource, "state/panel", panel);
    (void)Device_SetItemNamed(devices, object.device->ieee, object.resource, "state/seconds_remaining", seconds);
}

void CoreKeypad_ShowPanel(Devices *devices, const AlarmSystem *alarm)
{
    ModelValue panel = coreKeypadText(Alarm_PanelName(Alarm_Panel(alarm)));
    const AlarmDevice *keypad;
    ModelValue seconds;
    uint32_t at = 0;

    Dc_memset(&seconds, 0, sizeof(seconds));
    seconds.kind = MODEL_VALUE_NUMBER;
    seconds.number = Alarm_SecondsShown(alarm);
    keypad = Alarm_NextKeypad(alarm, &at);

    while (keypad)
    {
        coreKeypadShowPanelOn(devices, keypad, &panel, &seconds);
        keypad = Alarm_NextKeypad(alarm, &at);
    }
}

static void coreKeypadSetAction(Devices *devices, const ModelDevice *device, uint8_t endpoint, DcStr action)
{
    const ModelResource *resource;
    ModelValue value = coreKeypadText(action);
    uint32_t i;

    for (i = 0; i < device->resourceCount; i++)
    {
        resource = &devices->model->resources[device->firstResource + i];

        if (resource->endpoint == endpoint && !resource->isLight)
            (void)Device_SetItemNamed(devices, device->ieee, i, "state/action", &value);
    }
}

static uint8_t coreKeypadArmNotification(AlarmSystem *alarm, const ModelDevice *device, uint8_t aceArmMode, DcStr code,
                                         int isCodeWhole, uint32_t nowMs)
{
    AlarmMode mode;

    if (!isCodeWhole)
        return ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE;

    if (!Alarm_ModeOfAceArmMode(aceArmMode, &mode))
        return ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM;

    return Alarm_KeypadArm(alarm, device->ieee, mode, code, nowMs);
}

uint8_t CoreKeypad_Arm(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                       uint8_t aceArmMode, DcStr code, int isCodeWhole, uint32_t nowMs)
{
    uint8_t notification = coreKeypadArmNotification(alarm, device, aceArmMode, code, isCodeWhole, nowMs);

    coreKeypadSetAction(devices, device, endpoint, Alarm_ArmResponseName(notification));
    return notification;
}

void CoreKeypad_Trigger(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                        uint8_t command, uint32_t nowMs)
{
    DcStr action;

    switch (command)
    {
    case ZCL_CMD_IAS_ACE_EMERGENCY:
        action = DC_STR("emergency");
        break;
    case ZCL_CMD_IAS_ACE_FIRE:
        action = DC_STR("fire");
        break;
    case ZCL_CMD_IAS_ACE_PANIC:
        action = DC_STR("panic");
        break;
    default:
        return;
    }

    coreKeypadSetAction(devices, device, endpoint, action);
    Alarm_Trigger(alarm, device->ieee, nowMs);
}
