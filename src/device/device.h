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

/* The devices' behaviour, on the model's data: a device that announces,
   or is first heard, interviewed and matched to its DDF; its bindings made in rounds,
   its items read as legacy's device tick polls them, its frames through its items' DDF
   functions, its requests' state changes and commands. Turned by its caller with the
   time, like Net: the network's events go in through the Device_On* calls, its requests
   come out through its sink, Devices.sink. Pure: no actor, no thread, no clock. */

#include <stdint.h>
#include "zcl_codec.h"
#include "model.h"
#include "ddf_index.h"
#include "ddf_load.h"
#include "net_types.h"
#include "device_item.h"
#include "interview.h"
#include "bind_round.h"
#include "item_read.h"
#include "state_change.h"

#define DEVICE_INTERVIEWS_AT_ONCE 4      /* well below the requests the network takes at once */
#define DEVICE_SCRATCH_BYTES (64 * 1024) /* what one DDF script makes in a run */
#define DEVICE_BINDINGS_AT_ONCE 4        /* rounds running: legacy waits while more requests than that are out */
#define DEVICE_LEARNED_MAX 128           /* IEEE addresses the network learnt that are no device of the table */
#define DEVICE_READ_BOOT_MS 8000         /* legacy's DEV_TICK_BOOT_TIME: the first visit after the network is up */
#define DEVICE_READ_TICK_MS 1000         /* TICK_INTERVAL_IDLE: from one device's visit to the next's */
#define DEVICE_READ_VISIT_MS 10000       /* TICK_INTERVAL_POLL_TIMOUT: the tick moves on from a visit not done */
#define DEVICE_REQUESTS_OUT_MAX 4        /* no visit while as many requests wait for their confirm, as legacy */
#define DEVICE_NEIGHBORS_FIRST_MS 30000  /* the first neighbour table read after the network is up */
#define DEVICE_NEIGHBORS_EVERY_MS 60000  /* between two tables read: slow, and never stopping */
#define DEVICE_NEIGHBORS_ANSWER_MS 10000 /* a page's answer awaited */
#define DEVICE_NEIGHBORS_RECORD_MAX 64   /* one table's records gathered; a router lists up to some 30 */
#define DEVICE_NEIGHBORS_PAGES_MAX 24    /* one table's pages asked */
#define DEVICE_UNREACHABLE_AFTER 16      /* MaxIdleApsConfirmErrors: more confirms failed in a row, not reachable */
#define DEVICE_REQUEST_MAX 32            /* requests open, every device's */
#define DEVICE_AWAKE_MS 8000             /* a sleeper heard within it is sent to, as legacy's reachable sleeper */
#define DEVICE_SEND_PAYLOAD_MAX 64       /* a command's frame's payload: within an APS frame of 82 octets beside the ZCL head */
#define DEVICE_REQUEST_COMMAND_MAX 8     /* commands in one request */
#define DEVICE_TRANSITION_SETTLE_MS 1000 /* a target judged so long after its move's transition */
#define DEVICE_MATCH_READ_MAX 4          /* items the interview reads for a device's matchexprs: the corpus's most is 1 */

/* An item's target, by its name, as a request gives it. */
typedef struct DeviceTarget
{
    DcStr name;
    JsValue value;
} DeviceTarget;

typedef enum DeviceRefusal
{
    DEVICE_REFUSED_NONE = 0,
    DEVICE_REFUSED_NO_DEVICE = 1,    /* none of the ieee, or one without resources */
    DEVICE_REFUSED_NO_RESOURCE = 2,  /* the device has no sub-device of the index */
    DEVICE_REFUSED_NO_ITEM = 3,      /* the sub-device has no item of the name */
    DEVICE_REFUSED_NOT_WRITABLE = 4, /* its write is of a kind p4 does not send; it sends zcl:attr of one
                                        attribute with a dt and an eval, zcl:cmd, and scripted ones */
    DEVICE_REFUSED_INVALID_VALUE = 5, /* the item does not take the value, or its write makes no value of its dt */
    DEVICE_REFUSED_COUNT = 6,        /* none asked, or more targets or commands than a request holds */
    DEVICE_REFUSED_FULL = 7,         /* DEVICE_REQUEST_MAX open */
    DEVICE_REFUSED_NO_COMMAND = 8,   /* the sub-device is offered no command of the name */
    DEVICE_REFUSED_NO_PARAM = 9,     /* a parameter the command has not, one it must be given, or one out of its type or range */
    DEVICE_REFUSED_NOT_KNOWN = 10,   /* a target's expression read an item neither heard nor the target of an open request */
    DEVICE_REFUSED_NO_TARGETS = 11,  /* a command with nothing to verify and nothing to send */
    DEVICE_REFUSED_NO_SEND = 12,     /* its send is no zcl:cmd with a cluster and a command */
    DEVICE_REFUSED_NOT_SENT = 13     /* a group's command the network did not take */
} DeviceRefusal;

