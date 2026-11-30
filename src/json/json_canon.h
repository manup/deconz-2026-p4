/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JSON_CANON_H
#define JSON_CANON_H

/* A JSON value written again as legacy deCONZ's Json::serialize writes a QVariantMap: no space
   between tokens, every object's members in the order of their names' text; lists in their
   order; strings and numbers as they were written. Pure. */

#include <stdint.h>
#include "json_parse.h"
#include "json_write.h"

#define JSON_CANON_MEMBERS_MAX 32           /* an object's members, each level */
#define JSON_CANON_NAME_MAX 64              /* a member's name, unescaped */

/* A member of the top object set to value, a JSON value as written; its raw text empty takes
   it out. */
typedef struct JsonCanonMember
{
    const char *name;
    DcStr raw;
} JsonCanonMember;

/* The value at ref of json written into out, each object's members ordered; the top one, an
   object, with each of members set as it says. DC_ERR_NO_SPACE for an object of more than
   JSON_CANON_MEMBERS_MAX members, a name past JSON_CANON_NAME_MAX, or more than JSON_DEPTH_MAX
   levels. */
DcStatus JsonCanon_Write(JsonParse *json, JsonParseRef ref, const JsonCanonMember *members, uint32_t count,
                         JsonWrite *out);

#endif /* JSON_CANON_H */
