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

/* What the core writes to zll.db and deletes from it, on the core's side: which rows are due, one
   at a time lent to the store as a job that runs on the store's thread, and the deleted devices'
   and sensors' rows in turn. A row lent is not touched until its job is answered. The model and
   the behaviours are the caller's; the store is reached through a call the caller gives, so a
   suite turns it alone. */

#include <stdint.h>
#include "store.h"
#include "model_db.h"
#include "device.h"
#include "rule.h"
#include "schedule.h"
#include "alarm.h"

#define CORE_DB_SYNC_TAG_LOAD 1             /* the caller's load, which the sync's tags leave free */
#define CORE_DB_SYNC_TAG_SAVE 2
#define CORE_DB_SYNC_TAG_DEVICE_DELETE 3
#define CORE_DB_SYNC_DELETES_MAX 8          /* each delete queue's: rows that wait for the store, in turn */

/* The kinds of row a save writes, one a save. */
typedef enum CoreDbRowKind
{
    CORE_DB_ROW_NONE = 0,
    CORE_DB_ROW_DEVICE = 1,                 /* a device's rows, its items' among them */
    CORE_DB_ROW_RULE = 2,
    CORE_DB_ROW_SCHEDULE = 3,
    CORE_DB_ROW_RESOURCE_LINK = 4,
    CORE_DB_ROW_ALARM = 5,
    CORE_DB_ROW_SCENE = 6,
    CORE_DB_ROW_GROUP = 7,
    CORE_DB_ROW_COORDINATOR_PIN = 8,
    CORE_DB_ROW_SENSOR_DELETE = 9,          /* a sensor deleted alone */
    CORE_DB_ROW_VIRTUAL = 10
} CoreDbRowKind;

typedef struct CoreDbDeviceRows
{
    int hasDevice;                          /* its devices row, else its items alone */
    ModelDbDevice device;
    ModelDbItems items;
} CoreDbDeviceRows;

/* a schedule's or a resource link's row: its JSON, or its delete */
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
    ModelDbAlarmRow row;                    /* of alarm's texts */
} CoreDbAlarmRow;

typedef struct CoreDbPinRow
{
    uint64_t ieee;                          /* the coordinator's */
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
        CoreDbJsonRow json;                 /* a schedule's or a resource link's */
        CoreDbAlarmRow alarm;
        ModelScene scene;
        ModelGroup group;
        CoreDbPinRow pin;
        uint16_t sensorId;
        ModelDbVirtualWrite virtual;
    } as;
} CoreDbRow;

/* What the rows are read from: the caller's, outliving the sync. */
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
    CORE_DB_SYNC_NOTHING = 0,               /* nothing for the caller to do, or a job not the sync's */
    CORE_DB_SYNC_SAVED = 1,
    CORE_DB_SYNC_SAVE_FAILED = 2,           /* the store failed the row: it is not lent again */
    CORE_DB_SYNC_DELETED = 3,
    CORE_DB_SYNC_DELETE_FAILED = 4
} CoreDbSyncResult;

typedef struct CoreDbSyncStats
{
    uint32_t saves;
    uint32_t savesFailed;
} CoreDbSyncStats;

typedef struct CoreDbSync
{
    CoreDbSyncCalls calls;
    CoreDbSources sources;
    int hasDb;                              /* the store took the load: rows are written in this run */
    int isFlushing;
    StoreJob saveJob;
    int isSaving;                           /* lent is with the store */
    CoreDbRow lent;
    StoreJob deviceDeleteJob;
    int isDeviceDeleting;                   /* deviceDeletes[0]'s rows are with the store */
    uint32_t deviceDeleteCount;
    uint64_t deviceDeletes[CORE_DB_SYNC_DELETES_MAX];
    uint32_t sensorDeleteCount;
    uint16_t sensorDeletes[CORE_DB_SYNC_DELETES_MAX];   /* sensors deleted alone, virtual or a device's */
    uint8_t isDeviceDue[MODEL_DEVICE_MAX];  /* its devices row */
    uint8_t isItemsDue[MODEL_DEVICE_MAX];   /* an item of it changed */
    uint8_t isGroupDue[MODEL_GROUP_MAX];
    uint64_t pinDueCoordinator;             /* the coordinator whose place changed; 0: none */
    CoreDbSyncStats stats;
} CoreDbSync;

void CoreDbSync_Init(CoreDbSync *sync, const CoreDbSyncCalls *calls, const CoreDbSources *sources);

/* Rows are written from now on, once the store took the load; none before, and none in a run
   whose load it did not take. */
void CoreDbSync_Start(CoreDbSync *sync);

/* The model's and the device layer's events that make a device's rows due: its devices row for
   what that row holds, its items for an item set. A deleted device is not written again. */
void CoreDbSync_OnModelEvent(CoreDbSync *sync, const ModelEvent *event);
void CoreDbSync_OnDeviceEvent(CoreDbSync *sync, const DeviceEvent *event);

/* A device's devices row due, for a change no event tells. */
void CoreDbSync_DeviceDue(CoreDbSync *sync, const ModelDevice *device);
void CoreDbSync_GroupDue(CoreDbSync *sync, uint16_t address);
/* The coordinator's place on the map due, its own row. */
void CoreDbSync_CoordinatorPinDue(CoreDbSync *sync, uint64_t ieee);

/* 1 while a delete of the kind finds room in its queue. */
int CoreDbSync_CanDeleteSensor(const CoreDbSync *sync);
int CoreDbSync_CanDeleteDevice(const CoreDbSync *sync);
/* The row of the sensor of id deleted, in turn; DC_ERR_NO_SPACE when the queue is full. */
DcStatus CoreDbSync_DeleteSensor(CoreDbSync *sync, uint16_t id);
/* The rows of the device deleted, in turn, none of it written again; DC_ERR_NO_SPACE when the
   queue is full. */
DcStatus CoreDbSync_DeleteDevice(CoreDbSync *sync, const ModelDevice *device);

/* The next row due lent to the store, and the next deleted device's, each when the store holds
   none of the kind: a device's first, then a rule's, a schedule's, a resource link's, the alarm
   system's, a scene's, a group's, the coordinator's place, a sensor's delete, a virtual sensor's.
   DC_ERR_NO_SPACE when the store took none of a row due; that row stays due. */
DcStatus CoreDbSync_Next(CoreDbSync *sync);

/* Stopping: every item changed is due, a state/ item's delay or not. */
void CoreDbSync_Flush(CoreDbSync *sync);
/* 1 once stopping and no save is with the store. */
int CoreDbSync_IsFlushed(const CoreDbSync *sync);

/* What an answered job means for the caller. */
CoreDbSyncResult CoreDbSync_OnJobDone(CoreDbSync *sync, uint16_t tag, DcStatus status);

#endif /* CORE_DB_SYNC_H */
