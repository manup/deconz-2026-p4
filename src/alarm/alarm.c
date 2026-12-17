/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_deadline.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "zcl_spec.h"
#include "alarm.h"
#include "model_uid.h"

/* The items kept as alarm_systems_ritems rows, a bit each of itemsDue: the name, the mode, then
   the delays in AlarmDelay's order. */
#define ALARM_ITEM_NAME 0u
#define ALARM_ITEM_MODE 1u
#define ALARM_ITEM_DELAY 2u
#define ALARM_ITEM_COUNT (ALARM_ITEM_DELAY + ALARM_DELAY_COUNT)
#define ALARM_DELAY_ARMED_DEFAULT 120

static const char *const s_delayNames[ALARM_DELAY_COUNT] = {
    "armed_away_entry_delay", "armed_away_exit_delay", "armed_away_trigger_duration",
    "armed_night_entry_delay", "armed_night_exit_delay", "armed_night_trigger_duration",
    "armed_stay_entry_delay", "armed_stay_exit_delay", "armed_stay_trigger_duration",
    "disarmed_entry_delay", "disarmed_exit_delay",
};

static const char *const s_modeNames[ALARM_MODE_COUNT] = { "disarmed", "armed_stay", "armed_night", "armed_away" };

/* IAS ACE's panel statuses by their value, as state/armstate writes them */
static const DcStr s_panelNames[] = { DC_STR_INIT("disarmed"),     DC_STR_INIT("armed_stay"),
                                      DC_STR_INIT("armed_night"),  DC_STR_INIT("armed_away"),
                                      DC_STR_INIT("exit_delay"),   DC_STR_INIT("entry_delay"),
                                      DC_STR_INIT("not_ready"),    DC_STR_INIT("in_alarm"),
                                      DC_STR_INIT("arming_stay"),  DC_STR_INIT("arming_night"),
                                      DC_STR_INIT("arming_away") };

/* each mode's delays, by AlarmMode */
static const uint8_t s_exitDelay[ALARM_MODE_COUNT] = { ALARM_DELAY_DISARMED_EXIT, ALARM_DELAY_ARMED_STAY_EXIT,
                                                       ALARM_DELAY_ARMED_NIGHT_EXIT, ALARM_DELAY_ARMED_AWAY_EXIT };
static const uint8_t s_entryDelay[ALARM_MODE_COUNT] = { ALARM_DELAY_DISARMED_ENTRY, ALARM_DELAY_ARMED_STAY_ENTRY,
                                                        ALARM_DELAY_ARMED_NIGHT_ENTRY, ALARM_DELAY_ARMED_AWAY_ENTRY };
static const uint8_t s_triggerDuration[ALARM_MODE_COUNT] = { ALARM_DELAY_COUNT, ALARM_DELAY_ARMED_STAY_TRIGGER,
                                                             ALARM_DELAY_ARMED_NIGHT_TRIGGER,
                                                             ALARM_DELAY_ARMED_AWAY_TRIGGER };
static const uint32_t s_modeFlag[ALARM_MODE_COUNT] = { 0, ALARM_FLAG_ARMED_STAY, ALARM_FLAG_ARMED_NIGHT,
                                                       ALARM_FLAG_ARMED_AWAY };

void Alarm_Init(AlarmSystem *alarm, const AlarmSink *sink)
{
    uint32_t i;

    Dc_memset(alarm, 0, sizeof(*alarm));
    alarm->sink = *sink;
    (void)DC_TEXT_SET(alarm->name, DC_STR(""));

    for (i = 0; i < ALARM_DELAY_DISARMED_ENTRY; i++)
        alarm->delays[i] = ALARM_DELAY_ARMED_DEFAULT;
}

static void alarmChanged(AlarmSystem *alarm, uint8_t parts)
{
    if (alarm->sink.changed)
        alarm->sink.changed(alarm->sink.context, parts);
}

/* a decimal of 0 to max, as deCONZ v2's strtol reads a row's; 0 for any other */
static int alarmNumber(DcStr text, uint32_t max, uint32_t *out)
{
    uint32_t value = 0;
    uint32_t i;

    if (text.length == 0 || text.length > 10)
        return 0;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9')
            return 0;

        value = value * 10u + (uint32_t)(text.text[i] - '0');
    }

    if (value > max)
        return 0;

    *out = value;
    return 1;
}

