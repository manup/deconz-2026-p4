/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef FONT_H
#define FONT_H

/* The labels' font, Inter, carried in the program in three weights: each glyph's outline
   and advance and each pair's kerning in the font's units, y up from the baseline. A
   label's text is laid out as a browser lays it out with the font: advances and kerning,
   no ligature or contextual form. Pure: the faces are constant data. */

#include <stdint.h>
#include "dc_str.h"

typedef enum FontOp
{
    FONT_OP_MOVE = 0,           /* a contour begins at one point */
    FONT_OP_LINE,               /* to one point */
    FONT_OP_QUAD                /* through a control point to one point */
} FontOp;

/* A glyph: its character, its advance, its outline's ops and their points. */
typedef struct FontGlyph
{
    uint32_t codepoint;
    uint16_t advance;
    uint32_t firstOp;
    uint16_t opCount;
    uint32_t firstPoint;        /* x and y of each, in turn */
} FontGlyph;

/* Two glyphs side by side, by their indexes, and what the second moves along. */
typedef struct FontKern
{
    uint16_t left;
    uint16_t right;
    int16_t value;
} FontKern;

/* A weight of the font: its glyphs by character, the first that of none, drawn for a
   character the face has not; its kerns by pair; ascent and descent its typographic ones.
   */
typedef struct FontFace
{
    uint16_t weight;
    uint16_t unitsPerEm;
    int16_t ascent;
    int16_t descent;
    const FontGlyph *glyphs;
    uint32_t glyphCount;
    const FontKern *kerns;
    uint32_t kernCount;
    const uint8_t *ops;
    uint32_t opCount;
    const int16_t *points;
    uint32_t pointCount;        /* coordinates, two a point */
} FontFace;

/* Every face carried, lightest first. */
const FontFace *FontData_Faces(uint32_t *count);

/* The face a browser picks of these for a CSS weight: up to 400 the regular, to 500 the
   medium, past it the semi-bold. */
const FontFace *Font_ForWeight(double weight);
/* The index of a character's glyph, 0, the glyph of none, when the face has none. */
uint32_t Font_Glyph(const FontFace *face, uint32_t codepoint);
/* What right moves along after left, in the font's units. */
int32_t Font_Kern(const FontFace *face, uint32_t left, uint32_t right);
/* The next character of UTF-8 text from *at, *at past it; U+FFFD for a broken sequence's
   maximal subpart, as a decoder replaces it. */
uint32_t Font_Next(DcStr text, uint32_t *at);
/* A character as a canvas draws and measures it: ASCII whitespace a space. */
uint32_t Font_Canvas(uint32_t codepoint);
/* text's width in the font's units, its kerning in it, and its first and last glyphs, as a
   canvas lays it; 0 and no glyphs, first and last 0, for no text. */
int32_t Font_Units(const FontFace *face, DcStr text, uint32_t *first, uint32_t *last);
/* text's width at size, as measureText gives it. */
double Font_Width(const FontFace *face, DcStr text, double size);
/* How far below a label's top its baseline lies at size: the typographic ascent of an em
   whose ascent and descent fill it, where a canvas's top baseline puts it. */
double Font_TopToBaseline(const FontFace *face, double size);

#endif /* FONT_H */
