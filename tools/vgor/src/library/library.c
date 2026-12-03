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

static int libraryIsNameOctet(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

static const LibraryEntry *libraryEntry(const Library *library, DcStr name)
{
    uint32_t i;

    for (i = 0; i < library->count; i++)
    {
        if (DcStr_Equal(DcStr_Make(library->entries[i].name, library->entries[i].nameLength), name))
            return &library->entries[i];
    }

    return 0;
}

int Library_IsName(DcStr name)
{
    uint32_t slash = name.length;
    uint32_t i;

    if (name.length == 0 || name.length > LIBRARY_NAME_MAX)
        return 0;

    for (i = 0; i < name.length; i++)
    {
        if (name.text[i] == '/' && slash == name.length)
            slash = i;
        else if (!libraryIsNameOctet(name.text[i]))
            return 0;
    }

    return slash > 0 && slash + 1 < name.length;
}

void Library_Init(Library *library)
{
    Dc_memset(library, 0, sizeof(*library));
}

DcStatus Library_Add(Library *library, DcStr name, const GrphDoc *doc)
{
    LibraryEntry *entry;

    if (!Library_IsName(name) || libraryEntry(library, name))
        return DC_ERR_INVALID;

    if (library->count == LIBRARY_DOCS_MAX)
        return DC_ERR_NO_SPACE;

    entry = &library->entries[library->count];
    Dc_memcpy(entry->name, name.text, name.length);
    entry->nameLength = name.length;
    entry->doc = doc;
    library->count++;
    return DC_OK;
}

const GrphDoc *Library_Find(const Library *library, DcStr name)
{
    const LibraryEntry *entry = libraryEntry(library, name);

    if (!entry)
        return 0;

    return entry->doc;
}

int Library_Missing(const Library *library, const GrphDoc *doc, DcStr *name)
{
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    DcStr file;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        file = doc->texts[instances[i].file];

        if (Library_IsName(file) && !libraryEntry(library, file))
        {
            *name = file;
            return 1;
        }
    }

    return 0;
}
