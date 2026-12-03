/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GRPH_INNER_H
#define GRPH_INNER_H

/* What grph's files share: a record's members in its table's order, so that one reader
   and one writer serve every chunk. */

#include <stdint.h>
#include "grph.h"

#define GRPH_STRUCT_MAX 48

/* A member of a record in a document: where it is and its size, 0 for a reserved field. */
typedef struct GrphMember
{
    void *at;
    uint32_t size;
} GrphMember;

/* The members of record, one a field of its chunk's table. */
void GrphSpec_Bind(GrphChunk chunk, void *record, GrphMember *members);

uint32_t GrphSpec_GetU32(const GrphMember *member);
void GrphSpec_SetU32(const GrphMember *member, uint32_t value);

/* The record at index of a chunk in doc. */
void *GrphSpec_Record(const GrphDoc *doc, GrphChunk chunk, uint32_t index);
/* The index of a chunk's field by its name, GRPH_FIELD_NONE when it has none of it. */
uint32_t GrphSpec_FieldIndex(GrphChunk chunk, const char *name);

#define GRPH_PLACED (GRPH_KIND_BIT(GRPH_KIND_GROUP) | GRPH_KIND_BIT(GRPH_KIND_INSTANCE))
#define GRPH_DRAWN (GRPH_KIND_BIT(GRPH_KIND_PATH) | GRPH_KIND_BIT(GRPH_KIND_GROUP) | \
                    GRPH_KIND_BIT(GRPH_KIND_LABEL) | GRPH_KIND_BIT(GRPH_KIND_INSTANCE))
#define GRPH_KINDS_PRESENT 0u   /* of any kind the document has an object of */

/* A field that names an object, of one of kinds, or none where it is optional. */
typedef struct GrphReference
{
    GrphChunk chunk;
    const char *field;
    uint32_t kinds;
    int isOptional;
} GrphReference;

/* The references the check follows field by field, each chunk's in the order it checks
   them; a segment's points and a track's or a drive's object, which depend on another
   field, are not among them. */
const GrphReference *GrphCheck_References(uint32_t *count);

#endif /* GRPH_INNER_H */
