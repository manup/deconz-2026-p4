/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "arena.h"

static int arenaValidAlignment(uint32_t align)
{
    return align != 0 && align <= ARENA_ALIGN_MAX && (align & (align - 1)) == 0;
}

DcStatus Arena_Init(Arena *arena, void *mem, uint32_t size)
{
    if (!arena || !mem || ((uintptr_t)mem & (ARENA_ALIGN_MAX - 1)) != 0)
        return DC_ERR_INVALID;

    arena->base = (uint8_t *)mem;
    arena->size = size;
    arena->used = 0;
    arena->peak = 0;
    arena->refused = 0;
    return DC_OK;
}

void *Arena_Alloc(Arena *arena, uint32_t size, uint32_t align)
{
    uint32_t offset;

    if (size == 0 || !arenaValidAlignment(align))
    {
        arena->refused++;
        return 0;
    }

    /* the base is aligned to ARENA_ALIGN_MAX, so aligning the offset aligns the pointer */
    offset = (arena->used + (align - 1)) & ~(align - 1);

    if (offset < arena->used || offset > arena->size || size > arena->size - offset)
    {
        arena->refused++;
        return 0;
    }

    arena->used = offset + size;

    if (arena->used > arena->peak)
        arena->peak = arena->used;

    return arena->base + offset;
}

ArenaMark Arena_Mark(const Arena *arena)
{
    return arena->used;
}

void Arena_Rewind(Arena *arena, ArenaMark mark)
{
    if (mark <= arena->used)
        arena->used = mark;
}

void Arena_Reset(Arena *arena)
{
    arena->used = 0;
}
