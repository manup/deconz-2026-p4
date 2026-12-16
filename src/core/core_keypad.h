/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_KEYPAD_H
#define CORE_KEYPAD_H

/* Alarm system 1 and its keypads, as deCONZ v2 couples them: the system's panel status and the
   seconds left set as each keypad sensor's state/panel and state/seconds_remaining, and a keypad's
   IAS ACE Arm, Emergency, Fire and Panic commands handed to the alarm system and set as its
   state/action. Items are set with Device_SetItemNamed; no frame is sent. */

#include <stdint.h>
#include "device.h"
#include "alarm.h"

/* Sets state/panel to Alarm_PanelName of the system's panel status and state/seconds_remaining to
   Alarm_SecondsShown, on the sensor of every device of the alarm system flagged ALARM_FLAG_KEYPAD
   and not deleted; a keypad not in the model, or without those items, is skipped. */
void CoreKeypad_ShowPanel(Devices *devices, const AlarmSystem *alarm);

/* A keypad's Arm command: Alarm_KeypadArm when its code arrived whole, else answered
   ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE; the answer is returned and
   Alarm_ArmResponseName of it set as state/action of the keypad's sensors on endpoint. */
uint8_t CoreKeypad_Arm(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                       uint8_t mode, DcStr code, int isWhole, uint32_t nowMs);

/* A keypad's ZCL_CMD_IAS_ACE_EMERGENCY, _FIRE or _PANIC: "emergency", "fire" or "panic" set as
   state/action of its sensors on endpoint, then Alarm_Trigger with the keypad's IEEE address. Any
   other command does nothing. */
void CoreKeypad_Trigger(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                      uint8_t command, uint32_t nowMs);

#endif /* CORE_KEYPAD_H */
