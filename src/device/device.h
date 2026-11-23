/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEVICE_H
#define DEVICE_H

/* The devices' behaviour, on the model's data (layers-plan.md): a device that announces,
   or is first heard, interviewed and matched to its DDF; its bindings made in rounds,
   its items read as legacy's device tick polls them, its frames through its items' DDF
   functions, its requests' state changes and commands. Turned by its caller with the
   time, like Net: the network's events go in through the Device_On* calls, its requests
   come out through the model's sink. Pure: no actor, no thread, no clock. */

#include <stdint.h>
#include "model.h"

/* The DDFs an interviewed device is matched to, of the statuses in statusMask; ddf
   outlives the model and does not change while it is used. */
void Device_SetDdf(Model *model, const DdfIndex *ddf, uint32_t statusMask);

/* The generic commands a sub-device is offered, with its DDF's changes (ddf-commands.md
   §6), and the generic items whose reads the interview takes before the match;
   generic outlives the model and does not change while it is used. */
void Device_SetCommands(Model *model, const DdfGeneric *generic);

/* The network's state: once it is up, its coordinator's address, which every unicast
   binding names, and the rounds of devices that waited for it start. */
void Device_OnState(Model *model, const NetInfo *info, uint32_t nowMs);

void Device_OnJoined(Model *model, const NetJoined *joined, uint32_t nowMs);

void Device_OnIndication(Model *model, const NetDataIndication *indication, uint32_t nowMs);

void Device_OnConfirm(Model *model, const NetDataConfirm *confirm, uint32_t nowMs);

void Device_OnLeft(Model *model, const NetLeft *left, uint32_t nowMs);

void Device_OnAddress(Model *model, const NetAddressChange *address);

/* A child's poll: it is awake, as legacy takes a MAC Data Request (`handleMacDataRequest`), and what
   waited for it, an interview or a binding round, goes on now. */
void Device_OnPolled(Model *model, const NetPolled *polled, uint32_t nowMs);

/* Every deadline due at nowMs. */
void Device_Turn(Model *model, uint32_t nowMs);

/* 1 while some interview, binding round or read waits for a deadline, or the network is
   up and the next visit is due, the earliest in *atMs. */
int Device_NextDeadline(const Model *model, uint32_t nowMs, uint32_t *atMs);

/* The devices an earlier run kept: each one known without an interview, matched and
   given its resources when what it holds allows, and its first binding round started
   once the coordinator is known, a sleeper's when it is next heard. One the model knows
   already, heard in this run before, keeps what this run learnt. */
void Device_Restore(Model *model, const ModelKeptDevice *kept, uint32_t count, uint32_t nowMs);

/* Every node of the network is known now: the kept devices were read whole. From then on
   a node is known when it is the coordinator, a device of the table, or an address the
   network learnt; a device the table had no room for, or more learnt addresses than
   MODEL_LEARNED_MAX, end it for the run. */
void Device_KnowAllNodes(Model *model);

/* Nodes the network itself keeps, its children and link-key holders, known as learnt
   addresses are. */
void Device_RestoreNodes(Model *model, const uint64_t *ieees, uint32_t count);

/* A request of the device's sub-device of index resource: count targets set by its
   items' write functions, each checked before any is sent, a later target of the same
   item taking the place of an earlier; it replaces an open one of the same items in the
   same order. Its id, sent at once when the device may be sent to; 0 and *refusal, with
   the target refused in *refused, when it is refused whole. */
uint32_t Device_Request(Model *model, uint64_t ieee, uint32_t resource, const ModelTarget *targets, uint32_t count,
                       uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused);

/* A request of the device's sub-device of index resource: count commands, each with its
   parameters, run in order (ddf-commands.md §7). Every command checked before any is
   sent: offered to the sub-device, its parameters known, given or defaulted and in range,
   its targets' values computed, each from the items as they are to be, and its send's
   payload. Their targets make one state change, a later command's target of an item
   taking an earlier one's place; their sends go in order. As Device_Request otherwise. */
uint32_t Device_RequestCommands(Model *model, uint64_t ieee, uint32_t resource, const ModelCommandIn *commands,
                               uint32_t count, uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused);

/* The commands the device's sub-device of index resource is offered: the generic ones
   whose required items it has, as its DDF changes them, and its DDF's own; *out the
   index-th, merged, 1, or 0 past the last. */
int Device_CommandAt(const Model *model, const ModelDevice *device, uint32_t resource, uint32_t index,
                    DdfCommand *out);

/* The command of name the sub-device is offered, merged into *out; 0 when none. */
int Device_CommandOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name,
                    DdfCommand *out);

/* The open request of id; 0 when none is open of it, its event told. */
const ModelRequest *Device_RequestOf(const Model *model, uint32_t id);

/* The open request of id ended as cancelled, and told; what was sent of it stays sent.
   DC_ERR_NOT_FOUND when none is open of it. */
DcStatus Device_Cancel(Model *model, uint32_t id, uint32_t nowMs);

#endif /* DEVICE_H */