static int alarmRestoreItem(AlarmSystem *alarm, DcStr suffix, DcStr value)
{
    uint32_t number;
    uint32_t i;

    if (DcStr_EqualText(suffix, "attr/name"))
        return value.length > 0 && value.length <= ALARM_NAME_BYTES && DC_TEXT_SET(alarm->name, value) == DC_OK;

    if (DcStr_EqualText(suffix, "config/armmode"))
    {
        for (i = 0; i < ALARM_MODE_COUNT; i++)
        {
            if (DcStr_EqualText(value, s_modeNames[i]))
            {
                alarm->mode = (uint8_t)i;
                return 1;
            }
        }

        return 0;
    }

    if (!DcStr_StartsWith(suffix, DC_STR("config/")) || !alarmNumber(value, 255, &number))
        return 0;

    for (i = 0; i < ALARM_DELAY_COUNT; i++)
    {
        if (DcStr_EqualText(DcStr_Make(suffix.text + 7, suffix.length - 7), s_delayNames[i]))
        {
            alarm->delays[i] = (uint8_t)number;
            return 1;
        }
    }

    return 0;
}

int Alarm_RestoreItem(AlarmSystem *alarm, DcStr suffix, DcStr value)
{
    if (alarmRestoreItem(alarm, suffix, value))
        return 1;

    alarm->stats.unreadable++;
    return 0;
}

int Alarm_RestoreCode(AlarmSystem *alarm, DcStr hash)
{
    if (hash.length == 0 || hash.length > ALARM_HASH_MAX)
        return 0;

    Dc_memcpy(alarm->hash, hash.text, hash.length);
    alarm->hash[hash.length] = '\0';
    alarm->hashLength = hash.length;
    alarm->hasCode = 1;
    return 1;
}

static AlarmDevice *alarmDeviceOf(AlarmSystem *alarm, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; ieee != 0 && i < ALARM_DEVICES_MAX; i++)
    {
        if (alarm->devices[i].ieee == ieee && !alarm->devices[i].isDeleted)
            return &alarm->devices[i];
    }

    return 0;
}

static AlarmDevice *alarmDeviceFree(AlarmSystem *alarm)
{
    uint32_t i;

    for (i = 0; i < ALARM_DEVICES_MAX; i++)
    {
        if (alarm->devices[i].ieee == 0)
            return &alarm->devices[i];
    }

    return 0;
}

static AlarmRefusal alarmDeviceAdd(AlarmSystem *alarm, DcStr uniqueId, uint64_t ieee, uint32_t flags,
                                   int isSaveDue)
{
    AlarmDevice *device = alarmDeviceOf(alarm, ieee);

    if (device)
    {
        if (device->flags != flags)
            device->isSaveDue = (uint8_t)isSaveDue;

        device->flags = flags;
        return ALARM_REFUSED_NONE;
    }

    if (uniqueId.length > ALARM_UNIQUEID_MAX)
        return ALARM_REFUSED_TOO_LONG;

    device = alarmDeviceFree(alarm);

    if (!device)
    {
        alarm->stats.full++;
        return ALARM_REFUSED_FULL;
    }

    Dc_memset(device, 0, sizeof(*device));
    device->ieee = ieee;
    device->flags = flags;
    device->uniqueIdLength = (uint8_t)uniqueId.length;
    Dc_memcpy(device->uniqueId, uniqueId.text, uniqueId.length);
    device->isSaveDue = (uint8_t)isSaveDue;
    return ALARM_REFUSED_NONE;
}

int Alarm_RestoreDevice(AlarmSystem *alarm, DcStr uniqueId, uint64_t ieee, uint32_t flags)
{
    if (ieee != 0 && alarmDeviceAdd(alarm, uniqueId, ieee, flags, 0) == ALARM_REFUSED_NONE)
        return 1;

    alarm->stats.unreadable++;
    return 0;
}

/* the mode's delays taken, as deCONZ v2 takes them, only when the mode is set */
static void alarmTakeDelays(AlarmSystem *alarm)
{
    uint8_t mode = alarm->mode % ALARM_MODE_COUNT;

    alarm->exitS = alarm->delays[s_exitDelay[mode]];
    alarm->entryS = alarm->delays[s_entryDelay[mode]];
    alarm->triggerS = 0;

    if (mode != ALARM_MODE_DISARMED)
        alarm->triggerS = alarm->delays[s_triggerDuration[mode]];
}

