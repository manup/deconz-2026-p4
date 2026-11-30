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

/* A DDF directory read at the start, through the caller's reader (ddf_reader.h): its
   generic/constants.json, its generic items, commands and function files compiled, and
   every .json below it indexed (ddf_index.h), the names of each directory in byte order
   so that "the first read" is the same on every system. generic/ holds items and
   sub-devices, not devices, and is not indexed. A DDF is compiled later, when a device
   asks for it (ddf_load.h). Bundles (.ddb) are counted, not read yet. */

#include <stdint.h>
#include "dc_status.h"
#include "arena.h"
#include "ddf_compile.h"
#include "ddf_index.h"
#include "ddf_reader.h"
#include "pl.h"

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
    uint32_t genericItems;          /* read by DdfScan_Items */
    uint32_t genericCommands;       /* read by DdfScan_Commands */
    uint32_t genericFunctions;      /* read by DdfScan_Functions */
    uint32_t genericRefused;        /* of their files, refused */
    uint32_t compileSkipped;        /* parts of them known and not used yet */
    uint32_t unknownKeys;
    uint32_t functionsUnknown;      /* items' functions neither native nor of a function file */
    uint32_t droppedReports;
    uint32_t scripts;               /* evals, scripts and matchexprs compiled */
    uint32_t scriptsRefused;
    const char *firstScriptRefusal;
    char firstScriptRefusedPath[PL_PATH_MAX];
} DdfScanStats;

typedef struct DdfScan
{
    DdfReader *reader;
    char names[DDF_SCAN_DEPTH][DDF_SCAN_NAMES][DDF_SCAN_NAME_MAX];
    uint8_t isDirectory[DDF_SCAN_DEPTH][DDF_SCAN_NAMES];
    char path[PL_PATH_MAX];
    DdfScanStats stats;
} DdfScan;

/* A scan through reader, its counts zero. */
void DdfScan_Init(DdfScan *scan, DdfReader *reader);

/* root/generic/constants.json into index, read before any directory is indexed, as its
   DDFs' manufacturers name them: the first read of a name stands. DC_ERR_NOT_FOUND for
   none. */
DcStatus DdfScan_Constants(DdfScan *scan, DdfIndex *index, const char *root);

/* Every DDF below root indexed, of location: DC_ERR_NOT_FOUND when root is no directory;
   anything below it that fails is counted. */
DcStatus DdfScan_Directory(DdfScan *scan, DdfIndex *index, const char *root, DdfLocation location);

/* The generic items of root/generic/items, each file one, in name order, into generic, each
   taking the place of one of its id: the user's, read after the built-in ones (ddf_items.h).
   DC_ERR_NOT_FOUND only for a root too long. */
DcStatus DdfScan_Items(DdfScan *scan, DdfGeneric *generic, Arena *arena, const char *root);

/* The generic commands of root/generic/commands, each file one, in name order, into
   generic: one of an id it has takes its place (DdfGeneric_AddCommandFile). Read before
   any request is taken; DC_ERR_NOT_FOUND only for a root too long. */
DcStatus DdfScan_Commands(DdfScan *scan, DdfGeneric *generic, Arena *arena, const char *root);
/* The user's function files, each .json of root's generic/functions/, taking the place of the
   built-in one of its function's name, its
   scripts read beside it. */
DcStatus DdfScan_Functions(DdfScan *scan, DdfGeneric *generic, Arena *arena, const char *root);

#endif /* DDF_SCAN_H */
