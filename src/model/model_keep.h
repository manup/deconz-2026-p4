/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_KEEP_H
#define MODEL_KEEP_H

/* What keeps the model's devices between runs, in deCONZ v2's own tables of zll.db, so that
   each reads the other's rows (zll.db is extended, never migrated). Run on the store's thread. */

#include <stdint.h>
#include "dc_status.h"
#include "model_group.h"
#include "model_rest_id.h"
#include "model_scene.h"
#include "model_resourcelink.h"
#include "model_virtual.h"
#include "model_uid.h"
#include "zdp_codec.h"
#include "sql.h"
#include "dc_atom.h"
#include "dc_str.h"
#include "dc_sizes.h"

#define MODEL_KEEP_DEVICE_MAX DC_SIZES_DEVICES
#define MODEL_KEEP_NAME_MAX DC_ATOM_LENGTH_MAX       /* a manufacturer's or a model's longest: an atom's */
#define MODEL_KEEP_RULE_TEXT_MAX DC_SIZES_RULE_TEXT_MAX
#define MODEL_KEEP_SCHEDULE_TEXT_MAX DC_SIZES_SCHEDULE_TEXT_MAX
#define MODEL_KEEP_RULE_ADDRESS_MAX 128     /* a condition's address: a longer one names no sensor by its id */
#define MODEL_KEEP_RULE_TOKENS 128          /* their JSON's tokens */
#define MODEL_KEEP_VIRTUAL_KEY_MAX 32       /* a virtual sensor's item's key, its name without its prefix */
#define MODEL_KEEP_VIRTUAL_VALUE_MAX 80     /* its value as JSON */
#define MODEL_KEEP_VIRTUAL_JSON_MAX 512    /* a virtual sensor's state or config as JSON */
#define MODEL_KEEP_TYPE_MAX 32              /* a sub-device's type, which a sensors row holds */
#define MODEL_KEEP_SUB_MAX 16               /* a device's sub-devices */
#define MODEL_KEEP_GROUPS_MAX MODEL_GROUP_LIST_MAX   /* a device's own groups, written with it */
#define MODEL_KEEP_NODE_MAX DC_SIZES_NODES          /* the IEEE addresses the network's tables name */
#define MODEL_KEEP_NODE_DESC ZDP_NODE_DESC_REQ  /* device_descriptors.type: deCONZ v2 keeps the request's cluster */
#define MODEL_KEEP_SIMPLE_DESC ZDP_SIMPLE_DESC_REQ
#define MODEL_KEEP_ITEM_MAX DC_SIZES_ITEMS  /* every kept device's item rows */
#define MODEL_KEEP_ITEM_NAME_MAX 64         /* an item's name */
#define MODEL_KEEP_ITEM_VALUE_MAX 128       /* its value as text: a String item's MODEL_ITEM_TEXT_MAX */
#define MODEL_KEEP_ITEMS_WRITE_MAX 64       /* items one save writes; the rest the next */
#define MODEL_KEEP_OWN_MAX 4                /* the device's own cascaded items kept */
#define MODEL_KEEP_GUI_PINNED 0x01          /* device_gui.flags: the node placed on the web app's map */
#define MODEL_KEEP_PIN_MAX 100000           /* a place's farthest from the coordinator, each way */

/* An item of a sub-device, as resource_items keeps it: its value as text, its time in seconds. */
typedef struct ModelKeptItem
{
    uint8_t endpoint;                   /* its sub-device, as the uniqueid names it */
    uint8_t hasCluster;
    uint16_t cluster;
    int64_t timestampS;
    uint8_t name[DC_TEXT_SIZE(MODEL_KEEP_ITEM_NAME_MAX - 1)];
    uint8_t value[DC_TEXT_SIZE(MODEL_KEEP_ITEM_VALUE_MAX - 1)];
} ModelKeptItem;

/* The items one save writes, of one device: its sub-devices', and its own cascaded ones,
   which its sub-devices read, endpoint 0, into dev_resource_items. */