static uint32_t alarmRestoreDbRows(AlarmSystem *alarm, const ModelDbAlarm *loaded)
{
    uint32_t unrestored = loaded->dropped;
    DcStr uniqueId;
    uint64_t ieee;
    uint32_t i;

    for (i = 0; i < loaded->itemCount; i++)
    {
        if (!Alarm_RestoreItem(alarm, DcStr_Bounded(loaded->items[i].suffix, sizeof(loaded->items[i].suffix)),
                               DcStr_Make(loaded->items[i].value, loaded->items[i].valueLength)))
            unrestored++;
    }

    for (i = 0; i < loaded->deviceCount; i++)
    {
        uniqueId = DcStr_Bounded(loaded->devices[i].uniqueId, sizeof(loaded->devices[i].uniqueId));

        if (ModelUid_DeviceOf(uniqueId, &ieee) != DC_OK)
            unrestored++;
        else if (!Alarm_RestoreDevice(alarm, uniqueId, ieee, loaded->devices[i].flags))
            unrestored++;
    }

    if (loaded->codeLength == 0)
        return unrestored;

    if (!Alarm_RestoreCode(alarm, DcStr_Make(loaded->code, loaded->codeLength)))
        unrestored++;

    return unrestored;
}

AlarmStart Alarm_RestoreDb(AlarmSystem *alarm, const ModelDbAlarm *loaded, uint32_t *notRestored)
{
    *notRestored = alarmRestoreDbRows(alarm, loaded);

    if (loaded->itemCount > 0)
        return ALARM_START_FROM_DB;

    return ALARM_START_NEW;
}

void Alarm_Start(AlarmSystem *alarm, AlarmStart start, uint32_t nowMs)
{
    alarm->phase = ALARM_PHASE_DISARMED;

    if (alarm->mode != ALARM_MODE_DISARMED)
        alarm->phase = ALARM_PHASE_ARMED;

    alarm->phaseAtMs = nowMs;
    alarm->isStarted = 1;
    alarm->hasNoDb = start == ALARM_START_NO_DB;
    alarmTakeDelays(alarm);

    if (start == ALARM_START_FROM_DB)
        return;

    (void)DC_TEXT_SET(alarm->name, DC_STR("default"));

    if (start == ALARM_START_NO_DB)
        return;

    alarm->isRowDue = 1;
    alarm->itemsDue |= 1u << ALARM_ITEM_NAME;
}

uint8_t Alarm_Panel(const AlarmSystem *alarm)
{
    /* armed and arming, IAS ACE's statuses in the arm modes' order */
    switch (alarm->phase)
    {
    case ALARM_PHASE_EXIT_DELAY:
        return ZCL_IAS_ACE_PANEL_STATUS_EXIT_DELAY;

    case ALARM_PHASE_ARMING:
        return (uint8_t)(ZCL_IAS_ACE_PANEL_STATUS_ARMING_STAY + alarm->mode - ALARM_MODE_ARMED_STAY);

    case ALARM_PHASE_ARMED:
        return alarm->mode;

    case ALARM_PHASE_ENTRY_DELAY:
        return ZCL_IAS_ACE_PANEL_STATUS_ENTRY_DELAY;

    case ALARM_PHASE_IN_ALARM:
        return ZCL_IAS_ACE_PANEL_STATUS_IN_ALARM;

    default:
        return ZCL_IAS_ACE_PANEL_STATUS_DISARMED;
    }
}

DcStr Alarm_PanelName(uint8_t panel)
{
    if (panel < sizeof(s_panelNames) / sizeof(s_panelNames[0]))
        return s_panelNames[panel];

    return s_panelNames[ZCL_IAS_ACE_PANEL_STATUS_NOT_READY_TO_ARM];
}

const char *Alarm_ModeName(AlarmMode mode)
{
    return s_modeNames[mode % ALARM_MODE_COUNT];
}

uint8_t Alarm_SecondsShown(const AlarmSystem *alarm)
{
    if (alarm->phase == ALARM_PHASE_EXIT_DELAY || alarm->phase == ALARM_PHASE_ENTRY_DELAY)
        return alarm->secondsRemaining;

    return 0;
}

const char *Alarm_DelayName(AlarmDelay delay)
{
    return s_delayNames[delay];
}

DcStr Alarm_Name(const AlarmSystem *alarm)
{
    return DC_TEXT_GET(alarm->name);
}

