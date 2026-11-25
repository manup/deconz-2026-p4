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
#include "model_light.h"

static int modelLightIsUsed(const ModelLights *lights, uint32_t id)
{
    return (lights->used[id / 8] & (uint8_t)(1u << (id % 8))) != 0;
}

static ModelLight *modelLightFind(ModelLights *lights, uint64_t ieee, uint8_t endpoint, int hasCluster,
                                  uint16_t cluster)
{
    ModelLight *light;
    uint32_t i;

    for (i = 0; i < lights->count; i++)
    {
        light = &lights->entries[i];

        if (light->ieee == ieee && light->endpoint == endpoint && light->hasCluster == (uint8_t)(hasCluster != 0) &&
            (!hasCluster || light->cluster == cluster))
            return light;
    }

    return 0;
}

static ModelLight *modelLightAdd(ModelLights *lights, uint64_t ieee, uint8_t endpoint, int hasCluster,
                                 uint16_t cluster, uint16_t id)
{
    ModelLight *light;

    if (lights->count == MODEL_LIGHT_MAX)
    {
        lights->dropped++;
        return 0;
    }

    light = &lights->entries[lights->count];
    lights->count++;
    Dc_memset(light, 0, sizeof(*light));
    light->ieee = ieee;
    light->endpoint = endpoint;
    light->hasCluster = (uint8_t)(hasCluster != 0);
    light->cluster = cluster;
    light->id = id;
    (void)DC_TEXT_SET(light->name, DcStr_Make("", 0));
    ModelLights_Use(lights, id);
    return light;
}

void ModelLights_Init(ModelLights *lights)
{
    Dc_memset(lights, 0, sizeof(*lights));
}

void ModelLights_Use(ModelLights *lights, uint32_t id)
{
    if (id >= MODEL_LIGHT_ID_MAX)
    {
        lights->beyond++;
        return;
    }

    lights->used[id / 8] |= (uint8_t)(1u << (id % 8));
}

int ModelLights_Keep(ModelLights *lights, uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster,
                     uint16_t id, DcStr name)
{
    ModelLight *light;

    /* a uniqueid kept twice, as legacy's upper-case rows beside lower-case ones: the first */
    if (id == 0 || modelLightFind(lights, ieee, endpoint, hasCluster, cluster))
        return 0;

    light = modelLightAdd(lights, ieee, endpoint, hasCluster, cluster, id);

    if (!light)
        return 0;

    if (name.length <= MODEL_LIGHT_NAME_MAX)
        (void)DC_TEXT_SET(light->name, name);

    return 1;
}

ModelLight *ModelLights_Assign(ModelLights *lights, uint64_t ieee, uint8_t endpoint, int hasCluster, uint16_t cluster)
{
    ModelLight *light = modelLightFind(lights, ieee, endpoint, hasCluster, cluster);
    uint32_t id;

    if (light)
        return light;

    /* legacy's getFreeLightId: the lowest from 1 that no row holds */
    for (id = 1; id < MODEL_LIGHT_ID_MAX; id++)
    {
        if (!modelLightIsUsed(lights, id))
            break;
    }

    if (id == MODEL_LIGHT_ID_MAX)
    {
        lights->dropped++;
        return 0;
    }

    light = modelLightAdd(lights, ieee, endpoint, hasCluster, cluster, (uint16_t)id);

    if (light)
        light->isNew = 1;

    return light;
}

const ModelLight *ModelLights_ById(const ModelLights *lights, uint16_t id)
{
    uint32_t i;

    for (i = 0; i < lights->count; i++)
    {
        if (lights->entries[i].id == id)
            return &lights->entries[i];
    }

    return 0;
}
