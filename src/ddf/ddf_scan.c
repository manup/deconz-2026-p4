/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_scan.h"
#include "dc_mem.h"
#include "dc_str.h"

#define DDF_SCAN_CONSTANTS "generic/constants.json"
#define DDF_SCAN_GENERIC "generic"
#define DDF_SCAN_GENERIC_ITEMS "generic/items"
#define DDF_SCAN_GENERIC_COMMANDS "generic/commands"
#define DDF_SCAN_GENERIC_FUNCTIONS "generic/functions"

/* What one scan compiles into, when it compiles. */
typedef struct DdfScanTarget
{
    DdfIndex *index;
    DdfGeneric *generic;
    Arena *arena;
    DdfLocation location;
} DdfScanTarget;

static int ddfScanCompare(const char *a, const char *b)
{
    return DcStr_Compare(DcStr_Bounded(a, DDF_SCAN_NAME_MAX), DcStr_Bounded(b, DDF_SCAN_NAME_MAX));
}

static int ddfScanEndsWith(const char *name, const char *suffix)
{
    return DcStr_EndsWith(DcStr_Bounded(name, DDF_SCAN_NAME_MAX), DcStr_Bounded(suffix, DDF_SCAN_NAME_MAX));
}

/* out = root, then relative, joined by a separator (Pl_PathJoin); 0 when it does not fit. */
static int ddfScanJoin(char *out, const char *root, const char *relative)
{
    return Pl_PathJoin(out, PL_PATH_MAX, root, relative) == DC_OK;
}

/* A file of root's into scan->file; 0 when it cannot be read. */
static int ddfScanRead(DdfScan *scan, const char *root, const char *relative, uint32_t *length)
{
    if (!ddfScanJoin(scan->path, root, relative) ||
        Pl_ReadFile(scan->path, (uint8_t *)scan->file, DDF_SCAN_FILE_MAX, length) != DC_OK)
    {
        scan->stats.unreadable++;
        return 0;
    }

    return 1;
}

/* A script relative to the directory of the file at path, both under the scan's root (legacy: canonicalPath + "/" + script). */
static DcStatus ddfScanScript(void *context, const char *path, const char *script, const char **text,
                              uint32_t *length)
{
    DdfScan *scan = (DdfScan *)context;
    char relative[PL_PATH_MAX];
    uint32_t directory = Dc_strnlen(path, PL_PATH_MAX);
    uint32_t scriptLength = Dc_strnlen(script, PL_PATH_MAX);

    while (directory > 0 && path[directory - 1] != '/')
        directory--;

    if (directory + scriptLength + 1 > PL_PATH_MAX)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(relative, path, directory);
    Dc_memcpy(relative + directory, script, scriptLength + 1);

    if (!ddfScanJoin(scan->scriptPath, scan->root, relative) ||
        Pl_ReadFile(scan->scriptPath, (uint8_t *)scan->script, DDF_SCAN_FILE_MAX, length) != DC_OK)
        return DC_ERR_NOT_FOUND;

    *text = scan->script;
    return DC_OK;
}

/* What a compile met, into the scan's counts. */
static void ddfScanTally(DdfScan *scan, const DdfCompileReport *report, const char *relative)
{
    scan->stats.compileSkipped += report->skipped;
    scan->stats.unknownKeys += report->unknownKeys;
    scan->stats.functionsUnknown += report->functionsUnknown;
    scan->stats.droppedReports += report->droppedReports;
    scan->stats.scripts += report->scripts;
    scan->stats.scriptsRefused += report->scriptsRefused;

    if (report->scriptsRefused != 0 && !scan->stats.firstScriptRefusal)
    {
        scan->stats.firstScriptRefusal = report->scriptRefusal;
        Dc_memcpy(scan->stats.firstScriptRefusedPath, relative, Dc_strnlen(relative, PL_PATH_MAX - 1) + 1);
    }
}