/* A command, by its name, with the parameters a request gives it. */
typedef struct DeviceCommandIn
{
    DcStr name;
    uint32_t paramCount;
    const DeviceTarget *params;      /* each a parameter's name and its value */
} DeviceCommandIn;

/* A command's frame, made when it was asked for. */
typedef struct DeviceCommandFrame
{
    uint16_t cluster;
    uint8_t endpoint;
    uint8_t command;
    uint8_t frameControl;
    uint16_t mf;
    uint16_t sequence;              /* the ZCL sequence number it was sent with last; 0xffff: none */
    uint8_t length;
    uint8_t payload[DEVICE_SEND_PAYLOAD_MAX];
} DeviceCommandFrame;

/* An open request: its targets, as copies of their items set to the target, and its change. */
typedef struct DeviceRequest
{
    uint32_t id;                    /* the device layer's, never 0, never again in the run; 0: the slot is free */
    uint32_t device;                /* the device's slot in the table */
    uint32_t resource;              /* its sub-device, by its index among the device's */
    uint32_t count;
    uint32_t items[STATE_CHANGE_TARGET_MAX];        /* each target's item, by its index in the sub-device */
    uint32_t heardCounts[STATE_CHANGE_TARGET_MAX];  /* the item's ModelItem.heardCount when last looked at */
    uint16_t sequences[STATE_CHANGE_TARGET_MAX];    /* the ZCL sequence number of its last write; 0xffff: none */
    ModelItem targets[STATE_CHANGE_TARGET_MAX];
    uint32_t sendCount;             /* a request of commands: their frames, in order */
    DeviceCommandFrame sends[STATE_CHANGE_SEND_MAX];
    StateChange change;
    uint32_t madeMs;
} DeviceRequest;


typedef enum DeviceEventType
{
    DEVICE_EVENT_INTERVIEWED = 2,    /* device: it answered every question */
    DEVICE_EVENT_INTERVIEW_FAILED = 3,
    DEVICE_EVENT_ANNOUNCED = 5,      /* device: one it knew announced again, perhaps at a new address */
    DEVICE_EVENT_BOUND = 9,          /* device, binding: a Bind_rsp said SUCCESS */
    DEVICE_EVENT_REPORTING = 10,     /* device, binding, count: reports a Configure Reporting took */
    DEVICE_EVENT_BINDINGS_CHECKED = 11, /* device, count: a round done; count reports checked in it, each once */
    DEVICE_EVENT_BINDINGS_FAILED = 12,  /* device: a round failed after one that did not; tried again */
    DEVICE_EVENT_UNBOUND = 13,       /* device, stray: a binding the DDF no longer names, removed */
    DEVICE_EVENT_UNBIND_REFUSED = 14, /* device, stray: the device would not remove it */
    DEVICE_EVENT_HEARD = 17,         /* device: added on its first frame, without an announcement; interviewed */
    DEVICE_EVENT_POLLED = 18,        /* device: its first poll in this run, an awake; the others are counted */
    DEVICE_EVENT_SCRIPT_ERROR = 21,  /* device, resource, item, error: its parse's script failed, told once an item */
    DEVICE_EVENT_REQUEST_HANDLED = 22, /* device, request: it ended (its change's result), forgotten after this */
    DEVICE_EVENT_MOVE_REFUSED = 26   /* device, resource, item: a client's offset moved it past what it takes;
                                        left as it was */
} DeviceEventType;

/* What the device layer tells of what it does. */
typedef struct DeviceEvent
{
    DeviceEventType type;
    const ModelDevice *device;
    uint64_t ieee;
    const ModelResource *resource;
    const ModelItem *item;
    const BindRoundEntry *binding;
    BindRoundStray stray;           /* UNBOUND and UNBIND_REFUSED: held here, as the round keeps none */
    uint32_t count;
    const JsError *error;           /* SCRIPT_ERROR: valid while the event is told */
    const DeviceRequest *request;   /* REQUEST_HANDLED: valid while the event is told */
} DeviceEvent;