int Alarm_SetName(AlarmSystem *alarm, DcStr name)
{
    if (name.length == 0 || name.length > ALARM_NAME_BYTES || DcStr_Utf16Length(name) > ALARM_NAME_MAX)
        return 0;

    if (DcStr_Equal(name, Alarm_Name(alarm)))
        return 1;

    (void)DC_TEXT_SET(alarm->name, name);
    alarm->itemsDue |= 1u << ALARM_ITEM_NAME;
    alarmChanged(alarm, ALARM_PART_ATTR);
    return 1;
}

void Alarm_SetDelay(AlarmSystem *alarm, AlarmDelay delay, uint8_t seconds)
{
    if (alarm->delays[delay] == seconds)
        return;

    alarm->delays[delay] = seconds;
    alarm->itemsDue |= 1u << (ALARM_ITEM_DELAY + (uint32_t)delay);
    alarmChanged(alarm, ALARM_PART_CONFIG);
}

AlarmRefusal Alarm_SetCode(AlarmSystem *alarm, DcStr code)
{
    char hash[ALARM_HASH_MAX + 1];
    uint32_t length = 0;
    int hadCode = alarm->hasCode;

    if (alarm->sink.hash)
        length = alarm->sink.hash(alarm->sink.context, code, hash, sizeof(hash));

    if (length == 0 || length > ALARM_HASH_MAX)
        return ALARM_REFUSED_NO_HASH;

    (void)Alarm_RestoreCode(alarm, DcStr_Make(hash, length));
    Dc_memset(hash, 0, sizeof(hash));
    alarm->isCodeDue = 1;

    if (!hadCode)
        alarmChanged(alarm, ALARM_PART_CONFIG);

    return ALARM_REFUSED_NONE;
}

int Alarm_IsCode(const AlarmSystem *alarm, DcStr code)
{
    if (!alarm->hasCode || code.length == 0 || !alarm->sink.verify)
        return 0;

    return alarm->sink.verify(alarm->sink.context, DcStr_Make(alarm->hash, alarm->hashLength), code);
}

/* a phase of a timer begun at nowMs, seconds remaining its delay */
static void alarmBegin(AlarmSystem *alarm, AlarmPhase phase, uint8_t seconds, uint32_t nowMs)
{
    alarm->phase = (uint8_t)phase;
    alarm->secondsRemaining = seconds;
    alarm->phaseAtMs = nowMs;
    alarm->ticks = 0;
}

/* the mode set, its code checked: its delays taken and its exit delay begun; the mode it has
   changes nothing */
static void alarmSetMode(AlarmSystem *alarm, AlarmMode mode, uint32_t nowMs)
{
    if (mode == alarm->mode)
        return;

    alarm->mode = (uint8_t)mode;
    alarm->itemsDue |= 1u << ALARM_ITEM_MODE;
    alarm->stats.armed++;
    alarmTakeDelays(alarm);
    alarmBegin(alarm, ALARM_PHASE_EXIT_DELAY, alarm->exitS, nowMs);
    alarmChanged(alarm, ALARM_PART_CONFIG | ALARM_PART_STATE);
}

AlarmRefusal Alarm_Arm(AlarmSystem *alarm, AlarmMode mode, DcStr code, uint32_t nowMs)
{
    if (!Alarm_IsCode(alarm, code))
    {
        alarm->stats.refused++;
        return ALARM_REFUSED_CODE;
    }

    alarmSetMode(alarm, mode, nowMs);
    return ALARM_REFUSED_NONE;
}

int Alarm_ModeOfAceArmMode(uint8_t aceArmMode, AlarmMode *mode)
{
    switch (aceArmMode)
    {
    case ZCL_IAS_ACE_ARM_MODE_DISARM:
        *mode = ALARM_MODE_DISARMED;
        return 1;
    case ZCL_IAS_ACE_ARM_MODE_ARM_DAY_HOME_ZONES_ONLY:
        *mode = ALARM_MODE_ARMED_STAY;
        return 1;
    case ZCL_IAS_ACE_ARM_MODE_ARM_NIGHT_SLEEP_ZONES_ONLY:
        *mode = ALARM_MODE_ARMED_NIGHT;
        return 1;
    case ZCL_IAS_ACE_ARM_MODE_ARM_ALL_ZONES:
        *mode = ALARM_MODE_ARMED_AWAY;
        return 1;
    default:
        return 0;
    }
}

