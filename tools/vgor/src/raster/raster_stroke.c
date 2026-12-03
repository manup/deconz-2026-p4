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

#define RASTER_POLYGON_MAX 1024u    /* a round join's or cap's points, the most */
#define RASTER_STRAIGHT 1e-12       /* a turn this small no turn */
#define RASTER_DASHES_WALKED_MAX 1e6 /* a contour's dashes, past which it is stroked solid */
#define RASTER_SAME_POINT 1e-3      /* points nearer than this of the tolerance one point */

/* A stroke being made: what it is, where it goes, and room for a piece of a contour. */
typedef struct RasterStroking
{
    const RasterStroke *stroke;
    RasterLine *out;
    double half;
    double *dashes;
    uint32_t dashCount;
    double period;
    RasterPoint *piece;
    uint32_t pieceCount;
    uint32_t pieceCap;
    RasterPoint pieceWay;       /* the way a piece heads where it begins */
    double same;                /* how near two points are one, a segment between them none */
    RasterPoint *first;         /* a closed contour's first dash, kept to join its last */
    uint32_t firstCount;
    int isFirstOpen;            /* the first dash is being gathered */
    RasterPoint polygon[RASTER_POLYGON_MAX];
} RasterStroking;

static RasterPoint rasterPoint(double x, double y)
{
    RasterPoint p;

    p.x = x;
    p.y = y;
    return p;
}

/* The unit way from a to b, and the distance; 0 for none. */
static double rasterHeading(RasterPoint a, RasterPoint b, RasterPoint *way)
{
    double length = Pl_Hypot(b.x - a.x, b.y - a.y);

    way->x = 0.0;
    way->y = 0.0;

    if (length > 0.0)
    {
        way->x = (b.x - a.x) / length;
        way->y = (b.y - a.y) / length;
    }

    return length;
}

/* A closed polygon of points, as the orientation every stroke's are. */
static void rasterPolygon(RasterStroking *s, const RasterPoint *points, uint32_t count)
{
    double area = 0.0;
    uint32_t i;
    uint32_t j;

    if (count < 3)
        return;

    for (i = 0; i < count; i++)
    {
        j = (i + 1u) % count;
        area += points[i].x * points[j].y - points[j].x * points[i].y;
    }

    if (area == 0.0)
        return;

    if (area > 0.0)
    {
        Raster_LineMove(s->out, points[0].x, points[0].y);

        for (i = 1; i < count; i++)
            Raster_LineTo(s->out, points[i].x, points[i].y);
    }
    else
    {
        Raster_LineMove(s->out, points[count - 1u].x, points[count - 1u].y);

        for (i = count - 1u; i > 0; i--)
            Raster_LineTo(s->out, points[i - 1u].x, points[i - 1u].y);
    }

    Raster_LineClose(s->out);
}

/* The points of a turn round centre by half, from angle a0 by sweep, after `first` points
   already in the polygon; their count. */
static uint32_t rasterTurn(RasterStroking *s, RasterPoint centre, double a0, double sweep, uint32_t first)
{
    uint32_t steps = RasterLine_ArcSteps(s->half, sweep, s->out->tolerance);
    uint32_t n = first;
    uint32_t i;
    double a;

    if (steps > RASTER_POLYGON_MAX - first - 1u)
        steps = RASTER_POLYGON_MAX - first - 1u;

    for (i = 0; i <= steps; i++)
    {
        a = a0 + sweep * i / steps;
        s->polygon[n] = rasterPoint(centre.x + s->half * Pl_Cos(a), centre.y + s->half * Pl_Sin(a));
        n++;
    }

    return n;
}

static void rasterSegment(RasterStroking *s, RasterPoint a, RasterPoint b)
{
    RasterPoint way;
    RasterPoint quad[4];
    double nx;
    double ny;

    if (rasterHeading(a, b, &way) == 0.0)
        return;

    nx = -way.y * s->half;
    ny = way.x * s->half;
    quad[0] = rasterPoint(a.x + nx, a.y + ny);
    quad[1] = rasterPoint(b.x + nx, b.y + ny);
    quad[2] = rasterPoint(b.x - nx, b.y - ny);
    quad[3] = rasterPoint(a.x - nx, a.y - ny);
    rasterPolygon(s, quad, 4);
}

