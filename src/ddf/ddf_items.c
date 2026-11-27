/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_items.h"

uint32_t DdfItems_Load(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                       const char **refusal)
{
    const HttpFiles *files = DdfItemFiles();
    DdfCompileReport report;
    const char *deviceRefusal = 0;
    uint32_t taken = 0;
    uint32_t i;

    *refusal = 0;

    for (i = 0; i < files->count; i++)
    {
        if (DdfGeneric_AddFile(generic, (const char *)files->files[i].octets, files->files[i].length,
                               files->files[i].path, 0, arena, tokens, tokenMax, &report) == DC_OK)
            taken++;
        else if (!*refusal)
            *refusal = report.refusal;
    }

    /* the device's own resource, of these items, with them: a program has both or neither */
    if (DdfItems_LoadDevice(generic, arena, tokens, tokenMax, &deviceRefusal) != DC_OK && !*refusal)
        *refusal = deviceRefusal;

    if (DdfItems_LoadVirtual(generic, arena, tokens, tokenMax, &deviceRefusal) != DC_OK && !*refusal)
        *refusal = deviceRefusal;

    return taken;
}

DcStatus DdfItems_LoadVirtual(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                              const char **refusal)
{
    const HttpFiles *files = DdfResourceFiles();
    DdfCompileReport report;
    DcStatus status = DC_OK;
    uint32_t i;

    *refusal = 0;

    for (i = 0; i < files->count; i++)
    {
        if (DcStr_EqualText(DcStr_Make(files->files[i].path, files->files[i].pathLength), "/device.json"))
            continue;

        if (DdfGeneric_AddVirtualFile(generic, (const char *)files->files[i].octets, files->files[i].length,
                                      files->files[i].path, arena, tokens, tokenMax, &report) != DC_OK &&
            status == DC_OK)
        {
            status = DC_ERR_INVALID;
            *refusal = report.refusal;
        }
    }

    return status;
}

DcStatus DdfItems_LoadDevice(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                             const char **refusal)
{
    const HttpFile *file = HttpFiles_Find(DdfResourceFiles(), DC_STR("/device.json"));
    DdfCompileReport report;
    DcStatus status;

    *refusal = 0;

    if (!file)
        return DC_ERR_NOT_FOUND;

    status = DdfGeneric_SetDeviceFile(generic, (const char *)file->octets, file->length, file->path, arena, tokens,
                                      tokenMax, &report);

    if (status != DC_OK)
        *refusal = report.refusal;

    return status;
}
