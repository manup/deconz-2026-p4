/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The atom table under any sequence of adds and finds, of any size, against a list
   of the texts added.

   Held: the same text has the same id, different texts different ids, and an id
   reads back as its text, all the run long, the earlier atoms unchanged by the
   later. An add is refused exactly when the text is too long, or new and without
   an id or room in the pool left; a find answers what the list does; the counters
   agree with the list. */

#include "dc_mem.h"
#include "fuzz.h"
#include "dc_atom.h"

#define FUZZ_ATOM_SLOTS_MAX 64
#define FUZZ_ATOM_POOL_MAX 512
#define FUZZ_ATOM_TEXT_MAX 12
#define FUZZ_ATOM_OPS 96

typedef struct FuzzAtom
{
    char text[FUZZ_ATOM_TEXT_MAX];
    uint32_t length;
    DcAtom id;
} FuzzAtom;

static uint8_t s_pool[FUZZ_ATOM_POOL_MAX];
static uint32_t s_offsets[FUZZ_ATOM_SLOTS_MAX / 2];
static uint16_t s_slots[FUZZ_ATOM_SLOTS_MAX];
static FuzzAtom s_list[FUZZ_ATOM_SLOTS_MAX / 2];
static char s_long[DC_ATOM_LENGTH_MAX + 1];

static FuzzAtom *fuzzListed(const char *text, uint32_t length, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (s_list[i].length == length && Dc_memcmp(s_list[i].text, text, length) == 0)
            return &s_list[i];
    }

    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char text[FUZZ_ATOM_TEXT_MAX];
    uint32_t slotCount = 4u << (data[0] % 5);
    uint32_t poolSize;
    uint32_t poolUsed = 2;
    uint32_t count = 0;
    uint32_t length;
    uint32_t op;
    uint32_t i;
    DcAtomStats stats;
    DcAtoms atoms;
    DcStatus status;
    FuzzAtom *listed;
    FuzzInput in;
    DcAtom id;

    if (size == 0)
        return 0;

    Fuzz_Begin(&in, data + 1, size - 1);
    poolSize = 2 + (uint32_t)Fuzz_Byte(&in) * 2;
    FUZZ_REQUIRE(DcAtoms_Init(&atoms, s_pool, poolSize, s_offsets, s_slots, slotCount, 0) == DC_OK);
    Dc_memset(s_long, 'z', sizeof(s_long));

    for (op = 0; op < FUZZ_ATOM_OPS && !Fuzz_AtEnd(&in); op++)
    {
        length = Fuzz_Byte(&in) % FUZZ_ATOM_TEXT_MAX;

        /* a small alphabet, so that texts come again */
        for (i = 0; i < length; i++)
            text[i] = (char)('a' + Fuzz_Byte(&in) % 3);

        listed = fuzzListed(text, length, count);

        if (Fuzz_Byte(&in) % 4 == 0)
        {
            status = DcAtoms_Find(&atoms, DcStr_Make(text, length), &id);

            if (length == 0)
                FUZZ_REQUIRE(status == DC_OK && id == 0);
            else if (listed)
                FUZZ_REQUIRE(status == DC_OK && id == listed->id);
            else
                FUZZ_REQUIRE(status == DC_ERR_NOT_FOUND);

            continue;
        }

        if (Fuzz_Byte(&in) % 16 == 0)
        {
            FUZZ_REQUIRE(DcAtoms_Add(&atoms, DcStr_Make(s_long, sizeof(s_long)), &id) == DC_ERR_INVALID);
            continue;
        }

        status = DcAtoms_Add(&atoms, DcStr_Make(text, length), &id);

        if (length == 0)
        {
            FUZZ_REQUIRE(status == DC_OK && id == 0);
        }
        else if (listed)
        {
            FUZZ_REQUIRE(status == DC_OK && id == listed->id);
        }
        else if (count + 1 >= slotCount / 2 || poolUsed + length + 2 > poolSize)
        {
            FUZZ_REQUIRE(status == DC_ERR_NO_SPACE);
        }
        else
        {
            FUZZ_REQUIRE(status == DC_OK && id == count + 1);
            Dc_memcpy(s_list[count].text, text, length);
            s_list[count].length = length;
            s_list[count].id = id;
            count++;
            poolUsed += length + 2;
        }
    }

    for (i = 0; i < count; i++)
    {
        FUZZ_REQUIRE(DcStr_Equal(DcAtoms_Text(&atoms, s_list[i].id), DcStr_Make(s_list[i].text, s_list[i].length)));
        FUZZ_REQUIRE(DcAtoms_Text(&atoms, s_list[i].id).text[s_list[i].length] == '\0');
    }

    DcAtoms_Stats(&atoms, &stats);
    FUZZ_REQUIRE(stats.count == count && stats.poolUsed == poolUsed);
    return 0;
}
