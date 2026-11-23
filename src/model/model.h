/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_H
#define MODEL_H

/* The model: the devices of a network and what they are, as far as
   p4 knows them yet. A device enters the table when it announces itself, or when it is
   first heard, and is then interviewed (interview.h); what the answers say is kept with it, and once its
   manufacturer and model are known, which DDF describes it (ddf_index.h).

   Like Net, a Model is turned by its caller with the time and has no actor, thread or
   clock: the network's events go in through the Model_On* calls, its requests come
   out through the sink, and so do its own events. The caller owns the struct, which
   is large. A device it never saw announce enters the table on its first frame, when the
   network knows the sender's IEEE address, and is interviewed then; one the network does not
   know either is only counted.

   A device matched to a DDF without doubt gets its resources: one a sub-device, with
   its items (model_item.h). A ZCL frame it sends then goes through each item's parse
   function as legacy deCONZ's does (model_parse.h), and an item set comes out as an
   event. Its DDF's bindings and reporting are made and checked in rounds
   (model_bind.h), once the network is up and the coordinator's address known.

   A request sets a sub-device's items to their targets: a state change (model_change.h)
   in the model's queue, sent when the device may be sent to, a device's before its
   reads, its id the model's, its end told once (MODEL_EVENT_REQUEST_HANDLED) and then
   forgotten (docs/internals/state-change-parity.md). */

#include <stdint.h>
#include "dc_status.h"
#include "ddf_index.h"
#include "arena.h"
#include "ddf_compile.h"
#include "interview.h"
#include "model_bind.h"
#include "model_item.h"
#include "zcl_codec.h"
#include "zdp_codec.h"
#include "model_keep.h"
#include "model_read.h"
#include "model_change.h"
#include "js_value.h"
#include "net_types.h"
#include "dc_atom.h"

#define MODEL_DEVICE_MAX 64
#define MODEL_INTERVIEWS_AT_ONCE 4      /* well below the network's 32 requests at once */
#define MODEL_ENDPOINT 0x01             /* the coordinator's own, which ZCL frames leave from */
#define MODEL_RESOURCE_MAX 256          /* every device's sub-devices: 4 a device; one DDF has 12 */
#define MODEL_ITEM_MAX 2048             /* their items: 32 a device; one sub-device has 57 */
#define MODEL_SCRATCH_BYTES (64 * 1024) /* what one DDF script makes in a run */
#define MODEL_BINDINGS_AT_ONCE 4        /* rounds running: legacy waits while more than 4 requests are out */
#define MODEL_CAPABILITY_RX_ON 0x08     /* the capability's receiver on when idle */
#define MODEL_LEARNED_MAX 128           /* IEEE addresses the network learnt that are no device of the table */
#define MODEL_READ_BOOT_MS 8000         /* legacy's DEV_TICK_BOOT_TIME: the first visit after the network is up */
#define MODEL_READ_TICK_MS 1000         /* TICK_INTERVAL_IDLE: a device visited each second */
#define MODEL_READ_VISIT_MS 10000       /* TICK_INTERVAL_POLL_TIMOUT: the tick moves on from a visit not done */
#define MODEL_REQUESTS_OUT_MAX 4        /* no visit while as many requests wait for their confirm, as legacy */
#define MODEL_UNREACHABLE_AFTER 16      /* MaxIdleApsConfirmErrors: more confirms failed in a row, not reachable */
#define MODEL_REQUEST_MAX 32            /* requests open, every device's */
#define MODEL_AWAKE_MS 8000             /* a sleeper heard within it is sent to, as legacy's reachable sleeper */
#define MODEL_SEND_PAYLOAD_MAX 64       /* a command's frame's payload: an APS frame of 82 octets less the ZCL head */
#define MODEL_REQUEST_COMMAND_MAX 8     /* commands in one request */
#define MODEL_MATCH_READ_MAX 4          /* items the interview reads for a device's matchexprs: the corpus's most is 1 */

/* A sub-device's resource: its items are model->items[firstItem..], in the DDF's order. */
typedef struct ModelResource
{
    const DdfSubDevice *ddf;
    uint8_t endpoint;               /* the sub-device's own, its uniqueid's */
    uint32_t firstItem;
    uint32_t itemCount;
} ModelResource;

