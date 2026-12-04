/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PAINT_H
#define PAINT_H

/* A pose painted on a canvas as the browser's painter paints it. A file names its colours
   by number; a theme says what each looks like, the light one and the dark one the
   browser carries for a picture made without its page. A view maps the file's tenths of
   a millimetre to the canvas's pixels. Pure: memory is the caller's arena. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "pose.h"
#include "raster.h"

#define PAINT_COLOURS 10u
#define PAINT_RAMPS 4u
#define PAINT_STOPS_MAX 4u
#define PAINT_PAGE 4u               /* the colour of the page, a picture's ground */

/* Colours as 0xRRGGBB: 0 and 1 ink, 2 muted, 3 a hairline, 4 the page, 5 the amber, 6 ok,
   7 ochre, 8 err, 9 the well; a ramp's stops from its first to its last, a ramp of none
   none, 1 a temperature's, 2 humidity's, 3 light's. A line of width 0 is hairline pixels
   wide. */
typedef struct PaintTheme
{
    uint32_t colours[PAINT_COLOURS];
    uint32_t ramps[PAINT_RAMPS][PAINT_STOPS_MAX];
    uint32_t rampStops[PAINT_RAMPS];
    double hairline;
} PaintTheme;

const PaintTheme *Paint_Theme(int dark);
/* The theme's page, a picture's ground: straight RGBA 0 to 1, opaque. */
void Paint_Ground(const PaintTheme *theme, double rgba[4]);

/* The colour at place, 0 to 1, along a ramp's stops, mixed in OKLab and rounded to whole
   octets as the browser's hex gives it; black of no stops. */
uint32_t Paint_RampColour(const uint32_t *stops, uint32_t count, double place);

/* The box of ops in the file's frame, [x0, y0, x1, y1], each op's within its clips, a
   label's width guessed at 0.6 of its size a letter; 0 when they paint nothing. */
int Paint_Bounds(const PoseOps *ops, double box[4]);
/* One op's box, as Paint_Bounds takes it: 0 when it paints nothing. */
int Paint_OpBox(const PoseOp *op, double box[4]);
/* The box of segments placed by m, widened by pad: 0 for none. */
int Paint_SegmentsBox(const double m[6], const PoseSegment *segments, uint32_t count, double pad, double box[4]);
/* The view that fits box into a canvas of width by height pixels, pad pixels its margin. */
void Paint_Fit(const double box[4], double width, double height, double pad, double view[6]);

/* ops painted on canvas through view, in theme: each in its order, inside its clips, at
   its opacity. DC_ERR_NO_SPACE when arena is too small. */
DcStatus Paint_Ops(RasterCanvas *canvas, const PoseOps *ops, const double view[6], const PaintTheme *theme,
                   Arena *arena);

#endif /* PAINT_H */
