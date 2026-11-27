/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_quirks.h"

uint32_t DdfQuirks_Load(DdfQuirks *quirks, DcAtoms *atoms, const DdfIndex *index, cj_token *tokens,
                        uint32_t tokenMax, const char **refused)
{
    const HttpFiles *files = DdfQuirkFiles();
    uint32_t taken = 0;
    uint32_t i;

    *refused = 0;

    for (i = 0; i < files->count; i++)
    {
        if (DdfQuirks_Add(quirks, atoms, index, (const char *)files->files[i].octets, files->files[i].length, tokens,
                          tokenMax) == DC_OK)
            taken++;
        else if (!*refused)
            *refused = files->files[i].path;
    }

    return taken;
}