/* An item of the device's own that a matchexpr of its DDFs reads, read in its interview
   by its generic item's read function (docs/internals/interview-parity.md). */
typedef struct ModelMatchRead
{
    DcAtom name;                    /* attr/zonetype or attr/otaversion */
    uint8_t endpoint;               /* the first serving the cluster */
    uint16_t cluster;
    uint16_t attribute;
    uint16_t mf;                    /* 0: none */
} ModelMatchRead;

typedef struct ModelDevice
{
    int isUsed;
    int isWaiting;                  /* to be interviewed once fewer run at once */
    uint64_t ieee;
    uint16_t networkAddress;
    uint8_t capability;
    int hasNodeDesc;
    uint8_t nodeDesc[ZDP_CODEC_NODE_DESC_LEN];
    uint32_t endpointCount;
    uint8_t endpoints[ZDP_CODEC_ENDPOINT_MAX];
    uint32_t simpleCount;           /* simple descriptors read, in endpoint order */
    ZdpSimpleDesc simple[ZDP_CODEC_ENDPOINT_MAX];
    uint8_t basicEndpoint;          /* 0: none serves Basic */
    DcAtom manufacturer;            /* atoms of the model's table, as Basic and legacy's items give them; 0: none */
    DcAtom model;
    uint32_t otaVersion;            /* legacy's attr/otaversion of the device: as kept in zcl_values, else 0 */
    uint16_t zoneType;              /* its attr/zonetype, as kept in zcl_values, else 0 */
    uint8_t hasZoneType;            /* a kept or read zone type; the item is the device's too when it serves IAS Zone */
    uint8_t zoneTypeEndpoint;       /* the endpoint it was read from in this run, to be kept; 0: not read */
    uint8_t otaVersionEndpoint;
    uint32_t matchReadCount;        /* what its interview reads before the match */
    ModelMatchRead matchReads[MODEL_MATCH_READ_MAX];
    int isMatched;                  /* the DDFs were asked, once it was interviewed */
    DdfMatch ddf;
    const DdfDevice *ddfDevice;     /* the DDF its resources are of; 0: none */
    uint32_t firstResource;         /* model->resources[firstResource..] */
    uint32_t resourceCount;
    Interview interview;
    uint16_t awaitedCluster;        /* the answer the current step waits for */
    ModelBind bind;                 /* its bindings, once it has resources */
    uint32_t bindFailures;          /* rounds failed in a row */
    int isKept;                     /* known from an earlier run (model_keep.h), not interviewed in this one */
    int isHeard;                    /* heard in this run: a kept sleeper's round waits for it */
    int isAnnounced;                /* announced in this run: its capability is the announcement's */
    int isPolled;                   /* polled in this run: told once */
    uint32_t heardMs;               /* when a frame or a poll of it came last, while isHeard */
    uint32_t framesIn;              /* in this run: frames from it */
    uint32_t framesOut;             /* requests to it the network confirmed, sent or failed */
    uint32_t framesFailed;          /* of those, failed */
    ModelRead read;                 /* its items read, as legacy polls them (model_read.h) */
    uint32_t confirmsFailed;        /* in a row */
    int isUnreachable;              /* more than MODEL_UNREACHABLE_AFTER failed in a row: not visited until heard */
    uint32_t changeSending;         /* the request whose send is out, its slot + 1; 0: none */
    uint32_t changeStep;            /* every send of its requests counted: their tag's step */
    uint8_t readSequence;           /* the ZCL sequence number of its last read */
} ModelDevice;

/* An item's target, by its name, as a request gives it. */
typedef struct ModelTarget
{
    const char *name;
    JsValue value;
} ModelTarget;