static uint8_t alarmArmNotificationOf(AlarmMode mode)
{
    switch (mode)
    {
    case ALARM_MODE_ARMED_STAY:
        return ZCL_IAS_ACE_ARM_NOTIFICATION_ONLY_DAY_HOME_ZONES_ARMED;
    case ALARM_MODE_ARMED_NIGHT:
        return ZCL_IAS_ACE_ARM_NOTIFICATION_ONLY_NIGHT_SLEEP_ZONES_ARMED;
    case ALARM_MODE_ARMED_AWAY:
        return ZCL_IAS_ACE_ARM_NOTIFICATION_ALL_ZONES_ARMED;
    case ALARM_MODE_DISARMED:
    case ALARM_MODE_COUNT:
        break;
    }

    return ZCL_IAS_ACE_ARM_NOTIFICATION_ALL_ZONES_DISARMED;
}

uint8_t Alarm_KeypadArm(AlarmSystem *alarm, uint64_t ieee, AlarmMode mode, DcStr code, uint32_t nowMs)
{
    if (!alarmDeviceOf(alarm, ieee))
        return ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM;

    if (!Alarm_IsCode(alarm, code))
    {
        alarm->stats.refused++;
        return ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE;
    }

    if (mode == ALARM_MODE_DISARMED && alarm->mode == ALARM_MODE_DISARMED)
        return ZCL_IAS_ACE_ARM_NOTIFICATION_ALREADY_DISARMED;

    alarmSetMode(alarm, mode, nowMs);
    return alarmArmNotificationOf(mode);
}

int Alarm_KeypadPanel(const AlarmSystem *alarm, uint64_t ieee, uint8_t *status, uint8_t *seconds)
{
    if (!Alarm_Device(alarm, ieee))
        return 0;

    *status = Alarm_Panel(alarm);
    *seconds = Alarm_SecondsShown(alarm);
    return 1;
}

DcStr Alarm_ArmResponseName(uint8_t notification)
{
    static const DcStr names[] = { DC_STR_INIT("disarmed"),     DC_STR_INIT("armed_stay"),
                                   DC_STR_INIT("armed_night"),  DC_STR_INIT("armed_away"),
                                   DC_STR_INIT("invalid_code"), DC_STR_INIT("not_ready"),
                                   DC_STR_INIT("already_disarmed") };

    if (notification < sizeof(names) / sizeof(names[0]))
        return names[notification];

    return DC_STR("not_ready");
}

AlarmRefusal Alarm_PutDevice(AlarmSystem *alarm, DcStr uniqueId, uint64_t ieee, uint32_t flags)
{
    return alarmDeviceAdd(alarm, uniqueId, ieee, flags, 1);
}

int Alarm_RemoveDevice(AlarmSystem *alarm, uint64_t ieee)
{
    AlarmDevice *device = alarmDeviceOf(alarm, ieee);

    if (!device)
        return 0;

    if (alarm->hasNoDb)
    {
        Dc_memset(device, 0, sizeof(*device));
        return 1;
    }

    device->isDeleted = 1;
    device->isSaveDue = 1;
    return 1;
}

const AlarmDevice *Alarm_Device(const AlarmSystem *alarm, uint64_t ieee)
{
    return alarmDeviceOf((AlarmSystem *)alarm, ieee);
}

const char *Alarm_ArmMask(uint32_t flags, char out[4])
{
    uint32_t n = 0;

    if ((flags & ALARM_FLAG_ARM_MASK) == 0)
        return "none";

    if ((flags & ALARM_FLAG_ARMED_AWAY) != 0)
    {
        out[n] = 'A';
        n++;
    }

    if ((flags & ALARM_FLAG_ARMED_STAY) != 0)
    {
        out[n] = 'S';
        n++;
    }

    if ((flags & ALARM_FLAG_ARMED_NIGHT) != 0)
    {
        out[n] = 'N';
        n++;
    }

    out[n] = '\0';
    return out;
}

void Alarm_Trigger(AlarmSystem *alarm, uint64_t ieee, uint32_t nowMs)
{
    const AlarmDevice *device = alarmDeviceOf(alarm, ieee);

    if (!device || alarm->phase != ALARM_PHASE_ARMED || (device->flags & s_modeFlag[alarm->mode]) == 0)
        return;

    alarm->stats.triggered++;
    alarmBegin(alarm, ALARM_PHASE_ENTRY_DELAY, alarm->entryS, nowMs);
    alarmChanged(alarm, ALARM_PART_STATE);
}

