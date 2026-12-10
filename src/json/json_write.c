/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "json_write.h"
#include "pl.h"
#include "u_sstream_ex.h"

#define JSON_DIGITS_MAX 24
#define JSON_REPLACEMENT 0xfffdu

/* Text read as UTF-16 code units, as a QString holds it: the raw text a caller gives,
   read as fromUtf8 reads it, or a key as this writer wrote it, its escapes undone. */
typedef struct JsonUnits
{
    DcStr text;
    uint32_t at;
    int isWritten;
    uint32_t low;                   /* a surrogate pair's second unit, 0 for none */
} JsonUnits;

static void jsonRefuse(JsonWrite *out, DcStatus status)
{
    if (out->status == DC_OK)
        out->status = status;
}

static int jsonFailed(JsonWrite *out)
{
    if (out->status == DC_OK && out->ss.status != U_SSTREAM_OK)
        out->status = DC_ERR_NO_SPACE;

    return out->status != DC_OK;
}

static int jsonHasBom(DcStr text)
{
    return text.length >= 3 && (uint8_t)text.text[0] == 0xef && (uint8_t)text.text[1] == 0xbb &&
           (uint8_t)text.text[2] == 0xbf;
}

/* The code point of the well-formed sequence of length octets at text's offset at. */
static uint32_t jsonCodePoint(DcStr text, uint32_t at, uint32_t length)
{
    const uint8_t *octets = (const uint8_t *)text.text + at;
    uint32_t value;
    uint32_t i;

    if (length == 1)
        return octets[0];

    if (length == 2)
        value = octets[0] & 0x1fu;
    else if (length == 3)
        value = octets[0] & 0x0fu;
    else
        value = octets[0] & 0x07u;

    for (i = 1; i < length; i++)
        value = (value << 6) | (octets[i] & 0x3fu);

    return value;
}

/* The next code point of raw text as fromUtf8 reads it, *used its octets: 0 at the end. */
static int jsonNextRaw(DcStr text, uint32_t at, uint32_t *codePoint, uint32_t *used)
{
    uint32_t length;
    int isWhole;

    if (at >= text.length)
        return 0;

    length = DcStr_Utf8Sequence(text, at, &isWhole);

    if (isWhole)
    {
        *codePoint = jsonCodePoint(text, at, length);
        *used = length;
    }
    else
    {
        *codePoint = JSON_REPLACEMENT;
        *used = 1;
    }

    return 1;
}

static uint32_t jsonHexValue(DcStr text, uint32_t at)
{
    uint32_t value = 0;
    uint32_t i;
    int digit;

    for (i = 0; i < 4 && at + i < text.length; i++)
    {
        digit = U_digit_value(text.text[at + i], 16);

        if (digit >= 0)
            value = value * 16u + (uint32_t)digit;
    }

    return value;
}

/* The next code point of a key as written: an escape undone, else a well-formed sequence. */
static int jsonNextWritten(DcStr text, uint32_t at, uint32_t *codePoint, uint32_t *used)
{
    char c;

    if (at >= text.length)
        return 0;

    if (text.text[at] != '\\' || at + 1 >= text.length)
        return jsonNextRaw(text, at, codePoint, used);

    c = text.text[at + 1];
    *used = 2;

    if (c == 'b')
        *codePoint = 0x08;
    else if (c == 'f')
        *codePoint = 0x0c;
    else if (c == 'n')
        *codePoint = 0x0a;
    else if (c == 'r')
        *codePoint = 0x0d;
    else if (c == 't')
        *codePoint = 0x09;
    else if (c == 'u')
    {
        *codePoint = jsonHexValue(text, at + 2);
        *used = 6;
    }
    else
        *codePoint = (uint8_t)c;

    return 1;
}

static void jsonUnitsInit(JsonUnits *units, DcStr text, int isWritten)
{
    units->text = text;
    units->at = 0;
    units->isWritten = isWritten;
    units->low = 0;

    if (!isWritten && jsonHasBom(text))
        units->at = 3;
}

