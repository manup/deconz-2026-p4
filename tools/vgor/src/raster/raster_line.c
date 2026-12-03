/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "pl.h"
#include "raster_inner.h"

#define RASTER_POINTS_FIRST 64u
#define RASTER_CONTOURS_FIRST 8u
#define RASTER_STEPS_MAX 4096u      /* a curve's steps, the most: a stray of a millionth of its size */

static int rasterRoom(RasterLine *line)
{
    RasterPoint *grown;
    uint32_t cap = RASTER_POINTS_FIRST;

    if (line->status != DC_OK)
        return 0;

    if (line->count < line->cap)
        return 1;

    if (line->cap > 0)
        cap = line->cap * 2u;

    grown = 0;

    if (cap <= 0x7FFFFFFFu / (uint32_t)sizeof(RasterPoint))
        grown = Arena_Alloc(line->arena, cap * (uint32_t)sizeof(RasterPoint), sizeof(double));

    if (!grown)
    {
        line->status = DC_ERR_NO_SPACE;
        return 0;
    }

    if (line->count > 0)
        Dc_memcpy(grown, line->points, line->count * (uint32_t)sizeof(RasterPoint));

    line->points = grown;
    line->cap = cap;
    return 1;
}

static void rasterPush(RasterLine *line, double x, double y)
{
    if (!rasterRoom(line))
        return;

    line->points[line->count].x = x;
    line->points[line->count].y = y;
    line->count++;
    line->ends[line->contourCount - 1u] = line->count;
}

void Raster_LineInit(RasterLine *line, Arena *arena, double tolerance)
{
    Dc_memset(line, 0, sizeof(*line));
    line->arena = arena;
    line->tolerance = tolerance;
    line->status = DC_OK;
}