static void ddfScanCompile(DdfScan *scan, const DdfScanTarget *target, const char *relative, uint32_t length)
{
    DdfCompileReport report;
    const DdfDevice *device = 0;
    DdfIndex *index = target->index;

    DdfScriptReader reader;

    reader.read = ddfScanScript;
    reader.context = scan;

    if (Ddf_Compile(scan->file, length, relative, index, target->generic, &reader, target->arena, index->tokens,
                    DDF_TOKEN_MAX, &device, &report) == DC_OK)
    {
        index->entries[index->entryCount - 1].device = device;
        scan->stats.compiled++;
    }
    else
    {
        scan->stats.compileRefused++;
        scan->stats.lastRefusal = report.refusal;
        Dc_memcpy(scan->stats.lastRefusedPath, relative, Dc_strnlen(relative, PL_PATH_MAX - 1) + 1);
    }

    ddfScanTally(scan, &report, relative);
}

static void ddfScanFile(DdfScan *scan, const DdfScanTarget *target, const char *root, const char *relative)
{
    uint32_t length = 0;

    if (!ddfScanRead(scan, root, relative, &length))
        return;

    scan->stats.files++;

    if (DdfIndex_AddFile(target->index, scan->file, length, relative, target->location) == DC_OK && target->arena)
        ddfScanCompile(scan, target, relative, length);
}

/* The names of one directory into level, sorted; how many. */
static uint32_t ddfScanList(DdfScan *scan, const char *directory, uint32_t level)
{
    char name[DDF_SCAN_NAME_MAX];
    PlDir dir;
    DcStatus status;
    uint32_t count = 0;
    uint32_t i;
    int isDirectory = 0;

    if (Pl_DirOpen(&dir, directory) != DC_OK)
        return 0;

    scan->stats.directories++;

    for (;;)
    {
        status = Pl_DirNext(&dir, name, sizeof(name), &isDirectory);

        if (status == DC_ERR_NOT_FOUND)
            break;

        if (status != DC_OK || count == DDF_SCAN_NAMES)
        {
            scan->stats.skipped++;
            continue;
        }

        /* insertion into byte order */
        i = count;

        while (i > 0 && ddfScanCompare(scan->names[level][i - 1], name) > 0)
        {
            Dc_memcpy(scan->names[level][i], scan->names[level][i - 1], DDF_SCAN_NAME_MAX);
            scan->isDirectory[level][i] = scan->isDirectory[level][i - 1];
            i--;
        }

        Dc_memcpy(scan->names[level][i], name, DDF_SCAN_NAME_MAX);
        scan->isDirectory[level][i] = (uint8_t)isDirectory;
        count++;
    }

    Pl_DirClose(&dir);
    return count;
}

static void ddfScanTree(DdfScan *scan, const DdfScanTarget *target, const char *root, const char *relative,
                        uint32_t level)
{
    char child[PL_PATH_MAX];
    char directory[PL_PATH_MAX];
    const char *name;
    uint32_t count;
    uint32_t i;

    if (level == DDF_SCAN_DEPTH)
    {
        scan->stats.skipped++;
        return;
    }

    if (!ddfScanJoin(directory, root, relative))
        return;

    count = ddfScanList(scan, directory, level);

    for (i = 0; i < count; i++)
    {
        name = scan->names[level][i];

        if (!ddfScanJoin(child, relative, name))
        {
            scan->stats.skipped++;
            continue;
        }

        if (scan->isDirectory[level][i])
        {
            if (level != 0 || !Dc_streq(name, DDF_SCAN_GENERIC))
                ddfScanTree(scan, target, root, child, level + 1);
        }
        else if (ddfScanEndsWith(name, ".json"))
        {
            ddfScanFile(scan, target, root, child);
        }
        else if (ddfScanEndsWith(name, ".ddb"))
        {
            scan->stats.bundles++;
        }
    }
}

/* root/generic/items, each file one generic item, in name order. */
static void ddfScanGeneric(DdfScan *scan, const DdfScanTarget *target, const char *root)
{
    char directory[PL_PATH_MAX];
    char relative[PL_PATH_MAX];
    DdfCompileReport report;
    uint32_t length = 0;
    uint32_t count;
    uint32_t i;

    if (!ddfScanJoin(directory, root, DDF_SCAN_GENERIC_ITEMS))
        return;

    count = ddfScanList(scan, directory, 0);

    for (i = 0; i < count; i++)
    {
        if (scan->isDirectory[0][i] || !ddfScanEndsWith(scan->names[0][i], ".json") ||
            !ddfScanJoin(relative, DDF_SCAN_GENERIC_ITEMS, scan->names[0][i]) ||
            !ddfScanRead(scan, root, relative, &length))
            continue;

        if (DdfGeneric_AddFile(target->generic, scan->file, length, relative, 0, target->arena,
                               target->index->tokens, DDF_TOKEN_MAX, &report) == DC_OK)
            scan->stats.genericItems++;
        else
            scan->stats.compileRefused++;

        ddfScanTally(scan, &report, relative);
    }
}

