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

#define RASTER_BAND 16u             /* rows covered at once */

/* A box of whole pixels, x0 and y0 in it, x1 and y1 past it. */
typedef struct RasterBox
{
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
} RasterBox;

DcStatus Raster_CanvasInit(RasterCanvas *canvas, uint32_t width, uint32_t height, Arena *arena)
{
    canvas->pixels = 0;
    canvas->width = width;
    canvas->height = height;

    if (width == 0 || height == 0 || width > RASTER_SIZE_MAX || height > RASTER_SIZE_MAX)
        return DC_ERR_INVALID;

    canvas->pixels = Arena_Alloc(arena, width * height * 4u, sizeof(uint32_t));

    if (!canvas->pixels)
        return DC_ERR_NO_SPACE;

    Dc_memset(canvas->pixels, 0, width * height * 4u);
    return DC_OK;
}

static uint8_t rasterOctet(double value)
{
    if (!(value > 0.0))
        return 0;

    if (value >= 1.0)
        return 255;

    return (uint8_t)(value * 255.0 + 0.5);
}

void Raster_Clear(RasterCanvas *canvas, const double rgba[4])
{
    uint8_t pixel[4];
    uint32_t i;

    pixel[0] = rasterOctet(rgba[0] * rgba[3]);
    pixel[1] = rasterOctet(rgba[1] * rgba[3]);
    pixel[2] = rasterOctet(rgba[2] * rgba[3]);
    pixel[3] = rasterOctet(rgba[3]);

    for (i = 0; i < canvas->width * canvas->height; i++)
        Dc_memcpy(&canvas->pixels[i * 4u], pixel, 4);
}

int Raster_Invert(const double matrix[6], double inverse[6])
{
    double det = matrix[0] * matrix[3] - matrix[1] * matrix[2];

    if (det == 0.0 || det != det)
        return 0;

    inverse[0] = matrix[3] / det;
    inverse[1] = -matrix[1] / det;
    inverse[2] = -matrix[2] / det;
    inverse[3] = matrix[0] / det;
    inverse[4] = (matrix[2] * matrix[5] - matrix[3] * matrix[4]) / det;
    inverse[5] = (matrix[1] * matrix[4] - matrix[0] * matrix[5]) / det;
    return 1;
}

static double rasterLesser(double a, double b)
{
    if (b < a)
        return b;

    return a;
}

static double rasterGreater(double a, double b)
{
    if (b > a)
        return b;

    return a;
}

/* box narrowed to the whole pixels a line's points touch; empty, x1 at x0, for none. */
static void rasterNarrow(const RasterLine *line, RasterBox *box)
{
    double x0 = Pl_Infinity();
    double y0 = Pl_Infinity();
    double x1 = -Pl_Infinity();
    double y1 = -Pl_Infinity();
    uint32_t i;

    for (i = 0; i < line->count; i++)
    {
        x0 = rasterLesser(x0, line->points[i].x);
        x1 = rasterGreater(x1, line->points[i].x);
        y0 = rasterLesser(y0, line->points[i].y);
        y1 = rasterGreater(y1, line->points[i].y);
    }

    x0 = rasterGreater(Pl_Floor(x0), box->x0);
    y0 = rasterGreater(Pl_Floor(y0), box->y0);
    x1 = rasterLesser(Pl_Ceil(x1), box->x1);
    y1 = rasterLesser(Pl_Ceil(y1), box->y1);

    if (!(x0 < x1) || !(y0 < y1))
    {
        box->x1 = box->x0;
        return;
    }

    box->x0 = (int32_t)x0;
    box->y0 = (int32_t)y0;
    box->x1 = (int32_t)x1;
    box->y1 = (int32_t)y1;
}

/* An edge added to a band of w columns and h rows, its x from 0 to w: each pixel it crosses
   gets the signed area the edge leaves of it to its right, so a row's running sum is each
   pixel's covered area. Each row's x is held to the columns against the drift of its sums. */
