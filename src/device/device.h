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

/* An item of the device's own that a matchexpr of its DDFs reads, read in its interview
   by its generic item's read function (docs/internals/interview-parity.md). */
typedef struct DeviceMatchRead
{
    DcAtom name;                    /* attr/zonetype or attr/otaversion */
    uint8_t endpoint;               /* the first serving the cluster */
    uint16_t cluster;
    uint16_t attribute;
    uint16_t mf;                    /* 0: none */
} DeviceMatchRead;

/* What a device does now, by its slot in the model's table: its interview, its match,
   its binding round, its reads and its requests' sends. */
typedef struct DeviceState
{
    int isWaiting;                  /* to be interviewed once fewer run at once */
    uint32_t matchReadCount;        /* what its interview reads before the match */
    DeviceMatchRead matchReads[MODEL_MATCH_READ_MAX];
    int isMatched;                  /* the DDFs were asked, once it was interviewed */
    DdfMatch ddf;
    Interview interview;
    uint16_t awaitedCluster;        /* the answer the current step waits for */
    ModelBind bind;                 /* its bindings, once it has resources */
    uint32_t bindFailures;          /* rounds failed in a row */
    int isPolled;                   /* polled in this run: told once */
    ModelRead read;                 /* its items read, as legacy polls them (model_read.h) */
    uint32_t confirmsFailed;        /* in a row */
    uint32_t changeSending;         /* the request whose send is out, its slot + 1; 0: none */
    uint32_t changeStep;            /* every send of its requests counted: their tag's step */
    uint8_t readSequence;           /* the ZCL sequence number of its last read */
} DeviceState;

typedef struct DeviceSink
{
    /* DC_OK when the request went to the network, which then confirms it */
    DcStatus (*request)(void *context, const NetDataRequest *request);
    void *context;
} DeviceSink;

/* The device layer's state, the caller's, beside the model it acts on, which outlives it. */
typedef struct Devices
{
    Model *model;
    DeviceSink sink;
    const DdfIndex *ddf;            /* the DDFs, read-only; 0: none */
    const DdfGeneric *generic;      /* the generic commands and items, read-only; 0: none */
    uint32_t ddfStatusMask;
    uint32_t running;               /* interviews running now */
    int isNodesListed;              /* the kept devices were read whole (Device_KnowAllNodes) */
    int isNodeMissed;               /* a device the table had no room for, or a learnt address */
    uint32_t learnedCount;
    uint64_t learned[MODEL_LEARNED_MAX];
    Arena scratch;                  /* a script run's, rewound after it */
    uint64_t scratchStorage[MODEL_SCRATCH_BYTES / 8];
    uint32_t requestsOut;           /* sent, not confirmed yet */
    int hasReadTick;                /* the network is up: devices are visited */
    uint32_t readAtMs;              /* the next visit */
    uint32_t readIter;              /* the device the tick visits next */
    uint32_t visiting;              /* the device the tick visits now, its index + 1; 0: none */
    uint32_t visitStartMs;
    uint32_t requestId;             /* the last given */
    uint8_t zclSequence;            /* the last a read or a request's frame was sent with: one count, as legacy's
                                       zclNextSequenceNumber, so no answer is taken for another's */
    ModelRequest requests[MODEL_REQUEST_MAX];
    ModelKeptDevice remade;         /* scratch: a device's kept state, its groups, while its resources are made again */
    ModelKeptItem remadeItems[MODEL_KEEP_ITEMS_WRITE_MAX];  /* and its items' values */
    DeviceState states[MODEL_DEVICE_MAX];
} Devices;

void Device_Init(Devices *devices, Model *model, const DeviceSink *sink);

/* A device of ieee added to the model's table, its state new; 0 when it is full. */
ModelDevice *Device_Add(Devices *devices, uint64_t ieee);

/* The resources of a device matched without doubt (Model_MakeResources), its bindings and
   reads set up for them, and told. */
void Device_MakeResources(Devices *devices, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs);

/* What of device is to be kept (Model_Keep), once it was interviewed: 1 and *out, or 0. */
int Device_Keep(const Devices *devices, const ModelDevice *device, ModelKeptDevice *out);

/* The state of the model's device. */
DeviceState *Device_StateOf(Devices *devices, const ModelDevice *device);
const DeviceState *Device_StateOfConst(const Devices *devices, const ModelDevice *device);

/* The DDFs an interviewed device is matched to, of the statuses in statusMask; ddf
   outlives the model and does not change while it is used. */
