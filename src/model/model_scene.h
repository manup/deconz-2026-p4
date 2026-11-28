/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_SCENE_H
#define MODEL_SCENE_H

/* A group's scenes, as legacy's Scene keeps them (scene.h): a
   scene of a group by its id, 0 to 255, its name, its transition time in tenths of a second,
   and each light's state as it was taken, legacy's LightState. Kept in legacy's scenes table
   (model_keep.h). Pure; the caller's struct. */

#include <stdint.h>
#include "dc_str.h"

#define MODEL_SCENE_MAX 128                 /* the scenes of every group */
#define MODEL_SCENE_IDS 256                 /* a group's scene ids */
#define MODEL_SCENE_LIGHTS_MAX 16           /* a scene's lights */
#define MODEL_SCENE_NAME_MAX 32             /* legacy's MAX_SCENE_NAME_LENGTH */
#define MODEL_SCENE_TT_DEFAULT 10           /* legacy's transition time of a new scene, 1 s */

/* A light's state in a scene, legacy's LightState. */
typedef struct ModelSceneLight
{
    uint16_t lightId;
    uint8_t on;
    uint8_t bri;
    uint16_t tt;                            /* its transition time, tenths of a second */
    char colormode[5];                      /* "ct", "xy", "hs" or "none" */
    uint16_t x;
    uint16_t y;
    uint16_t ehue;                          /* legacy's enhanced hue */
    uint8_t sat;
    uint16_t ct;
    uint8_t isColorloop;
    uint16_t colorloopTime;
} ModelSceneLight;

typedef struct ModelScene
{
    uint16_t group;                         /* its group's address; 0: a free entry */
    uint8_t id;
    uint8_t isDeleted;                      /* its row to be deleted, then the entry freed */
    uint8_t isSaveDue;                      /* its row to write, or to delete */
    uint16_t tt;
    uint8_t name[DC_TEXT_SIZE(MODEL_SCENE_NAME_MAX)];
    uint32_t lightCount;
    ModelSceneLight lights[MODEL_SCENE_LIGHTS_MAX];
} ModelScene;

typedef struct ModelScenes
{
    ModelScene scenes[MODEL_SCENE_MAX];
    uint32_t refused;                       /* a scene to keep, and no room */
} ModelScenes;

void ModelScenes_Init(ModelScenes *scenes);

/* The scene id of the group of address, deleted ones too; 0 for none. */
ModelScene *ModelScenes_Find(ModelScenes *scenes, uint16_t group, uint8_t id);
const ModelScene *ModelScenes_FindConst(const ModelScenes *scenes, uint16_t group, uint8_t id);

/* A free entry for a scene of the group of address at id, the deleted one there taken back; 0
   when there is no room, counted. */
ModelScene *ModelScenes_Add(ModelScenes *scenes, uint16_t group, uint8_t id);

/* The ids of the group's scenes but the deleted ones, in their order, into ids: their count. */
uint32_t ModelScenes_Ids(const ModelScenes *scenes, uint16_t group, uint8_t ids[MODEL_SCENE_MAX]);

/* The lowest id from 1 that no scene of the group holds but a deleted one, as legacy's
   createScene searches; 0 when every one is held. */
uint8_t ModelScenes_FreeId(const ModelScenes *scenes, uint16_t group);

/* The scene's row with the store: none due; a deleted one's entry free. */
void ModelScenes_Saved(ModelScene *scene);

/* The light of lightId taken out of every scene of the group, as legacy's
   deleteLightFromScenes takes it; the count of scenes it was in. */
uint32_t ModelScenes_RemoveLight(ModelScenes *scenes, uint16_t group, uint16_t lightId);

/* The state of the light of lightId in the scene, made when it has none; 0 when it is full. */
ModelSceneLight *ModelScene_Light(ModelScene *scene, uint16_t lightId);

#endif /* MODEL_SCENE_H */