static void rasterEdge(float *band, uint32_t w, uint32_t h, double x0, double y0, double x1, double y1)
{
    double dir = 1.0;
    double swap;
    double dxdy;
    double x;
    double top;
    double bottom;
    double dy;
    double next;
    double d;
    double xa;
    double xb;
    double xaFloor;
    double xbCeil;
    double s;
    double xaFrac;
    double xbFrac;
    double a0;
    double a1;
    double a2;
    double am;
    double mid;
    float *row;
    int32_t xai;
    int32_t xbi;
    int32_t xi;
    uint32_t y;
    uint32_t last;

    if (y0 == y1)
        return;

    if (y0 > y1)
    {
        swap = x0;
        x0 = x1;
        x1 = swap;
        swap = y0;
        y0 = y1;
        y1 = swap;
        dir = -1.0;
    }

    if (y1 <= 0.0 || y0 >= h)
        return;

    dxdy = (x1 - x0) / (y1 - y0);
    x = x0;

    if (y0 < 0.0)
    {
        x = rasterGreater(0.0, rasterLesser(x - y0 * dxdy, w));
        y0 = 0.0;
    }

    if (y1 > h)
        y1 = h;

    last = (uint32_t)Pl_Ceil(y1);

    for (y = (uint32_t)Pl_Floor(y0); y < last; y++)
    {
        top = rasterGreater(y, y0);
        bottom = rasterLesser(y + 1.0, y1);
        dy = bottom - top;
        next = rasterGreater(0.0, rasterLesser(x + dxdy * dy, w));
        d = dy * dir;
        xa = rasterLesser(x, next);
        xb = rasterGreater(x, next);
        xaFloor = Pl_Floor(xa);
        xbCeil = Pl_Ceil(xb);
        xai = (int32_t)xaFloor;
        xbi = (int32_t)xbCeil;
        row = band + y * (w + 2u);

        if (xbi <= xai + 1)
        {
            mid = 0.5 * (x + next) - xaFloor;
            row[xai] += (float)(d - d * mid);
            row[xai + 1] += (float)(d * mid);
        }
        else
        {
            s = 1.0 / (xb - xa);
            xaFrac = xa - xaFloor;
            a0 = 0.5 * s * (1.0 - xaFrac) * (1.0 - xaFrac);
            xbFrac = xb - xbCeil + 1.0;
            am = 0.5 * s * xbFrac * xbFrac;
            row[xai] += (float)(d * a0);

            if (xbi == xai + 2)
            {
                row[xai + 1] += (float)(d * (1.0 - a0 - am));
            }
            else
            {
                a1 = s * (1.5 - xaFrac);
                row[xai + 1] += (float)(d * (a1 - a0));

                for (xi = xai + 2; xi < xbi - 1; xi++)
                    row[xi] += (float)(d * s);

                a2 = a1 + (xbi - xai - 3) * s;
                row[xbi - 1] += (float)(d * (1.0 - a2 - am));
            }

            row[xbi] += (float)(d * am);
        }

        x = next;
    }
}

static int rasterIsFinite(double value)
{
    return value == value && value < Pl_Infinity() && value > -Pl_Infinity();
}

/* An edge of a band whose columns are 0 to w: what lies left of them runs down column 0,
   what lies right of them down column w, so it still counts for the rows it crosses. */
static void rasterEdgeInside(float *band, uint32_t w, uint32_t h, RasterPoint a, RasterPoint b)
{
    double cuts[4];
    double t;
    double x0;
    double y0;
    double x1;
    double y1;
    double mid;
    uint32_t count = 1;
    uint32_t i;

    if (!rasterIsFinite(a.x) || !rasterIsFinite(a.y) || !rasterIsFinite(b.x) || !rasterIsFinite(b.y))
        return;

    cuts[0] = 0.0;

    if ((a.x < 0.0) != (b.x < 0.0))
    {
        cuts[count] = (0.0 - a.x) / (b.x - a.x);
        count++;
    }

    if ((a.x < (double)w) != (b.x < (double)w))
    {
        t = ((double)w - a.x) / (b.x - a.x);

        if (count == 2 && t < cuts[1])
        {
            cuts[2] = cuts[1];
            cuts[1] = t;
        }
        else
        {
            cuts[count] = t;
        }

        count++;
    }

    cuts[count] = 1.0;

    for (i = 0; i < count; i++)
    {
        x0 = a.x + (b.x - a.x) * cuts[i];
        y0 = a.y + (b.y - a.y) * cuts[i];
        x1 = a.x + (b.x - a.x) * cuts[i + 1u];
        y1 = a.y + (b.y - a.y) * cuts[i + 1u];
        mid = (x0 + x1) / 2.0;

        if (mid <= 0.0)
        {
            x0 = 0.0;
            x1 = 0.0;
        }
        else if (mid >= (double)w)
        {
            x0 = w;
            x1 = w;
        }
        else
        {
            x0 = rasterGreater(0.0, rasterLesser(x0, w));
            x1 = rasterGreater(0.0, rasterLesser(x1, w));
        }

        rasterEdge(band, w, h, x0, y0, x1, y1);
    }
}

