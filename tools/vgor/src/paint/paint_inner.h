/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PAINT_INNER_H
#define PAINT_INNER_H

/* The painter's parts: a pose's colours in a theme, matrices, and boxes. */

#include "font.h"
#include "paint.h"

#define PAINT_PI 3.141592653589793
#define PAINT_LINE_HEIGHT 1.25      /* a label's line below the last, of its size */

/* 1 and a pose's colour in theme as 0xRRGGBB; 0 when it paints nothing, a ramp of none. */
int PaintColour_Of(const PoseColour *colour, const PaintTheme *theme, uint32_t *rgb);
/* A colour as straight RGBA 0 to 1, of an alpha. */
void PaintColour_Rgba(uint32_t rgb, double alpha, double rgba[4]);

void PaintMatrix_Multiply(const double m[6], const double n[6], double out[6]);
/* The most a matrix stretches a length. */
double PaintMatrix_Stretch(const double m[6]);

/* The most lines text may break into: one past its spaces and line feeds. */
uint32_t PaintLabel_LinesMax(DcStr text);
/* A label's lines as the browser's painter breaks them: at line feeds and, with a max width
   above 0, between words where the next word would pass it at size; views of text into
   lines, PaintLabel_LinesMax of them. Their count. */
uint32_t PaintLabel_Lines(const FontFace *face, DcStr text, double size, double maxWidth, DcStr *lines);

/* The box of segments placed by m, widened by pad: 0 for none. */
int PaintBox_Of(const double m[6], const PoseSegment *segments, uint32_t count, double pad, double box[4]);

#endif /* PAINT_INNER_H */