/* An item of the device's own that a matchexpr of its DDFs reads, read in its interview
   by its generic item's read function. */
typedef struct DeviceMatchRead
{
    DcAtom name;                    /* attr/zonetype */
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
    DeviceMatchRead matchReads[DEVICE_MATCH_READ_MAX];
    int isMatched;                  /* the DDFs were asked, once it was interviewed */
    DdfMatch ddf;
    const DdfDevice *ddfDevice;     /* the DDF its resources are of; 0: none */
    Interview interview;
    uint16_t awaitedCluster;        /* the answer the current step waits for */
    BindRound bind;                 /* its bindings, once it has resources */
    uint32_t bindFailures;          /* rounds failed in a row */
    int isPolled;                   /* polled in this run: told once */
    ItemRead read;                  /* as legacy polls its items */
    uint32_t confirmsFailed;        /* in a row */
    uint32_t changeSending;         /* the request whose send is out, its slot + 1; 0: none */
    uint32_t changeStep;            /* every send of its requests counted: their tag's step */
    uint8_t readSequence;           /* the ZCL sequence number of its last read */
} DeviceState;

typedef struct DeviceSink
{
    /* DC_OK when the request went to the network, which then confirms it */
    DcStatus (*request)(void *context, const NetDataRequest *request);
    void (*event)(void *context, const DeviceEvent *event);
    void *context;
} DeviceSink;

/* The round of neighbour tables: the coordinator's and
   each reachable router's in turn, by Mgmt_Lqi_req, page by page, a table replaced in the
   model once read whole (model_neighbor.h); the coordinator's by its APS loopback. */
typedef struct DeviceNeighborRound
{
    uint8_t isScheduled;            /* the network is up: nextAtMs holds */
    uint8_t isReading;              /* a table is being read: deadlineMs holds */
    uint8_t owner;                  /* the one read: a device's index, or MODEL_NEIGHBOR_COORDINATOR */
    uint8_t step;                   /* the ZDP sequence number and the tag's step of the page asked */
    uint8_t startIndex;
    uint8_t pages;
    uint16_t address;
    uint32_t cursor;                /* the next to read: 0 the coordinator, i + 1 device i */
    uint32_t deadlineMs;
    uint32_t nextAtMs;
    uint32_t count;
    ZdpCodecLqiRecord records[DEVICE_NEIGHBORS_RECORD_MAX];
    uint32_t tablesRead;
    uint32_t tablesFailed;          /* no answer, a refusal, or a send that failed */
} DeviceNeighborRound;

/* The names of the items the layer's sensor behaviour looks up, added when it is made. */
typedef struct DeviceSensorNames
{
    DcAtom presence;                /* state/presence and state/vibration: back to false after duration */
    DcAtom vibration;
    DcAtom duration;                /* config/duration */
    DcAtom offset;                  /* config/offset: moves temperature and humidity */
    DcAtom temperature;
    DcAtom humidity;
    DcAtom thermostat;              /* ZHAThermostat: a sub-device of the type no offset moves */
} DeviceSensorNames;

/* The device layer's state, the caller's, beside the model it acts on, which outlives it. */
typedef struct Devices
{
    Model *model;
    DeviceSensorNames sensorNames;
    DeviceSink sink;
    NetInfo network;                /* the network's state as it told it last */
    const DdfIndex *ddfIndex;       /* the DDFs, read-only; 0: none */
    DdfLoad *ddfLoad;               /* those compiled, compiling a match's when asked for */
    const DdfGeneric *generic;      /* the generic commands and items, read-only; 0: none */
    uint32_t ddfStatusMask;
    uint32_t running;               /* interviews running now */
    int isNodesListed;              /* the kept devices were read whole (Device_KnowAllNodes) */
    int isNodeMissed;               /* a device the table, or a learnt address the list, had no room for */
    uint32_t learnedCount;
    uint64_t learned[DEVICE_LEARNED_MAX];
    Arena scratch;                  /* a script run's, rewound after it */
    uint64_t scratchStorage[DEVICE_SCRATCH_BYTES / 8];
    uint32_t requestsOut;           /* sent, not confirmed yet */
    int hasReadTick;                /* the network is up: devices are visited */
    uint32_t nextVisitMs;
    uint32_t readIter;              /* the device the tick visits next */
    uint32_t visiting;              /* the device the tick visits now, its index + 1; 0: none */
    uint32_t visitStartMs;
    uint32_t lastRequestId;
    uint8_t zclSequence;            /* the last a read or a request's frame was sent with: one count, as legacy's
                                       zclNextSequenceNumber, so no answer is taken for another's */
    DeviceRequest requests[DEVICE_REQUEST_MAX];
    DeviceNeighborRound neighbors;
    ModelKeptDevice remade;         /* scratch: a device's kept state, its groups, while its resources are made again */
    ModelKeptItem remadeItems[MODEL_KEEP_ITEMS_WRITE_MAX];  /* and its items' values */
    ModelResourceSpec specs[MODEL_RESOURCE_MAX];            /* scratch: a device's resources while they are made */
    ModelItemSpec specItems[MODEL_ITEM_MAX];
    DeviceState states[MODEL_DEVICE_MAX];
    const DdfSubDevice *subDevices[MODEL_RESOURCE_MAX];     /* each model resource's sub-device, by its index */
    DeviceItem items[MODEL_ITEM_MAX];                       /* beside each model item, by its index */
} Devices;

