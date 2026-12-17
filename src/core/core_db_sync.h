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

#include <stdint.h>
#include "store.h"
#include "model_db.h"
#include "device.h"
#include "rule.h"
#include "schedule.h"
#include "alarm.h"

#define CORE_DB_SYNC_TAG_LOAD 1
#define CORE_DB_SYNC_TAG_SAVE 2
#define CORE_DB_SYNC_QUEUED_DELETES_MAX 8
#define CORE_DB_SYNC_RETRY_AFTER_MS 10000u

typedef enum CoreDbSyncLoad
{
    CORE_DB_SYNC_LOAD_NOT_SUBMITTED = 0,
    CORE_DB_SYNC_LOAD_LOADING,
    CORE_DB_SYNC_LOAD_LOADED,
    CORE_DB_SYNC_LOAD_FAILED
} CoreDbSyncLoad;

typedef enum CoreDbSyncRowKind
{
    CORE_DB_SYNC_ROW_NONE = 0,
    CORE_DB_SYNC_ROW_DEVICE_DELETE,
    CORE_DB_SYNC_ROW_SENSOR_DELETE,
    CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS,
    CORE_DB_SYNC_ROW_RULE,
    CORE_DB_SYNC_ROW_SCHEDULE,
    CORE_DB_SYNC_ROW_RESOURCE_LINK,
    CORE_DB_SYNC_ROW_ALARM,
    CORE_DB_SYNC_ROW_SCENE,
    CORE_DB_SYNC_ROW_GROUP,
    CORE_DB_SYNC_ROW_COORDINATOR_PIN,
    CORE_DB_SYNC_ROW_VIRTUAL_SENSOR
} CoreDbSyncRowKind;

typedef struct CoreDbSyncDeviceRows
{
    uint32_t deviceIndex;
    int hasDeviceRow;
    ModelDbDevice device;
    ModelDbItems items;
    ModelItemsDue due;
} CoreDbSyncDeviceRows;

typedef struct CoreDbSyncJsonRow
{
    uint16_t id;
    uint8_t isDeleted;
    uint32_t length;
    char text[MODEL_RESOURCELINK_TEXT_MAX];
} CoreDbSyncJsonRow;

typedef struct CoreDbSyncRow
{
    CoreDbSyncRowKind kind;
    union
    {
        uint64_t deviceDeleteIeee;
        uint16_t sensorDeleteId;
        CoreDbSyncDeviceRows device;
        RuleDbRow rule;
        CoreDbSyncJsonRow schedule;
        CoreDbSyncJsonRow resourceLink;
        AlarmRow alarm;
        ModelScene scene;
        ModelGroup group;
        ModelCoordinatorPin coordinatorPin;
        ModelDbVirtualWrite virtualSensor;
    } as;
} CoreDbSyncRow;

typedef struct CoreDbSyncOwners
{
    Model *model;
    Devices *devices;
    Rules *rules;
    Schedules *schedules;
    AlarmSystem *alarm;
} CoreDbSyncOwners;

typedef struct CoreDbSyncCalls
{
    void *context;
    DcStatus (*submit)(void *context, uint16_t tag, StoreJob *job);
} CoreDbSyncCalls;

typedef enum CoreDbSyncAnswer
{
    CORE_DB_SYNC_ANSWER_NOT_ITS_JOB = 0,
    CORE_DB_SYNC_ANSWER_LOADED,
    CORE_DB_SYNC_ANSWER_LOAD_FAILED,
    CORE_DB_SYNC_ANSWER_SAVED,
    CORE_DB_SYNC_ANSWER_SAVED_AGAIN,        /* the first save answered DC_OK after a failed one */
    CORE_DB_SYNC_ANSWER_SAVE_FAILED,        /* the first of failed saves in a row */
    CORE_DB_SYNC_ANSWER_SAVE_FAILED_AGAIN
} CoreDbSyncAnswer;

