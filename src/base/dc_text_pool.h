/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_TEXT_POOL_H
#define DC_TEXT_POOL_H

/* Texts of varied length, each in its slot, packed in memory the caller owns. A text kept
   again leaves its old room unused; when a text does not fit, the live texts are moved
   together and the room after them is free. */

#include <stdint.h>
#include "dc_str.h"

typedef struct DcTextSlot
{
    uint32_t at;
    uint32_t length;                        /* 0: empty */
} DcTextSlot;

typedef struct DcTextPool
{
    char *bytes;
    uint32_t size;
    uint32_t used;
    DcTextSlot *slots;
    uint32_t slotCount;
} DcTextPool;

/* Every slot empty. */
void DcTextPool_Init(DcTextPool *pool, char *bytes, uint32_t size, DcTextSlot *slots, uint32_t slotCount);

/* text kept as slot's, in place of its own; 0, the slot's own as it was, when the pool has no room for it.
   text never lies in the pool: its texts move as it is kept. */
int DcTextPool_Keep(DcTextPool *pool, uint32_t slot, DcStr text);

/* The slot emptied, its room free at the next move. */
void DcTextPool_Free(DcTextPool *pool, uint32_t slot);

/* The slot's text; empty for an empty one. */
DcStr DcTextPool_Text(const DcTextPool *pool, uint32_t slot);

#endif /* DC_TEXT_POOL_H */