typedef struct ModelKeptItems
{
    uint64_t ieee;
    uint32_t count;
    ModelKeptItem items[MODEL_KEEP_ITEMS_WRITE_MAX];
    uint32_t ownCount;
    ModelKeptItem own[MODEL_KEEP_OWN_MAX];
} ModelKeptItems;

/* A sub-device as its uniqueid names it: the mac, its endpoint, and a cluster when the DDF states one. */
typedef struct ModelKeptSub
{
    uint8_t endpoint;
    uint8_t hasCluster;
    uint16_t cluster;
    uint8_t configGroup[DC_TEXT_SIZE(MODEL_GROUP_TEXT_MAX - 1)];  /* empty when it has none */
} ModelKeptSub;

/* A virtual sensor's row of sensors: its id, names, and its state and config as JSON objects. */
typedef struct ModelKeptVirtual
{
    uint16_t id;
    uint8_t type[DC_TEXT_SIZE(MODEL_KEEP_TYPE_MAX)];
    uint8_t name[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t modelId[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t manufacturer[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t swVersion[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t uniqueId[DC_TEXT_SIZE(MODEL_VIRTUAL_UNIQUEID_MAX)];
    char state[MODEL_KEEP_VIRTUAL_JSON_MAX];
    char config[MODEL_KEEP_VIRTUAL_JSON_MAX];
} ModelKeptVirtual;

typedef struct ModelKeptVirtualItem
{
    uint8_t isConfig;               /* a key of config; else of state */
    char key[MODEL_KEEP_VIRTUAL_KEY_MAX];
    char json[MODEL_KEEP_VIRTUAL_VALUE_MAX];
} ModelKeptVirtualItem;

/* A virtual sensor to be written: its names, and each of its items as a key of state or config
   and its value as JSON. */
typedef struct ModelKeptVirtualWrite
{
    uint16_t id;
    uint8_t type[DC_TEXT_SIZE(MODEL_KEEP_TYPE_MAX)];
    uint8_t name[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t modelId[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t manufacturer[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t swVersion[DC_TEXT_SIZE(MODEL_VIRTUAL_TEXT_MAX)];
    uint8_t uniqueId[DC_TEXT_SIZE(MODEL_VIRTUAL_UNIQUEID_MAX)];
    uint32_t count;
    ModelKeptVirtualItem items[MODEL_VIRTUAL_ITEM_MAX];
} ModelKeptVirtualWrite;

/* A light or a sensor of a device, its id and name, and a sensor's type, which its row holds. */
typedef struct ModelKeptRestId
{
    ModelRestId entry;
    uint8_t isLight;                    /* a nodes row; else a sensors row */
    uint8_t type[DC_TEXT_SIZE(MODEL_KEEP_TYPE_MAX)];
} ModelKeptRestId;

typedef struct ModelKeptDevice
{
    uint64_t ieee;
    uint16_t networkAddress;
    int hasNodeDesc;
    uint8_t nodeDesc[ZDP_CODEC_NODE_DESC_LEN];
    uint32_t simpleCount;               /* in endpoint order */
    ZdpSimpleDesc simple[ZDP_CODEC_ENDPOINT_MAX];
    uint8_t manufacturer[DC_TEXT_SIZE(MODEL_KEEP_NAME_MAX)];    /* both empty when not known */
    uint8_t model[DC_TEXT_SIZE(MODEL_KEEP_NAME_MAX)];
    uint32_t otaVersion;                /* from dev_resource_items, else zcl_values: 0 when none */
    uint16_t zoneType;
    uint8_t hasOtaVersion;              /* read only: dev_resource_items held it */
    uint8_t hasZoneType;
    uint8_t otaVersionEndpoint;         /* written only: where a value was read in this run; 0: not written */
    uint8_t zoneTypeEndpoint;
    uint32_t subCount;                  /* written all; read back, those with a config/group */
    ModelKeptSub subs[MODEL_KEEP_SUB_MAX];
    uint32_t groupCount;                /* written only: its own groups (ModelGroups_OfDevice) */
    ModelGroup groups[MODEL_KEEP_GROUPS_MAX];
    uint32_t restIdCount;               /* written only: its lights and sensors, a row each where none is */
    ModelKeptRestId restIds[MODEL_KEEP_SUB_MAX];
    uint32_t itemCount;                 /* read only: its sub-devices' items, of the read's pool */
    const ModelKeptItem *items;
    uint32_t ownCount;                  /* read only: its own cascaded items, from dev_resource_items */
    ModelKeptItem own[MODEL_KEEP_OWN_MAX];
    uint8_t isPinned;                   /* its place on the map, from device_gui */
    int32_t pinX;
    int32_t pinY;
} ModelKeptDevice;

#define MODEL_KEEP_SCHEDULES_MAX DC_SIZES_SCHEDULES
#define MODEL_KEEP_SCHEDULES_POOL DC_SIZES_SCHEDULE_TEXT_BYTES

/* schedules rows, each its id and its JSON, as they were written */
typedef struct ModelKeptSchedules
{
    uint32_t count;
    uint16_t ids[MODEL_KEEP_SCHEDULES_MAX];
    uint32_t at[MODEL_KEEP_SCHEDULES_MAX];
    uint32_t length[MODEL_KEEP_SCHEDULES_MAX];
    char pool[MODEL_KEEP_SCHEDULES_POOL];
    uint32_t poolUsed;
    uint32_t dropped;                   /* beyond the rows or the pool, or an id not a number */
    uint8_t held[DC_SIZES_ID_BYTES];    /* a bit for each id a row holds, read or dropped */
} ModelKeptSchedules;

/* resourcelinks rows, each its id and its JSON as it was written, by its id's number; every id
   the table holds, a row's not taken among them */
typedef struct ModelKeptResourceLinks
{
    uint32_t count;
    uint16_t ids[MODEL_RESOURCELINKS_MAX];
    uint32_t at[MODEL_RESOURCELINKS_MAX];
    uint32_t length[MODEL_RESOURCELINKS_MAX];
    char pool[MODEL_RESOURCELINK_POOL_BYTES];
    uint32_t poolUsed;
    uint8_t held[MODEL_RESOURCELINK_IDS / 8];
    uint32_t unreadable;                /* of an id not a number from 1 to 65535, or of no JSON */
    uint32_t dropped;                   /* beyond the rows or the pool, or past a link's length */
} ModelKeptResourceLinks;

#define MODEL_KEEP_ALARM_ITEMS_MAX 16        /* system 1's ritems: its name, its mode, its delays */
#define MODEL_KEEP_ALARM_SUFFIX_MAX 48
#define MODEL_KEEP_ALARM_VALUE_MAX 128       /* a name of 32 code units' UTF-8, and room */
#define MODEL_KEEP_ALARM_DEVICES_MAX DC_SIZES_ALARM_DEVICES
#define MODEL_KEEP_ALARM_UNIQUEID_MAX 32
#define MODEL_KEEP_ALARM_CODE_MAX 192        /* the code's hash, "$scrypt$…" */

/* An alarm_systems_ritems row of system 1: its suffix and its value. */
typedef struct ModelKeptAlarmItem
{
    char suffix[MODEL_KEEP_ALARM_SUFFIX_MAX];
    char value[MODEL_KEEP_ALARM_VALUE_MAX];
    uint32_t valueLength;
} ModelKeptAlarmItem;

typedef struct ModelKeptAlarmDevice
{
    char uniqueId[MODEL_KEEP_ALARM_UNIQUEID_MAX];
    uint32_t flags;
} ModelKeptAlarmDevice;

/* Alarm system 1: its ritems, its devices, and its code's hash from secrets, which is read to
   check a code and never written out of the store's and the system's hands. */
typedef struct ModelKeptAlarm
{
    uint32_t itemCount;                 /* 0: no system 1 */
    ModelKeptAlarmItem items[MODEL_KEEP_ALARM_ITEMS_MAX];
    uint32_t deviceCount;
    ModelKeptAlarmDevice devices[MODEL_KEEP_ALARM_DEVICES_MAX];
    uint32_t codeLength;                /* 0: no code */
    char code[MODEL_KEEP_ALARM_CODE_MAX];
    uint32_t dropped;                   /* rows beyond these, or too long */
} ModelKeptAlarm;

#define MODEL_KEEP_RULES_MAX DC_SIZES_RULES
#define MODEL_KEEP_RULES_POOL DC_SIZES_RULE_TEXT_BYTES

/* A rules row as p4 reads it: every column but owner, which holds a key and is never read. */
typedef struct ModelKeptRule
{
    uint16_t id;
    char name[130];
    char created[24];
    char status[12];
    int32_t periodicMs;
    uint32_t timesTriggered;
    uint32_t conditionsAt;              /* in the pool */
    uint32_t conditionsLength;
    uint32_t actionsAt;
    uint32_t actionsLength;
} ModelKeptRule;

typedef struct ModelKeptRules
{
    uint32_t count;
    ModelKeptRule rows[MODEL_KEEP_RULES_MAX];
    char pool[MODEL_KEEP_RULES_POOL];
    uint32_t poolUsed;
    uint32_t dropped;
    uint8_t held[DC_SIZES_ID_BYTES];    /* a bit for each id a row holds, read or dropped */
} ModelKeptRules;

typedef struct ModelKept
{
    uint32_t count;
    ModelKeptDevice devices[MODEL_KEEP_DEVICE_MAX];
    uint32_t dropped;                   /* beyond MODEL_KEEP_DEVICE_MAX */
    uint32_t unreadable;                /* a mac, descriptor or group that could not be read: left out */
    uint32_t rulesUnreadable;           /* a rule's conditions that could not be read: their sensor ids may be drawn */
    uint32_t groupCount;                /* every group of the file, a deleted one too */
    uint16_t allGroup;                  /* the All group's address, config2's group0; 0: none */
    uint64_t bridgeId;                  /* config2's bridgeid; 0: none */
    uint64_t pinnedCoordinator;         /* the network's own IEEE address when its devices row, of nwk 0,
                                           holds a place on the map; 0: none */
    int32_t coordinatorPinX;
    int32_t coordinatorPinY;
    char uuid[MODEL_UUID_SIZE];         /* the gateway's uuid, config2's, without braces; empty: none */
    ModelGroup groups[MODEL_GROUP_MAX];
    uint32_t groupsDropped;
    ModelScenes scenes;                 /* scenes' rows, by their group's address and their id */
    ModelKeptSchedules schedules;
    ModelKeptRules rules;
    ModelKeptResourceLinks resourceLinks;
    ModelKeptAlarm alarm;
    ModelRestIds lights;                /* nodes' lights and every id its rows hold */
    ModelRestIds sensors;               /* sensors' sensors and every sid its rows hold */
    uint32_t virtualCount;              /* sensors' virtual sensors, by their type: CLIP…, Daylight */
    ModelKeptVirtual virtuals[MODEL_VIRTUAL_MAX];
    uint32_t virtualsDropped;           /* beyond MODEL_VIRTUAL_MAX, or a field too long */
    uint32_t nodeCount;                 /* the network's children and link-key holders, deduplicated */
    uint64_t nodes[MODEL_KEEP_NODE_MAX];
    uint32_t nodesDropped;
    uint32_t itemCount;                 /* every device's items, a device's together */
    ModelKeptItem items[MODEL_KEEP_ITEM_MAX];
    uint32_t itemsDropped;              /* beyond MODEL_KEEP_ITEM_MAX, or a name or value too long */
} ModelKept;

/* deCONZ v2's tables as it creates them, where they are not. */
DcStatus ModelKeep_Create(SqlDb *db);
/* Every device kept, the coordinator's row left out, and every table ModelKept holds. */
DcStatus ModelKeep_Read(SqlDb *db, ModelKept *out);
/* The device's row, descriptors, sub-devices and their manufacturer and model, its place. */
DcStatus ModelKeep_Write(SqlDb *db, const ModelKeptDevice *device);
/* The coordinator's place on the map, as a device's: its devices row of network address 0,
   inserted where none is, and that row's device_gui row. */
DcStatus ModelKeep_WriteCoordinatorPin(SqlDb *db, uint64_t ieee, int isPinned, int32_t x, int32_t y);
/* A device deleted: its devices row and every row that cascades from it, one table after
   another, as this connection does not cascade; its lights' nodes rows marked deleted, so
   their ids are not given again; its sensors rows deleted. */
DcStatus ModelKeep_Delete(SqlDb *db, uint64_t ieee);

/* A rule's row of rules: owner written in a new row alone, a kept row's never read nor
   overwritten. A deleted rule's row deleted. */
typedef struct ModelKeepRuleRow
{
    uint16_t id;
    int isDeleted;
    int isNew;
    const char *name;
    const char *created;
    const char *etag;
    const char *lastTriggered;          /* "none" before one */
    const char *owner;                  /* a new row's */
    const char *status;
    uint32_t timesTriggered;
    int32_t periodicMs;
    const char *actions;
    const char *conditions;
} ModelKeepRuleRow;

DcStatus ModelKeep_WriteRule(SqlDb *db, const ModelKeepRuleRow *row);

/* A schedule's row of schedules, its id and its JSON, the row replaced; a deleted one's row
   deleted. */
DcStatus ModelKeep_WriteSchedule(SqlDb *db, uint16_t id, const char *json, uint32_t length, int isDeleted);

/* A resource link's row of resourcelinks, its id and its JSON, the row replaced; a deleted
   one's row deleted. */
DcStatus ModelKeep_WriteResourceLink(SqlDb *db, uint16_t id, DcStr json, int isDeleted);

typedef enum ModelKeepAlarmRowKind
{
    MODEL_KEEP_ALARM_SYSTEM = 1,        /* the alarm_systems row of id 1, kept where there is one */
    MODEL_KEEP_ALARM_ITEM,              /* an alarm_systems_ritems row: suffix and value */
    MODEL_KEEP_ALARM_CODE,              /* the secrets row as_1_code0: value the code's hash */
    MODEL_KEEP_ALARM_DEVICE,            /* an alarm_systems_devices row: uniqueId and flags */
    MODEL_KEEP_ALARM_DEVICE_DELETED
} ModelKeepAlarmRowKind;

/* A row of alarm system 1's, replaced, its timestamp now in milliseconds. */
typedef struct ModelKeepAlarmRow
{
    uint8_t kind;                       /* ModelKeepAlarmRowKind */
    const char *suffix;
    const char *value;
    const char *uniqueId;
    uint32_t flags;
} ModelKeepAlarmRow;

DcStatus ModelKeep_WriteAlarm(SqlDb *db, const ModelKeepAlarmRow *row);

/* A scene's row of scenes, its lights as ModelKeep_SceneLights writes them; a deleted one's
   row deleted. */
DcStatus ModelKeep_WriteScene(SqlDb *db, const ModelScene *scene);

/* A scene's lights as deCONZ v2 writes them, into out; 0 when cap is too small. */
uint32_t ModelKeep_SceneLights(const ModelScene *scene, char *out, uint32_t cap);

/* A group's row of groups, inserted where none is. A deleted group's scenes' rows deleted
   with it. */
DcStatus ModelKeep_WriteGroupRow(SqlDb *db, const ModelGroup *group);

/* A virtual sensor's row of sensors: its name and its items merged into the row's state and
   config, every other key as the row has it; a row inserted where none is. */
DcStatus ModelKeep_WriteVirtual(SqlDb *db, const ModelKeptVirtualWrite *virtual);

/* A sensor's row deleted by its id, a virtual sensor's or a device's a client deleted alone. */
DcStatus ModelKeep_DeleteSensor(SqlDb *db, uint16_t id);

/* Items of its sub-devices, each a row of resource_items: its value, source "dev", its time;
   of a sub-device kept already. Its own cascaded ones a row each of dev_resource_items. */
DcStatus ModelKeep_WriteItems(SqlDb *db, const ModelKeptItems *items);

#endif /* MODEL_KEEP_H */