void Device_Init(Devices *devices, Model *model, const DeviceSink *sink);

/* The device layer's event of type for the device, handed to its sink. */
void Device_Tell(Devices *devices, DeviceEventType type, const ModelDevice *device, uint64_t ieee);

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

/* What the device layer keeps beside the model's item, and its DDF item. */
DeviceItem *Device_ItemOf(Devices *devices, const ModelItem *item);
const DeviceItem *Device_ItemOfConst(const Devices *devices, const ModelItem *item);
const DdfItem *Device_DdfItem(const Devices *devices, const ModelItem *item);
/* The sub-device of the DDF the model's resource was made from. */
const DdfSubDevice *Device_SubDeviceOf(const Devices *devices, const ModelResource *resource);

/* 1 when its DDF writes the item to the device: a request sets it (Device_Request). */
int Device_IsItemWritten(const Devices *devices, const ModelItem *item);
/* 1 when its value comes from the device: its DDF parses or reads it, or it is the device's
   own (a reference). */
int Device_IsItemFromDevice(const Devices *devices, const ModelItem *item);

/* The device's sub-device's item set to value by a client, as deCONZ v2's REST sets an item it
   keeps alone (a sensor's config/offset, its name): kept and told as one the device set, but
   not heard from it; an offset changed moves the sub-device's temperature and humidity at
   once, as deCONZ v2's REST does. MODEL_ITEM_REFUSED for a value the item does not take, or a
   reference. */
ModelItemResult Device_SetItem(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                               const ModelValue *value);

/* The DDFs an interviewed device is matched to, of the statuses in statusMask, each compiled
   by load when a match first asks for it; load outlives the model, and its index does not
   change while it is used. */
void Device_SetDdf(Devices *devices, DdfLoad *load, uint32_t statusMask);

/* The generic commands a sub-device is offered, with its DDF's changes, and the generic items whose reads the interview takes before the match, each
   item defined in the model (Model_DefineItem), and the device's own resource's
   (Model_DefineDevice); generic outlives the model and does not change while it is used;
   set before a device is added. */
void Device_SetCommands(Devices *devices, const DdfGeneric *generic);

/* The network's state: once it is up, its coordinator's address, which every unicast
   binding names, and the rounds of devices that waited for it start. */
void Device_OnState(Devices *devices, const NetInfo *info, uint32_t nowMs);

void Device_OnJoined(Devices *devices, const NetJoined *joined, uint32_t nowMs);

/* A frame from a device; what the layer made of it, for zcl_server's answer: TAKEN when an
   item's parse ran on it, else NOT_TAKEN. */
ZclCodecTaken Device_OnIndication(Devices *devices, const NetDataIndication *indication, uint32_t nowMs);

/* A device deleted: asked to leave by a ZDP Mgmt_Leave_req,
   then released as one that leaves, its resources and requests ended, but not kept as known
   for the rest of the run; DC_ERR_NOT_FOUND for one the model does not hold. Its rows and the
   network's link key of it are the caller's to have deleted and forgotten. */
DcStatus Device_Delete(Devices *devices, uint64_t ieee, uint32_t nowMs);

/* The next ZCL sequence number of a read or a request's frame, zcl_server's own among them. */
uint8_t Device_NextSequence(Devices *devices);

/* Another behaviour's answer to device, zcl_server's, tagged as an answer and sent within
   the layer's budget of requests out, which its confirm frees as any. */
