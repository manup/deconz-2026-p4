/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_scene: a group's scenes as deCONZ v2's Scene keeps them: found by their
   group and id, a deleted one's id given again as createScene searches, a light's state made once,
   a light taken out of a group's scenes, a saved deleted scene's entry freed. */

#include "harness.h"
#include "model_scene.h"

static ModelScenes s_scenes;

int main(void)
{
    ModelScene *scene;
    ModelScene *other;
    ModelSceneLight *light;
    uint8_t ids[MODEL_SCENE_MAX];
    uint32_t i;

    ModelScenes_Init(&s_scenes);
    CHECK(ModelScenes_FreeId(&s_scenes, 5) == 1 && !ModelScenes_Find(&s_scenes, 5, 1), "none: the first id 1");

    scene = ModelScenes_Add(&s_scenes, 5, 1);
    other = ModelScenes_Add(&s_scenes, 6, 1);
    CHECK(scene && other && scene != other && ModelScenes_Find(&s_scenes, 5, 1) == scene &&
              ModelScenes_FindConst(&s_scenes, 6, 1) == other && ModelScenes_FreeId(&s_scenes, 5) == 2,
          "a scene of each group at the same id, each its own; the next free id 2");

    light = ModelScene_Light(scene, 3);
    CHECK(light && light->lightId == 3 && ModelScene_Light(scene, 3) == light && scene->lightCount == 1,
          "a light's state made once, found again");
    (void)ModelScene_Light(scene, 4);
    (void)ModelScene_Light(other, 3);
    CHECK(ModelScenes_RemoveLight(&s_scenes, 5, 3) == 1 && scene->lightCount == 1 && scene->lights[0].lightId == 4 &&
              other->lightCount == 1,
          "a light taken out of its group's scenes, the other group's left");

    (void)ModelScenes_Add(&s_scenes, 5, 255);
    (void)ModelScenes_Add(&s_scenes, 5, 0);
    CHECK(ModelScenes_Ids(&s_scenes, 5, ids) == 3 && ids[0] == 0 && ids[1] == 1 && ids[2] == 255,
          "a group's scene ids in their order, of the first id and the last, the other group's left out");
    ModelScenes_Find(&s_scenes, 5, 255)->isDeleted = 1;
    ModelScenes_Find(&s_scenes, 5, 0)->isDeleted = 1;

    scene->isDeleted = 1;
    CHECK(ModelScenes_Ids(&s_scenes, 5, ids) == 0, "deleted scenes: no ids");
    CHECK(ModelScenes_FreeId(&s_scenes, 5) == 1, "a deleted scene's id free again, as createScene searches");
    CHECK(ModelScenes_Add(&s_scenes, 5, 1) == scene && !scene->isDeleted && scene->lightCount == 0,
          "and taken back by a new scene at it, empty");

    scene->isDeleted = 1;
    scene->isSaveDue = 1;
    ModelScenes_Saved(scene);
    CHECK(scene->group == 0 && !ModelScenes_Find(&s_scenes, 5, 1), "a deleted scene saved: its entry free");

    for (i = 0; i < MODEL_SCENE_LIGHTS_MAX; i++)
        (void)ModelScene_Light(other, (uint16_t)(10 + i));

    CHECK(!ModelScene_Light(other, 99), "a scene of every light it holds: none more");

    for (i = 0; i < MODEL_SCENE_MAX; i++)
        (void)ModelScenes_Add(&s_scenes, 7, (uint8_t)i);

    CHECK(!ModelScenes_Add(&s_scenes, 8, 1) && s_scenes.refused > 0, "no room: none, counted");
    return Harness_Finish("unit.model_scene");
}
