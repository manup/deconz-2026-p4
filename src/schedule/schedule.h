/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef SCHEDULE_H
#define SCHEDULE_H

/* Schedules as legacy's rest_schedules.cpp keeps and fires them (docs/internal/rules-plan.md):
   a command, an address, a method and a body, run at a time:
   - YYYY-MM-DDThh:mm:ss once;
   - W<bbb>/Thh:mm:ss on the weekdays of bbb, Monday 64 to Sunday 1;
   - PThh:mm:ss after a timer, R<nn>/PThh:mm:ss as often, R or R00 without end;
   each with A hh:mm:ss a random delay of up to it added, drawn again at each firing; `time`
   in UTC, `localtime` in the zone's local time, its offset at each time (DcTime_OffsetAt).
   A schedule due is fired by its sink at its time; one late by SCHEDULE_LATE_S or more, as
   after a stop, is not: a time once or a timer disabled (deleted with autodelete), a weekly
   one left for its next day. A timer's next run counts from its last, where legacy's drifts
   (rules-plan.md §3). Each schedule's object is kept as the JSON legacy keeps in its
   schedules table, members in legacy's order (json_canon.h), in one pool of text.
   Pure: the time is the caller's, in seconds since 1970. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "dc_text_pool.h"
#include "dc_time.h"

#define SCHEDULE_MAX 500                    /* legacy's cap, which it never enforces */
#define SCHEDULE_POOL_BYTES (128u * 1024u)  /* every schedule's JSON */
#define SCHEDULE_TEXT_MAX 2048u             /* one schedule's JSON */
#define SCHEDULE_BODY_MAX 512u              /* a command's body as it is written */
#define SCHEDULE_NAME_MAX 32
#define SCHEDULE_DESCRIPTION_MAX 64
#define SCHEDULE_LATE_S 5                   /* legacy's: a time missed by this much is not fired */
#define SCHEDULE_RANDOM_WEEKLY_MAX_S 43200  /* a weekly time's random delay, at most 12 hours */

typedef enum ScheduleKind
{
    SCHEDULE_NONE = 0,
    SCHEDULE_ONCE = 1,                      /* legacy's TypeAbsoluteTime */
    SCHEDULE_WEEKLY = 2,                    /* TypeRecurringTime */
    SCHEDULE_TIMER = 3                      /* TypeTimer */
} ScheduleKind;

typedef struct Schedule
{
    uint16_t id;                            /* 0: a free entry */
    uint8_t kind;                           /* ScheduleKind */
    uint8_t isLocal;                        /* its time is a localtime */
    uint8_t isEnabled;
    uint8_t isAutodelete;
    uint8_t isSaveDue;                      /* its row to write, or to delete */
    uint8_t isDeleted;                      /* its row to delete, then the entry freed */
    uint8_t week;                           /* a weekly one's days */
    uint8_t recurring;                      /* a timer's runs, 0 without end */
    uint8_t remaining;                      /* runs left of them */
    uint32_t daySeconds;                    /* a weekly one's time of day, its random delay in it */
    uint32_t timeoutS;                      /* a timer's, its random delay in it */
    uint32_t randomMaxS;
    int64_t onceS;                          /* a time once: as written, read as UTC, before its zone */
    int64_t dueS;                           /* its next firing, UTC; 0: none */
    int64_t startS;                         /* a timer's start, legacy's starttime */
    int64_t firedS;                         /* its last firing, a weekly one's day */
} Schedule;

#define SCHEDULE_TIME_TEXT_MAX 40           /* "R05/PT00:30:00A00:10:00" and its like */
#define SCHEDULE_SET_KEYS_MAX 8             /* a PUT's keys: name, description, status, activation,
                                               command, autodelete, time or localtime */

/* Why a call's body, or one of its keys, was refused. */
typedef enum ScheduleRefusal
{
    SCHEDULE_REFUSED_NONE = 0,
    SCHEDULE_REFUSED_JSON = 1,              /* no object, or POST's an empty one */
    SCHEDULE_REFUSED_MISSING = 2,           /* no command, or neither time nor localtime */
    SCHEDULE_REFUSED_COMMAND = 3,           /* a command of no address, method and body */
    SCHEDULE_REFUSED_NO_TIME = 4,           /* time and localtime of no text */
    SCHEDULE_REFUSED_TIME = 5,              /* a time jsonToSchedule takes not */
    SCHEDULE_REFUSED_FULL = 6,              /* no entry, no id or no room for its JSON */
    SCHEDULE_REFUSED_VALUE = 7              /* a PUT's key of a bad value */
} ScheduleRefusal;

