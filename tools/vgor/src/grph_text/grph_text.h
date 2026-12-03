/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GRPH_TEXT_H
#define GRPH_TEXT_H

/* The text form of a graphic, JSON, compiled to a document and a document written as it.

   An object is named, and named where it is referenced; its id is given by "id" or, where
   none is, the lowest free one in the order the sections come. Lengths are millimetres,
   angles degrees, fractions 0 to 1, times milliseconds; an input's values, a test's and a
   colour's number are the item's own. A name is one kind's: a point, a style and a path
   may share one; a reference that could be of two kinds and finds both is refused. A key
   the form does not know is refused, so a typo is not lost. Members come in the order the
   text gives them. Pure: memory is the caller's arena. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "dc_str.h"
#include "grph.h"

#define GRPH_TEXT_MAX (2u * 1024u * 1024u)    /* a text form, the most compiled or written */

/* Why a text is not compiled. */
typedef enum GrphTextFault
{
    GRPH_TEXT_FAULT_NONE = 0,
    GRPH_TEXT_FAULT_JSON,               /* not JSON */
    GRPH_TEXT_FAULT_VERSION,            /* "grph" is not 0 */
    GRPH_TEXT_FAULT_KEY_UNKNOWN,        /* a key of no meaning there */
    GRPH_TEXT_FAULT_KEY_TWICE,
    GRPH_TEXT_FAULT_TYPE,               /* a value of the wrong JSON type */
    GRPH_TEXT_FAULT_RANGE,              /* a number its field cannot hold */
    GRPH_TEXT_FAULT_ID,                 /* an id no whole number from 1 to 2^32 - 1 */
    GRPH_TEXT_FAULT_ID_TWICE,
    GRPH_TEXT_FAULT_NAME_TWICE,         /* an object's name given to two of its kind */
    GRPH_TEXT_FAULT_NAME_UNKNOWN,       /* a reference to no object of the kinds it may name */
    GRPH_TEXT_FAULT_NAME_AMBIGUOUS,     /* a reference to objects of two kinds it may name */
    GRPH_TEXT_FAULT_ENUM,               /* a name no value of its enumeration has */
    GRPH_TEXT_FAULT_SEGMENT,            /* a segment not line, move, arc, circle or cubic */
    GRPH_TEXT_FAULT_PROPERTY,           /* no property of that name */
    GRPH_TEXT_FAULT_INPUT,              /* no input of that name in its symbol */
    GRPH_TEXT_FAULT_STATE,              /* no state of that name in its machine */
    GRPH_TEXT_FAULT_TIMELINE,           /* no timeline of that name in its symbol */
    GRPH_TEXT_FAULT_NO_INITIAL,         /* a machine without its initial state */
    GRPH_TEXT_FAULT_TOO_LARGE,          /* past the arena */
    GRPH_TEXT_FAULT_COUNT
} GrphTextFault;

typedef struct GrphTextFaultAt
{
    GrphTextFault fault;
    uint32_t at;                /* the octet of the text where it is found */
} GrphTextFaultAt;

const char *GrphText_FaultText(GrphTextFault fault);

/* DC_OK: doc compiled, its records and texts in arena, its texts copies of the text's.
   DC_ERR_INVALID: refused, why and where in *fault. */
DcStatus GrphText_Compile(DcStr text, Arena *arena, GrphDoc *doc, GrphTextFaultAt *fault);

/* The text form of doc, every object given its id and named by its kind and id, a symbol
   by its own name, as JSON indented by two spaces and a line feed at its end; compiled
   again it gives the same file. DC_ERR_NO_SPACE when cap or scratch is too small. */
DcStatus GrphText_Decompile(const GrphDoc *doc, Arena *scratch, char *out, uint32_t cap, uint32_t *length);

#endif /* GRPH_TEXT_H */