static int jsonNextUnit(JsonUnits *units, uint32_t *unit)
{
    uint32_t codePoint;
    uint32_t used;
    int hasNext;

    if (units->low != 0)
    {
        *unit = units->low;
        units->low = 0;
        return 1;
    }

    if (units->isWritten)
        hasNext = jsonNextWritten(units->text, units->at, &codePoint, &used);
    else
        hasNext = jsonNextRaw(units->text, units->at, &codePoint, &used);

    if (!hasNext)
        return 0;

    units->at += used;

    if (codePoint < 0x10000u)
    {
        *unit = codePoint;
        return 1;
    }

    codePoint -= 0x10000u;
    *unit = 0xd800u + (codePoint >> 10);
    units->low = 0xdc00u + (codePoint & 0x3ffu);
    return 1;
}

static int jsonUnitsCompare(JsonUnits *a, JsonUnits *b)
{
    uint32_t unitA = 0;
    uint32_t unitB = 0;
    int hasA;
    int hasB;

    for (;;)
    {
        hasA = jsonNextUnit(a, &unitA);
        hasB = jsonNextUnit(b, &unitB);

        if (!hasA || !hasB)
            return hasA - hasB;

        if (unitA != unitB)
        {
            if (unitA < unitB)
                return -1;

            return 1;
        }
    }
}

int JsonWrite_KeyCompare(DcStr a, DcStr b)
{
    JsonUnits unitsA;
    JsonUnits unitsB;

    jsonUnitsInit(&unitsA, a, 0);
    jsonUnitsInit(&unitsB, b, 0);
    return jsonUnitsCompare(&unitsA, &unitsB);
}

/* text between quotes, read as fromUtf8 reads it, escaped as deCONZ v2 escapes it, any
   other control as \u00xx. */
static void jsonPutText(JsonWrite *out, DcStr text)
{
    uint32_t at = 0;
    uint32_t length;
    uint8_t octet;
    int isWhole;

    U_sstream_put_char(&out->ss, '"');

    if (jsonHasBom(text))
        at = 3;

    while (at < text.length)
    {
        octet = (uint8_t)text.text[at];
        length = DcStr_Utf8Sequence(text, at, &isWhole);

        if (!isWhole)
        {
            U_sstream_put_str(&out->ss, "\xef\xbf\xbd");
            length = 1;
        }
        else if (octet == '"' || octet == '\\')
        {
            U_sstream_put_char(&out->ss, '\\');
            U_sstream_put_char(&out->ss, (char)octet);
        }
        else if (octet == 0x08)
            U_sstream_put_str(&out->ss, "\\b");
        else if (octet == 0x0c)
            U_sstream_put_str(&out->ss, "\\f");
        else if (octet == 0x0a)
            U_sstream_put_str(&out->ss, "\\n");
        else if (octet == 0x0d)
            U_sstream_put_str(&out->ss, "\\r");
        else if (octet == 0x09)
            U_sstream_put_str(&out->ss, "\\t");
        else if (octet < 0x20)
        {
            U_sstream_put_str(&out->ss, "\\u00");
            U_sstream_put_hex_u64(&out->ss, octet, 2, 0);
        }
        else
            U_sstream_put_strn(&out->ss, text.text + at, length);

        at += length;
    }

    U_sstream_put_char(&out->ss, '"');
}

/* Before a value: the separator, or the refusal where none is due. */
static int jsonValueDue(JsonWrite *out)
{
    JsonWriteLevel *level;

    if (jsonFailed(out))
        return 0;

    if (out->depth == 0)
    {
        if (out->hasValue)
        {
            jsonRefuse(out, DC_ERR_INVALID);
            return 0;
        }

        out->hasValue = 1;
        return 1;
    }

    level = &out->levels[out->depth - 1];

    if (level->isObject)
    {
        if (!level->hasKey)
        {
            jsonRefuse(out, DC_ERR_INVALID);
            return 0;
        }

        level->hasKey = 0;
        return 1;
    }

    if (level->hasMember)
        U_sstream_put_char(&out->ss, ',');

    level->hasMember = 1;
    return 1;
}

