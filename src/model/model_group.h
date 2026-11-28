/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_GROUP_H
#define MODEL_GROUP_H

/* The groups a device's config/group names, allocated as legacy deCONZ's
   DEV_AllocateGroup allocates them (de_web_plugin.cpp), pure; the caller's struct.

   config/group is a list, "auto,auto" or "20000,null": an entry per group the DDF's
   groupcast bindings name by index (config.group). Allocation fills it:
   - an empty list takes the DDF's default; one of another length is cut or padded to
     the default's;
   - "auto" becomes the id of the group whose uniqueid is the device's, "mac" for the
     first entry and "mac-i" for the later ones, else of a new group at the first id
     from 20000 to 24999 that no group holds;
   - an id names its group; a group missing for it is made at that id, unless another
     group holds the address, as one written "0x4E20" beside 20000 does (legacy makes
     a second group there, whose save overwrites the first's row); one that holds the
     entry's uniqueid keeps the entry; a uniqueid of the device's in the wrong place is
     put right;
   - "null" is left alone: no group.
   An id named twice moves its group's uniqueid between the two entries at each
   allocation, as legacy's does. A deleted group (legacy's state "deleted") is neither
   found nor in the way of a new one. A group made here has the uniqueid and a name, the
   sub-device's of up to DC_ATOM_LENGTH_MAX, as a model's name is, and " i"; legacy also adds the sub-device's
   REST id to its device membership, which p4 has none of before the REST API (legacy adds it
   when it runs on the file again). */

#include <stdint.h>
#include "model_uid.h"
#include "dc_atom.h"
#include "dc_str.h"

#define MODEL_GROUP_MAX 128
#define MODEL_GROUP_AUTO_FIRST 20000
#define MODEL_GROUP_AUTO_LAST 24999
#define MODEL_GROUP_LIST_MAX 8              /* config/group's entries: the corpus has 4 at most */
#define MODEL_GROUP_TEXT_MAX 64             /* its text: eight ids and their commas */
#define MODEL_GROUP_TYPE_MAX 24             /* a group's type or class: "Lightsource", "Living room" */
#define MODEL_GROUP_LIST_TEXT_MAX 96        /* a group's list of ids, as its row writes it */
#define MODEL_GROUP_NAME_MAX (DC_ATOM_LENGTH_MAX + 4) /* the longest: a sub-device's name, " " and an index */
#define MODEL_GROUP_UNIQUEID_MAX (MODEL_UID_MAX - 1)    /* the longest uniqueid */

/* A group's action, as legacy's Group caches its last command: not kept, legacy's defaults
   before the first (bri and sat 127, colormode hs). */
typedef struct ModelGroupAction
{
    uint8_t isSet;
    uint8_t on;
    uint8_t bri;
    uint8_t sat;
    uint16_t hue;
    uint16_t ct;
    uint16_t x;
    uint16_t y;
    char colormode[4];
    uint8_t hasScene;                       /* a scene recalled: legacy's action.scene */
    uint8_t scene;
} ModelGroupAction;

typedef struct ModelGroup
{
    uint16_t address;
    uint8_t isDeleted;
    uint8_t uniqueId[DC_TEXT_SIZE(MODEL_GROUP_UNIQUEID_MAX)];    /* DcText fields: both change */
    uint8_t name[DC_TEXT_SIZE(MODEL_GROUP_NAME_MAX)];
    uint8_t type[DC_TEXT_SIZE(MODEL_GROUP_TYPE_MAX)];   /* legacy's: LightGroup, Room, Luminaire, Lightsource */
    uint8_t className[DC_TEXT_SIZE(MODEL_GROUP_TYPE_MAX)];   /* a Room's class: Living room, Other, … */
    uint8_t isHidden;
    uint8_t lightSequence[DC_TEXT_SIZE(MODEL_GROUP_LIST_TEXT_MAX)];   /* Phoscon's lists, as legacy keeps them */
    uint8_t multiDeviceIds[DC_TEXT_SIZE(MODEL_GROUP_LIST_TEXT_MAX)];
    uint8_t deviceMembership[DC_TEXT_SIZE(MODEL_GROUP_LIST_TEXT_MAX)];
    ModelGroupAction action;
} ModelGroup;

typedef struct ModelGroups
{
    uint32_t count;
    ModelGroup groups[MODEL_GROUP_MAX];
    uint16_t allAddress;                    /* legacy's "All" group's, its config group0; 0: none */
    uint8_t isAllKept;                      /* every light kept in it and /groups/0 switched (--all-group) */
    uint32_t refused;                       /* a group to make, and no room */
    uint32_t overlong;                      /* a list longer than its text, or that might not fit it rewritten: left as it was */
} ModelGroups;

/* A group's text a client sets. */
typedef enum ModelGroupField
{
    MODEL_GROUP_FIELD_NAME = 0,
    MODEL_GROUP_FIELD_CLASS = 1,
    MODEL_GROUP_FIELD_LIGHT_SEQUENCE = 2,
    MODEL_GROUP_FIELD_MULTI_DEVICE_IDS = 3
} ModelGroupField;

void ModelGroups_Init(ModelGroups *groups);

/* The group of address, deleted ones too; 0 for none. */
ModelGroup *ModelGroups_ByAddress(ModelGroups *groups, uint16_t address);
/* The group of address, deleted ones too, for a reader; 0 for none. */
const ModelGroup *ModelGroups_Of(const ModelGroups *groups, uint16_t address);
/* The group of legacy's /groups/<id>: its address, legacy's All group at 0; 0 for none, or a
   deleted one. */
const ModelGroup *ModelGroups_ById(const ModelGroups *groups, uint16_t id);

/* The lowest address from 1 no group holds, a deleted one's included, nor the All group's, as
   legacy's createGroup draws one; 0 when the table is full. */
uint16_t ModelGroups_FreeAddress(const ModelGroups *groups);

/* field of the group of address set to text; 0 for none, or a text too long. */
int ModelGroups_SetText(ModelGroups *groups, uint16_t address, ModelGroupField field, DcStr text);
/* A group read back from zll.db; 0 when there is no room. */
int ModelGroups_Add(ModelGroups *groups, const ModelGroup *group);

/* Legacy's allocation over value, a config/group text of MODEL_GROUP_TEXT_MAX, in
   place, for the device of ieee whose sub-device is named name: 1 when a group was
   found or made for an entry, which legacy then stores; the text is rewritten either
   way. defaultValue is the DDF's, 0 when it has none. A list that might not fit the
   text once rewritten, its entries each as long as an id or longer, is left as it
   is, nothing allocated, and counted: legacy's has no bound, and an entry is never cut. */
int ModelGroups_Allocate(ModelGroups *groups, uint64_t ieee, const char *defaultValue, const char *name,
                         char value[MODEL_GROUP_TEXT_MAX]);

/* The group of each entry of a config/group text, as legacy's binding check reads them:
   the number, decimal or 0x hex; 0 for "auto", "null", 0 or anything else. The count of
   entries is returned. */
uint32_t ModelGroups_Parse(const char *value, uint16_t out[MODEL_GROUP_LIST_MAX]);

/* legacy's read of groups.gid, Qt's toUInt(&ok, 16): hex digits, after an optional 0x,
   at most 0xffff. 1 and the address, else 0. */
int ModelGroups_ParseGid(const char *gid, uint16_t *address);

/* The device's own groups, those not deleted whose uniqueid starts with its mac: up to max into out. */
uint32_t ModelGroups_OfDevice(const ModelGroups *groups, uint64_t ieee, ModelGroup *out, uint32_t max);

#endif /* MODEL_GROUP_H */