void Alarm_OnItem(AlarmSystem *alarm, uint64_t ieee, int isLight, DcStr name, double value, int isChanged,
                  uint32_t nowMs)
{
    int isTrigger;

    if (isLight)
        isTrigger = isChanged && value > 0 && DcStr_EqualText(name, "state/on");
    else
        isTrigger = DcStr_EqualText(name, "state/buttonevent") ||
                    (value > 0 && (DcStr_EqualText(name, "state/presence") || DcStr_EqualText(name, "state/open") ||
                                   DcStr_EqualText(name, "state/vibration")));

    if (isTrigger)
        Alarm_Trigger(alarm, ieee, nowMs);
}

/* the phase's delay or duration, in seconds, as the mode took them */
static uint32_t alarmPhaseSeconds(const AlarmSystem *alarm)
{
    switch (alarm->phase)
    {
    case ALARM_PHASE_EXIT_DELAY:
        return alarm->exitS;

    case ALARM_PHASE_ENTRY_DELAY:
        return alarm->entryS;

    case ALARM_PHASE_IN_ALARM:
        return alarm->triggerS;

    default:
        return 0;
    }
}

/* One second of the phase's timer told: a phase ends once its seconds have passed, the delays
   counting down meanwhile as deCONZ v2 counts, a second short of the time left after the tick. */
static void alarmTick(AlarmSystem *alarm)
{
    uint32_t seconds = alarmPhaseSeconds(alarm);
    uint32_t atMs = alarm->phaseAtMs + alarm->ticks * ALARM_TICK_MS;

    if (alarm->phase == ALARM_PHASE_ARMING)
    {
        alarm->phase = ALARM_PHASE_ARMED;
        alarmChanged(alarm, ALARM_PART_STATE);
        return;
    }

    if (alarm->ticks < seconds && alarm->phase != ALARM_PHASE_IN_ALARM)
    {
        if (alarm->secondsRemaining != (uint8_t)(seconds - alarm->ticks - 1u))
        {
            alarm->secondsRemaining = (uint8_t)(seconds - alarm->ticks - 1u);
            alarmChanged(alarm, ALARM_PART_STATE);
        }

        return;
    }

    if (alarm->ticks < seconds)
        return;

    alarm->secondsRemaining = 0;

    if (alarm->phase == ALARM_PHASE_EXIT_DELAY && alarm->mode == ALARM_MODE_DISARMED)
        alarm->phase = ALARM_PHASE_DISARMED;
    else if (alarm->phase == ALARM_PHASE_EXIT_DELAY)
        alarmBegin(alarm, ALARM_PHASE_ARMING, 0, atMs);
    else if (alarm->phase == ALARM_PHASE_ENTRY_DELAY)
        alarmBegin(alarm, ALARM_PHASE_IN_ALARM, 0, atMs);
    else
        alarm->phase = ALARM_PHASE_ARMED;

    alarmChanged(alarm, ALARM_PART_STATE);
}

static int alarmHasTimer(const AlarmSystem *alarm)
{
    return alarm->phase == ALARM_PHASE_EXIT_DELAY || alarm->phase == ALARM_PHASE_ARMING ||
           alarm->phase == ALARM_PHASE_ENTRY_DELAY || alarm->phase == ALARM_PHASE_IN_ALARM;
}

void Alarm_Turn(AlarmSystem *alarm, uint32_t nowMs)
{
    uint32_t atMs;

    while (Alarm_NextDeadline(alarm, &atMs) && DcDeadline_IsReached(atMs, nowMs))
    {
        alarm->ticks++;
        alarmTick(alarm);
    }
}

int Alarm_NextDeadline(const AlarmSystem *alarm, uint32_t *atMs)
{
    if (!alarmHasTimer(alarm))
        return 0;

    *atMs = alarm->phaseAtMs + (alarm->ticks + 1u) * ALARM_TICK_MS;
    return 1;
}

static void alarmRowText(AlarmRow *row, DcStr text)
{
    Dc_memcpy(row->value, text.text, text.length);
    row->value[text.length] = '\0';
    row->valueLength = text.length;
}