typedef struct CoreDbSyncStats
{
    uint32_t saves;
    uint32_t savesFailed;
    uint32_t submitsRefused;
    uint32_t answersNotItsJob;
    uint32_t deletesDropped;                /* a failed delete with its queue full again */
} CoreDbSyncStats;

typedef struct CoreDbSyncLoadReport
{
    CoreDbSyncLoad load;
    AlarmStart alarmStart;
    uint32_t devices;
    uint32_t devicesToInterview;
    int isEveryNodeKnown;
    uint32_t groups;
    uint32_t nodes;
    uint32_t unreadable;
    uint32_t noRoom;
    uint32_t rulesNotRestored;
    uint32_t schedulesNotRestored;
    uint32_t alarmRowsNotRestored;
} CoreDbSyncLoadReport;

typedef struct CoreDbSync
{
    CoreDbSyncCalls calls;
    CoreDbSyncOwners owners;
    CoreDbSyncLoad load;
    StoreJob loadJob;
    ModelDbLoaded loaded;                   /* the store thread's from the load's submit to its answer */
    StoreJob saveJob;
    int isSaving;
    int isFlushing;
    int isNothingDue;
    int isFailing;
    uint32_t retryAtMs;
    int isDeviceTurn;
    uint32_t nextDeviceIndex;
    CoreDbSyncRow saveRow;                  /* the store thread's from a save's submit to its answer */
    uint32_t deviceDeleteCount;
    uint64_t deviceDeletes[CORE_DB_SYNC_QUEUED_DELETES_MAX];
    uint32_t sensorDeleteCount;
    uint16_t sensorDeletes[CORE_DB_SYNC_QUEUED_DELETES_MAX];
    uint8_t isDeviceRowDue[MODEL_DEVICE_MAX];
    uint8_t isItemRowsDue[MODEL_DEVICE_MAX];
    CoreDbSyncStats stats;
} CoreDbSync;

void CoreDbSync_Init(CoreDbSync *sync, const CoreDbSyncCalls *calls, const CoreDbSyncOwners *owners);

DcStatus CoreDbSync_Load(CoreDbSync *sync);

/* After the load's answer, or the store's refusal of it: each owner restores its rows, groups and
   REST ids before the rules, which look them up, and the devices last. */
void CoreDbSync_Restore(CoreDbSync *sync, uint32_t nowMs, int64_t wallS, CoreDbSyncLoadReport *report);

void CoreDbSync_OnModelEvent(CoreDbSync *sync, const ModelEvent *event);
void CoreDbSync_OnDeviceEvent(CoreDbSync *sync, const DeviceEvent *event);
void CoreDbSync_MarkDeviceRowDue(CoreDbSync *sync, const ModelDevice *device);

int CoreDbSync_CanDeleteSensor(const CoreDbSync *sync);
int CoreDbSync_CanDeleteDevice(const CoreDbSync *sync);
DcStatus CoreDbSync_DeleteSensor(CoreDbSync *sync, uint16_t id);
DcStatus CoreDbSync_DeleteDevice(CoreDbSync *sync, const ModelDevice *device);

/* Submits the next due row once the load succeeded and no save is with the store: a queued
   delete first, then a device's rows and another owner's row in turn. After a failed save, none
   before CORE_DB_SYNC_RETRY_AFTER_MS passed. */
DcStatus CoreDbSync_Next(CoreDbSync *sync, uint32_t nowMs);
/* 1 and the time saves are retried after a failed one. */
int CoreDbSync_NextDeadline(const CoreDbSync *sync, uint32_t *atMs);

/* For the stop: every device's items due, a state/ item without waiting for its store delay. */
void CoreDbSync_Flush(CoreDbSync *sync);
/* Once nothing is due, or saves fail: those rows are not written. */
int CoreDbSync_IsFlushed(const CoreDbSync *sync);

/* A failed delete or device save is due again; another owner's row only once it changes again. */
CoreDbSyncAnswer CoreDbSync_OnJobDone(CoreDbSync *sync, uint16_t tag, DcStatus status, uint32_t nowMs);

#endif /* CORE_DB_SYNC_H */
