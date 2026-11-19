/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_commands.h"

uint32_t DdfCommands_Load(DdfGeneric *generic, Arena *arena, cj_token *tokens, uint32_t tokenMax,
                          const char **refusal)
{
    const HttpFiles *files = DdfCommandFiles();
    DdfCompileReport report;
    uint32_t taken = 0;
    uint32_t i;

    *refusal = 0;

    for (i = 0; i < files->count; i++)
    {
        if (DdfGeneric_AddCommandFile(generic, (const char *)files->files[i].octets, files->files[i].length,
                                      files->files[i].path, 0, arena, tokens, tokenMax, &report) == DC_OK)
            taken++;
        else if (!*refusal)
            *refusal = report.refusal;
    }

    return taken;
}