static void alarmRowItem(const AlarmSystem *alarm, uint32_t item, AlarmRow *row)
{
    U_SStream ss;

    row->kind = MODEL_DB_ALARM_ITEM;
    row->index = (uint16_t)item;
    U_sstream_init(&ss, row->suffix, sizeof(row->suffix));

    if (item == ALARM_ITEM_NAME)
    {
        U_sstream_put_str(&ss, "attr/name");
        alarmRowText(row, Alarm_Name(alarm));
        return;
    }

    U_sstream_put_str(&ss, "config/");

    if (item == ALARM_ITEM_MODE)
    {
        U_sstream_put_str(&ss, "armmode");
        alarmRowText(row, DcStr_Bounded(s_modeNames[alarm->mode], 16));
        return;
    }

    U_sstream_put_str(&ss, s_delayNames[item - ALARM_ITEM_DELAY]);
    U_sstream_init(&ss, row->value, sizeof(row->value));
    U_sstream_put_ulonglong(&ss, alarm->delays[item - ALARM_ITEM_DELAY]);
    row->valueLength = U_sstream_pos(&ss);
}

int Alarm_NextRow(const AlarmSystem *alarm, AlarmRow *out)
{
    const AlarmDevice *device;
    uint32_t pass;
    uint32_t i;

    Dc_memset(out, 0, sizeof(*out));

    if (alarm->hasNoDb)
        return 0;

    if (alarm->isRowDue)
    {
        out->kind = MODEL_DB_ALARM_SYSTEM;
        return 1;
    }

    for (i = 0; i < ALARM_ITEM_COUNT; i++)
    {
        if ((alarm->itemsDue & (1u << i)) != 0)
        {
            alarmRowItem(alarm, i, out);
            return 1;
        }
    }

    if (alarm->isCodeDue)
    {
        out->kind = MODEL_DB_ALARM_CODE;
        alarmRowText(out, DcStr_Make(alarm->hash, alarm->hashLength));
        return 1;
    }

    /* the deletes first: a device removed and added again is written after its old row is gone */
    for (pass = 0; pass < 2; pass++)
    {
        for (i = 0; i < ALARM_DEVICES_MAX; i++)
        {
            device = &alarm->devices[i];

            if (device->ieee == 0 || !device->isSaveDue || device->isDeleted != (pass == 0))
                continue;

            out->kind = MODEL_DB_ALARM_DEVICE;

            if (device->isDeleted)
                out->kind = MODEL_DB_ALARM_DEVICE_DELETED;

            out->index = (uint16_t)i;
            Dc_memcpy(out->uniqueId, device->uniqueId, device->uniqueIdLength);
            out->flags = device->flags;
            return 1;
        }
    }

    return 0;
}

void Alarm_RowSaved(AlarmSystem *alarm, const AlarmRow *row)
{
    AlarmDevice *device;

    switch (row->kind)
    {
    case MODEL_DB_ALARM_SYSTEM:
        alarm->isRowDue = 0;
        break;

    case MODEL_DB_ALARM_ITEM:
        alarm->itemsDue &= ~(1u << row->index);
        break;

    case MODEL_DB_ALARM_CODE:
        alarm->isCodeDue = 0;
        break;

    case MODEL_DB_ALARM_DEVICE:
    case MODEL_DB_ALARM_DEVICE_DELETED:
        device = &alarm->devices[row->index % ALARM_DEVICES_MAX];
        device->isSaveDue = 0;

        if (device->isDeleted)
            Dc_memset(device, 0, sizeof(*device));

        break;

    default:
        break;
    }
}

void Alarm_ToDbRow(const AlarmRow *row, ModelDbAlarmRow *out)
{
    out->kind = row->kind;
    out->suffix = row->suffix;
    out->value = row->value;
    out->uniqueId = row->uniqueId;
    out->flags = row->flags;
}

static int alarmIsKeypad(const AlarmDevice *device)
{
    if (device->ieee == 0 || device->isDeleted)
        return 0;

    return (device->flags & ALARM_FLAG_KEYPAD) != 0;
}

const AlarmDevice *Alarm_NextKeypad(const AlarmSystem *alarm, uint32_t *at)
{
    const AlarmDevice *device;

    while (*at < ALARM_DEVICES_MAX)
    {
        device = &alarm->devices[*at];
        *at += 1;

        if (alarmIsKeypad(device))
            return device;
    }

    return 0;
}
