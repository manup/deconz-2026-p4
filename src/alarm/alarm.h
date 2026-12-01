/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ALARM_H
#define ALARM_H

/* The alarm system as deCONZ v2's alarm_system.cpp runs it: armed in a mode by a code, it
   counts down the mode's exit delay, arms, and while armed an added device of the mode's arm
   mask starts the entry delay, then it is in alarm for the mode's trigger duration and armed
   again. One system, id 1, as deCONZ v2's rows hold one; its devices by their IEEE address,
   as deCONZ v2's table keeps them. Its code is kept as a hash the sink makes and checks.
   Each change marks what it changed, for the caller's events and rows.
   Pure: the time is the caller's, in milliseconds of a monotonic clock. */

#include <stdint.h>
#include "dc_str.h"

#define ALARM_ID 1
#define ALARM_NAME_MAX 32                   /* deCONZ v2's, in UTF-16 code units */
#define ALARM_NAME_BYTES (ALARM_NAME_MAX * 3u)  /* a code unit's UTF-8 at most, a pair's four for two */
#define ALARM_DEVICES_MAX 64                /* p4's: deCONZ v2's table has no bound */
#define ALARM_UNIQUEID_MAX 31               /* deCONZ v2's AS_MAX_UNIQUEID_LENGTH */
#define ALARM_CODE_MIN 4
#define ALARM_CODE_MAX 16
#define ALARM_HASH_MAX 191                  /* "$scrypt$N=1024$r=8$p=16$<salt>$<hash>", 133, and room */
#define ALARM_TICK_MS 1000u
#define ALARM_SUFFIX_MAX 40                 /* "config/armed_night_trigger_duration" */

/* The modes, IAS ACE's arm modes. */
typedef enum AlarmMode
{
    ALARM_MODE_DISARMED = 0,
    ALARM_MODE_ARMED_STAY = 1,
    ALARM_MODE_ARMED_NIGHT = 2,
    ALARM_MODE_ARMED_AWAY = 3,
    ALARM_MODE_COUNT = 4
} AlarmMode;

typedef enum AlarmPhase
{
    ALARM_PHASE_DISARMED = 0,
    ALARM_PHASE_EXIT_DELAY = 1,
    ALARM_PHASE_ARMING = 2,                 /* one tick before armed */
    ALARM_PHASE_ARMED = 3,
    ALARM_PHASE_ENTRY_DELAY = 4,
    ALARM_PHASE_IN_ALARM = 5
} AlarmPhase;

/* The config's delays and durations in seconds, in their names' order, as deCONZ v2's object
   writes them. */
typedef enum AlarmDelay
{
    ALARM_DELAY_ARMED_AWAY_ENTRY = 0,
    ALARM_DELAY_ARMED_AWAY_EXIT,
    ALARM_DELAY_ARMED_AWAY_TRIGGER,
    ALARM_DELAY_ARMED_NIGHT_ENTRY,
    ALARM_DELAY_ARMED_NIGHT_EXIT,
    ALARM_DELAY_ARMED_NIGHT_TRIGGER,
    ALARM_DELAY_ARMED_STAY_ENTRY,
    ALARM_DELAY_ARMED_STAY_EXIT,
    ALARM_DELAY_ARMED_STAY_TRIGGER,
    ALARM_DELAY_DISARMED_ENTRY,
    ALARM_DELAY_DISARMED_EXIT,
    ALARM_DELAY_COUNT
} AlarmDelay;

/* A device's flags, as deCONZ v2's alarm_systems_devices row keeps them. */
#define ALARM_FLAG_KEYPAD 0x00000008u
#define ALARM_FLAG_ARMED_AWAY 0x00000100u
#define ALARM_FLAG_ARMED_STAY 0x00000200u
#define ALARM_FLAG_ARMED_NIGHT 0x00000400u
#define ALARM_FLAG_ARM_MASK (ALARM_FLAG_ARMED_AWAY | ALARM_FLAG_ARMED_STAY | ALARM_FLAG_ARMED_NIGHT)

/* What a change changed, each the object deCONZ v2's event names. */
#define ALARM_PART_STATE 0x01u
#define ALARM_PART_CONFIG 0x02u
#define ALARM_PART_ATTR 0x04u

typedef struct AlarmDevice
{
    uint64_t ieee;                          /* 0: a free entry */
    uint32_t flags;
    uint8_t uniqueIdLength;
    uint8_t isSaveDue;                      /* its row to write, or to delete */
    uint8_t isDeleted;                      /* its row to delete, then the entry freed */
    char uniqueId[ALARM_UNIQUEID_MAX + 1];
} AlarmDevice;