DcStatus Device_SendAnswer(Devices *devices, const ModelDevice *device, NetDataRequest *request);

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
   DEVICE_LEARNED_MAX, end it for the run. */
void Device_KnowAllNodes(Devices *devices);

/* Nodes the network itself keeps, its children and link-key holders, known as learnt
   addresses are. */
void Device_RestoreNodes(Devices *devices, const uint64_t *ieees, uint32_t count);
/* 1 for a node known though the table holds no device of it (Device_Learn). */
int Device_IsLearned(const Devices *devices, uint64_t ieee);
/* Such a node no longer known: one deleted. */
void Device_Unlearn(Devices *devices, uint64_t ieee);

/* A request of the device's sub-device of index resource: count targets set by its
   items' write functions, each checked before any is sent, a later target of the same
   item taking the place of an earlier; it replaces an open one of the same items in the
   same order. Its id, sent at once when the device may be sent to; 0 and *refusal, with
   the target refused in *refused, when it is refused whole. */
uint32_t Device_Request(Devices *devices, uint64_t ieee, uint32_t resource, const DeviceTarget *targets, uint32_t count,
                       uint32_t nowMs, DeviceRefusal *refusal, uint32_t *refused);

/* A request of the device's sub-device of index resource: count commands, each with its
   parameters, run in order. Every command checked before any is
   sent: offered to the sub-device, its parameters known, given or defaulted and in range,
   its targets' values computed, each from the items as they are to be, and its send's
   payload. Their targets make one state change, a later command's target of an item
   taking an earlier one's place; their sends go in order. An open request of commands
   that shares a target item or a send's cluster with it gives up its targets: replaced
   once its sends are out, else they still go and it ends once they are confirmed. As
   Device_Request otherwise. */
uint32_t Device_RequestCommands(Devices *devices, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                               uint32_t count, uint32_t nowMs, DeviceRefusal *refusal, uint32_t *refused);

/* A light of a group: its device and the index of its sub-device. */
typedef struct DeviceGroupMember
{
    uint64_t ieee;
    uint32_t resource;
} DeviceGroupMember;

/* A group's commands, as deCONZ v2's setGroupState sends them: each a groupcast to address,
   endpoint 0xff, the generic command's frame (devices/generic/commands), its parameters
   checked and its payload made with the sub-device of the first of members the command is
   offered to. A command none of them is offered is left out, as deCONZ v2's groupcast of it
   is one no light acts on; one that is no generic command refused. Nothing is set of any light's items: what each member did is read
   back (Device_ReadNow). Every command checked before any is sent; the refusal and the index
   of the command refused, else DEVICE_REFUSED_NONE once each was sent; DEVICE_REFUSED_NO_DEVICE
   when no member is a device with resources. */
DeviceRefusal Device_RequestGroup(Devices *devices, uint16_t address, const DeviceGroupMember *members,
                                  uint32_t memberCount, const DeviceCommandIn *commands, uint32_t count,
                                  uint32_t *refused);

/* The device's sub-device's item of name read at the device's next visit, though its
   interval has not passed: 0 when it has none, or none with a read function. */
int Device_ReadNow(Devices *devices, uint64_t ieee, uint32_t resource, const char *name);

/* The commands the device's sub-device of index resource is offered: the generic ones
   whose required items it has, as its DDF changes them, and its DDF's own; *out the
   index-th, merged, 1, or 0 past the last. */
int Device_CommandAt(const Devices *devices, const ModelDevice *device, uint32_t resource, uint32_t index,
                    DdfCommand *out);

/* The command of name the sub-device is offered, merged into *out; 0 when none. */
int Device_CommandOf(const Devices *devices, const ModelDevice *device, uint32_t resource, DcStr name,
                    DdfCommand *out);

/* The open request of id; 0 when none is open of it, its event told. */
const DeviceRequest *Device_RequestOf(const Devices *devices, uint32_t id);

/* item of the device's sub-device as it is to be: the target of its newest open request, else
   itself, as a command's run sees it. */
const ModelItem *Device_ItemToBe(const Devices *devices, const ModelDevice *device, uint32_t resource,
                                 const ModelItem *item);

/* The open request of id ended as cancelled, and told; what was sent of it stays sent.
   DC_ERR_NOT_FOUND when none is open of it. */
DcStatus Device_Cancel(Devices *devices, uint32_t id, uint32_t nowMs);

#endif /* DEVICE_H */