static void jsonBegin(JsonWrite *out, int isObject)
{
    JsonWriteLevel *level;

    if (!jsonValueDue(out))
        return;

    if (out->depth == JSON_DEPTH_MAX)
    {
        jsonRefuse(out, DC_ERR_INVALID);
        return;
    }

    level = &out->levels[out->depth];
    level->isObject = (uint8_t)isObject;
    level->hasMember = 0;
    level->hasKey = 0;
    level->keyAt = 0;
    level->keyLength = 0;
    out->depth++;

    if (isObject)
        U_sstream_put_char(&out->ss, '{');
    else
        U_sstream_put_char(&out->ss, '[');

    jsonFailed(out);
}

static void jsonEnd(JsonWrite *out, int isObject)
{
    JsonWriteLevel *level;

    if (jsonFailed(out))
        return;

    if (out->depth == 0)
    {
        jsonRefuse(out, DC_ERR_INVALID);
        return;
    }

    level = &out->levels[out->depth - 1];

    if (level->isObject != isObject || level->hasKey)
    {
        jsonRefuse(out, DC_ERR_INVALID);
        return;
    }

    out->depth--;

    if (isObject)
        U_sstream_put_char(&out->ss, '}');
    else
        U_sstream_put_char(&out->ss, ']');

    jsonFailed(out);
}

void JsonWrite_Init(JsonWrite *out, char *buffer, uint32_t size)
{
    U_sstream_init(&out->ss, buffer, size);
    out->status = DC_OK;
    out->depth = 0;
    out->hasValue = 0;

    if (out->ss.status != U_SSTREAM_OK)
        out->status = DC_ERR_NO_SPACE;
}

void JsonWrite_ObjectBegin(JsonWrite *out)
{
    jsonBegin(out, 1);
}

void JsonWrite_ObjectEnd(JsonWrite *out)
{
    jsonEnd(out, 1);
}

void JsonWrite_ArrayBegin(JsonWrite *out)
{
    jsonBegin(out, 0);
}

void JsonWrite_ArrayEnd(JsonWrite *out)
{
    jsonEnd(out, 0);
}

void JsonWrite_Key(JsonWrite *out, DcStr key)
{
    JsonWriteLevel *level;
    JsonUnits written;
    JsonUnits next;
    uint32_t start;

    if (jsonFailed(out))
        return;

    if (out->depth == 0 || !out->levels[out->depth - 1].isObject || out->levels[out->depth - 1].hasKey)
    {
        jsonRefuse(out, DC_ERR_INVALID);
        return;
    }

    level = &out->levels[out->depth - 1];

    if (level->hasMember)
    {
        jsonUnitsInit(&written, DcStr_Make(out->ss.str + level->keyAt, level->keyLength), 1);
        jsonUnitsInit(&next, key, 0);

        if (jsonUnitsCompare(&next, &written) <= 0)
        {
            jsonRefuse(out, DC_ERR_INVALID);
            return;
        }

        U_sstream_put_char(&out->ss, ',');
    }

    start = U_sstream_pos(&out->ss) + 1;
    jsonPutText(out, key);

    if (jsonFailed(out))
        return;

    level->keyAt = start;
    level->keyLength = U_sstream_pos(&out->ss) - 1 - start;
    level->hasMember = 1;
    level->hasKey = 1;
    U_sstream_put_char(&out->ss, ':');
    jsonFailed(out);
}

void JsonWrite_String(JsonWrite *out, DcStr text)
{
    if (!jsonValueDue(out))
        return;

    jsonPutText(out, text);
    jsonFailed(out);
}