/* The join at v of a line coming in along in and going out along out, unit ways. */
static void rasterJoin(RasterStroking *s, RasterPoint v, RasterPoint in, RasterPoint out)
{
    double cross = in.x * out.y - in.y * out.x;
    double dot = in.x * out.x + in.y * out.y;
    double side = 1.0;
    double a0;
    double sweep;
    double ratio;
    RasterPoint n0;
    RasterPoint n1;
    uint32_t count;

    if (cross > -RASTER_STRAIGHT && cross < RASTER_STRAIGHT && dot > 0.0)
        return;

    if (cross > 0.0)
        side = -1.0;

    n0 = rasterPoint(-in.y * side * s->half, in.x * side * s->half);
    n1 = rasterPoint(-out.y * side * s->half, out.x * side * s->half);
    s->polygon[0] = v;
    s->polygon[1] = rasterPoint(v.x + n0.x, v.y + n0.y);

    if (s->stroke->join == RASTER_JOIN_ROUND)
    {
        a0 = Pl_Atan2(n0.y, n0.x);
        sweep = Pl_Atan2(cross, dot);

        if (cross > -RASTER_STRAIGHT && cross < RASTER_STRAIGHT)
            sweep = -side * RASTER_PI;

        count = rasterTurn(s, v, a0, sweep, 1);
        rasterPolygon(s, s->polygon, count);
        return;
    }

    count = 2;

    if (s->stroke->join == RASTER_JOIN_MITER && dot > -1.0)
    {
        ratio = 1.0 / Pl_Sqrt((1.0 + dot) / 2.0);

        if (ratio <= s->stroke->miterLimit)
        {
            s->polygon[2] = rasterPoint(v.x + (n0.x + n1.x) / (1.0 + dot), v.y + (n0.y + n1.y) / (1.0 + dot));
            count = 3;
        }
    }

    s->polygon[count] = rasterPoint(v.x + n1.x, v.y + n1.y);
    rasterPolygon(s, s->polygon, count + 1u);
}

/* The cap at p of a piece ending along way, a unit way out of it. */
static void rasterCap(RasterStroking *s, RasterPoint p, RasterPoint way)
{
    double nx = -way.y * s->half;
    double ny = way.x * s->half;
    uint32_t count;

    if (s->stroke->cap == RASTER_CAP_SQUARE)
    {
        s->polygon[0] = rasterPoint(p.x + nx, p.y + ny);
        s->polygon[1] = rasterPoint(p.x + nx + way.x * s->half, p.y + ny + way.y * s->half);
        s->polygon[2] = rasterPoint(p.x - nx + way.x * s->half, p.y - ny + way.y * s->half);
        s->polygon[3] = rasterPoint(p.x - nx, p.y - ny);
        rasterPolygon(s, s->polygon, 4);
    }
    else if (s->stroke->cap == RASTER_CAP_ROUND)
    {
        count = rasterTurn(s, p, Pl_Atan2(ny, nx), -RASTER_PI, 0);
        rasterPolygon(s, s->polygon, count);
    }
}

/* A piece of no length: a dot of the round cap, a square of the square one, along way. */
static void rasterDot(RasterStroking *s, RasterPoint p, RasterPoint way)
{
    uint32_t count;

    if (s->stroke->cap == RASTER_CAP_ROUND)
    {
        count = rasterTurn(s, p, 0.0, 2.0 * RASTER_PI, 0);
        rasterPolygon(s, s->polygon, count - 1u);
    }
    else if (s->stroke->cap == RASTER_CAP_SQUARE)
    {
        rasterCap(s, p, way);
        rasterCap(s, p, rasterPoint(-way.x, -way.y));
    }
}

/* A run of points stroked: its segments, the joins between, and caps at its ends unless
   it is closed, when the last point joins the first; a run of one point a dot along way. */
static void rasterRun(RasterStroking *s, const RasterPoint *points, uint32_t count, int closed, RasterPoint way)
{
    RasterPoint in;
    RasterPoint out;
    uint32_t i;

    if (count == 1)
    {
        rasterDot(s, points[0], way);
        return;
    }

    for (i = 0; i + 1u < count; i++)
        rasterSegment(s, points[i], points[i + 1u]);

    if (closed)
        rasterSegment(s, points[count - 1u], points[0]);

    for (i = 1; i + 1u < count; i++)
    {
        rasterHeading(points[i - 1u], points[i], &in);
        rasterHeading(points[i], points[i + 1u], &out);
        rasterJoin(s, points[i], in, out);
    }

    if (closed)
    {
        rasterHeading(points[count - 2u], points[count - 1u], &in);
        rasterHeading(points[count - 1u], points[0], &out);
        rasterJoin(s, points[count - 1u], in, out);
        rasterHeading(points[count - 1u], points[0], &in);
        rasterHeading(points[0], points[1], &out);
        rasterJoin(s, points[0], in, out);
        return;
    }

    rasterHeading(points[0], points[1], &in);
    rasterCap(s, points[0], rasterPoint(-in.x, -in.y));
    rasterHeading(points[count - 2u], points[count - 1u], &out);
    rasterCap(s, points[count - 1u], out);
}

