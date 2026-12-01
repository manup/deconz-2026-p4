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

/* The model: the data, passive. The devices of a network and what they
   are, as far as p4 knows them: each one's addresses, descriptors and names, the DDF
   chosen for it, its resources, one a sub-device, and their items (model_item.h), and the
   groups its config/group names; what is kept of them in zll.db (model_keep.h). Its
   setters tell what changed through its sink (ModelEvent). What a device does, its
   interview, match, bindings, reads and requests, is the device layer's (device.h), which
   acts on the model with its own state beside it. The caller owns the struct, which is
   large; no actor, thread or clock. */

#include <stdint.h>
#include "dc_status.h"
#include "model_item.h"
#include "zcl_codec.h"
#include "zdp_codec.h"
#include "model_keep.h"
#include "model_neighbor.h"
#include "model_virtual.h"
#include "model_scene.h"
#include "model_resourcelink.h"
#include "dc_atom.h"

#define MODEL_DEVICE_MAX 64
#define MODEL_ENDPOINT 0x01             /* the coordinator's own, which ZCL frames leave from */
#define MODEL_RESOURCE_MAX 256          /* every device's sub-devices: 4 a device; one DDF has 12 */
#define MODEL_ITEM_MAX 2048             /* their items: 32 a device; one sub-device has 57 */
#define MODEL_CAPABILITY_RX_ON 0x08     /* the capability's receiver on when idle */
#define MODEL_DEVICE_ITEM_MAX 16        /* the device's own items, a block each device slot: legacy's Device has 11 */
#define MODEL_CASCADE_MAX 4             /* the device's items its sub-devices read */

/* The groups a config/group names, as its first sub-device's are the groupcast bindings'. */
typedef struct ModelGroupList
{
    int isNamed;                    /* a sub-device has a config/group */
    uint32_t count;
    uint16_t groups[MODEL_GROUP_LIST_MAX];
} ModelGroupList;

#define MODEL_ITEM_DEF_MAX 512         /* item definitions: legacy's item files are 232 */

/* A sub-device's resource: its items are model->items[firstItem..], in the DDF's order. */
typedef struct ModelResource
{
    DcAtom type;                    /* ZHATemperature and the like */
    uint8_t isLight;                /* /lights; else /sensors */
    uint8_t endpoint;               /* its uniqueid's */
    uint8_t hasCluster;             /* its uniqueid's cluster, its third part */
    uint16_t cluster;
    uint16_t restId;                /* its legacy id, /lights/<id> or /sensors/<id> (model_rest_id.h); 0: none */
    uint8_t isRestHidden;           /* a sensor a client deleted alone: no id until its device announces again */
    uint32_t firstItem;
    uint32_t itemCount;
} ModelResource;


/* A resource to be made: what it is, and its items. */
typedef struct ModelResourceSpec
{
    DcAtom type;
    uint8_t isLight;
    uint8_t endpoint;
    uint8_t hasCluster;
    uint16_t cluster;
    uint32_t itemCount;
    const ModelItemSpec *items;
} ModelResourceSpec;

/* What an item of the device's own resource mirrors of the device: its source in the
   device's resource file (devices/generic/resources/device.json). */
typedef enum ModelDeviceSource
{
    MODEL_SOURCE_NONE = 0,          /* its item file's default */
    MODEL_SOURCE_REACHABLE = 1,     /* "reachable": not unreachable */
    MODEL_SOURCE_SLEEPER = 2,       /* "sleeper": its receiver off when idle */
    MODEL_SOURCE_IEEE = 3,          /* "ieee": its 64 bits, as legacy's signed UInt64 holds them */
    MODEL_SOURCE_NWK = 4,           /* "nwk": its network address */
    MODEL_SOURCE_UNIQUEID = 5,      /* "uniqueid": its MAC address's text */
    MODEL_SOURCE_MANUFACTURER = 6,  /* "manufacturer": Basic's, as the interview read it */
    MODEL_SOURCE_MODEL = 7,         /* "model" */
    MODEL_SOURCE_OTA_VERSION = 8,   /* "otaversion" */
    MODEL_SOURCE_ZONE_TYPE = 9      /* "zonetype": none unless it has one or serves IAS Zone */
} ModelDeviceSource;

