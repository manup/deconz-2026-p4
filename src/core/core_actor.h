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

/* The model's actor: a Model (model.h) on the core queue beside the supervisor, a
   component of it (lifecycle.h), and network 0's client: the network's messages come
   in (net_msg.h), its requests go out to it. One timer on the timer actor is armed
   for the model's next deadline. What the model learns of a device is logged; no key
   is ever among it. One per process: its state is a file-scope struct. */

#include "device.h"
#include "actor/plugin.h"
#include "dc_status.h"
#include "device.h"
#include "core_aps.h"
#include "ddf_quirks.h"
#include "group.h"
#include "rule.h"
#include "api_write.h"
#include "schedule.h"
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

/* On the core queue, for the REST API's actor: Device_RequestCommands and Device_Cancel
   on the actor's model, its timer armed again for what they changed. */
uint32_t CoreActor_RequestCommands(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands, uint32_t count,
                                    DeviceRefusal *refusal, uint32_t *refused);
DcStatus CoreActor_Cancel(uint32_t id);

/* A request of the device's sub-device of index resource: count targets set by their items'
   write functions (Device_Request); its id, or 0 and *refusal. */
uint32_t CoreActor_Request(uint64_t ieee, uint32_t resource, const DeviceTarget *targets, uint32_t count,
                           DeviceRefusal *refusal, uint32_t *refused);

/* A virtual sensor of type made by a client (Model_AddVirtual), its row written; its id, or 0
   when its type is not known or none fits. */
uint16_t CoreActor_AddVirtual(DcStr type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                              DcStr swVersion);

/* The virtual sensor of id's item of name set to value by a client (Model_SetVirtualItem). */
ModelItemResult CoreActor_SetVirtualItem(uint16_t id, const char *name, const ModelValue *value);

/* The virtual sensor of id's name set by a client, its row written. */
ModelItemResult CoreActor_SetVirtualName(uint16_t id, DcStr name);

/* The device's sensor of index resource deleted alone by a client (Model_HideSensor), its row
   deleted, back with a new id when its device announces again; DC_ERR_NOT_FOUND for none. */
DcStatus CoreActor_HideSensor(uint64_t ieee, uint32_t resource);

/* The virtual sensor of id deleted (Model_DeleteVirtual), its row deleted; DC_ERR_NOT_FOUND
   for none, DC_ERR_NO_SPACE when too many rows wait to be deleted. */
DcStatus CoreActor_DeleteVirtual(uint16_t id);

/* A group made by a client at the lowest free address (ModelGroups_FreeAddress), its row
   written; its address, or 0 when the table is full. */
uint16_t CoreActor_MakeGroup(DcStr name, DcStr type, DcStr className, DcStr uniqueId);
/* A group's text or hidden set by a client, its row written; 0 for no such group. */
int CoreActor_SetGroupText(uint16_t address, ModelGroupField field, DcStr text);
int CoreActor_SetGroupHidden(uint16_t address, int isHidden);
/* A light added to a group, or removed from it, by a client (the group behaviour, group.h). */
int CoreActor_AddGroupLight(uint16_t lightId, uint16_t address);
int CoreActor_RemoveGroupLight(uint16_t lightId, uint16_t address);
/* A group's action: each command groupcast through the first of its lights offered it, one
   none is offered left out (Device_RequestGroup), its lights read back after transitionMs, its
   action set to *action. */
DeviceRefusal CoreActor_ActGroup(uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                                    uint32_t transitionMs, const ModelGroupAction *action);

/* A group's scenes, through the group behaviour (Group_Scene*): made (its id, or 0), stored
   again, recalled, named, deleted; each scene's row written. */
uint8_t CoreActor_MakeScene(uint16_t address, uint8_t id, DcStr name);
int CoreActor_StoreScene(uint16_t address, uint8_t id, int hasTt, uint16_t tt);
int CoreActor_RecallScene(uint16_t address, uint8_t id);
int CoreActor_NameScene(uint16_t address, uint8_t id, DcStr name);
int CoreActor_DeleteScene(uint16_t address, uint8_t id);

/* What api_write's writes read and the sink of the core's calls they act through, the REST API's
   and a rule's or a schedule's alike; made once at the start. */
const ApiWriteInputs *CoreActor_ActionInputs(void);

/* The last search's round, 0 before any, and when it began (*startMs), as GET /sensors/new tells
   it. */
uint32_t CoreActor_SearchRound(uint64_t *startMs);

/* 1 while PUT /config's unlock holds: POST /api makes a key for a request from any host. */
int CoreActor_IsUnlocked(void);

/* PUT /config's unlock for seconds from now; 0 locks it. */
void CoreActor_Unlock(uint32_t seconds);

/* Joining opened for a sensor search of seconds, as legacy's searchNewSensors: a new round begun,
   unless one is still open. */
DcStatus CoreActor_Search(uint8_t seconds);

/* The schedules (schedule.h), and a client's calls of them, each its row written. */
const Schedules *CoreActor_Schedules(void);
uint16_t CoreActor_MakeSchedule(DcStr body, ScheduleFault *fault);
int CoreActor_SetSchedule(uint16_t id, DcStr body, ScheduleSetResult *out);
int CoreActor_DeleteSchedule(uint16_t id);

/* A client's calls of the resource links (model_resourcelink.h), each its row written; a link's
   owner the key of the call that made it. */
