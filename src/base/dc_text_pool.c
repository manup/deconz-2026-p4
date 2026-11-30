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
#include "dc_text_pool.h"

void DcTextPool_Init(DcTextPool *pool, char *bytes, uint32_t size, DcTextSlot *slots, uint32_t slotCount)
{
    pool->bytes = bytes;
    pool->size = size;
    pool->used = 0;
    pool->slots = slots;
    pool->slotCount = slotCount;
    Dc_memset(slots, 0, slotCount * sizeof(*slots));
}

/* 1 when slot a's text lies before slot b's, the lower slot first at the same place */
static int dcTextPoolBefore(const DcTextPool *pool, uint32_t a, uint32_t b)
{
    return pool->slots[a].at < pool->slots[b].at || (pool->slots[a].at == pool->slots[b].at && a < b);
}

/* The live texts moved together in the order they lie, each slot's in place. */
static void dcTextPoolCompact(DcTextPool *pool)
{
    uint32_t at = 0;
    uint32_t last = pool->slotCount;
    uint32_t next;
    uint32_t i;

    for (;;)
    {
        next = pool->slotCount;

        for (i = 0; i < pool->slotCount; i++)
        {
            if (pool->slots[i].length == 0 || (last < pool->slotCount && !dcTextPoolBefore(pool, last, i)))
                continue;

            if (next == pool->slotCount || dcTextPoolBefore(pool, i, next))
                next = i;
        }

        if (next == pool->slotCount)
            break;

        Dc_memmove(pool->bytes + at, pool->bytes + pool->slots[next].at, pool->slots[next].length);
        pool->slots[next].at = at;
        at += pool->slots[next].length;
        last = next;
    }

    pool->used = at;
}

int DcTextPool_Keep(DcTextPool *pool, uint32_t slot, DcStr text)
{
    uint32_t live = 0;
    uint32_t i;

    for (i = 0; i < pool->slotCount; i++)
    {
        if (i != slot)
            live += pool->slots[i].length;
    }

    if (live + text.length > pool->size)
        return 0;

    DcTextPool_Free(pool, slot);

    if (pool->used + text.length > pool->size)
        dcTextPoolCompact(pool);

    if (pool->used + text.length > pool->size)
        return 0;

    Dc_memcpy(pool->bytes + pool->used, text.text, text.length);
    pool->slots[slot].at = pool->used;
    pool->slots[slot].length = text.length;
    pool->used += text.length;
    return 1;
}

void DcTextPool_Free(DcTextPool *pool, uint32_t slot)
{
    pool->slots[slot].at = 0;
    pool->slots[slot].length = 0;
}

DcStr DcTextPool_Text(const DcTextPool *pool, uint32_t slot)
{
    return DcStr_Make(pool->bytes + pool->slots[slot].at, pool->slots[slot].length);
}
