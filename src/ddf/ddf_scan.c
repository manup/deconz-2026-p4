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

/* A file of root's read; 0 when it cannot be read. */
static int ddfScanRead(DdfScan *scan, const char *root, const char *relative, const char **text, uint32_t *length)
{
    if (DdfReader_File(scan->reader, root, relative, text, length) != DC_OK)
    {
        scan->stats.unreadable++;
        return 0;
    }

    return 1;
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

static void ddfScanFile(DdfScan *scan, DdfIndex *index, const char *root, const char *relative, DdfLocation location)
{
    const char *text = 0;
    uint32_t length = 0;

    if (!ddfScanRead(scan, root, relative, &text, &length))
        return;

    scan->stats.files++;
    (void)DdfIndex_AddFile(index, text, length, relative, location, scan->reader->tokens, DDF_TOKEN_MAX);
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

static void ddfScanTree(DdfScan *scan, DdfIndex *index, const char *root, const char *relative, DdfLocation location,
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
                ddfScanTree(scan, index, root, child, location, level + 1);
        }
        else if (ddfScanEndsWith(name, ".json"))
        {
            ddfScanFile(scan, index, root, child, location);
        }
        else if (ddfScanEndsWith(name, ".ddb"))
        {
            scan->stats.bundles++;
        }
    }
}

DcStatus DdfScan_Items(DdfScan *scan, DdfGeneric *generic, Arena *arena, const char *root)
{
    char directory[PL_PATH_MAX];
    char relative[PL_PATH_MAX];
    DdfCompileReport report;
    const char *text = 0;
    uint32_t length = 0;
    uint32_t count;
    uint32_t i;

    if (!ddfScanJoin(directory, root, DDF_SCAN_GENERIC_ITEMS))
        return DC_ERR_NOT_FOUND;

    count = ddfScanList(scan, directory, 0);

    for (i = 0; i < count; i++)
    {
        if (scan->isDirectory[0][i] || !ddfScanEndsWith(scan->names[0][i], ".json") ||
            !ddfScanJoin(relative, DDF_SCAN_GENERIC_ITEMS, scan->names[0][i]) ||
            !ddfScanRead(scan, root, relative, &text, &length))
            continue;

        if (DdfGeneric_AddFile(generic, text, length, relative, 0, arena, scan->reader->tokens,
                               DDF_TOKEN_MAX, &report) == DC_OK)
            scan->stats.genericItems++;
        else
            scan->stats.genericRefused++;

        ddfScanTally(scan, &report, relative);
    }

    return DC_OK;
}

void DdfScan_Init(DdfScan *scan, DdfReader *reader)
{
    scan->reader = reader;
    Dc_memset(&scan->stats, 0, sizeof(scan->stats));
}

DcStatus DdfScan_Commands(DdfScan *scan, DdfGeneric *generic, Arena *arena, const char *root)
{
    char directory[PL_PATH_MAX];
    char relative[PL_PATH_MAX];
    DdfReaderScripts scripts;
    DdfCompileReport report;
    const char *text = 0;
    uint32_t length = 0;
    uint32_t count;
    uint32_t i;

    if (!ddfScanJoin(directory, root, DDF_SCAN_GENERIC_COMMANDS))
        return DC_ERR_NOT_FOUND;

    DdfReader_Scripts(&scripts, scan->reader, root);

    count = ddfScanList(scan, directory, 0);

    for (i = 0; i < count; i++)
    {
        if (scan->isDirectory[0][i] || !ddfScanEndsWith(scan->names[0][i], ".json") ||
            !ddfScanJoin(relative, DDF_SCAN_GENERIC_COMMANDS, scan->names[0][i]) ||
            !ddfScanRead(scan, root, relative, &text, &length))
            continue;

        if (DdfGeneric_AddCommandFile(generic, text, length, relative, &scripts.scripts, arena,
                                      scan->reader->tokens, DDF_TOKEN_MAX, &report) == DC_OK)
            scan->stats.genericCommands++;
        else
            scan->stats.genericRefused++;

        ddfScanTally(scan, &report, relative);
    }

    return DC_OK;
}

DcStatus DdfScan_Functions(DdfScan *scan, DdfGeneric *generic, Arena *arena, const char *root)
{
    char directory[PL_PATH_MAX];
    char relative[PL_PATH_MAX];
    DdfReaderScripts scripts;
    DdfCompileReport report;
    const char *text = 0;
    uint32_t length = 0;
    uint32_t count;
    uint32_t i;

    if (!ddfScanJoin(directory, root, DDF_SCAN_GENERIC_FUNCTIONS))
        return DC_ERR_NOT_FOUND;

    DdfReader_Scripts(&scripts, scan->reader, root);

    count = ddfScanList(scan, directory, 0);

    for (i = 0; i < count; i++)
    {
        if (scan->isDirectory[0][i] || !ddfScanEndsWith(scan->names[0][i], ".json") ||
            !ddfScanJoin(relative, DDF_SCAN_GENERIC_FUNCTIONS, scan->names[0][i]) ||
            !ddfScanRead(scan, root, relative, &text, &length))
            continue;

        if (DdfGeneric_AddFunctionFile(generic, text, length, relative, &scripts.scripts, arena,
                                       scan->reader->tokens, DDF_TOKEN_MAX, &report) == DC_OK)
            scan->stats.genericFunctions++;
        else
            scan->stats.genericRefused++;

        ddfScanTally(scan, &report, relative);
    }

    return DC_OK;
}

DcStatus DdfScan_Constants(DdfScan *scan, DdfIndex *index, const char *root)
{
    const char *text = 0;
    uint32_t length = 0;

    if (DdfReader_File(scan->reader, root, DDF_SCAN_CONSTANTS, &text, &length) != DC_OK)
        return DC_ERR_NOT_FOUND;

    return DdfIndex_AddConstants(index, text, length, scan->reader->tokens, DDF_TOKEN_MAX);
}

DcStatus DdfScan_Directory(DdfScan *scan, DdfIndex *index, const char *root, DdfLocation location)
{
    PlDir dir;

    if (Pl_DirOpen(&dir, root) != DC_OK)
        return DC_ERR_NOT_FOUND;

    Pl_DirClose(&dir);
    ddfScanTree(scan, index, root, "", location, 0);
    return DC_OK;
}
