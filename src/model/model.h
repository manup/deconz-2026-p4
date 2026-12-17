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

/* The model: the data, passive. The network's devices as p4 knows them, their addresses,
   descriptors, names, resources and items, and the groups and virtual sensors beside them;
   its setters tell what changed through its sink. The device layer acts on it. The caller
   owns the struct, which is large; no actor, thread or clock. */

#include <stdint.h>
#include "dc_status.h"
#include "model_item.h"
#include "zcl_codec.h"
#include "zdp_codec.h"
#include "model_db.h"
#include "model_neighbor.h"
#include "model_virtual.h"
#include "model_scene.h"
#include "model_resourcelink.h"
#include "dc_atom.h"
#include "dc_sizes.h"

#define MODEL_DEVICE_MAX DC_SIZES_DEVICES
#define MODEL_ENDPOINT 0x01             /* the coordinator's own, which ZCL frames leave from */
#define MODEL_RESOURCE_MAX DC_SIZES_SUB_DEVICES
#define MODEL_ITEM_MAX DC_SIZES_ITEMS   /* their items */
#define MODEL_CAPABILITY_RX_ON 0x08     /* the capability's receiver on when idle */
#define MODEL_DEVICE_ITEM_MAX 16        /* the device's own items, a block each device slot */
#define MODEL_CASCADE_MAX 4             /* the device's items its sub-devices read */

/* The groups a config/group names. */
typedef struct ModelGroupList
{
    int isNamed;                    /* a sub-device has a config/group */
    uint32_t count;
    uint16_t groups[MODEL_GROUP_LIST_MAX];
} ModelGroupList;

#define MODEL_ITEM_DEF_MAX 512

/* A sub-device's resource: its items are model->items[firstItem..], in the DDF's order. */
typedef struct ModelResource
{
    DcAtom type;                    /* ZHATemperature and the like */
    uint8_t isLight;                /* /lights; else /sensors */
    uint8_t endpoint;               /* its uniqueid's */
    uint8_t hasCluster;             /* its uniqueid's cluster, its third part */
    uint16_t cluster;
    uint16_t restId;                /* /lights/<id> or /sensors/<id>; 0: none */
    uint8_t isRestHidden;           /* a sensor a client deleted alone: no id until its device announces again */
    uint32_t firstItem;
    uint32_t itemCount;
} ModelResource;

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

/* What an item of the device's own resource mirrors of the device, as its resource file
   names it. */
typedef enum ModelDeviceSource
{
    MODEL_SOURCE_NONE = 0,          /* its item file's default */
    MODEL_SOURCE_REACHABLE = 1,
    MODEL_SOURCE_SLEEPER = 2,       /* its receiver off when idle */
    MODEL_SOURCE_IEEE = 3,          /* its 64 bits, held signed */
    MODEL_SOURCE_NWK = 4,
    MODEL_SOURCE_UNIQUEID = 5,      /* its MAC address's text */
    MODEL_SOURCE_MANUFACTURER = 6,  /* Basic's, as the interview read it */
    MODEL_SOURCE_MODEL = 7,
    MODEL_SOURCE_OTA_VERSION = 8,
    MODEL_SOURCE_ZONE_TYPE = 9      /* none unless it has one or serves IAS Zone */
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
    DcAtom manufacturer;            /* atoms of the model's table; 0: none */
    DcAtom model;
    uint32_t otaVersion;            /* its attr/otaversion, as kept in zcl_values, else 0 */
    uint16_t zoneType;              /* its attr/zonetype, as kept in zcl_values, else 0 */
    uint8_t hasZoneType;            /* a kept or read zone type; the item is the device's too when it serves IAS Zone */
    uint8_t zoneTypeEndpoint;       /* the endpoint it was read from in this run, to be kept; 0: not read */
    uint8_t otaVersionEndpoint;
    uint32_t firstResource;         /* model->resources[firstResource..] */
    uint32_t resourceCount;
    int isKept;                     /* known from an earlier run, not interviewed in this one */
    int isHeard;                    /* heard in this run: a kept sleeper's round waits for it */
    int isAnnounced;                /* announced in this run: its capability is the announcement's */
    uint32_t heardMs;               /* when a frame or a poll of it came last, while isHeard */
    uint32_t framesIn;              /* in this run */
    uint32_t framesOut;             /* requests to it the network confirmed, sent or failed */
    uint32_t framesFailed;          /* of those, failed */
    int isUnreachable;              /* more than DEVICE_UNREACHABLE_AFTER failed in a row: not visited until heard */
    uint8_t isPinned;               /* put on the web app's map by its user */
    int32_t pinX;                   /* where, in the map's units; while isPinned */
    int32_t pinY;
} ModelDevice;

