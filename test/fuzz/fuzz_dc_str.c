/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Text views and fields over any octets.

   Held: a field of any size and content reads as text that lies inside it and ends
   at its terminator, or as the empty text. A text set into a field of any size reads
   back as itself, or is refused exactly when its prefix, octets and terminator do
   not fit, the field then as it was. Equal but for case is equal after folding ASCII
   letters, and symmetric; a text starts with each of its prefixes. A text split at
   a separator is its fields, one more than its separators, joined by it again. Its
   UTF-8 sequences tile it, and a whole one is the shortest form of a scalar value. */

#include "dc_mem.h"
#include "fuzz.h"
#include "dc_str.h"

#define FUZZ_FIELD_MAX 200

static uint32_t fuzzPrefix(uint32_t length)
{
    if (length < 0x80)
        return 1;

    return 2;
}

static void fuzzRead(const uint8_t *field, uint32_t size)
{
    DcStr got = DcText_Get(field, size);

    if (got.length == 0)
        return;

    FUZZ_REQUIRE(got.text > (const char *)field && got.text + got.length < (const char *)field + size &&
                 got.text[got.length] == '\0');
}

static void fuzzSet(uint8_t *field, uint32_t size, DcStr value)
{
    uint8_t before[FUZZ_FIELD_MAX];
    DcStatus status;
    DcStr got;

    Dc_memcpy(before, field, size);
    status = DcText_Set(field, size, value);

    if (fuzzPrefix(value.length) + value.length + 1 > size)
    {
        FUZZ_REQUIRE(status == DC_ERR_NO_SPACE && Dc_memcmp(before, field, size) == 0);
        return;
    }

    got = DcText_Get(field, size);
    FUZZ_REQUIRE(status == DC_OK && DcStr_Equal(got, value) && got.text[got.length] == '\0');
}

static char fuzzFold(char c)
{
    if (c >= 'A' && c <= 'Z')
        return (char)(c - 'A' + 'a');

    return c;
}

static void fuzzCompare(DcStr a, DcStr b)
{
    int isFolded = a.length == b.length;
    uint32_t i;

    for (i = 0; isFolded && i < a.length; i++)
        isFolded = fuzzFold(a.text[i]) == fuzzFold(b.text[i]);

    FUZZ_REQUIRE(DcStr_EqualCaseless(a, b) == isFolded && DcStr_EqualCaseless(b, a) == isFolded);
    FUZZ_REQUIRE(DcStr_Equal(a, b) == (a.length == b.length && Dc_memcmp(a.text, b.text, a.length) == 0));
    FUZZ_REQUIRE(DcStr_StartsWith(a, DcStr_Make(a.text, a.length / 2)));
}

static void fuzzSplit(DcStr text, char separator)
{
    char joined[FUZZ_FIELD_MAX];
    uint32_t separators = 0;
    uint32_t fields = 0;
    uint32_t length = 0;
    DcStr rest = text;
    DcStr field;
    uint32_t i;

    for (i = 0; i < text.length; i++)
        separators += text.text[i] == separator;

    while (DcStr_Split(&rest, separator, &field))
    {
        FUZZ_REQUIRE(field.text >= text.text && field.text + field.length <= text.text + text.length);

        if (fields > 0)
        {
            joined[length] = separator;
            length++;
        }

        Dc_memcpy(joined + length, field.text, field.length);
        length += field.length;
        fields++;
    }

    FUZZ_REQUIRE(fields == separators + 1 && length == text.length && Dc_memcmp(joined, text.text, length) == 0);
}

static void fuzzUtf8(DcStr text)
{
    unsigned long code;
    uint32_t at = 0;
    uint32_t n;
    uint32_t i;
    int isWhole;

    while (at < text.length)
    {
        n = DcStr_Utf8Sequence(text, at, &isWhole);
        FUZZ_REQUIRE(n >= 1 && n <= 4 && at + n <= text.length);

        if (isWhole && n > 1)
        {
            code = (uint8_t)text.text[at] & (0x7f >> n);

            for (i = 1; i < n; i++)
            {
                FUZZ_REQUIRE(((uint8_t)text.text[at + i] & 0xc0) == 0x80);
                code = (code << 6) | ((uint8_t)text.text[at + i] & 0x3f);
            }

            FUZZ_REQUIRE(code <= 0x10ffff && (code < 0xd800 || code > 0xdfff));
            FUZZ_REQUIRE((n == 2 && code >= 0x80) || (n == 3 && code >= 0x800) || (n == 4 && code >= 0x10000));
        }

        at += n;
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint8_t field[FUZZ_FIELD_MAX];
    char text[FUZZ_FIELD_MAX];
    char other[FUZZ_FIELD_MAX];
    uint32_t fieldSize;
    uint32_t length;
    FuzzInput in;
    uint32_t i;

    Fuzz_Begin(&in, data, size);
    fieldSize = Fuzz_Byte(&in) % (FUZZ_FIELD_MAX + 1);
    length = Fuzz_Byte(&in) % FUZZ_FIELD_MAX;

    for (i = 0; i < fieldSize; i++)
        field[i] = Fuzz_Byte(&in);

    fuzzRead(field, fieldSize);

    for (i = 0; i < length; i++)
    {
        text[i] = (char)(Fuzz_Byte(&in) | 0x40);
        other[i] = text[i];

        if (Fuzz_Byte(&in) & 1)
            other[i] = (char)(text[i] ^ 0x20);
    }

    fuzzSet(field, fieldSize, DcStr_Make(text, length));
    fuzzSplit(DcStr_Make(text, length), (char)(0x40 | (Fuzz_Byte(&in) & 0x07)));
    fuzzUtf8(DcStr_Make((const char *)field, fieldSize));
    fuzzCompare(DcStr_Make(text, length), DcStr_Make(other, length));
    fuzzCompare(DcStr_Make(text, length), DcStr_Make(other, length / 2));
    return 0;
}
