/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JSON_WRITE_H
#define JSON_WRITE_H

/* JSON written as legacy deCONZ's Json::serialize writes a QVariant (de_web json.cpp),
   into the caller's buffer, for the REST API's answers and events and the http actor's
   errors. Where legacy writes what no JSON parser takes, it does not, and
   docs/internal/http-parity.md lists it.

   - An object's keys come in legacy's order, the order a QMap keeps its QString keys
     in, UTF-16 code unit by unit: the caller writes them so, and a key out of that order,
     or one written twice, is refused.
   - Text is read as Qt's fromUtf8 reads it: a leading byte order mark dropped, every
     octet of an ill-formed sequence a U+FFFD. Legacy's escapes (\\ \" \b \f \n \r \t);
     any other control as \u00xx, where legacy writes it as it is.
   - A double in fixed notation with the fewest digits that read back as it, as
     QByteArray::number(value, 'f', QLocale::FloatingPointShortest) writes it, -0 as 0;
     NaN and the infinities as null, where legacy writes nan, inf and -inf.

   A writer is the caller's struct; the first refusal ends the text and is kept. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "u_sstream.h"

#define JSON_DEPTH_MAX 16

typedef struct JsonWriteLevel
{
    uint8_t isObject;
    uint8_t hasMember;
    uint8_t hasKey;                 /* an object's key written, its value due */
    uint32_t keyAt;                 /* the last key as written: its octets in the buffer */
    uint32_t keyLength;
} JsonWriteLevel;

typedef struct JsonWrite
{
    U_SStream ss;
    DcStatus status;
    uint32_t depth;
    int hasValue;                   /* the one value at the top written */
    JsonWriteLevel levels[JSON_DEPTH_MAX];
} JsonWrite;

void JsonWrite_Init(JsonWrite *out, char *buffer, uint32_t size);

void JsonWrite_ObjectBegin(JsonWrite *out);
void JsonWrite_ObjectEnd(JsonWrite *out);
void JsonWrite_ArrayBegin(JsonWrite *out);
void JsonWrite_ArrayEnd(JsonWrite *out);
/* An object's next key: DC_ERR_INVALID where no key is due, or for one not after the last. */
void JsonWrite_Key(JsonWrite *out, DcStr key);

void JsonWrite_String(JsonWrite *out, DcStr text);
void JsonWrite_Double(JsonWrite *out, double value);
/* A finite number as JsonWrite_Double writes it, its shortest digits in fixed notation,
   into out, terminated; its length, 0 when it does not fit or is not finite. */
uint32_t JsonWrite_DoubleText(double value, char *out, uint32_t cap);
void JsonWrite_Int(JsonWrite *out, int64_t value);
void JsonWrite_UInt(JsonWrite *out, uint64_t value);
void JsonWrite_Bool(JsonWrite *out, int value);
void JsonWrite_Null(JsonWrite *out);
/* A value the caller gives as JSON text, written as it is: a value read from a document, kept. */
void JsonWrite_Raw(JsonWrite *out, DcStr json);

/* The text, terminated in the buffer, once one value is whole: DC_OK. Else the first
   refusal: DC_ERR_NO_SPACE when the buffer was too small, DC_ERR_INVALID for a value or
   key where none is due, a key out of order, more than JSON_DEPTH_MAX levels, or a value
   not whole yet. */
DcStatus JsonWrite_Finish(JsonWrite *out, DcStr *text);

/* a against b in a QMap's order of their QString keys, both read as fromUtf8 reads text:
   <0, 0, >0. For a caller that sorts keys it did not make. */
int JsonWrite_KeyCompare(DcStr a, DcStr b);

#endif /* JSON_WRITE_H */
