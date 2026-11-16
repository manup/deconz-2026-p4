/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ARENA_H
#define ARENA_H

/* A bump allocator over memory the caller owns.

   Allocation moves a high-water offset; nothing is freed one by one. A lifetime
   (a request, an event, a DDF load) takes a mark and rewinds to it when it ends,
   and the whole arena resets at once. An allocation that does not fit returns 0
   and is counted: running out is a handled condition (docs/plan.md G11).
 */

#include <stdint.h>
#include "dc_status.h"

#define ARENA_ALIGN_MAX 8

/* Static storage for an arena, aligned to ARENA_ALIGN_MAX. */
#define ARENA_STORAGE(name, bytes) static uint64_t name[((bytes) + 7) / 8]

typedef struct Arena
{
    uint8_t *base;
    uint32_t size;
    uint32_t used;
    uint32_t peak;
    uint32_t refused;   /* allocations that did not fit */
} Arena;

typedef uint32_t ArenaMark;

/* mem must be aligned to ARENA_ALIGN_MAX, as ARENA_STORAGE is. */
DcStatus Arena_Init(Arena *arena, void *mem, uint32_t size);
/* align is a power of two up to ARENA_ALIGN_MAX. 0 when it does not fit, or for size 0. */
void *Arena_Alloc(Arena *arena, uint32_t size, uint32_t align);
ArenaMark Arena_Mark(const Arena *arena);
/* Releases everything allocated since mark was taken. */
void Arena_Rewind(Arena *arena, ArenaMark mark);
void Arena_Reset(Arena *arena);

#endif /* ARENA_H */
