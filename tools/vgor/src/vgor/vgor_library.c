/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "pl.h"
#include "u_sstream_ex.h"
#include "vgor_inner.h"

DcStatus VgorLibrary_Read(const uint8_t *octets, uint32_t length, const GrphDoc **doc, GrphFaultAt *fault)
{
    Arena *arena = VgorRun_Arena();
    GrphDoc *read = Arena_Alloc(arena, sizeof(GrphDoc), sizeof(void *));
    uint8_t *kept = Arena_Alloc(arena, length + 1u, 1);
    DcStatus status;

    fault->fault = GRPH_FAULT_NONE;
    fault->at = 0;
    *doc = 0;

    if (!read || !kept)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(kept, octets, length);
    status = Grph_Read(kept, length, arena, read, fault);

    if (status == DC_OK)
        *doc = read;

    return status;
}

DcStatus VgorLibrary_Find(const char *const *roots, uint32_t rootCount, DcStr name, const GrphDoc **doc,
                          char *path, GrphFaultAt *fault)
{
    uint32_t length;
    uint32_t i;
    U_SStream ss;

    *doc = 0;
    fault->fault = GRPH_FAULT_NONE;
    fault->at = 0;

    for (i = 0; i < rootCount; i++)
    {
        U_sstream_init(&ss, path, PL_PATH_MAX);
        U_sstream_put_str(&ss, roots[i]);
        U_sstream_put_str(&ss, "/");
        U_sstream_put_strn(&ss, name.text, name.length);
        U_sstream_put_str(&ss, ".grph");

        if (ss.status == U_SSTREAM_OK && Pl_ReadFile(path, VgorRun_Out(), GRPH_FILE_MAX, &length) == DC_OK)
            return VgorLibrary_Read(VgorRun_Out(), length, doc, fault);
    }

    return DC_ERR_NOT_FOUND;
}

const GrphSymbol *VgorLibrary_Symbol(const GrphDoc *doc, DcStr name)
{
    const GrphSymbol *symbols = doc->chunks[GRPH_SYMB].records;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_SYMB].count; i++)
    {
        if (DcStr_Equal(doc->texts[symbols[i].name], name))
            return &symbols[i];
    }

    return 0;
}
