/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_ALARMSYSTEMS_H
#define REST_ALARMSYSTEMS_H

/* /alarmsystems' objects as deCONZ v2's rest_alarmsystems.cpp writes them, from the alarm system
   (alarm.h), each map in a QMap's order of its keys; its code never among them. */

#include "alarm.h"
#include "json_write.h"

/* GET /alarmsystems/1: config, devices, name and state. */
void RestAlarmSystems_Write(const AlarmSystem *alarm, JsonWrite *out);

/* GET /alarmsystems: the system by its id. */
void RestAlarmSystems_List(const AlarmSystem *alarm, JsonWrite *out);

/* The changed event of a part (ALARM_PART_*) as deCONZ v2's pushEventToWebsocket writes it, every
   public item of that prefix: state, config, or attr's id and name. */
void RestAlarmSystems_Event(const AlarmSystem *alarm, uint8_t part, JsonWrite *out);

#endif /* REST_ALARMSYSTEMS_H */
