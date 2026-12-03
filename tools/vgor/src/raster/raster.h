/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef RASTER_H
#define RASTER_H

/* Shapes painted on a canvas as a browser's 2D canvas paints them. A path is built of
   lines, curves and arcs and flattened to polylines in the frame it is drawn in; a stroke
   is the outline of its width, dashed, joined and capped there, as a canvas strokes in its
   transform; a shape moved to the canvas's pixels is filled by the nonzero rule, each
   pixel covered by the area of it inside, through its clips, from a colour, a radial
   gradient or a repeated tile, blended over what is there. Pure: memory is the caller's
   arena. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"

#define RASTER_SIZE_MAX 4096u        /* a canvas's width or height, the most */
#define RASTER_STOPS_MAX 8u

typedef struct RasterPoint
{
    double x;
    double y;
} RasterPoint;

/* Contours of points, each closed or open; a fill closes every one. */
typedef struct RasterLine
{
    Arena *arena;
    RasterPoint *points;
    uint32_t count;
    uint32_t cap;
    uint32_t *ends;             /* each contour's end, its last point's index past */
    uint8_t *closed;
    uint32_t contourCount;
    uint32_t contourCap;
    double tolerance;           /* how far a flattened curve may stray, in the line's frame */
    DcStatus status;            /* DC_ERR_NO_SPACE once the arena ran out */
} RasterLine;

/* An empty line whose curves stray at most tolerance from their flattened lines. */
void Raster_LineInit(RasterLine *line, Arena *arena, double tolerance);
/* A new contour at (x, y). */
void Raster_LineMove(RasterLine *line, double x, double y);
void Raster_LineTo(RasterLine *line, double x, double y);
void Raster_LineQuad(RasterLine *line, double cx, double cy, double x, double y);
void Raster_LineCubic(RasterLine *line, double c1x, double c1y, double c2x, double c2y, double x, double y);
/* A canvas's arc: a line to its start, then round (cx, cy) from angle a0 to a1, clockwise
   on the canvas, the way the angles grow, unless anticlockwise; the whole circle when the
   angles are 2 pi or more apart the way it turns. */
void Raster_LineArc(RasterLine *line, double cx, double cy, double r, double a0, double a1, int anticlockwise);
/* The contour closed, a new one begun at its start. */
void Raster_LineClose(RasterLine *line);
/* Every point moved by matrix [a, b, c, d, e, f]: x' = a x + c y + e, y' = b x + d y + f. */
void Raster_LineTransform(RasterLine *line, const double matrix[6]);

typedef enum RasterCap
{
    RASTER_CAP_BUTT = 0,
    RASTER_CAP_ROUND,
    RASTER_CAP_SQUARE
} RasterCap;

typedef enum RasterJoin
{
    RASTER_JOIN_MITER = 0,
    RASTER_JOIN_ROUND,
    RASTER_JOIN_BEVEL
} RasterJoin;

/* A stroke: its width, caps, joins, a miter past miterLimit times the width beveled, and
   its dashes: lengths on and off in turn, an odd count given twice, begun dashOffset along
   each contour; none, or all 0, for a solid line. */
typedef struct RasterStroke
{
    double width;
    RasterCap cap;
    RasterJoin join;
    double miterLimit;
    const double *dashes;
    uint32_t dashCount;
    double dashOffset;
} RasterStroke;

/* out given the outline of in's stroke, as closed contours of one orientation, in in's
   frame and of out's tolerance. */
void Raster_Stroke(const RasterLine *in, const RasterStroke *stroke, RasterLine *out);

/* The canvas: premultiplied RGBA, 8 bits each, a row after a row. */
typedef struct RasterCanvas
{
    uint8_t *pixels;
    uint32_t width;
    uint32_t height;
} RasterCanvas;

/* DC_ERR_INVALID for a size of 0 or past RASTER_SIZE_MAX, DC_ERR_NO_SPACE when the arena
   cannot hold it. */
DcStatus Raster_CanvasInit(RasterCanvas *canvas, uint32_t width, uint32_t height, Arena *arena);
/* Every pixel of a colour, straight RGBA 0 to 1. */
void Raster_Clear(RasterCanvas *canvas, const double rgba[4]);

typedef enum RasterSourceKind
{
    RASTER_SOURCE_COLOUR = 0,
    RASTER_SOURCE_RADIAL,
    RASTER_SOURCE_TILE
} RasterSourceKind;

/* A gradient's colour at offset 0 to 1 along it, straight RGBA 0 to 1. */
typedef struct RasterStop
{
    double offset;
    double rgba[4];
} RasterStop;

/* What a fill paints with: a colour, straight RGBA 0 to 1; a radial gradient from (cx, cy)
   out to radius, its colours mixed straight between its stops, the first before and the
   last past; or a tile of premultiplied RGBA repeated from (0, 0), sampled between its
   pixels. A gradient and a tile lie in their own frame, inverse taking a pixel there. */
typedef struct RasterSource
{
    RasterSourceKind kind;
    double rgba[4];
    double inverse[6];
    double cx;
    double cy;
    double radius;
    RasterStop stops[RASTER_STOPS_MAX];
    uint32_t stopCount;
    const uint8_t *tile;
    uint32_t tileWidth;
    uint32_t tileHeight;
} RasterSource;

/* 1 and inverse of matrix; 0 when it has none. */
int Raster_Invert(const double matrix[6], double inverse[6]);

/* shape, in the canvas's pixels, filled from source at alpha, inside each of clips, closed
   shapes in the canvas's pixels too, of any count. A line that ran out of its arena gives
   its status; DC_ERR_NO_SPACE when scratch is too small. */
DcStatus Raster_Fill(RasterCanvas *canvas, const RasterLine *shape, const RasterLine *const *clips, uint32_t clipCount,
                     const RasterSource *source, double alpha, Arena *scratch);

#endif /* RASTER_H */
