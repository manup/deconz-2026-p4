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

static DcStatus ddfLoadStatusOf(const DdfLoaded *loaded)
{
    if (loaded->state == DDF_LOAD_COMPILED)
        return DC_OK;

    if (loaded->state == DDF_LOAD_INVALID)
        return DC_ERR_INVALID;

    if (loaded->state == DDF_LOAD_FULL)
        return DC_ERR_NO_SPACE;

    return DC_ERR_NOT_FOUND;
}

/* The entry's first try, in the order told, its state counted. */
static DcStatus ddfLoadTried(DdfLoad *load, uint32_t entry, DdfLoadState state)
{
    DdfLoaded *loaded = &load->entries[entry];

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

    return ddfLoadStatusOf(loaded);
}

static DcStatus ddfLoadCompile(DdfLoad *load, uint32_t entry, const char *text, uint32_t length)
{
    const char *root = load->roots[load->index->entries[entry].location];
    DdfLoaded *loaded = &load->entries[entry];
    DdfScriptReader scripts;
    const DdfScriptReader *reader = 0;
    DdfCompileReport report;
    DcStatus status;

    if (root)
    {
        scripts = DdfReader_Scripts(load->reader, root);
        reader = &scripts;
    }

    status = Ddf_Compile(text, length, DdfIndex_Path(load->index, entry), load->index, load->generic, reader,
                         load->arena, load->reader->tokens, DDF_TOKEN_MAX, &loaded->device, &report);
    loaded->refusal = report.refusal;
    loaded->scriptRefusal = report.scriptRefusal;
    loaded->scriptsRefused = (uint16_t)report.scriptsRefused;
    loaded->functionsUnknown = (uint16_t)report.functionsUnknown;
    load->stats.scripts += report.scripts;
    load->stats.scriptsRefused += report.scriptsRefused;
    load->stats.functionsUnknown += report.functionsUnknown;

    if (status == DC_OK)
        return ddfLoadTried(load, entry, DDF_LOAD_COMPILED);

    loaded->device = 0;

    if (status == DC_ERR_NO_SPACE)
        return ddfLoadTried(load, entry, DDF_LOAD_FULL);

    return ddfLoadTried(load, entry, DDF_LOAD_INVALID);
}

DcStatus DdfLoad_Device(DdfLoad *load, uint32_t entry, const DdfDevice **device)
{
    const DdfEntry *indexed = &load->index->entries[entry];
    const char *root = load->roots[indexed->location];
    uint32_t length = 0;

    if (load->entries[entry].state == DDF_LOAD_NOT_TRIED)
    {
        if (!root || DdfReader_File(load->reader, root, DdfIndex_Path(load->index, entry), &length) != DC_OK)
            (void)ddfLoadTried(load, entry, DDF_LOAD_UNREADABLE);
        else if (length != indexed->length ||
                 DcFnv1a_64(DC_FNV1A_64_OFFSET, load->reader->file, length) != indexed->hash)
            (void)ddfLoadTried(load, entry, DDF_LOAD_CHANGED);
        else
            (void)ddfLoadCompile(load, entry, load->reader->file, length);
    }

    *device = load->entries[entry].device;
    return ddfLoadStatusOf(&load->entries[entry]);
}

DcStatus DdfLoad_Compile(DdfLoad *load, uint32_t entry, const char *text, uint32_t length, const DdfDevice **device)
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

const DdfLoaded *DdfLoad_Entry(const DdfLoad *load, uint32_t entry)
{
    return &load->entries[entry];
}
