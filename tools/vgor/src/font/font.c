/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "font.h"

#define FONT_REPLACEMENT 0xFFFDu

const FontFace *Font_ForWeight(double weight)
{
    uint32_t count;
    const FontFace *faces = FontData_Faces(&count);
    uint32_t i;

    for (i = 0; i + 1 < count; i++)
    {
        if (weight <= faces[i].weight)
            return &faces[i];
    }

    return &faces[count - 1];
}

uint32_t Font_Glyph(const FontFace *face, uint32_t codepoint)
{
    uint32_t low = 1;
    uint32_t high = face->glyphCount;
    uint32_t middle;

    while (low < high)
    {
        middle = low + (high - low) / 2;

        if (face->glyphs[middle].codepoint < codepoint)
            low = middle + 1;
        else
            high = middle;
    }

    if (low < face->glyphCount && face->glyphs[low].codepoint == codepoint)
        return low;

    return 0;
}

int32_t Font_Kern(const FontFace *face, uint32_t left, uint32_t right)
{
    uint32_t low = 0;
    uint32_t high = face->kernCount;
    uint32_t middle;
    uint32_t key = (left << 16) | right;
    uint32_t at;

    while (low < high)
    {
        middle = low + (high - low) / 2;
        at = ((uint32_t)face->kerns[middle].left << 16) | face->kerns[middle].right;

        if (at < key)
            low = middle + 1;
        else
            high = middle;
    }

    if (low < face->kernCount && face->kerns[low].left == left && face->kerns[low].right == right)
        return face->kerns[low].value;

    return 0;
}

uint32_t Font_Next(DcStr text, uint32_t *at)
{
    int isWhole;
    uint32_t length = DcStr_Utf8Sequence(text, *at, &isWhole);
    uint32_t codepoint;
    uint32_t i;

    codepoint = (uint8_t)text.text[*at];

    if (length == 2)
        codepoint &= 0x1Fu;
    else if (length == 3)
        codepoint &= 0x0Fu;
    else if (length == 4)
        codepoint &= 0x07u;

    for (i = 1; i < length; i++)
        codepoint = (codepoint << 6) | ((uint8_t)text.text[*at + i] & 0x3Fu);

    *at += length;

    if (!isWhole)
        return FONT_REPLACEMENT;

    return codepoint;
}

uint32_t Font_Canvas(uint32_t codepoint)
{
    if (codepoint == 0x09u || codepoint == 0x0Au || codepoint == 0x0Cu || codepoint == 0x0Du)
        return 0x20u;

    return codepoint;
}

int32_t Font_Units(const FontFace *face, DcStr text, uint32_t *first, uint32_t *last)
{
    uint32_t at = 0;
    uint32_t glyph;
    int32_t units = 0;
    int started = 0;

    *first = 0;
    *last = 0;

    while (at < text.length)
    {
        glyph = Font_Glyph(face, Font_Canvas(Font_Next(text, &at)));

        if (started)
            units += Font_Kern(face, *last, glyph);
        else
            *first = glyph;

        units += face->glyphs[glyph].advance;
        *last = glyph;
        started = 1;
    }

    return units;
}

double Font_Width(const FontFace *face, DcStr text, double size)
{
    uint32_t first;
    uint32_t last;

    return Font_Units(face, text, &first, &last) * size / face->unitsPerEm;
}

double Font_TopToBaseline(const FontFace *face, double size)
{
    return size * face->ascent / ((double)face->ascent - (double)face->descent);
}
