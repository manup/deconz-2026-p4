/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_LIGHT_H
#define MODEL_LIGHT_H

/* Legacy deCONZ's light ids, /lights/<id>, as its nodes table of zll.db keeps them, pure; the
   caller's struct (docs/internal/lights-plan.md).

   A light is a sub-device whose DDF says restapi /lights. Its id is its nodes row's, found
   by its uniqueid; a light with no row gets the lowest id no row holds, as legacy's
   getFreeLightId gives one, every row counted, a deleted one's too, and that id is written
   in a new row. Its name is its row's, else legacy's "<type> <id>". */

#include <stdint.h>
#include "dc_str.h"

#define MODEL_LIGHT_MAX 256                 /* lights known: kept rows and new ones */
#define MODEL_LIGHT_ID_MAX 1024             /* ids drawn are below it; a kept one beyond is counted */
#define MODEL_LIGHT_NAME_MAX 32             /* legacy's longest name of a light (REST's limit) */

/* A light as its uniqueid names it, its id and its name. */
typedef struct ModelLight
{
    uint64_t ieee;
    uint8_t endpoint;
    uint8_t hasCluster;
    uint16_t cluster;
    uint16_t id;
    uint8_t isNew;                          /* drawn in this run: its row is to be written */
    uint8_t name[DC_TEXT_SIZE(MODEL_LIGHT_NAME_MAX)];  /* a DcText field, empty when its row has none */
} ModelLight;

typedef struct ModelLights
{
    uint32_t count;
    ModelLight entries[MODEL_LIGHT_MAX];
    uint8_t used[MODEL_LIGHT_ID_MAX / 8];   /* every id a row or a light holds */
    uint32_t dropped;                       /* a light that did not fit */
    uint32_t beyond;                        /* a row's id of MODEL_LIGHT_ID_MAX or more */
} ModelLights;

void ModelLights_Init(ModelLights *lights);

/* An id a nodes row holds, whatever its state: never drawn again. */
void ModelLights_Use(ModelLights *lights, uint32_t id);

/* A light a row keeps: its uniqueid's parts, its id and its name. 0 when it does not fit. */
int ModelLights_Keep(ModelLights *lights, uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster,
                     uint16_t id, DcStr name);

/* The light of a sub-device: its row's, or a new one at the lowest id free; 0 when none fits. */
ModelLight *ModelLights_Assign(ModelLights *lights, uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster);

/* The light of an id; 0 for none. */
const ModelLight *ModelLights_ById(const ModelLights *lights, uint16_t id);

#endif /* MODEL_LIGHT_H */
