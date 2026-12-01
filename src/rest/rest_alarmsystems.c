/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "rest_alarmsystems.h"

/* the config's members: the armed delays, armmode and configured, then the disarmed delays */
static void restAlarmConfig(const AlarmSystem *alarm, JsonWrite *out)
{
    uint32_t i;

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < ALARM_DELAY_COUNT; i++)
    {
        if (i == ALARM_DELAY_DISARMED_ENTRY)
        {
            JsonWrite_Key(out, DC_STR("armmode"));
            JsonWrite_String(out, DcStr_Bounded(Alarm_ModeName((AlarmMode)alarm->mode), 16));
            JsonWrite_Key(out, DC_STR("configured"));
            JsonWrite_Bool(out, alarm->hasCode);
        }

        JsonWrite_Key(out, DcStr_Bounded(Alarm_DelayName((AlarmDelay)i), 32));
        JsonWrite_UInt(out, alarm->delays[i]);
    }

    JsonWrite_ObjectEnd(out);
}

static void restAlarmState(const AlarmSystem *alarm, uint8_t seconds, JsonWrite *out)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("armstate"));
    JsonWrite_String(out, DcStr_Bounded(Alarm_PanelName(Alarm_Panel(alarm)), 16));
    JsonWrite_Key(out, DC_STR("seconds_remaining"));
    JsonWrite_UInt(out, seconds);
    JsonWrite_ObjectEnd(out);
}

/* the devices by their uniqueids' order, each its arm mask */
static void restAlarmDevices(const AlarmSystem *alarm, JsonWrite *out)
{
    const AlarmDevice *device;
    const AlarmDevice *last = 0;
    const AlarmDevice *next;
    char mask[4];
    uint32_t i;

    JsonWrite_ObjectBegin(out);

    for (;;)
    {
        next = 0;

        for (i = 0; i < ALARM_DEVICES_MAX; i++)
        {
            device = &alarm->devices[i];

            if (device->ieee == 0 || device->isDeleted)
                continue;

            if (last && DcStr_Compare(DcStr_Make(device->uniqueId, device->uniqueIdLength),
                                      DcStr_Make(last->uniqueId, last->uniqueIdLength)) <= 0)
                continue;

            if (!next || DcStr_Compare(DcStr_Make(device->uniqueId, device->uniqueIdLength),
                                       DcStr_Make(next->uniqueId, next->uniqueIdLength)) < 0)
                next = device;
        }

        if (!next)
            break;

        JsonWrite_Key(out, DcStr_Make(next->uniqueId, next->uniqueIdLength));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("armmask"));
        JsonWrite_String(out, DcStr_Bounded(Alarm_ArmMask(next->flags, mask), 4));
        JsonWrite_ObjectEnd(out);
        last = next;
    }

    JsonWrite_ObjectEnd(out);
}

void RestAlarmSystems_Write(const AlarmSystem *alarm, JsonWrite *out)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("config"));
    restAlarmConfig(alarm, out);
    JsonWrite_Key(out, DC_STR("devices"));
    restAlarmDevices(alarm, out);
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, Alarm_Name(alarm));
    JsonWrite_Key(out, DC_STR("state"));
    restAlarmState(alarm, Alarm_SecondsShown(alarm), out);
    JsonWrite_ObjectEnd(out);
}

void RestAlarmSystems_List(const AlarmSystem *alarm, JsonWrite *out)
{
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("1"));
    RestAlarmSystems_Write(alarm, out);
    JsonWrite_ObjectEnd(out);
}

void RestAlarmSystems_Event(const AlarmSystem *alarm, uint8_t part, JsonWrite *out)
{
    /* deCONZ v2's keys in a QMap's order: attr, config, e, id, r, state, t */
    JsonWrite_ObjectBegin(out);

    if (part == ALARM_PART_ATTR)
    {
        JsonWrite_Key(out, DC_STR("attr"));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("id"));
        JsonWrite_String(out, DC_STR("1"));
        JsonWrite_Key(out, DC_STR("name"));
        JsonWrite_String(out, Alarm_Name(alarm));
        JsonWrite_ObjectEnd(out);
    }

    if (part == ALARM_PART_CONFIG)
    {
        JsonWrite_Key(out, DC_STR("config"));
        restAlarmConfig(alarm, out);
    }

    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("changed"));
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DC_STR("1"));
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DC_STR("alarmsystems"));

    /* the item as it is, as deCONZ v2's event writes state/seconds_remaining */
    if (part == ALARM_PART_STATE)
    {
        JsonWrite_Key(out, DC_STR("state"));
        restAlarmState(alarm, alarm->secondsRemaining, out);
    }

    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_ObjectEnd(out);
}
