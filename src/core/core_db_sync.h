/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_DB_SYNC_H
#define CORE_DB_SYNC_H

/* The core's reads and writes of zll.db. At the start it submits ModelDb_Read as a store job and
   copies the result into the model, the device layer, the rules, the schedules and the alarm
   system. While running it marks which rows changed and keeps at most one save job (writing
   saveRow) and one device-delete job (deleting deviceDeletes[0]'s rows) with the store. The store
   thread writes loaded and reads saveRow and deviceDeletes[0] until it answers STORE_M_JOB_DONE;
   none of them is touched before. The tables in CoreDbSources are the caller's; store jobs go
   through calls.submit, so a unit test drives it without the store thread. */

#include <stdint.h>
#include "store.h"
#include "model_db.h"
#include "device.h"
#include "rule.h"
#include "schedule.h"
#include "alarm.h"

#define CORE_DB_SYNC_TAG_LOAD 1
#define CORE_DB_SYNC_TAG_SAVE 2
#define CORE_DB_SYNC_TAG_DEVICE_DELETE 3
#define CORE_DB_SYNC_DELETES_MAX 8          /* entries of sensorDeletes and of deviceDeletes */

typedef enum CoreDbRowKind
{
    CORE_DB_ROW_NONE = 0,
    CORE_DB_ROW_DEVICE = 1,                 /* its devices row and the rows of its items */
    CORE_DB_ROW_RULE = 2,
    CORE_DB_ROW_SCHEDULE = 3,
    CORE_DB_ROW_RESOURCE_LINK = 4,
    CORE_DB_ROW_ALARM = 5,
    CORE_DB_ROW_SCENE = 6,
    CORE_DB_ROW_GROUP = 7,
    CORE_DB_ROW_COORDINATOR_PIN = 8,
    CORE_DB_ROW_SENSOR_DELETE = 9,          /* the sensors row of a sensor a client deleted */
    CORE_DB_ROW_VIRTUAL = 10
} CoreDbRowKind;

typedef struct CoreDbDeviceRows
{
    int hasDevice;                          /* 0: only the items' rows are written */
    ModelDbDevice device;
    ModelDbItems items;
    ModelItemsDue due;
} CoreDbDeviceRows;

/* a row of schedules or of resourcelinks: its JSON text, or its delete */
typedef struct CoreDbJsonRow
{
    uint16_t id;
    uint8_t isDeleted;
    uint32_t length;
    char text[MODEL_RESOURCELINK_TEXT_MAX];
} CoreDbJsonRow;

typedef struct CoreDbAlarmRow
{
    AlarmRow alarm;
    ModelDbAlarmRow row;                    /* its text pointers point into alarm */
} CoreDbAlarmRow;

typedef struct CoreDbPinRow
{
    uint64_t ieee;                          /* the coordinator's IEEE address */
    uint8_t isPinned;
    int32_t x;
    int32_t y;
} CoreDbPinRow;

typedef struct CoreDbRow
{
    CoreDbRowKind kind;
    union
    {
        CoreDbDeviceRows device;
        RuleDbRow rule;
        CoreDbJsonRow json;                 /* CORE_DB_ROW_SCHEDULE, CORE_DB_ROW_RESOURCE_LINK */
        CoreDbAlarmRow alarm;
        ModelScene scene;
        ModelGroup group;
        CoreDbPinRow pin;
        uint16_t sensorId;
        ModelDbVirtualWrite virtual;
    } as;
} CoreDbRow;

/* The caller's model, devices, rules, schedules and alarm system: the restore writes into them,
   the saves copy rows from them; they outlive the CoreDbSync. */
typedef struct CoreDbSources
{
    Model *model;
    Devices *devices;
    Rules *rules;
    Schedules *schedules;
    AlarmSystem *alarm;
} CoreDbSources;

typedef struct CoreDbSyncCalls
{
    void *context;
    DcStatus (*submit)(void *context, uint16_t tag, StoreJob *job);
} CoreDbSyncCalls;

typedef enum CoreDbSyncResult
{
    CORE_DB_SYNC_NOTHING = 0,               /* the answer matches no job this CoreDbSync has with the store */
    CORE_DB_SYNC_LOADED = 1,                /* loaded holds zll.db's rows: call CoreDbSync_Restore */
    CORE_DB_SYNC_LOAD_FAILED = 2,           /* call CoreDbSync_Restore: it only starts the alarm system */
    CORE_DB_SYNC_SAVED = 3,
    CORE_DB_SYNC_SAVE_FAILED = 4,           /* the row is not submitted again until it changes again */
    CORE_DB_SYNC_DELETED = 5,
    CORE_DB_SYNC_DELETE_FAILED = 6
} CoreDbSyncResult;

typedef struct CoreDbSyncStats
{
    uint32_t saves;
    uint32_t savesFailed;
} CoreDbSyncStats;

/* What the alarm system's restore reports, for the caller to log. */
typedef struct CoreDbAlarmRestored
{
    AlarmStart start;
    uint32_t unrestored;                    /* alarm rows ModelDb_Read dropped or Alarm_Restore* refused */
} CoreDbAlarmRestored;

