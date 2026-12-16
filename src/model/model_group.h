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

/* The groups: those a device's config/group names, allocated as deCONZ v2 allocates them, and
   those of /groups. A deleted group is neither found nor in the way of a new one. Pure; the
   caller's struct. */

#include <stdint.h>
#include "model_uid.h"
#include "dc_atom.h"
#include "dc_str.h"
#include "dc_sizes.h"

#define MODEL_GROUP_MAX DC_SIZES_GROUPS
#define MODEL_GROUP_AUTO_FIRST 20000
#define MODEL_GROUP_AUTO_LAST 24999
#define MODEL_GROUP_LIST_MAX 8              /* config/group's entries */
#define MODEL_GROUP_TEXT_MAX 64             /* its text */
#define MODEL_GROUP_TYPE_MAX 24             /* a group's type or class: "Lightsource", "Living room" */
#define MODEL_GROUP_LIST_TEXT_MAX 96        /* a group's list of ids, as its row writes it */
#define MODEL_GROUP_NAME_MAX (DC_ATOM_LENGTH_MAX + 4) /* the longest: a sub-device's name, " " and an index */
#define MODEL_GROUP_UNIQUEID_MAX (MODEL_UID_MAX - 1)

/* A group's action, its last command's values: not kept; bri and sat 127, colormode hs before
   the first. */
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
    uint8_t isColorLoop;                    /* effect colorloop asked, none since */
    uint8_t hasScene;                       /* a scene recalled */
    uint8_t scene;
} ModelGroupAction;

typedef struct ModelGroup
{
    uint16_t address;
    uint8_t isDeleted;
    uint8_t uniqueId[DC_TEXT_SIZE(MODEL_GROUP_UNIQUEID_MAX)];
    uint8_t name[DC_TEXT_SIZE(MODEL_GROUP_NAME_MAX)];
    uint8_t type[DC_TEXT_SIZE(MODEL_GROUP_TYPE_MAX)];   /* LightGroup, Room, Luminaire, Lightsource */
    uint8_t className[DC_TEXT_SIZE(MODEL_GROUP_TYPE_MAX)];   /* a Room's class: Living room, Other, … */
    uint8_t isHidden;
    uint8_t isSaveDue;
    uint8_t lightSequence[DC_TEXT_SIZE(MODEL_GROUP_LIST_TEXT_MAX)];   /* Phoscon's lists */
    uint8_t multiDeviceIds[DC_TEXT_SIZE(MODEL_GROUP_LIST_TEXT_MAX)];
    uint8_t deviceMembership[DC_TEXT_SIZE(MODEL_GROUP_LIST_TEXT_MAX)];
    ModelGroupAction action;
} ModelGroup;

typedef struct ModelGroups
{
    uint32_t count;
    ModelGroup groups[MODEL_GROUP_MAX];
    uint16_t allAddress;                    /* the "All" group's, config2's group0; 0: none */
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
/* The group of /groups/<id>: its address, the All group at 0; 0 for none, or a deleted one. */
const ModelGroup *ModelGroups_ById(const ModelGroups *groups, uint16_t id);

/* The lowest address from 1 no group holds, a deleted one's included, nor the All group's; 0
   when the table is full. */
uint16_t ModelGroups_FreeAddress(const ModelGroups *groups);

/* field of the group of address set to text, its row due; 0 for none, or a text too long. */
int ModelGroups_SetText(ModelGroups *groups, uint16_t address, ModelGroupField field, DcStr text);
int ModelGroups_SetHidden(ModelGroups *groups, uint16_t address, int isHidden);
/* A client's group at the lowest free address, its row due; 0 when none is free or the name too long. */
uint16_t ModelGroups_Make(ModelGroups *groups, DcStr name, DcStr type, DcStr className, DcStr uniqueId);
void ModelGroups_MarkSaveDue(ModelGroups *groups, uint16_t address);
ModelGroup *ModelGroups_NextSaveDue(ModelGroups *groups);
void ModelGroups_Saved(ModelGroup *group);

/* A group read back from zll.db; 0 when there is no room. */
int ModelGroups_Add(ModelGroups *groups, const ModelGroup *group);

/* The allocation over value, a config/group text of MODEL_GROUP_TEXT_MAX, in place, for the
   device of ieee whose sub-device is named name. The list has an entry per groupcast binding:
   an empty one takes defaultValue, the DDF's or 0, one of another length is cut or padded to
   it; "auto" becomes the group whose uniqueid is the device's ("mac", then "mac-i"), else a
   new one at the first free id from MODEL_GROUP_AUTO_FIRST; an id names its group, made when
   missing, a uniqueid of the device's in the wrong place put right; "null" is no group. A
   group made is named name and " i". 1 when a group was found or made for an entry; the text
   is rewritten either way. A list that might not fit once rewritten is left as it is,
   nothing allocated, and counted, as an entry is never cut. */
int ModelGroups_Allocate(ModelGroups *groups, uint64_t ieee, const char *defaultValue, const char *name,
                         char value[MODEL_GROUP_TEXT_MAX]);

/* The group of each entry of a config/group text: the number, decimal or 0x hex; 0 for
   "auto", "null", 0 or anything else. The count of entries is returned. */
uint32_t ModelGroups_Parse(const char *value, uint16_t out[MODEL_GROUP_LIST_MAX]);

/* groups.gid as deCONZ v2 reads it: hex digits, after an optional 0x, at most 0xffff. 1 and
   the address, else 0. */
int ModelGroups_ParseGid(const char *gid, uint16_t *address);

/* The device's own groups, those not deleted whose uniqueid starts with its mac: up to max into out. */
uint32_t ModelGroups_OfDevice(const ModelGroups *groups, uint64_t ieee, ModelGroup *out, uint32_t max);

#endif /* MODEL_GROUP_H */
