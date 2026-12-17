/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_LOAD_H
#define DDF_LOAD_H

/* The DDFs compiled when a device first asks for one, beside the index of them all: an
   entry's file is read again from its location's root and compiled when its text is still
   the one indexed. What is compiled stays until the stop; a refusal stays too and is not
   tried again. Owned by the thread that matches devices: each compile writes its arena and
   reader; the index, the generic items and the roots outlive it, unchanged. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "ddf_compile.h"
#include "ddf_index.h"
#include "ddf_reader.h"

typedef enum DdfLoadState
{
    DDF_LOAD_NOT_TRIED = 0,
    DDF_LOAD_COMPILED = 1,
    DDF_LOAD_UNREADABLE = 2,        /* its file is gone, or cannot be read */
    DDF_LOAD_CHANGED = 3,           /* its file's text is no longer the one indexed */
    DDF_LOAD_INVALID = 4,           /* the compile refused it */
    DDF_LOAD_FULL = 5               /* the arena had no room for it */
} DdfLoadState;

typedef struct DdfLoadEntry
{
    const DdfDevice *device;        /* when compiled */
    const char *refusal;            /* the compile's, when invalid or full */
    const char *scriptRefusal;      /* why the first of its scripts that did not compile did not */
    uint16_t scriptsRefused;
    uint16_t functionsUnknown;      /* of its items, neither native nor of a function file */
    uint8_t state;                  /* DdfLoadState */
} DdfLoadEntry;

typedef struct DdfLoadStats
{
    uint32_t compiled;
    uint32_t unreadable;
    uint32_t changed;
    uint32_t invalid;
    uint32_t full;
    uint32_t scripts;               /* evals, scripts and matchexprs compiled */
    uint32_t scriptsRefused;
    uint32_t functionsUnknown;
} DdfLoadStats;

typedef struct DdfLoad DdfLoad;
typedef void (*DdfLoadTried)(void *context, const DdfLoad *load, uint32_t entry);

struct DdfLoad
{
    const DdfIndex *index;
    const DdfGeneric *generic;
    Arena *arena;
    DdfReader *reader;
    const char *roots[2];           /* by DdfLocation; 0: none, its files not read */
    DdfLoadEntry entries[DDF_INDEX_MAX];
    uint32_t triedCount;
    uint16_t tried[DDF_INDEX_MAX];  /* the entries in the order they were first asked for */
    DdfLoadStats stats;
    DdfLoadTried onTried;
    void *onTriedContext;
};

/* onTried called once for each entry's first try, after its outcome is kept. */
void DdfLoad_Watch(DdfLoad *load, DdfLoadTried onTried, void *context);
/* Why an entry was not compiled, in words; 0 for one compiled. */
const char *DdfLoad_RefusalText(DdfLoadState state);

/* Nothing compiled yet; the system's files under systemRoot, the user's under userRoot. */
void DdfLoad_Init(DdfLoad *load, const DdfIndex *index, const DdfGeneric *generic, Arena *arena, DdfReader *reader,
                  const char *systemRoot, const char *userRoot);

/* The entry's DDF, compiled the first time it is asked for: DC_OK and the DDF; otherwise
   the refusal kept, its kind in DdfLoad_Entry: DC_ERR_NOT_FOUND unreadable or changed,
   DC_ERR_INVALID invalid, DC_ERR_NO_SPACE full. */
DcStatus DdfLoad_Device(DdfLoad *load, uint32_t entry, const DdfDevice **device);

/* For the suites, which give a DDF's text instead of its file: the entry's DDF compiled
   from text when it was not asked for yet, its scripts read from its location's root, its
   length and hash not checked. Asked again, as DdfLoad_Device. */
DcStatus DdfLoad_CompileText(DdfLoad *load, uint32_t entry, const char *text, uint32_t length, const DdfDevice **device);

/* The entry's DDF when it is compiled; 0 otherwise, nothing compiled. */
const DdfDevice *DdfLoad_Compiled(const DdfLoad *load, uint32_t entry);

const DdfLoadEntry *DdfLoad_Entry(const DdfLoad *load, uint32_t entry);

#endif /* DDF_LOAD_H */
