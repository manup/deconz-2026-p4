/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GRPH_TEXT_INNER_H
#define GRPH_TEXT_INNER_H

/* What grph_text's files share: a JSON text walked over CJ's tokens, its strings and
   numbers read, and JSON written as JavaScript's JSON.stringify writes it. */

#include <stdint.h>
#include "cj.h"
#include "u_sstream.h"
#include "grph_text.h"

#define GRPH_JSON_NONE 0xFFFFFFFFu

typedef enum GrphJsonType
{
    GRPH_JSON_ABSENT = 0,
    GRPH_JSON_OBJECT,
    GRPH_JSON_ARRAY,
    GRPH_JSON_STRING,
    GRPH_JSON_NUMBER,
    GRPH_JSON_TRUE,
    GRPH_JSON_FALSE,
    GRPH_JSON_NULL
} GrphJsonType;

/* A parsed text: its tokens, and where each object and array ends. A value is named by
   its token's index, GRPH_JSON_NONE for none; an object's member by its key's. */
typedef struct GrphJson
{
    const char *text;
    uint32_t length;
    cj_token *tokens;
    uint32_t count;
    uint32_t *ends;
} GrphJson;

/* DC_ERR_INVALID when the text is no JSON, DC_ERR_NO_SPACE when its tokens do not fit. */
DcStatus GrphTextJson_Parse(GrphJson *json, DcStr text, Arena *arena);
uint32_t GrphTextJson_Root(const GrphJson *json);
GrphJsonType GrphTextJson_Type(const GrphJson *json, uint32_t value);
/* The octet of the text a value or a key begins at. */
uint32_t GrphTextJson_Offset(const GrphJson *json, uint32_t value);

/* An object's first member's key, or an array's first element; GRPH_JSON_NONE when empty
   or no object or array. */
uint32_t GrphTextJson_First(const GrphJson *json, uint32_t container);
/* The member or element after one, GRPH_JSON_NONE after the last. */
uint32_t GrphTextJson_Next(const GrphJson *json, uint32_t container, uint32_t item);
/* A member's value, by its key. */
uint32_t GrphTextJson_Value(const GrphJson *json, uint32_t key);
/* The value of an object's member of name, GRPH_JSON_NONE when it has none. */
uint32_t GrphTextJson_Member(const GrphJson *json, uint32_t object, const char *name);
/* An array's element at index, GRPH_JSON_NONE past its end or for no array. */
uint32_t GrphTextJson_At(const GrphJson *json, uint32_t array, uint32_t index);
uint32_t GrphTextJson_Count(const GrphJson *json, uint32_t container);

/* A string's or a key's text, its escapes read into arena when it has any. */
DcStatus GrphTextJson_String(const GrphJson *json, uint32_t value, Arena *arena, DcStr *out);
/* 1 and the number for a number. */
int GrphTextJson_Number(const GrphJson *json, uint32_t value, double *out);
/* As JavaScript takes a value in a condition: absent, null, false, 0 and "" are false. */
int GrphTextJson_IsTruthy(const GrphJson *json, uint32_t value);

/* A number as JavaScript writes it: the shortest digits that read back, no exponent from
   1e-7 to below 1e21. */
void GrphTextJson_PutNumber(U_SStream *ss, double value);
/* A string in quotes, escaped as JSON.stringify escapes it. */
void GrphTextJson_PutString(U_SStream *ss, DcStr text);

#endif /* GRPH_TEXT_INNER_H */