typedef enum ModelRefusal
{
    MODEL_REFUSED_NONE = 0,
    MODEL_REFUSED_NO_DEVICE = 1,    /* none of the ieee, or one without resources */
    MODEL_REFUSED_NO_RESOURCE = 2,  /* the device has no sub-device of the index */
    MODEL_REFUSED_NO_ITEM = 3,      /* the sub-device has no item of the name */
    MODEL_REFUSED_NOT_WRITABLE = 4, /* its write is no zcl:attr of one attribute, a dt and an eval */
    MODEL_REFUSED_INVALID_VALUE = 5, /* the item does not take the value, or its write makes no value of its dt */
    MODEL_REFUSED_COUNT = 6,        /* no target, or more than MODEL_CHANGE_TARGET_MAX */
    MODEL_REFUSED_FULL = 7,         /* MODEL_REQUEST_MAX open */
    MODEL_REFUSED_NO_COMMAND = 8,   /* the sub-device is offered no command of the name */
    MODEL_REFUSED_NO_PARAM = 9,     /* a parameter the command has not, one it must be given, or one out of its type or range */
    MODEL_REFUSED_NOT_KNOWN = 10,   /* a target's expression read an item neither heard nor the target of an open request */
    MODEL_REFUSED_NO_TARGETS = 11,  /* a command with nothing to verify: how it ends is not decided (ddf-commands.md §9) */
    MODEL_REFUSED_NO_SEND = 12      /* its send is no zcl:cmd with a cluster and a command */
} ModelRefusal;

/* A command, by its name, with the parameters a request gives it. */
typedef struct ModelCommandIn
{
    const char *name;
    uint32_t paramCount;
    const ModelTarget *params;      /* each a parameter's name and its value */
} ModelCommandIn;

/* A command's frame, made when it was asked for (ddf-commands.md §3). */
typedef struct ModelSend
{
    uint16_t cluster;
    uint8_t endpoint;
    uint8_t command;
    uint8_t frameControl;
    uint16_t mf;
    uint16_t sequence;              /* the ZCL sequence number it was sent with last; 0xffff: none */
    uint8_t length;
    uint8_t payload[MODEL_SEND_PAYLOAD_MAX];
} ModelSend;

/* An open request: its targets, as copies of their items set to the target, and its change. */
typedef struct ModelRequest
{
    uint32_t id;                    /* the model's, never 0, never again in the run; 0: the slot is free */
    uint32_t device;                /* the device's slot in the table */
    uint32_t resource;              /* its sub-device, by its index among the device's */
    uint32_t count;
    uint32_t items[MODEL_CHANGE_TARGET_MAX];        /* each target's item, by its index in the sub-device */
    uint32_t heardCounts[MODEL_CHANGE_TARGET_MAX];  /* the item's ModelItem.heardCount when last looked at */
    uint16_t sequences[MODEL_CHANGE_TARGET_MAX];    /* the ZCL sequence number of its last write; 0xffff: none */
    ModelItem targets[MODEL_CHANGE_TARGET_MAX];
    uint32_t sendCount;             /* a request of commands: their frames, in order */
    ModelSend sends[MODEL_CHANGE_SEND_MAX];
    ModelChange change;
    uint32_t madeMs;
} ModelRequest;

typedef enum ModelEventType
{
    MODEL_EVENT_ADDED = 1,          /* device */
    MODEL_EVENT_INTERVIEWED = 2,    /* device: it answered every question */
    MODEL_EVENT_INTERVIEW_FAILED = 3,
    MODEL_EVENT_TABLE_FULL = 4,     /* ieee: a device that did not fit */
    MODEL_EVENT_ANNOUNCED = 5,      /* device: one it knew announced again, perhaps at a new address */
    MODEL_EVENT_RESOURCES = 6,      /* device: its resources made, from device->ddfDevice */
    MODEL_EVENT_ITEM_SET = 7,       /* device, resource, item: set to the value it had */
    MODEL_EVENT_ITEM_CHANGED = 8,   /* device, resource, item: set to another */
    MODEL_EVENT_BOUND = 9,          /* device, binding: a Bind_rsp said SUCCESS */
    MODEL_EVENT_REPORTING = 10,     /* device, binding, count: reports a Configure Reporting took */
    MODEL_EVENT_BINDINGS_CHECKED = 11, /* device, count: a round done; count reports checked in it, each once */
    MODEL_EVENT_BINDINGS_FAILED = 12,  /* device: a round failed after one that did not; tried again */
    MODEL_EVENT_UNBOUND = 13,       /* device, stray: a binding the DDF no longer names, removed */
    MODEL_EVENT_UNBIND_REFUSED = 14, /* device, stray: the device would not remove it */
    MODEL_EVENT_RESTORED = 15,      /* device: kept from an earlier run; its resources follow when it is matched */
    MODEL_EVENT_ADDRESS = 16,       /* device: at a new network address, which the network or its frame told */
    MODEL_EVENT_HEARD = 17,         /* device: added on its first frame, without an announcement; interviewed */
    MODEL_EVENT_POLLED = 18,        /* device: its first poll in this run, an awake; the others are counted */
    MODEL_EVENT_UNREACHABLE = 19,   /* device: more than MODEL_UNREACHABLE_AFTER requests failed in a row */
    MODEL_EVENT_REACHABLE = 20,     /* device: heard again */
    MODEL_EVENT_SCRIPT_ERROR = 21,  /* device, resource, item, error: its parse's script failed, told once an item */
    MODEL_EVENT_REQUEST_HANDLED = 22, /* device, request: it ended (its change's result), forgotten after this */
    MODEL_EVENT_OTA_VERSION = 23    /* device: its OTA version, from its OTA frames, changed; to be kept */
} ModelEventType;