typedef enum AlarmRowKind
{
    ALARM_ROW_NONE = 0,
    ALARM_ROW_SYSTEM,                       /* the alarm_systems row */
    ALARM_ROW_ITEM,                         /* an alarm_systems_ritems row: suffix and value */
    ALARM_ROW_CODE,                         /* the secrets row: value the hash */
    ALARM_ROW_DEVICE,                       /* an alarm_systems_devices row: uniqueId and flags */
    ALARM_ROW_DEVICE_DELETED
} AlarmRowKind;

/* A row due, as deCONZ v2 writes it. */
typedef struct AlarmRow
{
    uint8_t kind;                           /* AlarmRowKind */
    uint8_t index;                          /* which item or device, for Alarm_RowSaved */
    char suffix[ALARM_SUFFIX_MAX];
    char value[ALARM_HASH_MAX + 1];         /* a number's decimal text, a string's own, the hash */
    uint32_t valueLength;
    char uniqueId[ALARM_UNIQUEID_MAX + 1];
    uint32_t flags;
} AlarmRow;

typedef struct AlarmSink
{
    /* code's hash as deCONZ v2 keeps it, of a salt drawn for it: its length in out, 0 when none
       can be made */
    uint32_t (*hash)(void *context, DcStr code, char *out, uint32_t cap);
    /* 1 when code is hash's */
    int (*verify)(void *context, DcStr hash, DcStr code);
    /* parts of the system changed: their events to tell */
    void (*changed)(void *context, uint8_t parts);
    void *context;
} AlarmSink;

/* Why a call was refused. */
typedef enum AlarmRefusal
{
    ALARM_REFUSED_NONE = 0,
    ALARM_REFUSED_CODE = 1,                 /* no code kept, or not its */
    ALARM_REFUSED_NO_HASH = 2,              /* the sink made no hash */
    ALARM_REFUSED_FULL = 3,                 /* no free device entry */
    ALARM_REFUSED_TOO_LONG = 4              /* a uniqueid past ALARM_UNIQUEID_MAX */
} AlarmRefusal;

/* How a system begins. */
typedef enum AlarmStart
{
    ALARM_START_KEPT = 0,                   /* of its rows taken back */
    ALARM_START_NEW = 1,                    /* of no rows: made as deCONZ v2 makes system 1, its rows due */
    ALARM_START_UNKEPT = 2                  /* nothing kept in this run: made so, no row ever due */
} AlarmStart;

typedef struct AlarmStats
{
    uint32_t unreadable;                    /* rows not taken back: a suffix not kept, a value not read, too long */
    uint32_t armed;                         /* modes set */
    uint32_t refused;                       /* arms of a code not the system's */
    uint32_t triggered;                     /* entry delays begun */
    uint32_t full;                          /* devices refused for no entry */
} AlarmStats;

typedef struct AlarmSystem
{
    uint8_t mode;                           /* AlarmMode, the target: deCONZ v2's config/armmode */
    uint8_t phase;                          /* AlarmPhase */
    uint8_t secondsRemaining;               /* in the delays */
    uint8_t hasCode;                        /* deCONZ v2's config/configured: a code is kept */
    uint8_t isStarted;
    uint8_t isUnkept;                       /* no row is written in this run */
    uint8_t exitS;                          /* the mode's delays as they were when it was set, as deCONZ v2 */
    uint8_t entryS;                         /* takes them only then */
    uint8_t triggerS;
    uint8_t delays[ALARM_DELAY_COUNT];
    uint8_t name[DC_TEXT_SIZE(ALARM_NAME_BYTES)];
    char hash[ALARM_HASH_MAX + 1];
    uint32_t hashLength;
    uint32_t phaseAtMs;                     /* the phase's timer's start */
    uint32_t ticks;                         /* its seconds told since */
    uint8_t isRowDue;                       /* the alarm_systems row */
    uint8_t isCodeDue;
    uint32_t itemsDue;                      /* a bit an item: ALARM_ITEM_* (alarm.c) */
    AlarmDevice devices[ALARM_DEVICES_MAX];
    AlarmSink sink;
    AlarmStats stats;
} AlarmSystem;

/* deCONZ v2's defaults: disarmed, delays 0 disarmed and 120 armed, named nothing, no code, no
   device. Alarm_Start begins it. */
void Alarm_Init(AlarmSystem *alarm, const AlarmSink *sink);

/* A row of deCONZ v2's alarm_systems_ritems taken back, before the start: 0 for a suffix it does
   not keep or a value it cannot read, as deCONZ v2's load skips them. */
int Alarm_RestoreItem(AlarmSystem *alarm, DcStr suffix, DcStr value);
/* The code's secrets row taken back, its hash; 0 when it does not fit. */
int Alarm_RestoreCode(AlarmSystem *alarm, DcStr hash);
/* An alarm_systems_devices row taken back; 0 when it does not fit. */
int Alarm_RestoreDevice(AlarmSystem *alarm, DcStr uniqueId, uint64_t ieee, uint32_t flags);

