/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "fuzz.h"
#include "dc_atom.h"

#define FUZZ_ATOM_SLOTS 2048
#define FUZZ_ATOM_POOL_BYTES (32 * 1024)

static uint8_t s_atomPool[FUZZ_ATOM_POOL_BYTES];
static uint32_t s_atomOffsets[FUZZ_ATOM_SLOTS / 2];
static uint16_t s_atomSlots[FUZZ_ATOM_SLOTS];
static DcAtoms s_atoms;

void Fuzz_Begin(FuzzInput *in, const uint8_t *data, size_t size)
{
    in->data = data;
    in->size = size;
    in->pos = 0;
}

uint8_t Fuzz_Byte(FuzzInput *in)
{
    if (in->pos >= in->size)
        return 0;

    in->pos++;
    return in->data[in->pos - 1];
}

int Fuzz_AtEnd(const FuzzInput *in)
{
    return in->pos >= in->size;
}

DcAtoms *Fuzz_Atoms(void)
{
    (void)DcAtoms_Init(&s_atoms, s_atomPool, sizeof(s_atomPool), s_atomOffsets, s_atomSlots, FUZZ_ATOM_SLOTS, 0);
    return &s_atoms;
}