typedef struct ModelEvent
{
    ModelEventType type;
    const ModelDevice *device;
    uint64_t ieee;
    const ModelResource *resource;
    const ModelItem *item;
    const ModelBindEntry *binding;
    ModelBindStray stray;           /* UNBOUND and UNBIND_REFUSED: held here, as the round keeps none */
    uint32_t count;
    const JsError *error;           /* SCRIPT_ERROR: valid while the event is told */
    const ModelRequest *request;    /* REQUEST_HANDLED: valid while the event is told */
} ModelEvent;

typedef struct ModelSink
{
    /* DC_OK when the request went to the network, which then confirms it */
    DcStatus (*request)(void *context, const NetDataRequest *request);
    void (*event)(void *context, const ModelEvent *event);
    void *context;
} ModelSink;

/* The atoms of the item names the model looks up itself, added when it is made. */
typedef struct ModelNames
{
    DcAtom configGroup;
    DcAtom zoneType;                /* the device's own items a matchexpr reads */
    DcAtom otaVersion;
} ModelNames;

typedef struct ModelStats
{
    uint32_t indicationsUnknown;    /* from a device neither the model nor the network knows by its IEEE */
    uint32_t answersUnmatched;      /* from a known device, not what it was asked */
    uint32_t answersMalformed;
    uint32_t stringsRefused;        /* a manufacturer or model the atom table refused: kept as none */
    uint32_t confirmsUnmatched;
    uint32_t requestsRefused;       /* the sink could not send */
    uint32_t tableRefused;
    uint32_t matchExprRuns;         /* a DDF's matchexpr evaluated for a device */
    uint32_t matchExprErrors;       /* of them, a run that threw: its DDF left out, as a false one is */
    uint32_t matchReadsDropped;     /* beyond MODEL_MATCH_READ_MAX */
    uint32_t matchReadsValued;      /* answered with the attribute's value */
    uint32_t otaQueries;            /* Query Next Image Requests, each answered: no image */
    uint32_t itemsRestored;         /* items given their value kept in zll.db */
    uint32_t itemsStored;           /* items handed to a save */
    uint32_t ddfsRematched;         /* devices given another DDF when their OTA version changed */
    uint32_t resourcesRefused;      /* no room in the pools */
    uint32_t framesMalformed;       /* a ZCL frame from a device with resources, cut short */
    uint32_t attributesMalformed;   /* a record that ended its frame early */
    uint32_t scriptRuns;
    uint32_t scriptErrors;          /* a run that threw, a setter's refusal among them */
    uint32_t scriptsOutOfSpace;     /* a run whose scratch ran out: MODEL_SCRATCH_BYTES too small */
    uint32_t scriptsMissing;        /* a parse function whose script did not compile */
    uint32_t bindingRounds;         /* done */
    uint32_t bindingRoundsFailed;
    uint32_t bindingsMade;          /* Bind_rsp SUCCESS */
    uint32_t reportsConfigured;     /* records a Configure Reporting Response took */
    uint32_t reportsVerified;       /* read back as the DDF has them */
    uint32_t bindingsNotMade;       /* groupcast, or beyond MODEL_BIND_MAX and MODEL_BIND_REPORT_MAX */
    uint32_t bindingsRemoved;       /* Unbind_rsp SUCCESS for a binding the DDF no longer names */
    uint32_t unbindsRefused;
    uint32_t devicesRestored;       /* kept from an earlier run */
    uint32_t devicesRestoredPart;   /* of those, without what a match needs: interviewed, a sleeper when heard */
    uint32_t devicesHeard;          /* added on a first frame, not an announcement */
    uint32_t devicesKeptHeard;      /* kept, and heard in this run before the load was done: this run's stands */
    uint32_t polls;                 /* a child's MAC Data Requests, each an awake */
    uint32_t pollsUnknown;          /* from a child neither the model nor the network knows by its IEEE */
    uint32_t readsSent;             /* an item's Read Attributes the network took */
    uint32_t readsAnswered;
    uint32_t readsGivenUp;          /* an item's every attempt failed: read at its next interval */
    uint32_t attributesUnsupported; /* answered UNSUPPORTED_ATTRIBUTE: its item not read again in the run */
    uint32_t devicesUnreachable;    /* times a device turned unreachable */
    uint32_t requestsMade;
    uint32_t requestsInvalid;       /* refused at once, a ModelRefusal */
    uint32_t requestsFinished;
    uint32_t requestsFailed;        /* not verified within its timeout, refused by the device, or the device gone */
    uint32_t requestsCancelled;
    uint32_t requestsReplaced;
    uint32_t writesSent;            /* a target's Write Attributes the network took */
    uint32_t writesRefused;         /* its value not made when it was to be sent */
    uint32_t commandsSent;          /* a command's frame the network took */
} ModelStats;

