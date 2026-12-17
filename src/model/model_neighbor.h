/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_NEIGHBOR_H
#define MODEL_NEIGHBOR_H

/* The neighbour tables of the network's routers and of the coordinator, as their Mgmt_Lqi_rsp
   pages gave them, kept in memory only. A table is replaced whole once its read is complete,
   so a read cut short keeps the one before. Pure; the caller's struct. */

#include <stdint.h>
#include "dc_sizes.h"
#include "zdp_codec.h"

#define MODEL_NEIGHBOR_MAX DC_SIZES_NEIGHBOR_RECORDS  /* every table's records */
#define MODEL_NEIGHBOR_COORDINATOR 0xffffu      /* the owner of the coordinator's own table */

/* A record of a table: whose table (a device's index, or MODEL_NEIGHBOR_COORDINATOR), the
   neighbour and how its owner hears it. */
typedef struct ModelNeighbor
{
    uint16_t owner;
    uint8_t deviceType;                         /* ZdpCodecNeighborRecord's */
    uint8_t rxOnWhenIdle;
    uint8_t relationship;
    uint8_t depth;
    uint8_t lqi;
    uint16_t networkAddress;
    uint64_t ieee;
    uint64_t readAtMs;                          /* the wall clock's at its read; 0: not known */
} ModelNeighbor;

typedef struct ModelNeighbors
{
    uint32_t count;
    ModelNeighbor entries[MODEL_NEIGHBOR_MAX];
    uint32_t dropped;                           /* a record that did not fit */
} ModelNeighbors;

void ModelNeighbors_Init(ModelNeighbors *neighbors);

/* owner's table replaced by count records, read at wallMs; those beyond the room counted. */
void ModelNeighbors_Replace(ModelNeighbors *neighbors, uint16_t owner, const ZdpCodecNeighborRecord *records,
                            uint32_t count, uint64_t wallMs);

/* owner's table gone, as when its device leaves. */
void ModelNeighbors_Forget(ModelNeighbors *neighbors, uint16_t owner);

#endif /* MODEL_NEIGHBOR_H */
