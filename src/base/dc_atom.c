/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_atom.h"
#include "dc_mem.h"
#include "u_bstream_ex.h"

#define DC_ATOM_FNV_OFFSET 2166136261u
#define DC_ATOM_FNV_PRIME 16777619u
#define DC_ATOM_EMPTY_SIZE 2            /* the empty text at offset 0: its length and terminator */

static uint32_t dcAtomHash(DcStr text)
{
    uint32_t hash = DC_ATOM_FNV_OFFSET;
    uint32_t i;

    for (i = 0; i < text.length; i++)
    {
        hash ^= (uint8_t)text.text[i];
        hash *= DC_ATOM_FNV_PRIME;
    }

    return hash;
}

static void dcAtomLock(DcAtoms *atoms)
{
    if (atoms->lock.lock)
        atoms->lock.lock(atoms->lock.context);
}

static void dcAtomUnlock(DcAtoms *atoms)
{
    if (atoms->lock.unlock)
        atoms->lock.unlock(atoms->lock.context);
}

/* The slot of text: the one holding its id, or the empty one where it would go. */
static uint32_t dcAtomSlot(const DcAtoms *atoms, DcStr text)
{
    uint32_t mask = atoms->slotCount - 1;
    uint32_t slot = dcAtomHash(text) & mask;

    while (atoms->slots[slot] != 0 && !DcStr_Equal(DcAtoms_Text(atoms, atoms->slots[slot]), text))
        slot = (slot + 1) & mask;

    return slot;
}

DcStatus DcAtoms_Init(DcAtoms *atoms, uint8_t *pool, uint32_t poolSize, uint32_t *offsets, uint16_t *slots,
                      uint32_t slotCount, const DcAtomLock *lock)
{
    if (!pool || !offsets || !slots || poolSize < DC_ATOM_EMPTY_SIZE)
        return DC_ERR_INVALID;

    if (slotCount < 4 || slotCount > DC_ATOM_SLOTS || (slotCount & (slotCount - 1)) != 0)
        return DC_ERR_INVALID;

    Dc_memset(atoms, 0, sizeof(*atoms));

    if (lock)
        atoms->lock = *lock;

    atoms->pool = pool;
    atoms->poolSize = poolSize;
    atoms->offsets = offsets;
    atoms->slots = slots;
    atoms->slotCount = slotCount;
    Dc_memset(offsets, 0, (slotCount / 2) * (uint32_t)sizeof(*offsets));
    Dc_memset(slots, 0, slotCount * (uint32_t)sizeof(*slots));
    Dc_memset(pool, 0, DC_ATOM_EMPTY_SIZE);
    atoms->stats.poolUsed = DC_ATOM_EMPTY_SIZE;
    return DC_OK;
}

DcStatus DcAtoms_Add(DcAtoms *atoms, DcStr text, DcAtom *out)
{
    uint32_t slot;
    uint32_t size;
    uint32_t id;

    if (text.length == 0)
    {
        *out = 0;
        return DC_OK;
    }

    dcAtomLock(atoms);

    if (text.length > DC_ATOM_LENGTH_MAX)
    {
        atoms->stats.refusedLong++;
        dcAtomUnlock(atoms);
        return DC_ERR_INVALID;
    }

    slot = dcAtomSlot(atoms, text);

    if (atoms->slots[slot] != 0)
    {
        *out = atoms->slots[slot];
        dcAtomUnlock(atoms);
        return DC_OK;
    }

    size = (uint32_t)U_bstream_leb128_u32_size(text.length) + text.length + 1;
    id = atoms->stats.count + 1;

    if (id >= atoms->slotCount / 2 || size > atoms->poolSize - atoms->stats.poolUsed)
    {
        atoms->stats.refusedFull++;
        dcAtomUnlock(atoms);
        return DC_ERR_NO_SPACE;
    }

    /* the text and its offset before the id is anywhere to be found */
    DcText_Set((char *)atoms->pool + atoms->stats.poolUsed, size, text);
    atoms->offsets[id] = atoms->stats.poolUsed;
    atoms->stats.poolUsed += size;
    atoms->slots[slot] = (uint16_t)id;
    atoms->stats.count = id;
    *out = (DcAtom)id;
    dcAtomUnlock(atoms);
    return DC_OK;
}

DcStatus DcAtoms_Find(DcAtoms *atoms, DcStr text, DcAtom *out)
{
    DcAtom id;

    if (text.length == 0)
    {
        *out = 0;
        return DC_OK;
    }

    dcAtomLock(atoms);
    id = atoms->slots[dcAtomSlot(atoms, text)];
    dcAtomUnlock(atoms);

    if (id == 0)
        return DC_ERR_NOT_FOUND;

    *out = id;
    return DC_OK;
}

DcStr DcAtoms_Text(const DcAtoms *atoms, DcAtom atom)
{
    uint32_t offset;

    if (atom == 0 || atom >= atoms->slotCount / 2)
        return DcStr_Make((const char *)atoms->pool + 1, 0);

    offset = atoms->offsets[atom];
    return DcText_Get((const char *)atoms->pool + offset, atoms->poolSize - offset);
}

void DcAtoms_Stats(DcAtoms *atoms, DcAtomStats *out)
{
    dcAtomLock(atoms);
    *out = atoms->stats;
    dcAtomUnlock(atoms);
}
