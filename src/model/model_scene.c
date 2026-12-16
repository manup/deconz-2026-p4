/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "model_scene.h"

void ModelScenes_Init(ModelScenes *scenes)
{
    Dc_memset(scenes, 0, sizeof(*scenes));
}

ModelScene *ModelScenes_Find(ModelScenes *scenes, uint16_t group, uint8_t id)
{
    uint32_t i;

    for (i = 0; group != 0 && i < MODEL_SCENE_MAX; i++)
    {
        if (scenes->scenes[i].group == group && scenes->scenes[i].id == id)
            return &scenes->scenes[i];
    }

    return 0;
}

const ModelScene *ModelScenes_FindConst(const ModelScenes *scenes, uint16_t group, uint8_t id)
{
    uint32_t i;

    for (i = 0; group != 0 && i < MODEL_SCENE_MAX; i++)
    {
        if (scenes->scenes[i].group == group && scenes->scenes[i].id == id)
            return &scenes->scenes[i];
    }

    return 0;
}

ModelScene *ModelScenes_Add(ModelScenes *scenes, uint16_t group, uint8_t id)
{
    ModelScene *scene = ModelScenes_Find(scenes, group, id);
    uint32_t i;

    for (i = 0; !scene && i < MODEL_SCENE_MAX; i++)
    {
        if (scenes->scenes[i].group == 0)
            scene = &scenes->scenes[i];
    }

    if (!scene)
    {
        scenes->refused++;
        return 0;
    }

    Dc_memset(scene, 0, sizeof(*scene));
    scene->group = group;
    scene->id = id;
    scene->tt = MODEL_SCENE_TT_DEFAULT;
    return scene;
}

uint32_t ModelScenes_Ids(const ModelScenes *scenes, uint16_t group, uint8_t ids[MODEL_SCENE_MAX])
{
    const ModelScene *scene;
    uint32_t count = 0;
    uint32_t id;

    for (id = 0; id < MODEL_SCENE_IDS && count < MODEL_SCENE_MAX; id++)
    {
        scene = ModelScenes_FindConst(scenes, group, (uint8_t)id);

        if (!scene || scene->isDeleted)
            continue;

        ids[count] = (uint8_t)id;
        count++;
    }

    return count;
}

uint8_t ModelScenes_FreeId(const ModelScenes *scenes, uint16_t group)
{
    const ModelScene *scene;
    uint32_t id;

    for (id = 1; id < MODEL_SCENE_IDS; id++)
    {
        scene = ModelScenes_FindConst(scenes, group, (uint8_t)id);

        if (!scene || scene->isDeleted)
            return (uint8_t)id;
    }

    return 0;
}

uint32_t ModelScenes_RemoveLight(ModelScenes *scenes, uint16_t group, uint16_t lightId)
{
    ModelScene *scene;
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        scene = &scenes->scenes[i];

        if (scene->group != group || scene->isDeleted)
            continue;

        for (j = 0; j < scene->lightCount; j++)
        {
            if (scene->lights[j].lightId != lightId)
                continue;

            scene->lightCount--;
            Dc_memmove(&scene->lights[j], &scene->lights[j + 1], (scene->lightCount - j) * sizeof(scene->lights[0]));
            count++;
            break;
        }
    }

    return count;
}

ModelSceneLight *ModelScene_Light(ModelScene *scene, uint16_t lightId)
{
    ModelSceneLight *light;
    uint32_t i;

    for (i = 0; i < scene->lightCount; i++)
    {
        if (scene->lights[i].lightId == lightId)
            return &scene->lights[i];
    }

    if (scene->lightCount == MODEL_SCENE_LIGHTS_MAX)
        return 0;

    light = &scene->lights[scene->lightCount];
    scene->lightCount++;
    Dc_memset(light, 0, sizeof(*light));
    light->lightId = lightId;
    light->tt = scene->tt;
    Dc_memcpy(light->colormode, "none", 5);
    return light;
}

int ModelScenes_SetName(ModelScenes *scenes, uint16_t group, uint8_t id, DcStr name)
{
    ModelScene *scene = ModelScenes_Find(scenes, group, id);

    if (!scene || scene->isDeleted)
        return 0;

    if (DC_TEXT_SET(scene->name, name) != DC_OK)
        return 0;

    scene->isSaveDue = 1;
    return 1;
}

ModelScene *ModelScenes_NextSaveDue(ModelScenes *scenes)
{
    uint32_t i;

    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        if (scenes->scenes[i].group != 0 && scenes->scenes[i].isSaveDue)
            return &scenes->scenes[i];
    }

    return 0;
}

void ModelScenes_Saved(ModelScene *scene)
{
    scene->isSaveDue = 0;

    if (scene->isDeleted)
        Dc_memset(scene, 0, sizeof(*scene));
}