/* Every contour of line, each closed, added to the band of rows from top, columns from
   left. */
static void rasterBand(const RasterLine *line, float *band, int32_t left, int32_t top, uint32_t w, uint32_t h)
{
    const RasterPoint *points;
    RasterPoint a;
    RasterPoint b;
    uint32_t count;
    uint32_t c;
    uint32_t i;

    Dc_memset(band, 0, (w + 2u) * h * (uint32_t)sizeof(float));

    for (c = 0; c < line->contourCount; c++)
    {
        count = RasterLine_Contour(line, c, &points);

        for (i = 0; i < count && count > 1; i++)
        {
            a.x = points[i].x - left;
            a.y = points[i].y - top;
            b.x = points[(i + 1u) % count].x - left;
            b.y = points[(i + 1u) % count].y - top;
            rasterEdgeInside(band, w, h, a, b);
        }
    }
}

/* A whole number's place in a repeat of size, 0 for one that is no number. */
static uint32_t rasterRepeat(double value, uint32_t size)
{
    double place = Pl_Fmod(value, size);

    if (place < 0.0)
        place += size;

    if (!(place >= 0.0 && place < size))
        return 0;

    return (uint32_t)place;
}

/* A tile's pixel at (x, y), whole numbers, the tile repeated every way. */
static const uint8_t *rasterTexel(const RasterSource *source, double x, double y)
{
    return &source->tile[(rasterRepeat(y, source->tileHeight) * source->tileWidth +
                          rasterRepeat(x, source->tileWidth)) * 4u];
}

/* A source's colour at a pixel's middle, premultiplied RGBA 0 to 1. */
static void rasterSourceAt(const RasterSource *source, double px, double py, double out[4])
{
    const double *m = source->inverse;
    const RasterStop *s0;
    const RasterStop *s1;
    const uint8_t *texel;
    double u = m[0] * px + m[2] * py + m[4];
    double v = m[1] * px + m[3] * py + m[5];
    double rgba[4];
    double t;
    double f;
    double fx;
    double fy;
    double wx[2];
    double wy[2];
    double tx;
    double ty;
    uint32_t i;
    uint32_t j;
    uint32_t k;

    if (source->kind == RASTER_SOURCE_COLOUR || (source->kind == RASTER_SOURCE_RADIAL && source->stopCount == 0) ||
        (source->kind == RASTER_SOURCE_TILE && (!source->tile || source->tileWidth == 0 || source->tileHeight == 0)))
    {
        Dc_memcpy(rgba, source->rgba, sizeof(rgba));
    }
    else if (source->kind == RASTER_SOURCE_RADIAL)
    {
        t = 0.0;

        if (source->radius > 0.0)
            t = Pl_Hypot(u - source->cx, v - source->cy) / source->radius;

        k = 0;

        while (k + 1u < source->stopCount && t > source->stops[k + 1u].offset)
            k++;

        s0 = &source->stops[k];
        s1 = s0;

        if (k + 1u < source->stopCount)
            s1 = &source->stops[k + 1u];

        f = 0.0;

        if (s1->offset > s0->offset)
            f = rasterGreater(0.0, rasterLesser(1.0, (t - s0->offset) / (s1->offset - s0->offset)));

        for (i = 0; i < 4; i++)
            rgba[i] = s0->rgba[i] + (s1->rgba[i] - s0->rgba[i]) * f;
    }
    else
    {
        fx = u - 0.5;
        fy = v - 0.5;
        tx = Pl_Floor(fx);
        ty = Pl_Floor(fy);
        wx[1] = fx - tx;
        wx[0] = 1.0 - wx[1];
        wy[1] = fy - ty;
        wy[0] = 1.0 - wy[1];
        out[0] = 0.0;
        out[1] = 0.0;
        out[2] = 0.0;
        out[3] = 0.0;

        for (j = 0; j < 2; j++)
        {
            for (i = 0; i < 2; i++)
            {
                texel = rasterTexel(source, tx + i, ty + j);

                for (k = 0; k < 4; k++)
                    out[k] += texel[k] / 255.0 * wx[i] * wy[j];
            }
        }

        return;
    }

    out[0] = rgba[0] * rgba[3];
    out[1] = rgba[1] * rgba[3];
    out[2] = rgba[2] * rgba[3];
    out[3] = rgba[3];
}