typedef struct Model
{
    ModelSink sink;
    DcAtoms *atoms;                 /* the process's, the DDF index's too */
    ModelNames names;               /* the items the model looks up itself */
    const DdfIndex *ddf;            /* the DDFs, read-only; 0: none */
    const DdfGeneric *generic;      /* the generic commands and items, read-only; 0: none */
    uint32_t ddfStatusMask;
    uint64_t coordinator;           /* the network's own IEEE address, once it is up; 0 before */
    NetInfo network;                /* the network's state as it told it last */
    ModelDevice devices[MODEL_DEVICE_MAX];
    uint32_t running;               /* interviews running now */
    uint32_t resourceCount;         /* in use, packed: a device's are released when it leaves */
    ModelResource resources[MODEL_RESOURCE_MAX];
    uint32_t itemCount;
    ModelItem items[MODEL_ITEM_MAX];
    ModelGroups groups;             /* config/group's, allocated as legacy allocates them (model_group.h) */
    int isNodesListed;              /* the kept devices were read whole (Model_KnowAllNodes) */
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
    uint64_t wallMs;                /* the wall clock, Model_SetWallClock's: items' times as legacy keeps them; 0: not known */
    ModelStats stats;
} Model;

/* atoms is the table the DDF index is of, which outlives the model. */
void Model_Init(Model *model, const ModelSink *sink, DcAtoms *atoms);
/* The DDFs an interviewed device is matched to, of the statuses in statusMask; ddf
   outlives the model and does not change while it is used. */
void Model_SetDdf(Model *model, const DdfIndex *ddf, uint32_t statusMask);
/* The generic commands a sub-device is offered, with its DDF's changes (ddf-commands.md
   §6), and the generic items whose reads the interview takes before the match;
   generic outlives the model and does not change while it is used. */
void Model_SetCommands(Model *model, const DdfGeneric *generic);

/* The network's state: once it is up, its coordinator's address, which every unicast
   binding names, and the rounds of devices that waited for it start. */
void Model_OnState(Model *model, const NetInfo *info, uint32_t nowMs);
void Model_OnJoined(Model *model, const NetJoined *joined, uint32_t nowMs);
void Model_OnIndication(Model *model, const NetDataIndication *indication, uint32_t nowMs);
void Model_OnConfirm(Model *model, const NetDataConfirm *confirm, uint32_t nowMs);
void Model_OnLeft(Model *model, const NetLeft *left, uint32_t nowMs);
void Model_OnAddress(Model *model, const NetAddressChange *address);
/* A child's poll: it is awake, as legacy takes a MAC Data Request (`handleMacDataRequest`), and what
   waited for it, an interview or a binding round, goes on now. */
void Model_OnPolled(Model *model, const NetPolled *polled, uint32_t nowMs);

/* Every deadline due at nowMs. */
void Model_Turn(Model *model, uint32_t nowMs);

