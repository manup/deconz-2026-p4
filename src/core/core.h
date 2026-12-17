/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_H
#define CORE_H

/* A Core holds pointers into itself: it is not moved after Core_Init. */

#include <stdint.h>
#include "api_write.h"
#include "core_daylight.h"
#include "core_db_sync.h"
#include "dc_window.h"
#include "device.h"
#include "group.h"
#include "rule.h"
#include "schedule.h"
#include "alarm.h"
#include "zcl_server.h"

typedef struct CoreClock
{
    uint32_t monotonicMs;
    uint64_t wallMs;                        /* 0 when the wall clock is not known */
} CoreClock;

typedef struct CoreSetup
{
    DdfLoad *ddfLoad;                       /* 0 for none; it, ddfGeneric, atoms and quirks outlive the core */
    uint32_t ddfStatusMask;
    const DdfGeneric *ddfGeneric;
    DcAtoms *atoms;
    DcStr coordinatorModelId;               /* what Basic tells devices of the coordinator; empty: none */
    DcStr coordinatorSwBuild;
    const DdfQuirks *quirks;                /* 0 for none */
} CoreSetup;

typedef struct CoreSink
{
    DcStatus (*apsDataRequest)(void *context, const NetDataRequest *request);
    DcStatus (*permitJoin)(void *context, uint8_t seconds);
    void (*forgetLinkKey)(void *context, uint64_t ieee);
    /* its answer comes as Core_OnJobDone with tag */
    DcStatus (*submit)(void *context, uint16_t tag, StoreJob *job);
    uint32_t (*random)(void *context);
    DcTimeUtcOffset utcOffset;
    uint32_t (*alarmCodeHash)(void *context, DcStr code, char *out, uint32_t cap);
    int (*alarmCodeVerify)(void *context, DcStr hash, DcStr code);
    void (*modelEvent)(void *context, const ModelEvent *event);
    void (*deviceEvent)(void *context, const DeviceEvent *event);
    void (*zclServerEvent)(void *context, const ZclServerEvent *event);
    void (*alarmChanged)(void *context, uint8_t parts);
    void (*alarmRefused)(void *context, AlarmRefusal refusal);
    void (*keypadArmRefused)(void *context, uint8_t armNotification);
    /* device 0 for one network 0 alone knows */
    void (*deviceDeleting)(void *context, const ModelDevice *device, uint64_t ieee);
    void *context;
} CoreSink;

typedef struct Core
{
    CoreSink sink;
    CoreClock clock;
    Model model;
    Devices devices;
    ZclServer zclServer;
    Groups groups;
    Schedules schedules;
    Rules rules;
    AlarmSystem alarm;
    DcWindow joining;
    DcWindow unlock;
    uint32_t searchRound;
    uint64_t searchStartWallMs;
    CoreDbSync dbSync;
    ApiWrite actionWrite;
    ApiWriteSink writeSink;
    ApiWriteInputs apiWriteInputs;
    DeviceGroupMember groupMembers[MODEL_REST_ID_MAX];
    CoreDaylight daylight;
    int isRestored;
} Core;

void Core_Init(Core *core, const CoreSink *sink, const CoreSetup *setup);

void Core_SetClock(Core *core, const CoreClock *clock);

void Core_OnIndication(Core *core, const NetDataIndication *indication);
void Core_OnConfirm(Core *core, const NetDataConfirm *confirm);
void Core_OnJoined(Core *core, const NetJoined *joined);
void Core_OnLeft(Core *core, const NetLeft *left);
void Core_OnAddress(Core *core, const NetAddressChange *address);
void Core_OnPolled(Core *core, const NetPolled *polled);
void Core_OnState(Core *core, const NetInfo *info);
void Core_OnJoining(Core *core, const NetJoining *joining);

/* The store's refusal of the load restores at once, without zll.db, into *report. */
DcStatus Core_Load(Core *core, CoreDbLoadReport *report);
/* After the load's answer the restore has run, into *report. */
CoreDbSyncResult Core_OnJobDone(Core *core, uint16_t tag, DcStatus status, CoreDbLoadReport *report);

void Core_Turn(Core *core);
int Core_NextDeadline(const Core *core, uint32_t *atMs);
DcStatus Core_SaveNext(Core *core);
/* For the stop: every changed item written; Core_IsFlushed once the last save is answered. */
void Core_Flush(Core *core);
int Core_IsFlushed(const Core *core);
CoreDbRowKind Core_LastSaveRowKind(const Core *core);

const ApiWriteInputs *Core_ApiWriteInputs(const Core *core);
int Core_IsUnlocked(const Core *core);
uint32_t Core_JoiningSecondsLeft(const Core *core);

#endif /* CORE_H */