/* What the model tells of its data; numbered apart from DeviceEventType's, so a log tells
   them apart. */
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
    int64_t previous;               /* an item's set: its number before it */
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
    DcAtom zoneType;
    DcAtom otaVersion;
    DcAtom name;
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
    uint32_t loadedRefused;         /* kept items' rows whose value their item does not take */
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
    uint32_t devicesLoadedHeard;    /* kept, and heard in this run before the load was done: this run's stands */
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

typedef struct ModelCoordinatorPin
{
    uint64_t ieee;
    uint8_t isPinned;
    uint8_t isSaveDue;
    int32_t x;
    int32_t y;
} ModelCoordinatorPin;

typedef struct Model
{
    ModelSink sink;
    DcAtoms *atoms;                 /* the process's, the DDF index's too */
    ModelNames names;
    uint64_t coordinator;           /* the network's own IEEE address, once it is up; 0 before */
    uint64_t dbBridgeId;            /* deCONZ v2's bridge id kept in zll.db; 0: none */
    ModelCoordinatorPin coordinatorPin;
    char dbUuid[MODEL_UUID_SIZE]; /* deCONZ v2's gateway uuid kept in zll.db; empty: none */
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
    ModelGroups groups;
    ModelScenes scenes;
    ModelResourceLinks resourceLinks;
    ModelRestIds lights;
    ModelRestIds sensors;
    ModelVirtuals virtuals;         /* sensors of no device: CLIP sensors, the Daylight sensor */
    ModelNeighbors neighbors;       /* the routers' and the coordinator's neighbour tables */
    uint64_t wallMs;                /* Model_SetWallClock's; 0: not known */
    ModelStats stats;
} Model;

/* atoms is the table the DDF index is of, which outlives the model. */
void Model_Init(Model *model, const ModelSink *sink, DcAtoms *atoms);

/* The wall clock in milliseconds since 1970: when an item changed, and how old a kept one is. */
void Model_SetWallClock(Model *model, uint64_t wallMs);

typedef struct ModelItemsDue
{
    uint32_t items[MODEL_DB_ITEMS_WRITE_MAX];
    uint32_t own[MODEL_DB_OWN_MAX];
} ModelItemsDue;

/* The device's items due to be kept, copied into out: one set since it was kept whose row is
   missing or holds another value, a state/ item only when it changed its store delay or more
   after its row's time unless isFlush (the stop). Their count, at most MODEL_DB_ITEMS_WRITE_MAX.
   They stay due until Model_ItemsStored. */
uint32_t Model_CopyItemsDue(Model *model, const ModelDevice *device, int isFlush, ModelDbItems *out, ModelItemsDue *due);
void Model_ItemsStored(Model *model, const ModelDbItems *rows, const ModelItemsDue *due);
/* Their store job failed: due again, as items never kept. */
void Model_ItemsStoreFailed(Model *model, const ModelDbItems *rows, const ModelItemsDue *due);

int Model_IsPinInRange(int32_t x, int32_t y);
void Model_PinDevice(ModelDevice *device, int isPinned, int32_t x, int32_t y);
void Model_PinCoordinator(Model *model, uint64_t ieee, int isPinned, int32_t x, int32_t y);
void Model_CoordinatorPinSaved(Model *model);

/* What zll.db kept of the model: groups, scenes, REST ids, virtual sensors, resource links,
   config2 and the coordinator's pin; before the devices are restored. */
void Model_RestoreDb(Model *model, const ModelDbLoaded *loaded);