/* Whether two points are one: a segment between them of no way to head, whose join would
   turn anywhere, as an arc begun where the line already is leaves one. */
static int rasterIsSame(const RasterStroking *s, RasterPoint a, RasterPoint b)
{
    return Pl_Hypot(a.x - b.x, a.y - b.y) <= s->same;
}

static void rasterPieceAdd(RasterStroking *s, RasterPoint p)
{
    if (s->pieceCount > 0 && rasterIsSame(s, s->piece[s->pieceCount - 1u], p))
        return;

    if (s->pieceCount < s->pieceCap)
    {
        s->piece[s->pieceCount] = p;
        s->pieceCount++;
    }
}

/* A dash drawn; a closed contour's first kept instead, to join its last. */
static void rasterPieceEnd(RasterStroking *s)
{
    if (s->isFirstOpen && s->pieceCount > 0)
    {
        Dc_memcpy(s->first, s->piece, s->pieceCount * (uint32_t)sizeof(RasterPoint));
        s->firstCount = s->pieceCount;
        s->isFirstOpen = 0;
    }
    else if (s->pieceCount > 0)
    {
        rasterRun(s, s->piece, s->pieceCount, 0, s->pieceWay);
    }

    s->pieceCount = 0;
}

/* A contour's length, closed or open. */
static double rasterLength(const RasterPoint *points, uint32_t count, int closed)
{
    RasterPoint way;
    double total = 0.0;
    uint32_t k;

    for (k = 0; k + 1u < count; k++)
        total += rasterHeading(points[k], points[k + 1u], &way);

    if (closed)
        total += rasterHeading(points[count - 1u], points[0], &way);

    return total;
}

/* A closed contour's dashes ended: its last joined to its first where the pattern is on at
   both ends, the whole contour one dash a closed run. */
static void rasterDashesEnd(RasterStroking *s, int on)
{
    uint32_t i;

    if (on && s->isFirstOpen)
    {
        s->isFirstOpen = 0;

        if (s->pieceCount > 2u)
        {
            rasterRun(s, s->piece, s->pieceCount - 1u, 1, s->pieceWay);
            s->pieceCount = 0;
        }

        rasterPieceEnd(s);
        return;
    }

    if (on && s->firstCount > 0)
    {
        for (i = 1; i < s->firstCount; i++)
            rasterPieceAdd(s, s->first[i]);

        s->firstCount = 0;
    }

    if (on)
        rasterPieceEnd(s);

    if (s->firstCount > 0)
        rasterRun(s, s->first, s->firstCount, 0, s->pieceWay);

    s->firstCount = 0;
}

/* A contour's dashes stroked, the pattern begun at the stroke's offset. */
static void rasterDashed(RasterStroking *s, const RasterPoint *points, uint32_t count, int closed)
{
    double phase = Pl_Fmod(s->stroke->dashOffset, s->period);
    double left;
    double step;
    double at;
    double length;
    uint32_t dash = 0;
    uint32_t segments = count - 1u;
    uint32_t k;
    RasterPoint a;
    RasterPoint b;
    RasterPoint way;
    int on;

    if (phase < 0.0)
        phase += s->period;

    while (phase > 0.0 && phase >= s->dashes[dash])
    {
        phase -= s->dashes[dash];
        dash = (dash + 1u) % s->dashCount;
    }

    left = s->dashes[dash] - phase;
    on = dash % 2u == 0;
    s->pieceCount = 0;
    s->firstCount = 0;
    s->isFirstOpen = closed && on && left > 0.0;

    if (closed)
        segments = count;

    for (k = 0; k < segments && s->out->status == DC_OK; k++)
    {
        a = points[k];
        b = points[(k + 1u) % count];
        length = rasterHeading(a, b, &way);
        at = 0.0;

        if (length == 0.0)
            continue;

        if (on && s->pieceCount == 0)
        {
            s->pieceWay = way;
            rasterPieceAdd(s, a);
        }

        while (s->out->status == DC_OK)
        {
            step = length - at;

            if (left < step)
                step = left;

            at += step;
            left -= step;

            if (on)
                rasterPieceAdd(s, rasterPoint(a.x + way.x * at, a.y + way.y * at));

            if (left > 0.0)
                break;

            if (on)
                rasterPieceEnd(s);

            dash = (dash + 1u) % s->dashCount;
            left = s->dashes[dash];
            on = !on;

            if (on)
            {
                s->pieceWay = way;
                rasterPieceAdd(s, rasterPoint(a.x + way.x * at, a.y + way.y * at));
            }

            if (at >= length && left > 0.0)
                break;
        }
    }

    rasterDashesEnd(s, on);
}

