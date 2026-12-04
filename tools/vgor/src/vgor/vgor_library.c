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
#include "library.h"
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

/* The file of a library name from the first root that holds it, *doc 0 when none does or
   it is refused, said so when isSaid. DC_ERR_NO_SPACE when the run's memory cannot hold
   it. */
static DcStatus vgorFind(const char *const *roots, uint32_t rootCount, DcStr name, const GrphDoc **doc, int isSaid)
{
    char path[PL_PATH_MAX];
    GrphFaultAt fault;
    VgorLine line;
    DcStatus status = VgorLibrary_Find(roots, rootCount, name, doc, path, &fault);

    if (status == DC_ERR_INVALID && isSaid)
        VgorCheck_SayFault(path, &fault);

    if (status != DC_ERR_NOT_FOUND)
    {
        if (status == DC_ERR_INVALID)
            status = DC_OK;

        return status;
    }

    *doc = 0;

    if (!isSaid)
        return DC_OK;

    VgorSay_Begin(&line);
    U_sstream_put_str(&line.ss, "vgor: ");
    U_sstream_put_strn(&line.ss, name.text, name.length);
    U_sstream_put_str(&line.ss, " is in no root, its instances not drawn");
    VgorSay_End(&line);
    return DC_OK;
}

/* Each file an instance of doc names that is no library name, said once: it is not drawn. */
static void vgorSayNoNames(const GrphDoc *doc)
{
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    VgorLine line;
    DcStr file;
    uint32_t i;
    uint32_t j;
    int said;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        file = doc->texts[instances[i].file];
        said = 0;

        for (j = 0; j < i && !said; j++)
            said = DcStr_Equal(doc->texts[instances[j].file], file);

        if (file.length == 0 || Library_IsName(file) || said)
            continue;

        VgorSay_Begin(&line);
        U_sstream_put_str(&line.ss, "vgor: ");
        U_sstream_put_strn(&line.ss, file.text, file.length);
        U_sstream_put_str(&line.ss, " is no library name, of two parts of a-z, 0-9 and -; its instances not drawn");
        VgorSay_End(&line);
    }
}

DcStatus VgorLibrary_Gather(const char *const *roots, uint32_t rootCount, const GrphDoc *doc, Library *library,
                            int isSaid)
{
    const GrphDoc *found;
    DcStr name;
    uint32_t next = 0;
    DcStatus status = DC_OK;
    int isFull = 0;

    Library_Init(library);

    while (doc && status == DC_OK)
    {
        if (isSaid)
            vgorSayNoNames(doc);

        while (status == DC_OK && !isFull && Library_Missing(library, doc, &name))
        {
            if (library->count == LIBRARY_DOCS_MAX)
            {
                if (isSaid)
                    VgorSay_Text("vgor: a drawing names more than 32 files; the rest are not drawn");
                isFull = 1;
                break;
            }

            status = vgorFind(roots, rootCount, name, &found, isSaid);

            if (status == DC_OK)
                status = Library_Add(library, name, found);
        }

        doc = 0;

        while (!doc && next < library->count)
        {
            doc = library->entries[next].doc;
            next++;
        }
    }

    return status;
}
