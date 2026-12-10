/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/model/model_neighbor: a table replaced whole, another owner's left; one forgotten;
   records past the room counted. */

#include "harness.h"
#include "model_neighbor.h"
#include "dc_mem.h"

static ModelNeighbors s_neighbors;

static uint32_t testCount(uint16_t owner)
{
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < s_neighbors.count; i++)
    {
        if (s_neighbors.entries[i].owner == owner)
            count++;
    }

    return count;
}

int main(void)
{
    ZdpCodecLqiRecord records[3];
    uint32_t i;

    Dc_memset(records, 0, sizeof(records));
    records[0].ieee = 0x000B57FFFE265680u;
    records[0].networkAddress = 0xef51;
    records[0].deviceType = 1;
    records[0].relationship = 2;
    records[0].lqi = 200;
    records[1].ieee = 0x00158D00010FFD66u;
    records[1].deviceType = 2;
    records[1].relationship = 1;
    records[2].ieee = 0x00212EFFFF05A888u;

    ModelNeighbors_Init(&s_neighbors);
    ModelNeighbors_Replace(&s_neighbors, MODEL_NEIGHBOR_COORDINATOR, records, 2, 1794800000000u);
    ModelNeighbors_Replace(&s_neighbors, 3, records, 3, 1794800060000u);
    CHECK(testCount(MODEL_NEIGHBOR_COORDINATOR) == 2 && testCount(3) == 3 &&
              s_neighbors.entries[0].lqi == 200 && s_neighbors.entries[0].networkAddress == 0xef51 &&
              s_neighbors.entries[0].readAtMs == 1794800000000u,
          "two tables, each its owner's records and the time of its read");

    ModelNeighbors_Replace(&s_neighbors, MODEL_NEIGHBOR_COORDINATOR, records, 1, 1794800120000u);
    CHECK(testCount(MODEL_NEIGHBOR_COORDINATOR) == 1 && testCount(3) == 3, "one read again: replaced whole, the other left");

    ModelNeighbors_Forget(&s_neighbors, 3);
    CHECK(testCount(3) == 0 && s_neighbors.count == 1, "a device gone: its table forgotten");

    for (i = 0; i < MODEL_NEIGHBOR_MAX; i++)
        ModelNeighbors_Replace(&s_neighbors, (uint8_t)(i % 200), records, 3, 0);

    CHECK(s_neighbors.count == MODEL_NEIGHBOR_MAX && s_neighbors.dropped > 0, "past the room: counted, never overrun");
    return Harness_Finish("model_neighbor");
}
