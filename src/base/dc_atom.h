/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_ATOM_H
#define DC_ATOM_H

/* Atoms: text that never changes once made, kept once and named by a small id, as
   legacy deCONZ's atom table keeps it (atom_table.c; docs/internals/coding-rules.md §8). An atom
   is never removed, so an id stays valid for the table's life; adding text that is
   there already gives its id. Id 0 is the empty text, which is also "none".

   The table is the caller's struct over the caller's storage, as an arena is: a pool
   of the atoms' text, each kept as a DcText field (dc_str.h), an id's offset into it,
   and the slots of an open hash of slotCount, a power of two; it holds at most
   slotCount / 2 - 1 atoms, so a search always ends at an empty slot. It refuses when
   full and counts it. The program's one table (DC_ATOM_SLOTS, DC_ATOM_POOL_BYTES) is
   legacy's size, AT_Init(1 << 15).

   Threads: any thread may add, find and read the counters, each under the lock the
   owner gives, which the table calls and nothing else under. The text of an id is
   read without it: an atom's text and offset are written before its id is given out,
   and never again, and an id reaches another thread only in a message, whose queue
   orders the two. An id the table never gave reads as the empty text. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"

#define DC_ATOM_LENGTH_MAX 255          /* a ZCL character string's; legacy's DDF strings are 118 at most */
#define DC_ATOM_SLOTS 65536
#define DC_ATOM_POOL_BYTES (1024 * 1024)

typedef uint16_t DcAtom;

/* The owner's lock; both 0 for a table of one thread. */
typedef struct DcAtomLock
{
    void (*lock)(void *context);
    void (*unlock)(void *context);
    void *context;
} DcAtomLock;

typedef struct DcAtomStats
{
    uint32_t count;
    uint32_t poolUsed;
    uint32_t refusedFull;           /* no id or no pool left */
    uint32_t refusedLong;           /* longer than DC_ATOM_LENGTH_MAX */
} DcAtomStats;

typedef struct DcAtoms
{
    DcAtomLock lock;
    uint8_t *pool;
    uint32_t poolSize;
    uint32_t *offsets;              /* slotCount / 2 of them, by id */
    uint16_t *slots;
    uint32_t slotCount;
    DcAtomStats stats;              /* under the lock: DcAtoms_Stats */
} DcAtoms;

/* DC_ERR_INVALID unless slotCount is a power of two from 4 to DC_ATOM_SLOTS and the
   pool holds the empty text. lock may be 0. */
DcStatus DcAtoms_Init(DcAtoms *atoms, uint8_t *pool, uint32_t poolSize, uint32_t *offsets, uint16_t *slots,
                      uint32_t slotCount, const DcAtomLock *lock);

/* The id of text, added when it is new. DC_ERR_INVALID for text longer than
   DC_ATOM_LENGTH_MAX, DC_ERR_NO_SPACE when the table is full; each is counted, and
   the caller goes on without an atom. */
DcStatus DcAtoms_Add(DcAtoms *atoms, DcStr text, DcAtom *out);
/* The id of text when it is an atom, else DC_ERR_NOT_FOUND. */
DcStatus DcAtoms_Find(DcAtoms *atoms, DcStr text, DcAtom *out);
/* The atom's text, terminated, valid as long as the table. */
DcStr DcAtoms_Text(const DcAtoms *atoms, DcAtom atom);
void DcAtoms_Stats(DcAtoms *atoms, DcAtomStats *out);

#endif /* DC_ATOM_H */
