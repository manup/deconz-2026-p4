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
#include "model_neighbor.h"

void ModelNeighbors_Init(ModelNeighbors *neighbors)
{
    Dc_memset(neighbors, 0, sizeof(*neighbors));
}

void ModelNeighbors_Forget(ModelNeighbors *neighbors, uint16_t owner)
{
    uint32_t kept = 0;
    uint32_t i;

    for (i = 0; i < neighbors->count; i++)
    {
        if (neighbors->entries[i].owner != owner)
        {
            neighbors->entries[kept] = neighbors->entries[i];
            kept++;
        }
    }

    neighbors->count = kept;
}

void ModelNeighbors_Replace(ModelNeighbors *neighbors, uint16_t owner, const ZdpCodecNeighborRecord *records,
                            uint32_t count, uint64_t wallMs)
{
    ModelNeighbor *entry;
    uint32_t i;

    ModelNeighbors_Forget(neighbors, owner);

    for (i = 0; i < count; i++)
    {
        if (neighbors->count == MODEL_NEIGHBOR_MAX)
        {
            neighbors->dropped += count - i;
            return;
        }

        entry = &neighbors->entries[neighbors->count];
        neighbors->count++;
        entry->owner = owner;
        entry->deviceType = records[i].deviceType;
        entry->rxOnWhenIdle = records[i].rxOnWhenIdle;
        entry->relationship = records[i].relationship;
        entry->depth = records[i].depth;
        entry->lqi = records[i].lqi;
        entry->networkAddress = records[i].networkAddress;
        entry->ieee = records[i].ieee;
        entry->readAtMs = wallMs;
    }
}