uint16_t CoreActor_MakeResourceLink(const ModelResourceLinkInput *input, DcStr owner,
                                    ModelResourceLinkRefusal *refusal);
ModelResourceLinkRefusal CoreActor_SetResourceLink(uint16_t id, const ModelResourceLinkInput *input);
int CoreActor_DeleteResourceLink(uint16_t id);

/* deCONZ v2's alarm system 1 (alarm.h), and a client's calls of it, each its rows written. */
const AlarmSystem *CoreActor_Alarm(void);
int CoreActor_SetAlarmName(DcStr name);
void CoreActor_SetAlarmDelay(AlarmDelay delay, uint8_t seconds);
AlarmRefusal CoreActor_SetAlarmCode(DcStr code);
AlarmRefusal CoreActor_ArmAlarm(AlarmMode mode, DcStr code);
AlarmRefusal CoreActor_PutAlarmDevice(DcStr uniqueId, uint64_t ieee, uint32_t flags);
int CoreActor_RemoveAlarmDevice(uint64_t ieee);

/* The rules (rule.h), and a client's calls of them, each its row written; a rule's owner the
   key of the call that made it. */
const Rules *CoreActor_Rules(void);
uint16_t CoreActor_MakeRule(const RuleInput *input, DcStr owner);
int CoreActor_SetRule(uint16_t id, const RuleInput *input);
int CoreActor_DeleteRule(uint16_t id);

/* A group deleted by a client: its lights removed from it, its row marked deleted. */
DcStatus CoreActor_DeleteGroup(uint16_t address);

/* The device's sub-device's item of name set to value by a client (Device_SetItem); its
   result, MODEL_ITEM_REFUSED for no such item too. */
ModelItemResult CoreActor_SetItem(uint64_t ieee, uint32_t resource, const char *name, const ModelValue *value);

/* On the core queue, for the REST API's actor: a device deleted:
   asked to leave, released, its rows deleted from zll.db in turn, and network 0 told to
   forget its link key; one the network alone knows only forgotten there. DC_ERR_NOT_FOUND
   for an IEEE address neither knows, DC_ERR_NO_SPACE while CORE_ACTOR_DELETES_MAX deletes
   wait for the store. */
DcStatus CoreActor_Delete(uint64_t ieee);
/* On the core queue, for the REST API's actor: the device's place on the web app's map,
   kept with it in device_gui (model_keep.h), or none, written with its next save (one
   still interviewed: once it is done); the coordinator's too, by the network's own IEEE
   address, kept in its own row; DC_ERR_NOT_FOUND for no such device, DC_ERR_INVALID for a
   place beyond MODEL_KEEP_PIN_MAX. */
DcStatus CoreActor_Pin(uint64_t ieee, int isPinned, int32_t x, int32_t y);

/* What Basic tells devices of the coordinator (ZclServer_SetIdentity): its model
   identifier, the radio's name, and its SW build id; set before the runtime runs. */
void CoreActor_SetIdentity(DcStr modelId, DcStr swBuild);
/* The vendor quirks zcl_server answers devices by (ZclServer_SetQuirks), read-only and
   outliving the actor; set before the runtime runs. */
void CoreActor_SetQuirks(const DdfQuirks *quirks);

/* Joining as --permit-join opens it once the network is up, for the seconds left it tells;
   set before the runtime runs. */
void CoreActor_SetPermitOnUp(uint8_t seconds);

/* On the core queue, for the REST API's actor: joining opened for seconds (Mgmt_Permit_Joining_req's,
   254 at most), or closed by 0, by network 0, logged; DC_ERR_STATE while the network is not up. */
DcStatus CoreActor_PermitJoin(uint8_t seconds);
/* The seconds joining stays open, as p4 opened it; 0: closed. */
uint32_t CoreActor_PermitLeft(void);

/* The device layer's every event, told to watch as the layer tells it, on the core
   queue: for the REST API's actor, which sends a request's handled event to its
   WebSocket. The event's pointers hold while it is told. One watcher; set before the
   runtime runs. */
typedef void (*CoreActorWatch)(void *context, const DeviceEvent *event);
void CoreActor_Watch(CoreActorWatch watch, void *context);

/* The model's every event, its items' changes among them, told to watch as the model tells
   it, on the core queue: for the REST API's actor, which sends legacy's changed events.
   One watcher; set before the runtime runs. */
typedef void (*CoreActorModelWatch)(void *context, const ModelEvent *event);
void CoreActor_WatchModel(CoreActorModelWatch watch, void *context);

/* The APS indications the model receives and the requests it sends (core_aps.h), told to
   watch on the core queue while they are wanted: for the REST API's actor, whose sockets
   may ask for them. None is made while they are not.
   One watcher; set before the runtime runs. */
typedef void (*CoreActorApsWatch)(void *context, const CoreAps *aps);
void CoreActor_WatchAps(CoreActorApsWatch watch, void *context);

/* The alarm system's parts changed (ALARM_PART_*), told to watch on the core queue: for the
   REST API's actor, which sends deCONZ v2's changed events of /alarmsystems. One watcher; set
   before the runtime runs. */
typedef void (*CoreActorAlarmWatch)(void *context, uint8_t parts);
void CoreActor_WatchAlarm(CoreActorAlarmWatch watch, void *context);

/* APS events wanted or not, from the core queue; their confirms awaited forgotten when not. */
void CoreActor_WantAps(int isWanted);

#endif /* CORE_ACTOR_H */