/* The fixed notation of 0.d1..dk x 10^n: zeros before or after the digits, or a point inside. */
static void jsonPutDigits(U_SStream *ss, const char *digits, uint32_t count, int32_t exponent)
{
    int32_t i;

    if (exponent <= 0)
    {
        U_sstream_put_str(ss, "0.");

        for (i = exponent; i < 0; i++)
            U_sstream_put_char(ss, '0');

        U_sstream_put_strn(ss, digits, count);
    }
    else if ((uint32_t)exponent >= count)
    {
        U_sstream_put_strn(ss, digits, count);

        for (i = (int32_t)count; i < exponent; i++)
            U_sstream_put_char(ss, '0');
    }
    else
    {
        U_sstream_put_strn(ss, digits, (uint32_t)exponent);
        U_sstream_put_char(ss, '.');
        U_sstream_put_strn(ss, digits + exponent, count - (uint32_t)exponent);
    }
}

void JsonWrite_Double(JsonWrite *out, double value)
{
    char digits[JSON_DIGITS_MAX];
    uint32_t count;
    int32_t exponent;

    if (!jsonValueDue(out))
        return;

    if (value != value || value == Pl_Infinity() || value == -Pl_Infinity())
        U_sstream_put_str(&out->ss, "null");
    else if (value == 0.0)
        U_sstream_put_char(&out->ss, '0');
    else
    {
        if (value < 0.0)
        {
            U_sstream_put_char(&out->ss, '-');
            value = -value;
        }

        if (Pl_ShortestDigits(value, digits, sizeof(digits), &count, &exponent) == DC_OK)
            jsonPutDigits(&out->ss, digits, count, exponent);
        else
            jsonRefuse(out, DC_ERR_INVALID);
    }

    jsonFailed(out);
}

uint32_t JsonWrite_DoubleText(double value, char *out, uint32_t cap)
{
    char digits[JSON_DIGITS_MAX];
    uint32_t count;
    int32_t exponent;
    U_SStream ss;

    if (cap == 0 || value != value || value == Pl_Infinity() || value == -Pl_Infinity())
        return 0;

    U_sstream_init(&ss, out, cap);

    if (value == 0.0)
        U_sstream_put_char(&ss, '0');
    else
    {
        if (value < 0.0)
        {
            U_sstream_put_char(&ss, '-');
            value = -value;
        }

        if (Pl_ShortestDigits(value, digits, sizeof(digits), &count, &exponent) != DC_OK)
            return 0;

        jsonPutDigits(&ss, digits, count, exponent);
    }

    if (ss.status != U_SSTREAM_OK || U_sstream_pos(&ss) >= cap)
        return 0;

    out[U_sstream_pos(&ss)] = '\0';
    return U_sstream_pos(&ss);
}

void JsonWrite_Int(JsonWrite *out, int64_t value)
{
    if (!jsonValueDue(out))
        return;

    U_sstream_put_longlong(&out->ss, (long long)value);
    jsonFailed(out);
}

void JsonWrite_UInt(JsonWrite *out, uint64_t value)
{
    if (!jsonValueDue(out))
        return;

    U_sstream_put_ulonglong(&out->ss, (unsigned long long)value);
    jsonFailed(out);
}

void JsonWrite_Bool(JsonWrite *out, int value)
{
    if (!jsonValueDue(out))
        return;

    if (value)
        U_sstream_put_str(&out->ss, "true");
    else
        U_sstream_put_str(&out->ss, "false");

    jsonFailed(out);
}

void JsonWrite_Null(JsonWrite *out)
{
    if (!jsonValueDue(out))
        return;

    U_sstream_put_str(&out->ss, "null");
    jsonFailed(out);
}

void JsonWrite_Raw(JsonWrite *out, DcStr json)
{
    uint32_t i;

    if (!jsonValueDue(out))
        return;

    for (i = 0; i < json.length; i++)
        U_sstream_put_char(&out->ss, json.text[i]);

    jsonFailed(out);
}

DcStatus JsonWrite_Finish(JsonWrite *out, DcStr *text)
{
    if (jsonFailed(out))
        return out->status;

    if (!out->hasValue || out->depth != 0)
        return DC_ERR_INVALID;

    *text = DcStr_Make(out->ss.str, U_sstream_pos(&out->ss));
    return DC_OK;
}
