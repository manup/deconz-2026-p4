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

/* The core without its actor: the model, the device layer, zcl_server, groups, schedules, rules,
   alarm system 1, the joining and unlock windows (CoreGateway) and core_db_sync in one struct, the
   caller's, turned by calls. It sends no message, reads no clock and writes no log: what it sends
   and submits, asks of the platform and reports goes through CoreSink, and the time is the
   CoreClock the caller sets before each entry, so a suite drives it without threads. A Core holds
   pointers into itself (its behaviours' sinks, inputs.sink): it is not moved after Core_Init. */

#include <stdint.h>
#include "api_write.h"
#include "core_db_sync.h"
#include "core_gateway.h"
#include "device.h"
#include "group.h"
#include "rule.h"
#include "schedule.h"
#include "alarm.h"
#include "zcl_server.h"

/* The two clocks, read once by the caller for each entry into the core. */
typedef struct CoreClock
{
    uint32_t monotonicMs;
    uint64_t wallMs;                        /* 0 when the wall clock is not known */
} CoreClock;

/* A refusal of the alarm system's or a keypad's, for the caller's log. */
typedef enum CoreRefusal
{
    CORE_REFUSED_ALARM_CODE_NOT_HASHED = 1, /* a client's code: no hash could be made of it */
    CORE_REFUSED_ALARM_ARM_CODE = 2,        /* a client's arm: not the system's code */
    CORE_REFUSED_ALARM_DEVICES_FULL = 3,    /* a client's device: the system holds ALARM_DEVICES_MAX */
    CORE_REFUSED_ALARM_UNIQUEID_LONG = 4,   /* a client's device: its uniqueid longer than ALARM_UNIQUEID_MAX */
    CORE_REFUSED_KEYPAD_ARM_CODE = 5,       /* a keypad's Arm: not the system's code */
    CORE_REFUSED_KEYPAD_NOT_READY = 6       /* a keypad's Arm: the keypad is in no alarm system */
} CoreRefusal;

/* The caller's side of the core; each entry required, context its first argument. */
typedef struct CoreSink
{
    /* --- what the core sends and submits --- */
    /* an APS request to network 0 (NET_M_DATA_REQUEST); DC_OK when it went */
    DcStatus (*send)(void *context, const NetDataRequest *request);
    /* joining opened for seconds, 0 closing it (NET_M_PERMIT_JOIN); DC_OK when it went */
    DcStatus (*permitJoin)(void *context, uint8_t seconds);
    /* network 0 to forget the link key of a deleted device (NET_M_FORGET) */
    void (*forget)(void *context, uint64_t ieee);
    /* a job for the store thread, its answer to come as Core_OnJobDone with tag */
    DcStatus (*submit)(void *context, uint16_t tag, StoreJob *job);
    /* --- what the core asks of the platform --- */
    /* a random number, for a schedule's random time (ScheduleSink.random) */
    uint32_t (*random)(void *context);
    /* the local zone's offset from UTC at a time (Pl_UtcOffset) */
    DcTimeUtcOffset utcOffset;
    /* the alarm system's code hashed and verified (AlarmSink.hash, AlarmSink.verify) */
    uint32_t (*hash)(void *context, DcStr code, char *out, uint32_t cap);
    int (*verify)(void *context, DcStr hash, DcStr code);
    /* --- what the core reports --- */
    /* the model's every event, before the core hands it to the rules, the alarm system and
       core_db_sync */
    void (*modelEvent)(void *context, const ModelEvent *event);
    /* the device layer's and zcl_server's events, after the core handled them, and the alarm
       system's parts changed (ALARM_PART_*) */
    void (*deviceEvent)(void *context, const DeviceEvent *event);
    void (*zclServerEvent)(void *context, const ZclServerEvent *event);
    void (*alarmChanged)(void *context, uint8_t parts);
    /* a device about to be deleted, 0 for one network 0 alone knows */
    void (*deleting)(void *context, const ModelDevice *device, uint64_t ieee);
    void (*refused)(void *context, CoreRefusal refusal);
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
    CoreGateway gateway;
    CoreDbSync dbSync;
    CoreDbAlarmRestored alarmRestored;      /* Core_Restore's report, for the caller to log after it */
    ApiWrite actionWrite;                   /* a rule's or a schedule's action while api_write makes it */
    ApiWriteSink writeSink;                 /* the core's write calls, context this Core */
    ApiWriteInputs inputs;                  /* what api_write reads, and writeSink */
    DeviceGroupMember groupMembers[MODEL_REST_ID_MAX];  /* a group's lights, as its action is sent */
    int isRestored;                         /* the load's rows restored: rule events, the group, schedule
                                               and rule turns and the Daylight sensor run */
    uint32_t daylightAtMs;                  /* the Daylight sensor's next reckoning */
} Core;