DcStatus DdfScan_Commands(DdfScan *scan, DdfIndex *index, DdfGeneric *generic, Arena *arena, const char *root)
{
    char directory[PL_PATH_MAX];
    char relative[PL_PATH_MAX];
    DdfCompileReport report;
    DdfScriptReader reader;
    uint32_t length = 0;
    uint32_t count;
    uint32_t i;

    if (!ddfScanJoin(directory, root, DDF_SCAN_GENERIC_COMMANDS))
        return DC_ERR_NOT_FOUND;

    reader.read = ddfScanScript;
    reader.context = scan;
    scan->root = root;
    count = ddfScanList(scan, directory, 0);

    for (i = 0; i < count; i++)
    {
        if (scan->isDirectory[0][i] || !ddfScanEndsWith(scan->names[0][i], ".json") ||
            !ddfScanJoin(relative, DDF_SCAN_GENERIC_COMMANDS, scan->names[0][i]) ||
            !ddfScanRead(scan, root, relative, &length))
            continue;

        if (DdfGeneric_AddCommandFile(generic, scan->file, length, relative, &reader, arena, index->tokens,
                                      DDF_TOKEN_MAX, &report) == DC_OK)
            scan->stats.genericCommands++;
        else
            scan->stats.compileRefused++;

        ddfScanTally(scan, &report, relative);
    }

    return DC_OK;
}

DcStatus DdfScan_Functions(DdfScan *scan, DdfIndex *index, DdfGeneric *generic, Arena *arena, const char *root)
{
    char directory[PL_PATH_MAX];
    char relative[PL_PATH_MAX];
    DdfCompileReport report;
    DdfScriptReader reader;
    uint32_t length = 0;
    uint32_t count;
    uint32_t i;

    if (!ddfScanJoin(directory, root, DDF_SCAN_GENERIC_FUNCTIONS))
        return DC_ERR_NOT_FOUND;

    reader.read = ddfScanScript;
    reader.context = scan;
    scan->root = root;
    count = ddfScanList(scan, directory, 0);

    for (i = 0; i < count; i++)
    {
        if (scan->isDirectory[0][i] || !ddfScanEndsWith(scan->names[0][i], ".json") ||
            !ddfScanJoin(relative, DDF_SCAN_GENERIC_FUNCTIONS, scan->names[0][i]) ||
            !ddfScanRead(scan, root, relative, &length))
            continue;

        if (DdfGeneric_AddFunctionFile(generic, scan->file, length, relative, &reader, arena, index->tokens,
                                      DDF_TOKEN_MAX, &report) == DC_OK)
            scan->stats.genericFunctions++;
        else
            scan->stats.compileRefused++;

        ddfScanTally(scan, &report, relative);
    }

    return DC_OK;
}

DcStatus DdfScan_Directory(DdfScan *scan, DdfIndex *index, DdfGeneric *generic, Arena *arena, const char *root,
                           DdfLocation location)
{
    DdfScanTarget target;
    uint32_t length = 0;
    PlDir dir;

    if (Pl_DirOpen(&dir, root) != DC_OK)
        return DC_ERR_NOT_FOUND;

    Pl_DirClose(&dir);
    target.index = index;
    target.generic = generic;
    target.arena = arena;
    target.location = location;
    scan->root = root;

    if (!generic)
        target.arena = 0;

    if (ddfScanJoin(scan->path, root, DDF_SCAN_CONSTANTS) &&
        Pl_ReadFile(scan->path, (uint8_t *)scan->file, DDF_SCAN_FILE_MAX, &length) == DC_OK)
        DdfIndex_AddConstants(index, scan->file, length);

    /* the user's items take the place of those of the same id; the program's are read
       when none are built in */
    if (target.arena && (generic->count == 0 || location == DDF_LOCATION_USER))
        ddfScanGeneric(scan, &target, root);

    ddfScanTree(scan, &target, root, "", 0);
    return DC_OK;
}
