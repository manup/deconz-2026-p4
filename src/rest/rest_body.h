/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_BODY_H
#define REST_BODY_H

/* A PUT's body as legacy walks it: a JSON object's keys in a QMap's order of their names,
   each value's kind and its text as legacy's QVariant::toString gives it. Pure. */

#include <stdint.h>
#include "dc_str.h"
#include "json_parse.h"

#define REST_BODY_KEYS_MAX 24           /* a body's keys: legacy's light state takes 19 */
#define REST_BODY_KEY_TEXT_MAX 32       /* a key's name */
#define REST_BODY_VALUE_TEXT_MAX 48     /* a value's text, as an error names it */
#define REST_BODY_TOKENS 128

typedef enum RestBodyValue
{
    REST_BODY_OTHER = 0,            /* a list, an object, null */
    REST_BODY_BOOL = 1,
    REST_BODY_NUMBER = 2,
    REST_BODY_STRING = 3            /* text its string's, cut to REST_BODY_VALUE_TEXT_MAX */
} RestBodyValue;

/* A key of a body: its name, its value and the value's text as legacy's QVariant::toString
   gives it. */
typedef struct RestBodyKey
{
    char name[REST_BODY_KEY_TEXT_MAX];
    char text[REST_BODY_VALUE_TEXT_MAX];
    uint8_t value;                  /* RestBodyValue */
    uint8_t isInteger;              /* a number without a fraction */
    double number;                  /* a bool's 0 or 1 */
    DcStr raw;                      /* the whole value as the body writes it, in the body */
} RestBodyKey;

/* A body read: its keys in a QMap's order of their names, as legacy walks them. */
typedef struct RestBody
{
    uint32_t count;
    RestBodyKey keys[REST_BODY_KEYS_MAX];
    JsonParseToken tokens[REST_BODY_TOKENS];
} RestBody;

/* body, a JSON object of at least one key, into out: DC_ERR_INVALID for any other, legacy's
   invalid JSON; DC_ERR_NO_SPACE for more keys than it holds, or a name too long. */
DcStatus RestBody_Parse(const char *body, uint32_t length, RestBody *out);

#endif /* REST_BODY_H */