typedef struct ModelDevice
{
    int isUsed;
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
    uint32_t firstResource;         /* model->resources[firstResource..] */
    uint32_t resourceCount;
    int isKept;                     /* known from an earlier run (model_keep.h), not interviewed in this one */
    int isHeard;                    /* heard in this run: a kept sleeper's round waits for it */
    int isAnnounced;                /* announced in this run: its capability is the announcement's */
    uint32_t heardMs;               /* when a frame or a poll of it came last, while isHeard */
    uint32_t framesIn;              /* in this run: frames from it */
    uint32_t framesOut;             /* requests to it the network confirmed, sent or failed */
    uint32_t framesFailed;          /* of those, failed */
    int isUnreachable;              /* more than DEVICE_UNREACHABLE_AFTER failed in a row: not visited until heard */
    uint8_t isPinned;               /* put on the web app's map by its user, kept in device_gui (model_keep.h) */
    int32_t pinX;                   /* where, in the map's units; while isPinned */
    int32_t pinY;
} ModelDevice;

/* What the model tells of its data; numbered apart from DeviceEventType's (device.h), the
   device layer's, so a log tells them apart. */
typedef enum ModelEventType
{
    MODEL_EVENT_ADDED = 1,          /* device */
    MODEL_EVENT_TABLE_FULL = 4,     /* ieee: a device that did not fit */
    MODEL_EVENT_RESOURCES = 6,      /* device: its resources made */
    MODEL_EVENT_ITEM_SET = 7,       /* device, resource, item: set to the value it had */
    MODEL_EVENT_ITEM_CHANGED = 8,   /* device, resource, item: set to another */
    MODEL_EVENT_RESTORED = 15,      /* device: kept from an earlier run; its resources follow when it is matched */
    MODEL_EVENT_ADDRESS = 16,       /* device: at a new network address, which the network or its frame told */
    MODEL_EVENT_UNREACHABLE = 19,   /* device: more than DEVICE_UNREACHABLE_AFTER requests failed in a row */
    MODEL_EVENT_REACHABLE = 20,     /* device: heard again */
    MODEL_EVENT_OTA_VERSION = 23,   /* device: its OTA version, from its OTA frames, changed; to be kept */
    MODEL_EVENT_DELETED = 24,       /* device: deleted, its resources still there, released after this */
    MODEL_EVENT_HIDDEN = 25         /* device, resource: a sensor deleted alone, its id still there, forgotten after this */
} ModelEventType;

typedef struct ModelEvent
{
    ModelEventType type;
    const ModelDevice *device;
    uint64_t ieee;
    const ModelResource *resource;
    const ModelItem *item;
    uint16_t virtualId;             /* a virtual sensor's item, of no device and resource: its id */
    int64_t previous;               /* an item's set: its number before it, legacy's numPrevious */
} ModelEvent;

typedef struct ModelSink
{
    void (*event)(void *context, const ModelEvent *event);
    void *context;
} ModelSink;

