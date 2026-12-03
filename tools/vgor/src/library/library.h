/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef LIBRARY_H
#define LIBRARY_H

/* Graphics by name: a library's name checked, and the documents a drawing's instances name,
   held by name for whoever resolves them. A name looked for and not found is held too,
   its document 0, so it is not looked for again and its instances are not drawn. The
   documents are the caller's; the library holds where they are. Pure: no file is read
   here. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "grph.h"

#define LIBRARY_NAME_MAX 64
#define LIBRARY_DOCS_MAX 32         /* the drawing and the files it names, theirs among them */

typedef struct LibraryEntry
{
    char name[LIBRARY_NAME_MAX];
    uint32_t nameLength;
    const GrphDoc *doc;
} LibraryEntry;

typedef struct Library
{
    LibraryEntry entries[LIBRARY_DOCS_MAX];
    uint32_t count;
} Library;

/* A library's name: two parts of a-z, 0-9 and -, joined by one /, 64 octets at most. */
int Library_IsName(DcStr name);

void Library_Init(Library *library);
/* doc held by name, 0 for a file not found: DC_ERR_INVALID for no library name or one
   held already, DC_ERR_NO_SPACE when LIBRARY_DOCS_MAX are held. */
DcStatus Library_Add(Library *library, DcStr name, const GrphDoc *doc);
/* The document held by name, 0 when none is. */
const GrphDoc *Library_Find(const Library *library, DcStr name);
/* The first library name doc's instances give that the library does not hold, found or
   not; 0 when none. */
int Library_Missing(const Library *library, const GrphDoc *doc, DcStr *name);

#endif /* LIBRARY_H */