/* The system begun at nowMs in its kept mode, armed at once when armed, as deCONZ v2 starts
   one; a new one or one not kept named "default", a new one's alarm_systems row and name due,
   as deCONZ v2 makes system 1. */
void Alarm_Start(AlarmSystem *alarm, AlarmStart start, uint32_t nowMs);

/* IAS ACE's panel status of the system, deCONZ v2's state/armstate. */
uint8_t Alarm_Panel(const AlarmSystem *alarm);
/* The panel status's name, as state/armstate writes it. */
const char *Alarm_PanelName(uint8_t panel);
/* The mode's name, as config/armmode writes it. */
const char *Alarm_ModeName(AlarmMode mode);
/* seconds_remaining as deCONZ v2's object writes it: in the delays, else 0. */
uint8_t Alarm_SecondsShown(const AlarmSystem *alarm);
/* A delay's name in config. */
const char *Alarm_DelayName(AlarmDelay delay);
DcStr Alarm_Name(const AlarmSystem *alarm);

/* The name set; 0 for one empty or past ALARM_NAME_MAX. */
int Alarm_SetName(AlarmSystem *alarm, DcStr name);
/* A delay set, at most 255. */
void Alarm_SetDelay(AlarmSystem *alarm, AlarmDelay delay, uint8_t seconds);
/* The code set, its hash kept; its length the caller's to check. */
AlarmRefusal Alarm_SetCode(AlarmSystem *alarm, DcStr code);
/* 1 when code is the system's. */
int Alarm_IsCode(const AlarmSystem *alarm, DcStr code);

/* The mode asked with code: the new mode's delays taken and its exit delay begun, as deCONZ v2's
   when its config/armmode changes; the mode it has changes nothing. */
AlarmRefusal Alarm_Arm(AlarmSystem *alarm, AlarmMode mode, DcStr code, uint32_t nowMs);

/* A device added by its IEEE address, or its entry's flags set, its first uniqueid kept, as
   deCONZ v2's table puts one. */
AlarmRefusal Alarm_PutDevice(AlarmSystem *alarm, DcStr uniqueId, uint64_t ieee, uint32_t flags);
/* The device of ieee removed, its entry free once its row is deleted, at once when nothing is
   kept; 0 for none. */
int Alarm_RemoveDevice(AlarmSystem *alarm, uint64_t ieee);
/* The device of ieee; 0 for none. */
const AlarmDevice *Alarm_Device(const AlarmSystem *alarm, uint64_t ieee);
/* The device's arm mask as deCONZ v2 writes it, "A", "S", "N" in that order, "none" for none. */
const char *Alarm_ArmMask(uint32_t flags, char out[4]);

/* A trigger of the device of ieee: armed in a mode its arm mask holds, the entry delay begun. */
void Alarm_Trigger(AlarmSystem *alarm, uint64_t ieee, uint32_t nowMs);

/* A keypad's Arm of mode with code, as deCONZ v2's handleArmCommand takes it: its Arm Response's
   notification, the mode set, invalid code, already disarmed, or not ready from a device not
   added. */
uint8_t Alarm_KeypadArm(AlarmSystem *alarm, uint64_t ieee, AlarmMode mode, DcStr code, uint32_t nowMs);
/* A keypad's Get Panel Status: 1 and its status and seconds left, or 0 for a device not added. */
int Alarm_KeypadPanel(const AlarmSystem *alarm, uint64_t ieee, uint8_t *status, uint8_t *seconds);
/* The name of an Arm Response's notification, as deCONZ v2 sets a keypad's state/action to it. */
const char *Alarm_ArmResponseName(uint8_t notification);

/* An item of the device of ieee set to value, isChanged when it changed: a trigger when it is
   deCONZ v2's, a sensor's state/presence, state/open or state/vibration set true, any
   state/buttonevent, or a light's state/on turned true (Alarm_Trigger). */
void Alarm_OnItem(AlarmSystem *alarm, uint64_t ieee, int isLight, DcStr name, double value, int isChanged,
                  uint32_t nowMs);

/* Each second due at nowMs told. */
void Alarm_Turn(AlarmSystem *alarm, uint32_t nowMs);
/* 1 and *atMs when a second is due: the next. */
int Alarm_NextDeadline(const AlarmSystem *alarm, uint32_t *atMs);

/* 1 and *out when a row is due, the system's, its items', its code's, then its devices' deletes
   before their writes, so that a device removed and added again keeps its row. */
int Alarm_NextRow(const AlarmSystem *alarm, AlarmRow *out);
/* The row's due mark cleared: it is with the store; a deleted device's entry freed. */
void Alarm_RowSaved(AlarmSystem *alarm, const AlarmRow *row);

#endif /* ALARM_H */