void Raster_LineMove(RasterLine *line, double x, double y)
{
    uint32_t *ends;
    uint8_t *closed;
    uint32_t cap = RASTER_CONTOURS_FIRST;

    if (line->status != DC_OK)
        return;

    if (line->contourCount == line->contourCap)
    {
        if (line->contourCap > 0)
            cap = line->contourCap * 2u;

        ends = Arena_Alloc(line->arena, cap * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
        closed = Arena_Alloc(line->arena, cap, 1);

        if (!ends || !closed)
        {
            line->status = DC_ERR_NO_SPACE;
            return;
        }

        if (line->contourCount > 0)
        {
            Dc_memcpy(ends, line->ends, line->contourCount * (uint32_t)sizeof(uint32_t));
            Dc_memcpy(closed, line->closed, line->contourCount);
        }

        line->ends = ends;
        line->closed = closed;
        line->contourCap = cap;
    }

    line->ends[line->contourCount] = line->count;
    line->closed[line->contourCount] = 0;
    line->contourCount++;
    rasterPush(line, x, y);
}

uint32_t RasterLine_Contour(const RasterLine *line, uint32_t contour, const RasterPoint **points)
{
    uint32_t first = 0;

    if (contour > 0)
        first = line->ends[contour - 1u];

    *points = &line->points[first];
    return line->ends[contour] - first;
}

/* Where the line is: its last point, after a close the start of the contour closed, which
   a new contour begins at. 0 when the line has none. */
static int rasterHere(RasterLine *line, RasterPoint *here)
{
    const RasterPoint *points;
    uint32_t count;

    if (line->contourCount == 0 || line->status != DC_OK)
        return 0;

    count = RasterLine_Contour(line, line->contourCount - 1u, &points);

    if (line->closed[line->contourCount - 1u])
    {
        *here = points[0];
        Raster_LineMove(line, here->x, here->y);
        return line->status == DC_OK;
    }

    *here = points[count - 1u];
    return 1;
}

void Raster_LineTo(RasterLine *line, double x, double y)
{
    RasterPoint here;

    if (!rasterHere(line, &here))
    {
        Raster_LineMove(line, x, y);
        return;
    }

    rasterPush(line, x, y);
}

static uint32_t rasterSteps(double deviation, double tolerance)
{
    double steps;

    if (!(tolerance > 0.0) || !(deviation > tolerance))
        return 1;

    steps = Pl_Ceil(Pl_Sqrt(deviation / tolerance));

    if (!(steps < RASTER_STEPS_MAX))
        return RASTER_STEPS_MAX;

    return (uint32_t)steps;
}

void Raster_LineQuad(RasterLine *line, double cx, double cy, double x, double y)
{
    RasterPoint here;
    double ddx;
    double ddy;
    double t;
    double u;
    uint32_t steps;
    uint32_t i;

    if (!rasterHere(line, &here))
        Raster_LineMove(line, cx, cy);

    if (!rasterHere(line, &here))
        return;

    ddx = here.x - 2.0 * cx + x;
    ddy = here.y - 2.0 * cy + y;
    steps = rasterSteps(Pl_Hypot(ddx, ddy) / 4.0, line->tolerance);

    for (i = 1; i <= steps; i++)
    {
        t = (double)i / steps;
        u = 1.0 - t;
        rasterPush(line, u * u * here.x + 2.0 * u * t * cx + t * t * x, u * u * here.y + 2.0 * u * t * cy + t * t * y);
    }
}

void Raster_LineCubic(RasterLine *line, double c1x, double c1y, double c2x, double c2y, double x, double y)
{
    RasterPoint here;
    double d1;
    double d2;
    double t;
    double u;
    uint32_t steps;
    uint32_t i;

    if (!rasterHere(line, &here))
        Raster_LineMove(line, c1x, c1y);

    if (!rasterHere(line, &here))
        return;

    d1 = Pl_Hypot(here.x - 2.0 * c1x + c2x, here.y - 2.0 * c1y + c2y);
    d2 = Pl_Hypot(c1x - 2.0 * c2x + x, c1y - 2.0 * c2y + y);

    if (d2 > d1)
        d1 = d2;

    steps = rasterSteps(0.75 * d1, line->tolerance);

    for (i = 1; i <= steps; i++)
    {
        t = (double)i / steps;
        u = 1.0 - t;
        rasterPush(line, u * u * u * here.x + 3.0 * u * u * t * c1x + 3.0 * u * t * t * c2x + t * t * t * x,
                   u * u * u * here.y + 3.0 * u * u * t * c1y + 3.0 * u * t * t * c2y + t * t * t * y);
    }
}

uint32_t RasterLine_ArcSteps(double r, double angle, double tolerance)
{
    double step;
    double steps;

    if (angle < 0.0)
        angle = -angle;

    if (!(r > tolerance) || !(tolerance > 0.0))
        return 4;

    step = 2.0 * Pl_Acos(1.0 - tolerance / r);
    steps = Pl_Ceil(angle / step);

    if (steps < 1.0)
        return 1;

    if (!(steps < RASTER_STEPS_MAX))
        return RASTER_STEPS_MAX;

    return (uint32_t)steps;
}

void Raster_LineArc(RasterLine *line, double cx, double cy, double r, double a0, double a1, int anticlockwise)
{
    RasterPoint here;
    double sweep;
    double a;
    uint32_t steps;
    uint32_t i;

    if (!(r >= 0.0))
        return;

    if (!anticlockwise)
    {
        sweep = 2.0 * RASTER_PI;

        if (a1 - a0 < 2.0 * RASTER_PI)
        {
            sweep = Pl_Fmod(a1 - a0, 2.0 * RASTER_PI);

            if (sweep < 0.0)
                sweep += 2.0 * RASTER_PI;
        }
    }
    else
    {
        sweep = -2.0 * RASTER_PI;

        if (a0 - a1 < 2.0 * RASTER_PI)
        {
            sweep = -Pl_Fmod(a0 - a1, 2.0 * RASTER_PI);

            if (sweep > 0.0)
                sweep -= 2.0 * RASTER_PI;
        }
    }

    if (rasterHere(line, &here))
        rasterPush(line, cx + r * Pl_Cos(a0), cy + r * Pl_Sin(a0));
    else
        Raster_LineMove(line, cx + r * Pl_Cos(a0), cy + r * Pl_Sin(a0));

    steps = RasterLine_ArcSteps(r, sweep, line->tolerance);

    if (sweep == 0.0)
        return;

    for (i = 1; i <= steps; i++)
    {
        a = a0 + sweep * i / steps;
        rasterPush(line, cx + r * Pl_Cos(a), cy + r * Pl_Sin(a));
    }
}

void Raster_LineClose(RasterLine *line)
{
    if (line->contourCount > 0 && line->status == DC_OK)
        line->closed[line->contourCount - 1u] = 1;
}

void Raster_LineTransform(RasterLine *line, const double matrix[6])
{
    double x;
    uint32_t i;

    for (i = 0; i < line->count; i++)
    {
        x = line->points[i].x;
        line->points[i].x = matrix[0] * x + matrix[2] * line->points[i].y + matrix[4];
        line->points[i].y = matrix[1] * x + matrix[3] * line->points[i].y + matrix[5];
    }
}
