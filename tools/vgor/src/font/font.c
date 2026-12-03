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

/* The continuation octets of a sequence its first octet begins, and the bits it gives. */
static uint32_t fontSequence(uint8_t first, uint32_t *bits)
{
    if (first < 0x80u)
    {
        *bits = first;
        return 0;
    }

    if ((first & 0xE0u) == 0xC0u)
    {
        *bits = first & 0x1Fu;
        return 1;
    }

    if ((first & 0xF0u) == 0xE0u)
    {
        *bits = first & 0x0Fu;
        return 2;
    }

    if ((first & 0xF8u) == 0xF0u)
    {
        *bits = first & 0x07u;
        return 3;
    }

    *bits = 0;
    return 4;
}

uint32_t Font_Next(DcStr text, uint32_t *at)
{
    uint32_t codepoint;
    uint32_t more = fontSequence((uint8_t)text.text[*at], &codepoint);
    uint32_t i;
    uint8_t octet;

    *at += 1;

    if (more == 4)
        return FONT_REPLACEMENT;

    for (i = 0; i < more; i++)
    {
        if (*at >= text.length)
            return FONT_REPLACEMENT;

        octet = (uint8_t)text.text[*at];

        if ((octet & 0xC0u) != 0x80u)
            return FONT_REPLACEMENT;

        codepoint = (codepoint << 6) | (octet & 0x3Fu);
        *at += 1;
    }

    return codepoint;
}

double Font_Width(const FontFace *face, DcStr text, double size)
{
    uint32_t at = 0;
    uint32_t glyph;
    uint32_t previous = 0;
    int32_t units = 0;
    int started = 0;

    while (at < text.length)
    {
        glyph = Font_Glyph(face, Font_Next(text, &at));

        if (started)
            units += Font_Kern(face, previous, glyph);

        units += face->glyphs[glyph].advance;
        previous = glyph;
        started = 1;
    }

    return units * size / face->unitsPerEm;
}

double Font_TopToBaseline(const FontFace *face, double size)
{
    return size * face->ascent / ((double)face->ascent - (double)face->descent);
}