/* The atoms of the item names the model looks up itself, added when it is made. */
typedef struct ModelNames
{
    DcAtom configGroup;
    DcAtom zoneType;                /* the device's own items a matchexpr reads */
    DcAtom otaVersion;
    DcAtom name;                    /* attr/name: a light's, from its nodes row or legacy's "<type> <id>" */
    DcAtom cascade[MODEL_CASCADE_MAX][3];  /* each cascaded item: the device's name, a light's, a sensor's */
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
    uint32_t matchExprRuns;
    uint32_t matchExprErrors;       /* of them, a run that threw: its DDF left out, as a false one is */
    uint32_t matchReadsDropped;     /* beyond DEVICE_MATCH_READ_MAX */
    uint32_t matchReadsValued;      /* answered with the attribute's value */
    uint32_t otaQueries;            /* Query Next Image Requests, each answered: no image */
    uint32_t itemsRestored;         /* items given their value kept in zll.db */
    uint32_t itemsStored;           /* items handed to a save */
    uint32_t ddfsRematched;         /* devices given another DDF when their OTA version changed */
    uint32_t resourcesRefused;      /* no room in the pools */
    uint32_t definitionsRefused;    /* no room in the item definitions' table */
    uint32_t keptRefused;           /* kept items' rows whose value their item does not take */
    uint32_t framesMalformed;       /* a ZCL frame from a device with resources, cut short */
    uint32_t attributesMalformed;   /* a record that ended its frame early */
    uint32_t scriptRuns;
    uint32_t functionScriptRuns;    /* a scripted function's own script run on a frame, before any item's */
    uint32_t scriptErrors;          /* a run that threw, a setter's refusal among them */
    uint32_t scriptsOutOfSpace;     /* a run whose scratch ran out: DEVICE_SCRATCH_BYTES too small */
    uint32_t scriptsMissing;        /* a parse function whose script did not compile */
    uint32_t bindingRoundsDone;
    uint32_t bindingRoundsFailed;
    uint32_t bindingsMade;          /* Bind_rsp SUCCESS */
    uint32_t reportsConfigured;     /* records a Configure Reporting Response took */
    uint32_t reportsVerified;       /* read back as the DDF has them */
    uint32_t bindingsNotMade;       /* groupcast, or beyond BIND_ROUND_MAX and BIND_ROUND_REPORT_MAX */
    uint32_t bindingsRemoved;       /* Unbind_rsp SUCCESS for a binding the DDF no longer names */
    uint32_t unbindsRefused;
    uint32_t devicesRestored;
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
    uint32_t requestsInvalid;       /* refused at once, a DeviceRefusal */
    uint32_t requestsFinished;
    uint32_t requestsFailed;        /* not verified within its timeout, refused by the device, or the device gone */
    uint32_t requestsCancelled;
    uint32_t requestsReplaced;
    uint32_t requestConfirmsLate;   /* a request's frame confirmed when no longer waited for: it ended, or the wait was given up */
    uint32_t writesSent;            /* a target's Write Attributes the network took */
    uint32_t writesRefused;         /* its value not made when it was to be sent */
    uint32_t commandsSent;          /* a command's frame the network took */
    uint32_t defaultSuccess;        /* Default Responses sent (ZCL 2.5.12): SUCCESS */
    uint32_t defaultUnsupported;    /* UNSUP_COMMAND */
    uint32_t defaultNoCluster;      /* UNSUPPORTED_CLUSTER */
    uint32_t defaultMalformed;      /* MALFORMED_COMMAND */
    uint32_t defaultNotSent;        /* one due to a sender the model does not know, which has no slot to send from */
} ModelStats;

typedef struct Model
{
    ModelSink sink;
    DcAtoms *atoms;                 /* the process's, the DDF index's too */
    ModelNames names;
    uint64_t coordinator;           /* the network's own IEEE address, once it is up; 0 before */
    uint64_t keptBridgeId;          /* deCONZ v2's bridge id kept in zll.db; 0: none */
    uint64_t pinnedCoordinator;     /* the coordinator put on the web app's map by its user, whose place
                                       is below, kept in its device_gui row (model_keep.h); 0: none */
    int32_t coordinatorPinX;        /* in the map's units */
    int32_t coordinatorPinY;
    char keptUuid[MODEL_UUID_SIZE]; /* deCONZ v2's gateway uuid kept in zll.db; empty: none */
    uint32_t defCount;
    ModelItemDef defs[MODEL_ITEM_DEF_MAX];
    ModelDevice devices[MODEL_DEVICE_MAX];
    uint32_t resourceCount;         /* in use, packed: a device's are released when it leaves */
    ModelResource resources[MODEL_RESOURCE_MAX];
    uint32_t itemCount;
    ModelItem items[MODEL_ITEM_MAX];
    uint32_t deviceItemCount;       /* the device's own resource's items, every device's alike */
    ModelItemSpec deviceSpecs[MODEL_DEVICE_ITEM_MAX];
    uint8_t deviceSources[MODEL_DEVICE_ITEM_MAX];   /* each one's ModelDeviceSource */
    ModelItem deviceItems[MODEL_DEVICE_MAX * MODEL_DEVICE_ITEM_MAX];    /* devices[i]'s at i * MODEL_DEVICE_ITEM_MAX */
    ModelGroups groups;             /* config/group's, allocated as legacy allocates them (model_group.h) */
    ModelScenes scenes;             /* the groups' scenes, as legacy's scenes table keeps them (model_scene.h) */
    ModelResourceLinks resourceLinks;   /* the REST API's resource links (model_resourcelink.h) */
    ModelRestIds lights;            /* legacy's light ids, as its nodes table keeps them (model_rest_id.h) */
    ModelRestIds sensors;           /* legacy's sensor ids, as its sensors table keeps them */
    ModelVirtuals virtuals;         /* sensors of no device: CLIP sensors, the Daylight sensor (model_virtual.h) */
    ModelNeighbors neighbors;       /* the routers' and the coordinator's neighbour tables (model_neighbor.h) */
    uint64_t wallMs;                /* the wall clock, Model_SetWallClock's: items' times as legacy keeps them; 0: not known */
    ModelStats stats;
} Model;

