/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JSJSON_H
#define JSJSON_H

/* JSON as JavaScript reads and writes it: a text checked and walked over CJ's tokens, its
   strings and numbers read, and JSON written as JSON.stringify writes it. Pure: memory is
   the caller's arena. */

#include <stdint.h>
#include "arena.h"
#include "cj.h"
#include "dc_status.h"
#include "dc_str.h"
#include "u_sstream.h"

#define JSJSON_NONE 0xFFFFFFFFu

typedef enum JsJsonType
{
    JSJSON_ABSENT = 0,
    JSJSON_OBJECT,
    JSJSON_ARRAY,
    JSJSON_STRING,
    JSJSON_NUMBER,
    JSJSON_TRUE,
    JSJSON_FALSE,
    JSJSON_NULL
} JsJsonType;

/* A parsed text: its tokens, and where each object and array ends. A value is named by
   its token's index, JSJSON_NONE for none; an object's member by its key's. */
typedef struct JsJson
{
    const char *text;
    uint32_t length;
    cj_token *tokens;
    uint32_t count;
    uint32_t *ends;
} JsJson;

/* DC_ERR_INVALID when the text is no JSON, DC_ERR_NO_SPACE when its tokens do not fit. */
DcStatus JsJson_Parse(JsJson *json, DcStr text, Arena *arena);
uint32_t JsJson_Root(const JsJson *json);
JsJsonType JsJson_Type(const JsJson *json, uint32_t value);
/* The octet of the text a value or a key begins at. */
uint32_t JsJson_Offset(const JsJson *json, uint32_t value);

/* An object's first member's key, or an array's first element; JSJSON_NONE when empty
   or no object or array. */
uint32_t JsJson_First(const JsJson *json, uint32_t container);
/* The member or element after one, JSJSON_NONE after the last. */
uint32_t JsJson_Next(const JsJson *json, uint32_t container, uint32_t item);
/* A member's value, by its key. */
uint32_t JsJson_Value(const JsJson *json, uint32_t key);
/* The value of an object's member of name, JSJSON_NONE when it has none. */
uint32_t JsJson_Member(const JsJson *json, uint32_t object, const char *name);
/* An array's element at index, JSJSON_NONE past its end or for no array. */
uint32_t JsJson_At(const JsJson *json, uint32_t array, uint32_t index);
uint32_t JsJson_Count(const JsJson *json, uint32_t container);

/* A string's or a key's text, its escapes read into arena when it has any. */
DcStatus JsJson_String(const JsJson *json, uint32_t value, Arena *arena, DcStr *out);
/* 1 and the number for a number. */
int JsJson_Number(const JsJson *json, uint32_t value, double *out);
/* As JavaScript takes a value in a condition: absent, null, false, 0 and "" are false. */
int JsJson_IsTruthy(const JsJson *json, uint32_t value);

/* A number as JavaScript's String() writes it: the shortest digits that read back, no
   exponent from 1e-7 to below 1e21, Infinity and NaN by name. */
void JsJson_PutNumber(U_SStream *ss, double value);
/* A string in quotes, escaped as JSON.stringify escapes it. */
void JsJson_PutString(U_SStream *ss, DcStr text);

#endif /* JSJSON_H */
