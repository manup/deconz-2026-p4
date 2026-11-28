/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_REST_ID_H
#define MODEL_REST_ID_H

/* Legacy deCONZ's ids of its REST resources, /lights/<id> and /sensors/<id>, as its tables of
   zll.db keep them, pure; the caller's struct (docs/internal/lights-plan.md,
   docs/internal/sensors-plan.md). A table holds one kind.

   A light or a sensor is a sub-device whose DDF says restapi /lights or /sensors. Its id is
   its row's, found by its uniqueid; one with no row gets an id no row holds, every row
   counted, a deleted one's too, drawn as legacy draws it for its kind, and that id is
   written in a new row. Its name is its row's, else legacy's "<type> <id>". */

#include <stdint.h>
#include "dc_str.h"

#define MODEL_REST_ID_MAX 512               /* lights or sensors known: kept rows and new ones */
#define MODEL_REST_ID_LIMIT 1024            /* ids drawn are below it; a kept one beyond is counted */
#define MODEL_REST_GROUPS_MAX 16            /* a light's groups: the ZCL group table a light commonly has */
#define MODEL_REST_NAME_MAX 32              /* legacy's longest name of a light or a sensor (REST's limit) */

/* The resource an address of legacy's REST API names. */
typedef enum ModelRestKind
{
    MODEL_REST_KIND_NONE = 0,
    MODEL_REST_KIND_SENSORS = 1,
    MODEL_REST_KIND_LIGHTS = 2,
    MODEL_REST_KIND_GROUPS = 3
} ModelRestKind;

/* /sensors/<id>/<item>, /lights/… or /groups/…, as legacy's rules and its getFreeSensorId read one. */
typedef struct ModelRestAddress
{
    uint8_t kind;                           /* ModelRestKind */
    uint16_t id;                            /* 0: a uniqueid in its place */
    DcStr uniqueId;                         /* a sensor's or a light's in place of its id, as legacy's
                                               getSensorNodeForId takes one */
    DcStr item;                             /* all after the id and its slash; empty without them */
} ModelRestAddress;

/* How a new id is drawn. */
typedef enum ModelRestIdDraw
{
    MODEL_REST_ID_LOWEST_FREE = 0,          /* the lowest from 1 that no row holds: legacy's getFreeLightId */
    MODEL_REST_ID_AFTER_LARGEST = 1         /* from the largest held below 1000 upwards, a gap never filled:
                                               legacy's getFreeSensorId, 1000 its old Daylight sensor's */
} ModelRestIdDraw;

/* A light or a sensor as its uniqueid names it, its id and its name. */
typedef struct ModelRestId
{
    uint64_t ieee;
    uint8_t endpoint;
    uint8_t hasCluster;
    uint16_t cluster;
    uint16_t id;
    uint8_t isNew;                          /* drawn in this run: its row is to be written */
    uint8_t groupCount;                     /* a light's groups, as its nodes row's groups list them */
    uint8_t isGroupsChanged;                /* its groups changed since its row was written */
    uint16_t groups[MODEL_REST_GROUPS_MAX];
    uint8_t name[DC_TEXT_SIZE(MODEL_REST_NAME_MAX)];  /* a DcText field, empty when its row has none */
} ModelRestId;

typedef struct ModelRestIds
{
    uint32_t count;
    ModelRestIdDraw draw;
    ModelRestId entries[MODEL_REST_ID_MAX];
    uint8_t used[MODEL_REST_ID_LIMIT / 8];  /* every id a row or an entry holds */
    uint32_t dropped;                       /* one that did not fit */
    uint32_t beyond;                        /* a row's id of MODEL_REST_ID_LIMIT or more */
} ModelRestIds;

void ModelRestIds_Init(ModelRestIds *ids, ModelRestIdDraw draw);

/* An id a row holds, whatever its state: never drawn again. */
void ModelRestIds_Use(ModelRestIds *ids, uint32_t id);

/* One a row keeps: its uniqueid's parts, its id and its name. 0 when it does not fit. */
int ModelRestIds_Keep(ModelRestIds *ids, uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster,
                      uint16_t id, DcStr name);

/* The entry of a sub-device: its row's, or a new one at the id its draw gives; 0 when none fits. */
ModelRestId *ModelRestIds_Assign(ModelRestIds *ids, uint64_t ieee, uint8_t endpoint, int hasCluster,
                                 uint16_t cluster);

/* An id drawn as the table draws its kind and held, for one of no sub-device (a virtual
   sensor); 0 when none is left. */
uint16_t ModelRestIds_Draw(ModelRestIds *ids);

/* The groups of the entry of id, a light's, from its row's list of decimal ids: one past
   MODEL_REST_GROUPS_MAX, or no id, left out. */
void ModelRestIds_SetGroupsText(ModelRestIds *ids, uint16_t id, DcStr text);

/* The entry of id forgotten, its id kept as used: never drawn again. */
void ModelRestIds_Forget(ModelRestIds *ids, uint16_t id);

/* The entry of an id; 0 for none. */
const ModelRestId *ModelRestIds_ById(const ModelRestIds *ids, uint16_t id);

#define MODEL_REST_UNIQUEID_MIN 26    /* legacy's MIN_UNIQUEID_LENGTH: a path's id this long is a uniqueid */

/* An id as legacy's paths name one: 1 and *id for its decimal text, 0 alone or of no leading
   zero, 65535 at most; 0 for any other text, *id left. */
int ModelRestId_Parse(DcStr text, uint16_t *id);

/* address read into *out; 0 for another resource's, an id of 0 or beyond 0xffff, or a group's
   not by its id. */
int ModelRestId_ParseAddress(DcStr address, ModelRestAddress *out);

/* 1 when the light lists the group of address. */
int ModelRestId_HasGroup(const ModelRestId *entry, uint16_t address);

#endif /* MODEL_REST_ID_H */