/* The dashes a stroke draws, an odd count twice; 0 when its line is solid. */
static int rasterDashes(RasterStroking *s)
{
    uint32_t i;

    s->dashCount = s->stroke->dashCount;
    s->period = 0.0;

    if (s->dashCount == 0 || s->dashCount > 0x0FFFFFFFu)
        return 0;

    s->dashes = Arena_Alloc(s->out->arena, 2u * s->dashCount * (uint32_t)sizeof(double), sizeof(double));

    if (!s->dashes)
    {
        s->out->status = DC_ERR_NO_SPACE;
        return 0;
    }

    for (i = 0; i < s->dashCount; i++)
    {
        if (!(s->stroke->dashes[i] >= 0.0) || !(s->stroke->dashes[i] < Pl_Infinity()))
            return 0;

        s->dashes[i] = s->stroke->dashes[i];
        s->period += s->dashes[i];
    }

    if (s->dashCount % 2u == 1u)
    {
        for (i = 0; i < s->dashCount; i++)
            s->dashes[s->dashCount + i] = s->dashes[i];

        s->dashCount *= 2u;
        s->period *= 2.0;
    }

    return s->period > 0.0;
}

void Raster_Stroke(const RasterLine *in, const RasterStroke *stroke, RasterLine *out)
{
    RasterStroking *s;
    const RasterPoint *points;
    RasterPoint *kept;
    uint32_t count;
    uint32_t n;
    uint32_t c;
    uint32_t i;
    int dashed;
    int closed;

    if (in->status != DC_OK || out->status != DC_OK || !(stroke->width > 0.0))
        return;

    s = Arena_Alloc(out->arena, (uint32_t)sizeof(RasterStroking), sizeof(double));

    if (!s)
    {
        out->status = DC_ERR_NO_SPACE;
        return;
    }

    Dc_memset(s, 0, sizeof(*s));
    s->stroke = stroke;
    s->out = out;
    s->half = stroke->width / 2.0;
    s->same = in->tolerance * RASTER_SAME_POINT;
    dashed = rasterDashes(s);

    for (c = 0; c < in->contourCount && out->status == DC_OK; c++)
    {
        count = RasterLine_Contour(in, c, &points);
        closed = in->closed[c];
        kept = Arena_Alloc(in->arena, (count + 1u) * (uint32_t)sizeof(RasterPoint), sizeof(double));
        s->piece = Arena_Alloc(in->arena, (2u * count + 4u) * (uint32_t)sizeof(RasterPoint), sizeof(double));
        s->first = Arena_Alloc(in->arena, (count + 2u) * (uint32_t)sizeof(RasterPoint), sizeof(double));
        s->pieceCap = 2u * count + 4u;

        if (!kept || !s->piece || !s->first)
        {
            out->status = DC_ERR_NO_SPACE;
            break;
        }

        n = 0;

        for (i = 0; i < count; i++)
        {
            if (n == 0 || !rasterIsSame(s, kept[n - 1u], points[i]))
            {
                kept[n] = points[i];
                n++;
            }
        }

        if (closed && n > 1 && rasterIsSame(s, kept[n - 1u], kept[0]))
            n--;

        if (n == 1 && count > 1)
            rasterDot(s, kept[0], rasterPoint(1.0, 0.0));
        else if (n > 1 && dashed && rasterLength(kept, n, closed) / s->period * s->dashCount <= RASTER_DASHES_WALKED_MAX)
            rasterDashed(s, kept, n, closed);
        else if (n > 1)
            rasterRun(s, kept, n, closed, rasterPoint(1.0, 0.0));
    }
}
