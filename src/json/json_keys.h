/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JSON_KEYS_H
#define JSON_KEYS_H

/* One JSON object's keys as legacy walks a PUT's body: in a QMap's order of their names, each
   value's kind and its text as legacy's QVariant::toString gives it. Pure. */

#include <stdint.h>
#include "dc_str.h"
#include "json_parse.h"

#define JSON_KEYS_MAX 24                /* a body's keys: legacy's light state takes 19 */
#define JSON_KEY_NAME_MAX 32
#define JSON_KEY_TEXT_MAX 48            /* a value's text, as an error names it */
#define JSON_KEYS_TOKENS 128

typedef enum JsonKeyValue
{
    JSON_KEY_OTHER = 0,            /* a list, an object, null */
    JSON_KEY_BOOL = 1,
    JSON_KEY_NUMBER = 2,
    JSON_KEY_STRING = 3            /* text its string's, cut to JSON_KEY_TEXT_MAX */
} JsonKeyValue;

/* A key of a body: its name, its value and the value's text as legacy's QVariant::toString
   gives it. */
typedef struct JsonKey
{
    char name[JSON_KEY_NAME_MAX];
    char text[JSON_KEY_TEXT_MAX];
    uint8_t value;                  /* JsonKeyValue */
    uint8_t isInteger;              /* a number without a fraction */
    double number;                  /* a bool's 0 or 1 */
    DcStr raw;                      /* the whole value as the body writes it, in the body */
    JsonParseRef ref;               /* the value's token, while the read's tokens live */
} JsonKey;

/* A body read: its keys in a QMap's order of their names, as legacy walks them. */
typedef struct JsonKeys
{
    uint32_t count;
    JsonKey keys[JSON_KEYS_MAX];
    JsonParseToken tokens[JSON_KEYS_TOKENS];
} JsonKeys;

/* body, a JSON object of at least one key, into out: DC_ERR_INVALID for any other, legacy's
   invalid JSON; DC_ERR_NO_SPACE for a body too large for its tokens, more keys than it holds, or
   a name too long. */
DcStatus JsonKeys_Parse(DcStr body, JsonKeys *out);

/* The members of object, a JSON object json holds, into out, none among them: DC_ERR_NO_SPACE for
   more keys than it holds, or a name too long. */
DcStatus JsonKeys_Read(JsonParse *json, JsonParseRef object, JsonKeys *out);

/* A key's text, a string's unescaped or a value's as written. */
DcStr JsonKey_Text(const JsonKey *key);

/* The key of name; 0 for none. */
const JsonKey *JsonKeys_Find(const JsonKeys *keys, const char *name);

#endif /* JSON_KEYS_H */
