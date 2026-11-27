/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_SCAN_H
#define DDF_SCAN_H

/* A DDF directory read into an index (ddf_index.h), through the platform's file calls:
   its generic/constants.json first, when it has one, then every .json below it, the
   names of each directory in byte order so that "the first read" is the same on every
   system. generic/ holds items and sub-devices, not devices, and is not read here.
   Bundles (.ddb) are counted, not read yet. The workspace is the caller's and large:
   static storage. What it compiles is immutable once the scan is over. */

#include <stdint.h>
#include "dc_status.h"
#include "arena.h"
#include "ddf_compile.h"
#include "ddf_index.h"
#include "pl.h"

#define DDF_SCAN_FILE_MAX (64 * 1024)   /* the largest legacy DDF is 22 KB */
#define DDF_SCAN_DEPTH 4                /* devices/<vendor>/<file>, with room */
#define DDF_SCAN_NAMES 256              /* in one directory: legacy's largest holds 150 */
#define DDF_SCAN_NAME_MAX 96

typedef struct DdfScanStats
{
    uint32_t directories;
    uint32_t files;                 /* .json files read */
    uint32_t bundles;               /* .ddb files, not read yet */
    uint32_t unreadable;            /* could not be read, or too large */
    uint32_t skipped;               /* too deep, a name too long, or a directory too full */
    uint32_t genericItems;
    uint32_t genericCommands;       /* read by DdfScan_Commands */
    uint32_t genericFunctions;      /* read by DdfScan_Functions */
    uint32_t compiled;
    uint32_t compileRefused;        /* DDFs whose identity was read and whose compile was refused */
    uint32_t compileSkipped;        /* parts of them known and not used yet */
    uint32_t unknownKeys;
    uint32_t functionsUnknown;      /* items' functions neither native nor of a function file */
    uint32_t droppedReports;
    uint32_t scripts;               /* evals, scripts and matchexprs compiled */
    uint32_t scriptsRefused;
    const char *firstScriptRefusal;
    char firstScriptRefusedPath[PL_PATH_MAX];
    const char *lastRefusal;        /* why the last compile was refused, and where */
    char lastRefusedPath[PL_PATH_MAX];
} DdfScanStats;

typedef struct DdfScan
{
    char file[DDF_SCAN_FILE_MAX];
    char script[DDF_SCAN_FILE_MAX];   /* a script being compiled */
    char scriptPath[PL_PATH_MAX];
    const char *root;               /* of the scan going on, for its scripts */
    char names[DDF_SCAN_DEPTH][DDF_SCAN_NAMES][DDF_SCAN_NAME_MAX];
    uint8_t isDirectory[DDF_SCAN_DEPTH][DDF_SCAN_NAMES];
    char path[PL_PATH_MAX];
    DdfScanStats stats;
} DdfScan;

/* DC_ERR_NOT_FOUND when root is no directory; anything below it that fails is counted.
   With generic and arena, the generic items of root/generic/items are read when generic
   has none yet (the built-in ones, ddf_items.h, come first), and a user's location's
   always, each taking the place of one of its id; every DDF added is compiled into arena
   and kept with its entry. Without, only the identities are read. */
DcStatus DdfScan_Directory(DdfScan *scan, DdfIndex *index, DdfGeneric *generic, Arena *arena, const char *root,
                           DdfLocation location);

/* The generic commands of root/generic/commands, each file one, in name order, into
   generic: one of an id it has takes its place (DdfGeneric_AddCommandFile). Read before
   any request is taken; DC_ERR_NOT_FOUND only for a root too long. */
DcStatus DdfScan_Commands(DdfScan *scan, DdfIndex *index, DdfGeneric *generic, Arena *arena, const char *root);
/* The user's function files, each .json of root's generic/functions/, taking the place of the
   built-in one of its function's name (docs/internal/ddf-function-scripts.md §1), its
   scripts read beside it. */
DcStatus DdfScan_Functions(DdfScan *scan, DdfIndex *index, DdfGeneric *generic, Arena *arena, const char *root);

#endif /* DDF_SCAN_H */
