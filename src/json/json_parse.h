/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JSON_PARSE_H
#define JSON_PARSE_H

/* JSON parsed with CJ (vendor/cj), the DDFs' and the REST API's request bodies: a
   document parsed into the caller's tokens, then members, elements, strings, numbers and
   booleans looked up by token. Every token of a container names it as its parent, so an
   element is a value token whose parent is the array. A string is copied unescaped, or
   not at all when it does not fit; nothing here is cut short silently. The writer is
   json_write.h. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "cj_ex.h"

#define JSON_PARSE_NONE CJ_INVALID_TOKEN_INDEX

typedef cj_token JsonParseToken;            /* the caller's room for a document's tokens */
typedef cj_token_ref JsonParseRef;          /* a token, by its index */

typedef struct JsonParse
{
    cj_ctx ctx;
} JsonParse;

/* DC_ERR_NO_SPACE when the tokens run out, DC_ERR_INVALID when it is not one JSON value or
   tokenMax is under 8, the least CJ takes. */
DcStatus JsonParse_Document(JsonParse *json, const char *text, uint32_t length, cj_token *tokens, uint32_t tokenMax);

int JsonParse_IsObject(const JsonParse *json, cj_token_ref ref);
int JsonParse_IsArray(const JsonParse *json, cj_token_ref ref);
int JsonParse_IsString(const JsonParse *json, cj_token_ref ref);
/* a number, true, false or null */
int JsonParse_IsPrimitive(const JsonParse *json, cj_token_ref ref);

/* The value of key in object, or JSON_PARSE_NONE. */
cj_token_ref JsonParse_Member(JsonParse *json, cj_token_ref object, const char *key);
/* The member of object after the one whose name is after (JSON_PARSE_NONE for the first):
   its name's token, and its value's in *value; JSON_PARSE_NONE after the last. */
cj_token_ref JsonParse_NextMember(const JsonParse *json, cj_token_ref object, cj_token_ref after, cj_token_ref *value);
/* The elements of array, and the one at index, or JSON_PARSE_NONE. */
uint32_t JsonParse_Count(const JsonParse *json, cj_token_ref array);
cj_token_ref JsonParse_Element(const JsonParse *json, cj_token_ref array, uint32_t index);
/* The string at ref, unescaped and terminated; 0 when it is no string or does not fit cap. */
int JsonParse_String(JsonParse *json, cj_token_ref ref, char *out, uint32_t cap);

/* The token at ref as it is written in the document, a string's without its quotes; empty
   for no token. */
DcStr JsonParse_Raw(const JsonParse *json, cj_token_ref ref);

/* The whole value at ref as it is written, an object or a list to its end, a string with its
   quotes; empty for no token. */
DcStr JsonParse_Extent(const JsonParse *json, cj_token_ref ref);
/* A whole number at ref; 1 and *out, else 0, a fraction, an exponent or a string among it. */
int JsonParse_Long(JsonParse *json, cj_token_ref ref, long *out);
/* true or false at ref; 1 and *out, else 0. */
int JsonParse_Bool(const JsonParse *json, cj_token_ref ref, int *out);

#endif /* JSON_PARSE_H */
