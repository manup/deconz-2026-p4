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

#include <stdint.h>
#include "device.h"
#include "alarm.h"

/* On each keypad sensor of the alarm system: state/panel its panel status, state/seconds_remaining
   the seconds it shows. */
void CoreKeypad_ShowPanel(Devices *devices, const AlarmSystem *alarm);

/* A keypad's IAS ACE Arm: Alarm_KeypadArm when its code arrived whole; the Arm Response's
   notification, its name set as state/action of the keypad's sensors on endpoint. */
uint8_t CoreKeypad_Arm(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                       uint8_t aceArmMode, DcStr code, int isCodeWhole, uint32_t nowMs);

/* A keypad's IAS ACE Emergency, Fire or Panic: its name set as state/action of the keypad's sensors
   on endpoint, and the alarm system triggered. */
void CoreKeypad_Trigger(Devices *devices, AlarmSystem *alarm, const ModelDevice *device, uint8_t endpoint,
                        uint8_t command, uint32_t nowMs);

#endif /* CORE_KEYPAD_H */
