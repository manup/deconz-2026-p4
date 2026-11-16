/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The arena under any sequence of allocations, marks, rewinds and resets.

   Held: an allocation lies inside the arena, is aligned as asked, and overlaps no
   allocation still live; used never passes the size, the peak never falls below
   used, and a refusal changes nothing but the count. */

#include "fuzz.h"
#include "arena.h"

#define FUZZ_ARENA_BYTES 512
#define FUZZ_ARENA_LIVE_MAX 1024
#define FUZZ_ARENA_MARK_MAX 16

typedef struct FuzzBlock
{
    uint32_t offset;
    uint32_t size;
} FuzzBlock;

typedef struct FuzzArena
{
    Arena arena;
    FuzzBlock live[FUZZ_ARENA_LIVE_MAX];
    uint32_t liveCount;
    ArenaMark marks[FUZZ_ARENA_MARK_MAX];
    uint32_t markCount;
} FuzzArena;

ARENA_STORAGE(s_memory, FUZZ_ARENA_BYTES);
static FuzzArena s_fuzz;

static void fuzzDropFrom(uint32_t offset)
{
    uint32_t i = 0;

    while (i < s_fuzz.liveCount)
    {
        if (s_fuzz.live[i].offset >= offset)
        {
            s_fuzz.liveCount--;
            s_fuzz.live[i] = s_fuzz.live[s_fuzz.liveCount];
        }
        else
        {
            i++;
        }
    }
}

static void fuzzAlloc(uint32_t size, uint32_t align)
{
    Arena before = s_fuzz.arena;
    uint8_t *p;
    uint32_t offset;
    uint32_t i;

    p = (uint8_t *)Arena_Alloc(&s_fuzz.arena, size, align);

    if (!p)
    {
        FUZZ_REQUIRE(s_fuzz.arena.used == before.used && s_fuzz.arena.refused == before.refused + 1);
        return;
    }

    offset = (uint32_t)(p - (uint8_t *)s_memory);
    FUZZ_REQUIRE(p >= (uint8_t *)s_memory && offset + size <= FUZZ_ARENA_BYTES);
    FUZZ_REQUIRE(offset % align == 0);

    for (i = 0; i < s_fuzz.liveCount; i++)
    {
        FUZZ_REQUIRE(offset >= s_fuzz.live[i].offset + s_fuzz.live[i].size ||
                     offset + size <= s_fuzz.live[i].offset);
    }

    if (s_fuzz.liveCount < FUZZ_ARENA_LIVE_MAX)
    {
        s_fuzz.live[s_fuzz.liveCount].offset = offset;
        s_fuzz.live[s_fuzz.liveCount].size = size;
        s_fuzz.liveCount++;
    }
}

static void fuzzStep(uint8_t op, uint8_t a, uint8_t b)
{
    switch (op % 4)
    {
    case 0:
        /* sizes 0 to 511, alignments 1 to 16, the last one invalid */
        fuzzAlloc((uint32_t)a + ((uint32_t)(b & 1) << 8), (uint32_t)1 << (b % 5));
        break;

    case 1:
        if (s_fuzz.markCount < FUZZ_ARENA_MARK_MAX)
        {
            s_fuzz.marks[s_fuzz.markCount] = Arena_Mark(&s_fuzz.arena);
            s_fuzz.markCount++;
        }
        break;

    case 2:
        if (s_fuzz.markCount != 0)
        {
            s_fuzz.markCount--;
            Arena_Rewind(&s_fuzz.arena, s_fuzz.marks[s_fuzz.markCount]);
            fuzzDropFrom(s_fuzz.marks[s_fuzz.markCount]);
        }
        break;

    default:
        Arena_Reset(&s_fuzz.arena);
        s_fuzz.liveCount = 0;
        s_fuzz.markCount = 0;
        break;
    }

    FUZZ_REQUIRE(s_fuzz.arena.used <= s_fuzz.arena.size);
    FUZZ_REQUIRE(s_fuzz.arena.peak >= s_fuzz.arena.used);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    FuzzInput in;
    uint8_t op;
    uint8_t a;
    uint8_t b;

    Fuzz_Begin(&in, data, size);
    FUZZ_REQUIRE(Arena_Init(&s_fuzz.arena, s_memory, FUZZ_ARENA_BYTES) == DC_OK);
    s_fuzz.liveCount = 0;
    s_fuzz.markCount = 0;

    while (!Fuzz_AtEnd(&in))
    {
        op = Fuzz_Byte(&in);
        a = Fuzz_Byte(&in);
        b = Fuzz_Byte(&in);
        fuzzStep(op, a, b);
    }

    return 0;
}
