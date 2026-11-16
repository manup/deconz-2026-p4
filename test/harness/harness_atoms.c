/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "harness_atoms.h"

static uint8_t s_pool[DC_ATOM_POOL_BYTES];
static uint32_t s_offsets[DC_ATOM_SLOTS / 2];
static uint16_t s_slots[DC_ATOM_SLOTS];
static DcAtoms s_atoms;
static int s_isMade;

DcAtoms *Harness_Atoms(void)
{
    if (!s_isMade)
    {
        (void)DcAtoms_Init(&s_atoms, s_pool, sizeof(s_pool), s_offsets, s_slots, DC_ATOM_SLOTS, 0);
        s_isMade = 1;
    }

    return &s_atoms;
}