/* The wall clock in milliseconds since 1970: when an item changed, and how old a kept one is. */
void Model_SetWallClock(Model *model, uint64_t wallMs);

/* The device's items due to be kept, as legacy's DB_StoreSubDeviceItem keeps them, into out,
   each then not due: one set since it was kept that has no row yet or whose row holds
   another value, but a state/ item only when it changed its store delay or more after its
   row's time, unless isFlush (the stop); a String, a number or a bool, of the items legacy
   keeps (docs/internals/keep-parity.md). Their count; MODEL_KEEP_ITEMS_WRITE_MAX of them
   at most, the rest still due. */
uint32_t Model_StoreItems(Model *model, ModelDevice *device, int isFlush, ModelKeptItems *out);
/* 1 while some interview, binding round or read waits for a deadline, or the network is
   up and the next visit is due, the earliest in *atMs. */
int Model_NextDeadline(const Model *model, uint32_t nowMs, uint32_t *atMs);

/* The devices an earlier run kept: each one known without an interview, matched and
   given its resources when what it holds allows, and its first binding round started
   once the coordinator is known, a sleeper's when it is next heard. One the model knows
   already, heard in this run before, keeps what this run learnt. */
void Model_Restore(Model *model, const ModelKeptDevice *kept, uint32_t count, uint32_t nowMs);
/* Every node of the network is known now: the kept devices were read whole. From then on
   a node is known when it is the coordinator, a device of the table, or an address the
   network learnt; a device the table had no room for, or more learnt addresses than
   MODEL_LEARNED_MAX, end it for the run. */
void Model_KnowAllNodes(Model *model);
/* Nodes the network itself keeps, its children and link-key holders, known as learnt
   addresses are. */
void Model_RestoreNodes(Model *model, const uint64_t *ieees, uint32_t count);
/* The groups an earlier run or legacy kept, before the devices are restored. */
void Model_RestoreGroups(Model *model, const ModelGroup *groups, uint32_t count);
/* What of device is to be kept: 1 and *out, or 0 while it has not been interviewed. */
int Model_Keep(const Model *model, const ModelDevice *device, ModelKeptDevice *out);

const ModelDevice *Model_DeviceOf(const Model *model, uint64_t ieee);

/* A request of the device's sub-device of index resource: count targets set by its
   items' write functions, each checked before any is sent, a later target of the same
   item taking the place of an earlier; it replaces an open one of the same items in the
   same order. Its id, sent at once when the device may be sent to; 0 and *refusal, with
   the target refused in *refused, when it is refused whole. */
uint32_t Model_Request(Model *model, uint64_t ieee, uint32_t resource, const ModelTarget *targets, uint32_t count,
                       uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused);
/* A request of the device's sub-device of index resource: count commands, each with its
   parameters, run in order (ddf-commands.md §7). Every command checked before any is
   sent: offered to the sub-device, its parameters known, given or defaulted and in range,
   its targets' values computed, each from the items as they are to be, and its send's
   payload. Their targets make one state change, a later command's target of an item
   taking an earlier one's place; their sends go in order. As Model_Request otherwise. */
uint32_t Model_RequestCommands(Model *model, uint64_t ieee, uint32_t resource, const ModelCommandIn *commands,
                               uint32_t count, uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused);

/* The commands the device's sub-device of index resource is offered: the generic ones
   whose required items it has, as its DDF changes them, and its DDF's own; *out the
   index-th, merged, 1, or 0 past the last. */
int Model_CommandAt(const Model *model, const ModelDevice *device, uint32_t resource, uint32_t index,
                    DdfCommand *out);
/* The command of name the sub-device is offered, merged into *out; 0 when none. */
int Model_CommandOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name,
                    DdfCommand *out);

/* The open request of id; 0 when none is open of it, its event told. */
const ModelRequest *Model_RequestOf(const Model *model, uint32_t id);
/* The open request of id ended as cancelled, and told; what was sent of it stays sent.
   DC_ERR_NOT_FOUND when none is open of it. */
DcStatus Model_Cancel(Model *model, uint32_t id, uint32_t nowMs);

/* A device's item by its sub-device's index and the item's name; 0: none. */
const ModelItem *Model_ItemOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name);

#endif /* MODEL_H */