void Device_SetDdf(Devices *devices, const DdfIndex *ddf, uint32_t statusMask);

/* The generic commands a sub-device is offered, with its DDF's changes (ddf-commands.md
   §6), and the generic items whose reads the interview takes before the match;
   generic outlives the model and does not change while it is used. */
void Device_SetCommands(Devices *devices, const DdfGeneric *generic);

/* The network's state: once it is up, its coordinator's address, which every unicast
   binding names, and the rounds of devices that waited for it start. */
void Device_OnState(Devices *devices, const NetInfo *info, uint32_t nowMs);

void Device_OnJoined(Devices *devices, const NetJoined *joined, uint32_t nowMs);

void Device_OnIndication(Devices *devices, const NetDataIndication *indication, uint32_t nowMs);

void Device_OnConfirm(Devices *devices, const NetDataConfirm *confirm, uint32_t nowMs);

void Device_OnLeft(Devices *devices, const NetLeft *left, uint32_t nowMs);

void Device_OnAddress(Devices *devices, const NetAddressChange *address);

/* A child's poll: it is awake, as legacy takes a MAC Data Request (`handleMacDataRequest`), and what
   waited for it, an interview or a binding round, goes on now. */
void Device_OnPolled(Devices *devices, const NetPolled *polled, uint32_t nowMs);

/* Every deadline due at nowMs. */
void Device_Turn(Devices *devices, uint32_t nowMs);

/* 1 while some interview, binding round or read waits for a deadline, or the network is
   up and the next visit is due, the earliest in *atMs. */
int Device_NextDeadline(const Devices *devices, uint32_t nowMs, uint32_t *atMs);

/* The devices an earlier run kept: each one known without an interview, matched and
   given its resources when what it holds allows, and its first binding round started
   once the coordinator is known, a sleeper's when it is next heard. One the model knows
   already, heard in this run before, keeps what this run learnt. */
void Device_Restore(Devices *devices, const ModelKeptDevice *kept, uint32_t count, uint32_t nowMs);

/* Every node of the network is known now: the kept devices were read whole. From then on
   a node is known when it is the coordinator, a device of the table, or an address the
   network learnt; a device the table had no room for, or more learnt addresses than
   MODEL_LEARNED_MAX, end it for the run. */
void Device_KnowAllNodes(Devices *devices);

/* Nodes the network itself keeps, its children and link-key holders, known as learnt
   addresses are. */
void Device_RestoreNodes(Devices *devices, const uint64_t *ieees, uint32_t count);

/* A request of the device's sub-device of index resource: count targets set by its
   items' write functions, each checked before any is sent, a later target of the same
   item taking the place of an earlier; it replaces an open one of the same items in the
   same order. Its id, sent at once when the device may be sent to; 0 and *refusal, with
   the target refused in *refused, when it is refused whole. */
uint32_t Device_Request(Devices *devices, uint64_t ieee, uint32_t resource, const ModelTarget *targets, uint32_t count,
                       uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused);

/* A request of the device's sub-device of index resource: count commands, each with its
   parameters, run in order (ddf-commands.md §7). Every command checked before any is
   sent: offered to the sub-device, its parameters known, given or defaulted and in range,
   its targets' values computed, each from the items as they are to be, and its send's
   payload. Their targets make one state change, a later command's target of an item
   taking an earlier one's place; their sends go in order. As Device_Request otherwise. */
uint32_t Device_RequestCommands(Devices *devices, uint64_t ieee, uint32_t resource, const ModelCommandIn *commands,
                               uint32_t count, uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused);

/* The commands the device's sub-device of index resource is offered: the generic ones
   whose required items it has, as its DDF changes them, and its DDF's own; *out the
   index-th, merged, 1, or 0 past the last. */
int Device_CommandAt(const Devices *devices, const ModelDevice *device, uint32_t resource, uint32_t index,
                    DdfCommand *out);

/* The command of name the sub-device is offered, merged into *out; 0 when none. */
int Device_CommandOf(const Devices *devices, const ModelDevice *device, uint32_t resource, const char *name,
                    DdfCommand *out);

/* The open request of id; 0 when none is open of it, its event told. */
const ModelRequest *Device_RequestOf(const Devices *devices, uint32_t id);

/* The open request of id ended as cancelled, and told; what was sent of it stays sent.
   DC_ERR_NOT_FOUND when none is open of it. */
DcStatus Device_Cancel(Devices *devices, uint32_t id, uint32_t nowMs);

#endif /* DEVICE_H */