/* atoms is the table the DDF index is of, which outlives the model. */
void Model_Init(Model *model, const ModelSink *sink, DcAtoms *atoms);

/* The wall clock in milliseconds since 1970: when an item changed, and how old a kept one is. */
void Model_SetWallClock(Model *model, uint64_t wallMs);

/* The device's items due to be kept, as legacy's DB_StoreSubDeviceItem keeps them, into out,
   each then not due: one set since it was kept that has no row yet or whose row holds
   another value, but a state/ item only when it changed its store delay or more after its
   row's time, unless isFlush (the stop); a String, a number or a bool, of the items legacy
   keeps. Their count; MODEL_KEEP_ITEMS_WRITE_MAX of them
   at most, the rest still due. */
uint32_t Model_StoreItems(Model *model, ModelDevice *device, int isFlush, ModelKeptItems *out);

/* The device's own cascaded items an earlier run kept, before its resources are made. */
void Model_RestoreOwn(Model *model, ModelDevice *device, const ModelKeptDevice *kept);
/* The groups an earlier run or legacy kept, before the devices are restored. */
void Model_RestoreGroups(Model *model, const ModelGroup *groups, uint32_t count);
/* The virtual sensors an earlier run or legacy kept, after the rest ids (Model_RestoreRestIds):
   each of a type the model knows made at its id, its items from its row's JSON; one of a type
   not known counted. */
void Model_RestoreVirtuals(Model *model, const ModelKeptVirtual *kept, uint32_t count);
/* The virtual sensor of id's item of name set to value by a client, an optional item of its
   type made; a state item stamping each item stamped "state" (state/lastupdated) at the wall
   clock; told as an item event of virtualId, the sensor to be kept. MODEL_ITEM_REFUSED for no
   such sensor or item, or a value it does not take. */
ModelItemResult Model_SetVirtualItem(Model *model, uint16_t id, DcAtom name, const ModelValue *value);
/* A virtual sensor of type made at a new id, its names a client's; its id, or 0 when the type
   is not known or none fits. To be kept. */
uint16_t Model_AddVirtual(Model *model, DcAtom type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                          DcStr swVersion);
/* The virtual sensor of id deleted, told as MODEL_EVENT_DELETED of virtualId while it is still
   there; its id kept, never drawn again in this run. */
void Model_DeleteVirtual(Model *model, uint16_t id);
/* The device's sensor of index resource deleted alone by a client, as legacy's deleteSensor:
   told as MODEL_EVENT_HIDDEN while its id is there, then hidden, its id forgotten but never drawn
   again in this run; its id, 0 for none. */
uint16_t Model_HideSensor(Model *model, ModelDevice *device, uint32_t resource);
/* The device's hidden sensors given new ids, its device having announced again, as legacy's
   comes back; how many. */
uint32_t Model_UnhideSensors(Model *model, ModelDevice *device);
/* What of a virtual sensor is to be written to its row: its names, and each of its items as
   a key of state or config and its value as JSON, legacy's toVariant serialized; null for one
   never set. */
void Model_KeepVirtual(const Model *model, const ModelVirtual *virtual, ModelKeptVirtualWrite *out);
/* The lights and sensors an earlier run or legacy kept, and every id their rows hold, before the devices are
   restored; each table drawn as legacy draws its kind. */
void Model_RestoreRestIds(Model *model, const ModelRestIds *lights, const ModelRestIds *sensors);
/* What of device is to be kept: 1 and *out, or 0 while it has no node descriptor; the
   caller keeps only one whose interview is done (Device_Keep). */
int Model_Keep(const Model *model, const ModelDevice *device, ModelKeptDevice *out);

/* A device's slot in the table. */
uint32_t Model_IndexOf(const Model *model, const ModelDevice *device);
ModelDevice *Model_ByIeee(Model *model, uint64_t ieee);
ModelDevice *Model_ByAddress(Model *model, uint16_t networkAddress);
/* A device of ieee added to the table; 0 when it is full. */
ModelDevice *Model_Add(Model *model, uint64_t ieee);
/* The model's event of type for the device, handed to its sink. */
void Model_Tell(Model *model, ModelEventType type, const ModelDevice *device, uint64_t ieee);
/* A name as the atom it is; none when the table refuses it, counted. */
DcAtom Model_Name(Model *model, DcStr text);
/* 1 when the endpoint serves the Basic cluster. */
int Model_ServesBasic(const ZdpSimpleDesc *desc);
/* 1 when the device's endpoint has cluster on its server side, by its simple descriptor. */
int Model_ServesAt(const ModelDevice *device, uint32_t endpoint, uint16_t cluster);
/* An item's definition into the table, one of its name taking the place of the one there;
   0 when the table is full, counted. */
