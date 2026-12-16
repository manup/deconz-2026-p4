/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_ACTOR_H
#define CORE_ACTOR_H

/* The core actor: the model, the device layer and the behaviours on the core queue beside the
   supervisor, a component of it, and network 0's client: the network's messages come in, its
   requests go out to it. One timer on the timer actor is armed for the next deadline of them all.
   What the model learns of a device is logged; no key is ever among it. One per process. */

#include "actor/plugin.h"
#include "dc_status.h"
#include "device.h"
#include "core_aps.h"
#include "ddf_quirks.h"
#include "group.h"
#include "api_write.h"
#include "alarm.h"

/* Registers the actor on the core queue, which main.c creates and serves; load, 0 for
   none, compiles a device's DDF on the core thread from then on and outlives the actor,
   as atoms, the process's table its index is of, does. */
DcStatus CoreActor_Init(DdfLoad *load, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms);

/* The model, for a test that has stopped the runtime; its devices and counters. Also
   for an actor beside it on the core queue, the REST API's, which reads it there. */
const Model *CoreActor_Model(void);

/* The device layer's state beside it, likewise. */
const Devices *CoreActor_Devices(void);
const Groups *CoreActor_Groups(void);

/* deCONZ v2's alarm system 1 (alarm.h), likewise. */
const AlarmSystem *CoreActor_Alarm(void);

/* What api_write's writes read and the sink of the core's calls they act through, the REST API's
   and a rule's or a schedule's alike; made once at the start. */
const ApiWriteInputs *CoreActor_ActionInputs(void);

/* On the core queue, after another actor's write, the REST API's: the timer armed for the
   earliest deadline, and what is due given to the store, as after each of the core's own
   messages, a rule's or a schedule's write among them. */
void CoreActor_Settle(void);

/* On the core queue, for the REST API's /devices: Device_RequestCommands and Device_Cancel on
   the actor's model. */
uint32_t CoreActor_RequestCommands(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands, uint32_t count,
                                   DeviceRefusal *refusal, uint32_t *refused);
DcStatus CoreActor_Cancel(uint32_t id);

/* On the core queue, for the REST API's actor: a device deleted: asked to leave, released,
   its rows deleted from zll.db in turn, and network 0 told to forget its link key; one the
   network alone knows only forgotten there. DC_ERR_NOT_FOUND for an IEEE address neither
   knows, DC_ERR_NO_SPACE while too many deletes wait for the store. */
DcStatus CoreActor_Delete(uint64_t ieee);

/* On the core queue, for the REST API's actor: the device's place on the web app's map,
   kept with it in device_gui (model_db.h), or none, written with its next save (one
   still interviewed: once it is done); the coordinator's too, by the network's own IEEE
   address, kept in its own row; DC_ERR_NOT_FOUND for no such device, DC_ERR_INVALID for a
   place beyond MODEL_DB_PIN_MAX. */
DcStatus CoreActor_Pin(uint64_t ieee, int isPinned, int32_t x, int32_t y);

/* The last search's round, 0 before any, and when it began (*startMs), as GET /sensors/new tells
   it. */
uint32_t CoreActor_SearchRound(uint64_t *startMs);

/* 1 while PUT /config's unlock holds: POST /api makes a key for a request from any host. */
int CoreActor_IsUnlocked(void);

/* The seconds joining stays open, as network 0 last told it; 0: closed. */
uint32_t CoreActor_PermitLeft(void);

/* What Basic tells devices of the coordinator (ZclServer_SetIdentity): its model
   identifier, the radio's name, and its SW build id; set before the runtime runs. */
void CoreActor_SetIdentity(DcStr modelId, DcStr swBuild);
/* The vendor quirks zcl_server answers devices by (ZclServer_SetQuirks), read-only and
   outliving the actor; set before the runtime runs. */
void CoreActor_SetQuirks(const DdfQuirks *quirks);

/* What the core tells the actor that watches it, on the core queue, each as it happens; each 0
   for none. The pointers an event carries hold while it is told. */
typedef struct CoreActorWatchers
{
    void (*device)(void *context, const DeviceEvent *event);
    void (*model)(void *context, const ModelEvent *event);
    /* the APS indications received and the requests sent, only while CoreActor_WantAps holds */
    void (*aps)(void *context, const CoreAps *aps);
    /* the alarm system's parts changed, ALARM_PART_* */
    void (*alarm)(void *context, uint8_t parts);
    void *context;
} CoreActorWatchers;

/* One watcher; set before the runtime runs. */
void CoreActor_Watch(const CoreActorWatchers *watchers);

/* APS events wanted or not, from the core queue; their confirms awaited forgotten when not. */
void CoreActor_WantAps(int isWanted);

#endif /* CORE_ACTOR_H */