typedef struct CoreDbSync
{
    CoreDbSyncCalls calls;
    CoreDbSources sources;
    StoreJob loadJob;
    ModelDbLoaded loaded;                   /* the store thread writes it while isLoading */
    int isLoading;
    int isLoaded;                           /* ModelDb_Read answered DC_OK */
    int canWrite;                           /* the store accepted the load job: saves are submitted in this run */
    int isFlushing;
    StoreJob saveJob;
    int isSaving;                           /* the store thread reads saveRow */
    CoreDbRow saveRow;
    StoreJob deviceDeleteJob;
    int isDeviceDeleting;                   /* the store thread deletes deviceDeletes[0]'s rows */
    uint32_t deviceDeleteCount;
    uint64_t deviceDeletes[CORE_DB_SYNC_DELETES_MAX];
    uint32_t sensorDeleteCount;
    uint16_t sensorDeletes[CORE_DB_SYNC_DELETES_MAX];   /* REST sensor ids, oldest first */
    uint8_t isDeviceChanged[MODEL_DEVICE_MAX];  /* by the model's device index: its devices row */
    uint8_t isItemsChanged[MODEL_DEVICE_MAX];   /* by the model's device index: one of its items */
    uint8_t isGroupChanged[MODEL_GROUP_MAX];    /* by index in the model's groups */
    uint64_t coordinatorPinChanged;         /* the coordinator whose map position changed; 0: none */
    CoreDbSyncStats stats;
} CoreDbSync;

void CoreDbSync_Init(CoreDbSync *sync, const CoreDbSyncCalls *calls, const CoreDbSources *sources);

/* Submits ModelDb_Read; CoreDbSync_OnJobDone then answers CORE_DB_SYNC_LOADED or
   CORE_DB_SYNC_LOAD_FAILED. When the store refuses the job, its status is returned and no row
   is written in this run. */
DcStatus CoreDbSync_Load(CoreDbSync *sync);

/* After CORE_DB_SYNC_LOADED: copies loaded into the model's groups, scenes, REST ids, virtual
   sensors, resource links and its fields of config2 and the coordinator pin, into the schedules,
   the rules (after the REST ids, which their conditions by uniqueid look up) and the alarm system,
   which it starts, and last into the device layer's devices and node list, which look up the
   groups and REST ids restored before them; 1. Without a successful load it only starts the
   alarm system, as ALARM_START_NO_DB; 0. */
int CoreDbSync_Restore(CoreDbSync *sync, uint32_t nowMs, CoreDbAlarmRestored *alarm);

/* Marks a device's devices row or item rows as changed, from the events that change them.
   MODEL_EVENT_DELETED marks nothing. */
void CoreDbSync_OnModelEvent(CoreDbSync *sync, const ModelEvent *event);
void CoreDbSync_OnDeviceEvent(CoreDbSync *sync, const DeviceEvent *event);

/* Marks a device's devices row as changed, for a change no event reports. */
void CoreDbSync_DeviceChanged(CoreDbSync *sync, const ModelDevice *device);
void CoreDbSync_GroupChanged(CoreDbSync *sync, uint16_t address);
/* Marks the coordinator's map position as changed; it is stored in a row of its own. */
void CoreDbSync_CoordinatorPinChanged(CoreDbSync *sync, uint64_t ieee);

/* 1 while sensorDeletes, or deviceDeletes, has a free entry. */
int CoreDbSync_CanDeleteSensor(const CoreDbSync *sync);
int CoreDbSync_CanDeleteDevice(const CoreDbSync *sync);
/* Queues the deletion of the sensors row of id; DC_ERR_NO_SPACE when sensorDeletes is full. */
DcStatus CoreDbSync_DeleteSensor(CoreDbSync *sync, uint16_t id);
/* Queues the deletion of every row of the device and unmarks its changes;
   DC_ERR_NO_SPACE when deviceDeletes is full. */
DcStatus CoreDbSync_DeleteDevice(CoreDbSync *sync, const ModelDevice *device);

/* Submits the next queued device delete, unless one is with the store, and the next changed row
   into saveRow, unless a save is with the store. A changed device goes first, then a rule, a
   schedule, a resource link, the alarm system, a scene, a group, the coordinator's map position,
   a queued sensor delete, a virtual sensor. DC_ERR_NO_SPACE when the store refused the job; the
   row stays marked and is submitted on a later call. */
DcStatus CoreDbSync_Next(CoreDbSync *sync);

/* For the stop: marks every device's items as changed, and from now on writes a state/ item
   without waiting for its store delay. */
void CoreDbSync_Flush(CoreDbSync *sync);
/* 1 after CoreDbSync_Flush once no save job is with the store. */
int CoreDbSync_IsFlushed(const CoreDbSync *sync);

CoreDbSyncResult CoreDbSync_OnJobDone(CoreDbSync *sync, uint16_t tag, DcStatus status);

#endif /* CORE_DB_SYNC_H */