const ModelItemDef *Model_DefineItem(Model *model, const ModelItemDef *def);
/* The definition of an item of name; 0: none. */
const ModelItemDef *Model_ItemDef(const Model *model, DcAtom name);

/* A device's resources, one a spec, packed after the others', their items as zll.db kept
   them (kept, or 0) and each one's config/group allocated; the groups the first one's
   names in *first. 1 when made; 0 when it has them already, or the pools are full,
   counted. */
int Model_MakeResources(Model *model, ModelDevice *device, const ModelResourceSpec *specs, uint32_t count,
                        const ModelKeptDevice *kept, uint32_t nowMs, ModelGroupList *first);
/* 1 when the item is one legacy keeps: of a type it writes as text, and not one it skips
   (state/presence, attr/mode in scenes mode); config/group is the device save's. */
int Model_IsKeptType(const Model *model, const ModelItem *item);

const ModelDevice *Model_DeviceOf(const Model *model, uint64_t ieee);

/* The device and the index of its sub-device whose legacy REST id of kind, lights or sensors, is
   id; 0 for none, a hidden one's id being 0. */
const ModelDevice *Model_ByRestId(const Model *model, ModelRestKind kind, uint16_t id, uint32_t *resource);

/* The REST id of the light or the sensor of uniqueId, of kind, lights or sensors, a virtual
   sensor's among them, as legacy's getSensorNodeForId finds one; 0 for none. */
uint16_t Model_RestIdOf(const Model *model, ModelRestKind kind, DcStr uniqueId);
/* What a light's or a sensor's REST id names: a device's sub-device, or a virtual sensor. */
typedef struct ModelRestObject
{
    const ModelDevice *device;
    uint32_t resource;
    const ModelVirtual *virtual;
} ModelRestObject;

/* The sensor of id, a device's or a virtual one, into *out: 1, or 0 for none. */
int Model_SensorOf(const Model *model, uint16_t id, ModelRestObject *out);

/* The object's item of name; 0 for none. */
const ModelItem *Model_ObjectItem(const Model *model, const ModelRestObject *object, const char *name);

/* 1 when a sensor, a device's or a virtual one, has uniqueId, in either case, its id given or not. */
int Model_HasSensorUid(const Model *model, DcStr uniqueId);
/* The id of kind a path's id names: its decimal text, or a light's or a sensor's uniqueid of
   MODEL_REST_UNIQUEID_MIN or more characters, as legacy's getLightNodeForId and getSensor take
   either; 0 for none. */
uint16_t Model_PathRestId(const Model *model, ModelRestKind kind, DcStr text);

/* A device's item by its sub-device's index and the item's name; 0: none. */
const ModelItem *Model_ItemOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name);

/* The item whose value item shows: its device's when it is a reference of a cascaded item,
   else itself. */
const ModelItem *Model_Value(const Model *model, const ModelItem *item);

/* model_device.c: the device's own resource, its sub-devices' resources nested in it.
   Its items are made with the device, each mirroring the source
   its resource file names, the device's fields the truth while the model holds them. */

/* A source's name as the device's resource file gives it; -1 for none known. */
int Model_SourceOf(DcStr name);
/* The device's own items, every device's alike, specs[i] mirroring sources[i]; set once,
   before a device is added. DC_ERR_INVALID for more than MODEL_DEVICE_ITEM_MAX. */
DcStatus Model_DefineDevice(Model *model, const ModelItemSpec *specs, const uint8_t *sources, uint32_t count);
/* The device's own item of name; 0 for none. Its source's, when it has one: *source. */
ModelItem *Model_DeviceItem(Model *model, const ModelDevice *device, DcAtom name, uint8_t *source);
/* The device's own item of name, for a reader; 0 for none. */
const ModelItem *Model_DeviceItemOf(const Model *model, const ModelDevice *device, const char *name);
/* The device's own items set from its fields, each one whose source gives none unset. */
void Model_SyncDevice(Model *model, ModelDevice *device);

#endif /* MODEL_H */