/* The device's own cascaded items an earlier run kept, before its resources are made. */
void Model_RestoreOwn(Model *model, ModelDevice *device, const ModelDbDevice *kept);
void Model_RestoreGroups(Model *model, const ModelGroup *groups, uint32_t count);
/* The virtual sensors zll.db kept, after Model_RestoreRestIds: each of a type the model knows
   made at its id, its items from its row's JSON; one of a type not known counted. */
void Model_RestoreVirtuals(Model *model, const ModelDbVirtual *kept, uint32_t count);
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
/* The device's sensor of index resource deleted alone by a client: told as MODEL_EVENT_HIDDEN
   while its id is there, then hidden, its id forgotten but never drawn again in this run; its
   id, 0 for none. */
uint16_t Model_HideSensor(Model *model, ModelDevice *device, uint32_t resource);
/* The device's hidden sensors given new ids, its device having announced again; how many. */
uint32_t Model_UnhideSensors(Model *model, ModelDevice *device);
/* What of a virtual sensor is to be written to its row: its names, and each of its items as
   a key of state or config and its value as JSON, null for one never set. */
void Model_ToDbVirtualWrite(const Model *model, const ModelVirtual *virtual, ModelDbVirtualWrite *out);
/* The lights and sensors zll.db kept, and every id their rows hold, before the devices are
   restored. */
void Model_RestoreRestIds(Model *model, const ModelRestIds *lights, const ModelRestIds *sensors);
/* What of device is to be kept: 1 and *out, or 0 while it has no node descriptor. */
int Model_ToDbDevice(const Model *model, const ModelDevice *device, ModelDbDevice *out);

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

/* A device's resources, one a spec, packed after the others', their items as kept (or 0
   kept) and each one's config/group allocated; the groups the first one's names in *first,
   which the groupcast bindings take. 1 when made; 0 when it has them already, or the pools
   are full, counted. */
int Model_MakeResources(Model *model, ModelDevice *device, const ModelResourceSpec *specs, uint32_t count,
                        const ModelDbDevice *kept, uint32_t nowMs, ModelGroupList *first);
/* 1 when the item is kept in a row of its own: of a type written as text, and not one its
   definition leaves unkept, at all or at its value; config/group is the device save's. */
int Model_HasOwnRow(const Model *model, const ModelItem *item);

const ModelDevice *Model_DeviceOf(const Model *model, uint64_t ieee);

/* The device and the index of its sub-device whose REST id of kind is id; 0 for none, a
   hidden one's id being 0. */
const ModelDevice *Model_ByRestId(const Model *model, ModelRestKind kind, uint16_t id, uint32_t *resource);

/* The REST id of the light or the sensor of uniqueId, a virtual sensor's among them; 0 for
   none. */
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
   MODEL_REST_UNIQUEID_MIN or more characters; 0 for none. */
uint16_t Model_PathRestId(const Model *model, ModelRestKind kind, DcStr text);

/* A device's item by its sub-device's index and the item's name; 0: none. */
const ModelItem *Model_ItemOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name);

/* The item whose value item shows: its device's when it is a reference of a cascaded item,
   else itself. */
const ModelItem *Model_Value(const Model *model, const ModelItem *item);

/* A source's name as the device's resource file gives it; -1 for none known. */
int Model_SourceOf(DcStr name);
/* The device's own items, every device's alike, specs[i] mirroring sources[i], the device's
   fields their truth; set once, before a device is added. DC_ERR_INVALID for more than
   MODEL_DEVICE_ITEM_MAX. */
DcStatus Model_DefineDevice(Model *model, const ModelItemSpec *specs, const uint8_t *sources, uint32_t count);
/* The device's own item of name; 0 for none. Its source's, when it has one: *source. */
ModelItem *Model_DeviceItem(Model *model, const ModelDevice *device, DcAtom name, uint8_t *source);
/* The device's own item of name, for a reader; 0 for none. */
const ModelItem *Model_DeviceItemOf(const Model *model, const ModelDevice *device, const char *name);
/* The device's own items set from its fields, each one whose source gives none unset. */
void Model_SyncDevice(Model *model, ModelDevice *device);

#endif /* MODEL_H */
