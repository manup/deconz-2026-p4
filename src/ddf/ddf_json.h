/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DDF_JSON_H
#define DDF_JSON_H

/* Reading a DDF's JSON with CJ (vendor/cj, docs/plan.md D19): a document parsed into
   the caller's tokens, then members, elements and strings looked up by token. Every
   token of a container names it as its parent, so an element is a value token whose
   parent is the array. A string is copied unescaped, or not at all when it does not
   fit; nothing here is cut short silently. */

#include <stdint.h>
#include "dc_status.h"
#include "cj_ex.h"

#define DDF_JSON_NONE CJ_INVALID_TOKEN_INDEX

typedef struct DdfJson
{
    cj_ctx ctx;
} DdfJson;

/* DC_ERR_NO_SPACE when the tokens run out, DC_ERR_INVALID when it is not one JSON value. */
DcStatus DdfJson_Parse(DdfJson *json, const char *text, uint32_t length, cj_token *tokens, uint32_t tokenMax);

int DdfJson_IsObject(const DdfJson *json, cj_token_ref ref);
int DdfJson_IsArray(const DdfJson *json, cj_token_ref ref);
int DdfJson_IsString(const DdfJson *json, cj_token_ref ref);

/* The value of key in object, or DDF_JSON_NONE. */
cj_token_ref DdfJson_Member(DdfJson *json, cj_token_ref object, const char *key);
/* The elements of array, and the one at index, or DDF_JSON_NONE. */
uint32_t DdfJson_Count(const DdfJson *json, cj_token_ref array);
cj_token_ref DdfJson_Element(const DdfJson *json, cj_token_ref array, uint32_t index);
/* The string at ref, unescaped and terminated; 0 when it is no string or does not fit cap. */
int DdfJson_String(DdfJson *json, cj_token_ref ref, char *out, uint32_t cap);

#endif /* DDF_JSON_H */