static double rasterCover(double sum)
{
    if (sum < 0.0)
        sum = -sum;

    if (sum > 1.0)
        return 1.0;

    return sum;
}

DcStatus Raster_Fill(RasterCanvas *canvas, const RasterLine *shape, const RasterLine *const *clips, uint32_t clipCount,
                     const RasterSource *source, double alpha, Arena *scratch)
{
    ArenaMark mark = Arena_Mark(scratch);
    float *band;
    float *cover;
    double colour[4];
    double sum;
    double k;
    uint8_t *pixel;
    RasterBox box;
    uint32_t w;
    uint32_t h;
    uint32_t c;
    uint32_t r;
    uint32_t x;
    uint32_t i;
    int32_t top;

    if (shape->status != DC_OK)
        return shape->status;

    for (c = 0; c < clipCount; c++)
    {
        if (clips[c]->status != DC_OK)
            return clips[c]->status;
    }

    if (!(alpha > 0.0))
        return DC_OK;

    if (alpha > 1.0)
        alpha = 1.0;

    box.x0 = 0;
    box.y0 = 0;
    box.x1 = (int32_t)canvas->width;
    box.y1 = (int32_t)canvas->height;
    rasterNarrow(shape, &box);

    for (c = 0; c < clipCount && box.x1 > box.x0; c++)
        rasterNarrow(clips[c], &box);

    if (box.x1 <= box.x0)
        return DC_OK;

    w = (uint32_t)(box.x1 - box.x0);
    band = Arena_Alloc(scratch, (w + 2u) * RASTER_BAND * (uint32_t)sizeof(float), sizeof(float));
    cover = Arena_Alloc(scratch, w * RASTER_BAND * (uint32_t)sizeof(float), sizeof(float));

    if (!band || !cover)
    {
        Arena_Rewind(scratch, mark);
        return DC_ERR_NO_SPACE;
    }

    for (top = box.y0; top < box.y1; top += (int32_t)RASTER_BAND)
    {
        h = RASTER_BAND;

        if ((uint32_t)(box.y1 - top) < h)
            h = (uint32_t)(box.y1 - top);

        for (i = 0; i < w * h; i++)
            cover[i] = (float)alpha;

        for (c = 0; c < clipCount; c++)
        {
            rasterBand(clips[c], band, box.x0, top, w, h);

            for (r = 0; r < h; r++)
            {
                sum = 0.0;

                for (x = 0; x < w; x++)
                {
                    sum += band[r * (w + 2u) + x];
                    cover[r * w + x] *= (float)rasterCover(sum);
                }
            }
        }

        rasterBand(shape, band, box.x0, top, w, h);

        for (r = 0; r < h; r++)
        {
            sum = 0.0;

            for (x = 0; x < w; x++)
            {
                sum += band[r * (w + 2u) + x];
                k = cover[r * w + x] * rasterCover(sum);

                if (k <= 0.0)
                    continue;

                rasterSourceAt(source, box.x0 + x + 0.5, top + r + 0.5, colour);
                pixel = &canvas->pixels[(((uint32_t)top + r) * canvas->width + (uint32_t)box.x0 + x) * 4u];

                for (i = 0; i < 4; i++)
                    pixel[i] = rasterOctet(colour[i] * k + pixel[i] / 255.0 * (1.0 - colour[3] * k));
            }
        }
    }

    Arena_Rewind(scratch, mark);
    return DC_OK;
}