/* load, 0 for none, compiles a device's DDF when a match first asks for it; load, generic and atoms
   outlive the core. */
void Core_Init(Core *core, const CoreSink *sink, DdfLoad *load, uint32_t ddfStatusMask, const DdfGeneric *generic,
               DcAtoms *atoms);

/* The clocks every following call reads, until the next Core_SetClock. */
void Core_SetClock(Core *core, const CoreClock *clock);

/* Network 0's messages, decoded. */
void Core_OnIndication(Core *core, const NetDataIndication *indication);
void Core_OnConfirm(Core *core, const NetDataConfirm *confirm);
void Core_OnJoined(Core *core, const NetJoined *joined);
void Core_OnLeft(Core *core, const NetLeft *left);
void Core_OnAddress(Core *core, const NetAddressChange *address);
void Core_OnPolled(Core *core, const NetPolled *polled);
void Core_OnState(Core *core, const NetInfo *info);
void Core_OnJoining(Core *core, const NetJoining *joining);

/* Submits the load of zll.db (CoreDbSync_Load); the store's refusal when it took none, after which
   the caller calls Core_Restore. */
DcStatus Core_Load(Core *core);
/* What the load read restored into the core, or without a load alarm system 1 started alone;
   alarmRestored holds what the alarm system's restore reports. */
void Core_Restore(Core *core);
/* The store's answer to a job of the core's; after the load's, Core_Restore has run. */
CoreDbSyncResult Core_OnJobDone(Core *core, uint16_t tag, DcStatus status);

/* After each of the caller's messages: the device layer, groups, schedules, rules, the alarm system
   and the Daylight sensor turned at the clock set, as far as each is due. */
void Core_Turn(Core *core);
/* The earliest of their deadlines into *atMs; 0 when none is pending. */
int Core_NextDeadline(const Core *core, uint32_t *atMs);
/* CoreDbSync_Next: the next changed row, or a deleted device's rows, submitted. */
DcStatus Core_SaveNext(Core *core);
/* For the stop: every changed item written, and 1 from Core_IsFlushed once the last save is
   answered. */
void Core_Flush(Core *core);
int Core_IsFlushed(const Core *core);

/* What api_write reads and the sink its writes act through, a client's and a rule's or a
   schedule's action alike. */
const ApiWriteInputs *Core_Inputs(const Core *core);

/* /devices' calls: a sub-device's commands (Device_RequestCommands), a request cancelled
   (Device_Cancel), a device deleted, a device's or the coordinator's place on the map. */
uint32_t Core_RequestCommands(Core *core, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                              uint32_t count, DeviceRefusal *refusal, uint32_t *refused);
DcStatus Core_Cancel(Core *core, uint32_t id);
/* The device asked to leave and released, its rows deleted from zll.db in turn, and network 0 told
   to forget its link key; one the network alone knows only forgotten there. DC_ERR_NOT_FOUND for
   an IEEE address neither knows, DC_ERR_NO_SPACE while CORE_DB_SYNC_DELETES_MAX deletes wait. */
DcStatus Core_Delete(Core *core, uint64_t ieee);
/* The device's place on the web app's map, or none, written with its next save; the coordinator's,
   by the network's own IEEE address, in its own row. DC_ERR_NOT_FOUND for no such device,
   DC_ERR_INVALID for a place beyond MODEL_DB_PIN_MAX. */
DcStatus Core_Pin(Core *core, uint64_t ieee, int isPinned, int32_t x, int32_t y);

#endif /* CORE_H */