/* What a call refused: why, and the time or value refused as text. */
typedef struct ScheduleFault
{
    uint8_t refusal;                        /* ScheduleRefusal */
    char text[SCHEDULE_DESCRIPTION_MAX * 2 + 4];
} ScheduleFault;

/* One key of a PUT: set, its value as the body wrote it; or refused, and why. */
typedef struct ScheduleKeyResult
{
    const char *key;
    DcStr raw;
    ScheduleFault fault;                    /* refusal SCHEDULE_REFUSED_NONE: set */
} ScheduleKeyResult;

/* A PUT's outcome: each key's in legacy's order; a body refused, or a time refused, which ends
   the call there and sets nothing more; no room for the schedule's JSON. */
typedef struct ScheduleSetResult
{
    uint8_t isRefused;                      /* the body, or its time: the last key's fault */
    uint8_t isFull;
    uint32_t count;
    ScheduleKeyResult keys[SCHEDULE_SET_KEYS_MAX];
} ScheduleSetResult;

typedef struct ScheduleSink
{
    /* a command run, as legacy's scheduleTimerFired hands it to the lights', groups' and
       sensors' APIs: its address, its method and its body; 1 when it was answered 200 */
    int (*act)(void *context, DcStr address, DcStr method, DcStr body);
    DcTimeUtcOffset offset;                 /* the local zone */
    void *offsetContext;
    uint32_t (*random)(void *context);      /* a random delay's draw */
    void *context;
} ScheduleSink;

typedef struct ScheduleStats
{
    uint32_t fired;
    uint32_t refused;                       /* fired and not answered 200 */
    uint32_t missed;                        /* late by SCHEDULE_LATE_S or more, not fired */
    uint32_t full;                          /* no entry or no room in the pool */
} ScheduleStats;

typedef struct Schedules
{
    Schedule entries[SCHEDULE_MAX];
    char pool[SCHEDULE_POOL_BYTES];
    DcTextSlot slots[SCHEDULE_MAX];         /* each schedule's JSON, by its entry */
    DcTextPool texts;
    ScheduleSink sink;
    ScheduleStats stats;
} Schedules;

void Schedules_Init(Schedules *schedules, const ScheduleSink *sink);

const Schedule *Schedules_Find(const Schedules *schedules, uint16_t id);

/* The schedule's JSON as legacy's schedules table keeps it. */
DcStr Schedules_Text(const Schedules *schedules, const Schedule *schedule);

/* POST /schedules' body made a schedule as legacy's createSchedule makes one: the body checked
   as jsonToSchedule checks it, name (at most 32, "Schedule <id>" without one, a name another
   has given a suffix that is kept), description (at most 64), command, status, activation,
   autodelete, time or localtime; its id the lowest from 1 that none holds, as legacy draws it.
   Its id, or 0 and *fault. */
uint16_t Schedules_Make(Schedules *schedules, const char *body, uint32_t length, int64_t nowS, ScheduleFault *fault);

/* PUT /schedules/<id>'s body set as legacy's setScheduleAttributes sets it: each key good set,
   a key of a bad value refused; a time refused ends the call. 0 for no such schedule; else 1
   and *out each key's outcome. */
int Schedules_Set(Schedules *schedules, uint16_t id, const char *body, uint32_t length, int64_t nowS,
                  ScheduleSetResult *out);

/* DELETE /schedules/<id>: its row to be deleted. 0 for none. */
int Schedules_Delete(Schedules *schedules, uint16_t id);

/* The schedule's row with the store: none due; a deleted one's entry free. */
void Schedules_Saved(Schedules *schedules, Schedule *schedule);

/* A row of legacy's schedules table taken back, its times from nowS as legacy's load makes
   them; 0 for one it cannot read. */
int Schedules_Restore(Schedules *schedules, uint16_t id, const char *json, uint32_t length, int64_t nowS);

/* Each schedule due at nowS fired, one late missed. */
void Schedules_Turn(Schedules *schedules, int64_t nowS);

/* 1 and *atS when a schedule is due later: the soonest. */
int Schedules_NextDeadline(const Schedules *schedules, int64_t *atS);

/* The schedule's time text as legacy's object writes it: `time` the one given, a time once's
   in UTC when only localtime was; `localtime` the one given, a time once's local one when
   only time was, empty for none. */
void Schedules_TimeText(const Schedules *schedules, const Schedule *schedule, int isLocal, char *out, uint32_t cap);

#endif /* SCHEDULE_H */
