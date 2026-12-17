/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_load.h"
#include "dc_digest.h"
#include "dc_mem.h"

void DdfLoad_Init(DdfLoad *load, const DdfIndex *index, const DdfGeneric *generic, Arena *arena, DdfReader *reader,
                  const char *systemRoot, const char *userRoot)
{
    Dc_memset(load, 0, sizeof(*load));
    load->index = index;
    load->generic = generic;
    load->arena = arena;
    load->reader = reader;
    load->roots[DDF_LOCATION_SYSTEM] = systemRoot;
    load->roots[DDF_LOCATION_USER] = userRoot;
}

static DcStatus ddfLoadStatusOf(const DdfLoadEntry *loaded)
{
    if (loaded->state == DDF_LOAD_COMPILED)
        return DC_OK;

    if (loaded->state == DDF_LOAD_INVALID)
        return DC_ERR_INVALID;

    if (loaded->state == DDF_LOAD_FULL)
        return DC_ERR_NO_SPACE;

    return DC_ERR_NOT_FOUND;
}

/* The entry's first try: its outcome kept, appended to tried and counted. */
static DcStatus ddfLoadTried(DdfLoad *load, uint32_t entry, DdfLoadState state)
{
    DdfLoadEntry *loaded = &load->entries[entry];

    loaded->state = (uint8_t)state;
    load->tried[load->triedCount] = (uint16_t)entry;
    load->triedCount++;

    if (state == DDF_LOAD_COMPILED)
        load->stats.compiled++;
    else if (state == DDF_LOAD_UNREADABLE)
        load->stats.unreadable++;
    else if (state == DDF_LOAD_CHANGED)
        load->stats.changed++;
    else if (state == DDF_LOAD_INVALID)
        load->stats.invalid++;
    else
        load->stats.full++;

    if (load->onTried)
        load->onTried(load->onTriedContext, load, entry);

    return ddfLoadStatusOf(loaded);
}

static DcStatus ddfLoadCompile(DdfLoad *load, uint32_t entry, const char *text, uint32_t length)
{
    const char *root = load->roots[load->index->entries[entry].location];
    DdfLoadEntry *loaded = &load->entries[entry];
    DdfReaderScripts scripts;
    const DdfScriptReader *reader = 0;
    DdfCompileReport report;
    DcStatus status;

    if (root)
    {
        DdfReader_Scripts(&scripts, load->reader, root);
        reader = &scripts.scripts;
    }

    status = Ddf_Compile(text, length, DdfIndex_Path(load->index, entry), load->index, load->generic, reader,
                         load->arena, load->reader->tokens, DDF_TOKEN_MAX, &loaded->device, &report);
    loaded->refusal = report.refusal;
    loaded->scriptRefusal = report.scriptRefusal;
    loaded->scriptsRefused = (uint16_t)report.scriptsRefused;
    loaded->functionsUnknown = (uint16_t)report.functionsUnknown;

    if (status == DC_OK)
    {
        load->stats.scripts += report.scripts;
        load->stats.scriptsRefused += report.scriptsRefused;
        load->stats.functionsUnknown += report.functionsUnknown;
        return ddfLoadTried(load, entry, DDF_LOAD_COMPILED);
    }

    loaded->device = 0;

    if (status == DC_ERR_NO_SPACE)
        return ddfLoadTried(load, entry, DDF_LOAD_FULL);

    return ddfLoadTried(load, entry, DDF_LOAD_INVALID);
}

DcStatus DdfLoad_Device(DdfLoad *load, uint32_t entry, const DdfDevice **device)
{
    const DdfEntry *indexed = &load->index->entries[entry];
    const char *root = load->roots[indexed->location];
    const char *text = 0;
    uint32_t length = 0;

    if (load->entries[entry].state == DDF_LOAD_NOT_TRIED)
    {
        if (!root || DdfReader_File(load->reader, root, DdfIndex_Path(load->index, entry), &text, &length) != DC_OK)
            (void)ddfLoadTried(load, entry, DDF_LOAD_UNREADABLE);
        else if (length != indexed->length ||
                 DcFnv1a_64(DC_FNV1A_64_OFFSET, text, length) != indexed->hash)
            (void)ddfLoadTried(load, entry, DDF_LOAD_CHANGED);
        else
            (void)ddfLoadCompile(load, entry, text, length);
    }

    *device = load->entries[entry].device;
    return ddfLoadStatusOf(&load->entries[entry]);
}

DcStatus DdfLoad_CompileText(DdfLoad *load, uint32_t entry, const char *text, uint32_t length, const DdfDevice **device)
{
    if (load->entries[entry].state == DDF_LOAD_NOT_TRIED)
        (void)ddfLoadCompile(load, entry, text, length);

    *device = load->entries[entry].device;
    return ddfLoadStatusOf(&load->entries[entry]);
}

const DdfDevice *DdfLoad_Compiled(const DdfLoad *load, uint32_t entry)
{
    return load->entries[entry].device;
}

const DdfLoadEntry *DdfLoad_Entry(const DdfLoad *load, uint32_t entry)
{
    return &load->entries[entry];
}

void DdfLoad_Watch(DdfLoad *load, DdfLoadTried onTried, void *context)
{
    load->onTried = onTried;
    load->onTriedContext = context;
}

const char *DdfLoad_RefusalText(DdfLoadState state)
{
    switch (state)
    {
    case DDF_LOAD_UNREADABLE:
        return "its file cannot be read";
    case DDF_LOAD_CHANGED:
        return "its file changed since the start";
    case DDF_LOAD_INVALID:
        return "the compile refused it";
    case DDF_LOAD_FULL:
        return "the DDF arena is full";
    case DDF_LOAD_NOT_TRIED:
    case DDF_LOAD_COMPILED:
        break;
    }

    return 0;
}
