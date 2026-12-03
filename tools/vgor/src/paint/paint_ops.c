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
#include "paint_inner.h"

#define PAINT_TOLERANCE 0.1         /* pixels a flattened curve strays, the most */
#define PAINT_MITER_LIMIT 10.0      /* a canvas's own */
#define PAINT_HATCH 8u              /* a hatch tile's side, in the frame it fills */
#define PAINT_DASHES_MAX 1000.0     /* a trimmed pattern's dashes, past which it is drawn solid */
#define PAINT_GLOW_MIDDLE 0.55
#define PAINT_GLOW_ALPHA (170.0 / 255.0)
#define PAINT_WEIGHT 400.0

static const double s_identity[6] = { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 };

/* A canvas's path of segments: a closed path's every outline closed. */
static void paintPathOf(RasterLine *line, const PoseSegment *segments, uint32_t count, int closed)
{
    const PoseSegment *s;
    uint32_t i;
    int started = 0;

    for (i = 0; i < count; i++)
    {
        s = &segments[i];

        if (s->kind == POSE_SEGMENT_MOVE)
        {
            if (closed && started)
                Raster_LineClose(line);

            Raster_LineMove(line, s->x, s->y);
            started = 1;
        }
        else if (s->kind == POSE_SEGMENT_LINE)
        {
            Raster_LineTo(line, s->x, s->y);
        }
        else if (s->kind == POSE_SEGMENT_ARC)
        {
            Raster_LineArc(line, s->cx, s->cy, s->r, s->a0, s->a1, !s->clockwise);
        }
        else
        {
            Raster_LineCubic(line, s->x1, s->y1, s->x2, s->y2, s->x, s->y);
        }
    }

    if (closed)
        Raster_LineClose(line);
}

/* How far a curve drawn through m may stray in its own frame. */
static double paintTolerance(const double m[6])
{
    double stretch = PaintMatrix_Stretch(m);

    if (!(stretch > 0.0))
        return PAINT_TOLERANCE;

    return PAINT_TOLERANCE / stretch;
}

static void paintColourSource(uint32_t rgb, RasterSource *source)
{
    Dc_memset(source, 0, sizeof(*source));
    source->kind = RASTER_SOURCE_COLOUR;
    PaintColour_Rgba(rgb, 1.0, source->rgba);
}

/* A hatch's tile: diagonal lines a pixel wide every 8, as the browser's painter draws it. */
static DcStatus paintHatch(uint32_t rgb, Arena *arena, RasterSource *source)
{
    static const double clear[4] = { 0.0, 0.0, 0.0, 0.0 };
    RasterCanvas tile;
    RasterStroke stroke;
    RasterSource ink;
    RasterLine line;
    RasterLine outline;
    DcStatus status = Raster_CanvasInit(&tile, PAINT_HATCH, PAINT_HATCH, arena);

    if (status != DC_OK)
        return status;

    Raster_Clear(&tile, clear);
    Raster_LineInit(&line, arena, PAINT_TOLERANCE);
    Raster_LineInit(&outline, arena, PAINT_TOLERANCE);
    Raster_LineMove(&line, -2.0, 10.0);
    Raster_LineTo(&line, 10.0, -2.0);
    Raster_LineMove(&line, -2.0, 2.0);
    Raster_LineTo(&line, 2.0, -2.0);
    Raster_LineMove(&line, 6.0, 10.0);
    Raster_LineTo(&line, 10.0, 6.0);
    Dc_memset(&stroke, 0, sizeof(stroke));
    stroke.width = 1.0;
    stroke.miterLimit = PAINT_MITER_LIMIT;
    Raster_Stroke(&line, &stroke, &outline);
    paintColourSource(rgb, &ink);
    status = Raster_Fill(&tile, &outline, 0, 0, &ink, 1.0, arena);

    if (status != DC_OK)
        return status;

    source->kind = RASTER_SOURCE_TILE;
    source->tile = tile.pixels;
    source->tileWidth = PAINT_HATCH;
    source->tileHeight = PAINT_HATCH;
    return DC_OK;
}

/* A path's fill: a hatch, a glow fading from the middle of its path's box to nothing at
   its edge, or its colour. 0 when it is filled with nothing. */
static int paintFill(const PoseOp *op, const double m[6], const PaintTheme *theme, Arena *arena,
                     RasterSource *source, DcStatus *status)
{
    uint32_t rgb;
    double box[4];
    double r;

    if (op->style.fillKind == GRPH_FILL_NONE || !PaintColour_Of(&op->style.fill, theme, &rgb))
        return 0;

    paintColourSource(rgb, source);

    if (op->style.fillKind != GRPH_FILL_HATCHED && op->style.fillKind != GRPH_FILL_GLOW)
        return 1;

    if (!Raster_Invert(m, source->inverse))
        return 0;

    if (op->style.fillKind == GRPH_FILL_HATCHED)
    {
        *status = paintHatch(rgb, arena, source);
        return *status == DC_OK;
    }

    if (!PaintBox_Of(s_identity, op->segments, op->segmentCount, 0.0, box))
        return 0;

    r = box[2] - box[0];

    if (box[3] - box[1] > r)
        r = box[3] - box[1];

    r /= 2.0;

    if (!(r >= 1.0))
        r = 1.0;

    source->kind = RASTER_SOURCE_RADIAL;
    source->cx = (box[0] + box[2]) / 2.0;
    source->cy = (box[1] + box[3]) / 2.0;
    source->radius = r;
    source->stopCount = 3;
    PaintColour_Rgba(rgb, 1.0, source->stops[0].rgba);
    source->stops[1].offset = PAINT_GLOW_MIDDLE;
    PaintColour_Rgba(rgb, PAINT_GLOW_ALPHA, source->stops[1].rgba);
    source->stops[2].offset = 1.0;
    PaintColour_Rgba(rgb, 0.0, source->stops[2].rgba);
    return 1;
}

/* A dash array drawing pattern along shown of a path's length and nothing after: a dashed
   swing still dashed while its trim grows. Solid past 1000 dashes. */
static uint32_t paintTrimmed(const double *pattern, double shown, double length, double *out)
{
    double period = 0.0;
    double at = 0.0;
    uint32_t count = 0;

    if (pattern)
        period = pattern[0] + pattern[1];

    if (!pattern || period <= 0.0 || shown / period > PAINT_DASHES_MAX)
    {
        out[0] = shown;
        out[1] = length * 2.0;
        return 2;
    }

    while (at + period < shown)
    {
        out[count] = pattern[0];
        out[count + 1u] = pattern[1];
        count += 2u;
        at += period;
    }

    out[count] = pattern[0];

    if (shown - at < pattern[0])
        out[count] = shown - at;

    out[count + 1u] = length * 2.0;
    return count + 2u;
}

static RasterCap paintCap(uint8_t cap)
{
    if (cap == GRPH_CAP_ROUND)
        return RASTER_CAP_ROUND;

    if (cap == GRPH_CAP_SQUARE)
        return RASTER_CAP_SQUARE;

    return RASTER_CAP_BUTT;
}

static RasterJoin paintJoin(uint8_t join)
{
    if (join == GRPH_JOIN_ROUND)
        return RASTER_JOIN_ROUND;

    if (join == GRPH_JOIN_BEVEL)
        return RASTER_JOIN_BEVEL;

    return RASTER_JOIN_MITER;
}

/* A path's stroke as a canvas strokes it: 0 when it draws none, or when its room is not
   there, *status then DC_ERR_NO_SPACE. */
static int paintStroke(const PoseOp *op, const double m[6], const PaintTheme *theme, Arena *arena,
                       RasterStroke *stroke, double *pattern, uint32_t *rgb, DcStatus *status)
{
    double scale = m[0] * m[3] - m[1] * m[2];
    double length;
    double *dashes;
    int patterned = op->style.line == GRPH_LINE_DASHED || op->style.line == GRPH_LINE_DOTTED;

    if (op->style.line == GRPH_LINE_NONE || !PaintColour_Of(&op->style.stroke, theme, rgb))
        return 0;

    if (scale < 0.0)
        scale = -scale;

    scale = Pl_Sqrt(scale);

    if (!(scale > 0.0))
        scale = 1.0;

    Dc_memset(stroke, 0, sizeof(*stroke));
    stroke->width = op->style.width;

    if (!(op->style.width > 0.0))
        stroke->width = theme->hairline / scale;

    stroke->cap = paintCap(op->style.cap);
    stroke->join = paintJoin(op->style.join);
    stroke->miterLimit = PAINT_MITER_LIMIT;
    pattern[0] = stroke->width * 4.0;
    pattern[1] = stroke->width * 3.0;

    if (op->style.line == GRPH_LINE_DOTTED)
    {
        pattern[0] = 0.0;
        pattern[1] = stroke->width * 2.0;
        stroke->cap = RASTER_CAP_ROUND;
    }

    if (op->trim[0] > 0.0 || op->trim[1] < 1.0)
    {
        if (op->trim[1] <= op->trim[0])
            return 0;

        length = Pose_LengthOf(op->segments, op->segmentCount, op->closed);
        dashes = Arena_Alloc(arena, (2u * (uint32_t)PAINT_DASHES_MAX + 4u) * (uint32_t)sizeof(double), sizeof(double));

        if (!dashes)
        {
            *status = DC_ERR_NO_SPACE;
            return 0;
        }

        if (patterned)
            stroke->dashCount = paintTrimmed(pattern, (op->trim[1] - op->trim[0]) * length, length, dashes);
        else
            stroke->dashCount = paintTrimmed(0, (op->trim[1] - op->trim[0]) * length, length, dashes);

        stroke->dashes = dashes;
        stroke->dashOffset = -op->trim[0] * length;
    }
    else if (patterned)
    {
        stroke->dashes = pattern;
        stroke->dashCount = 2;
    }

    return 1;
}

static DcStatus paintPath(RasterCanvas *canvas, const PoseOp *op, const double m[6], const PaintTheme *theme,
                          const RasterLine *const *clips, double alpha, Arena *arena)
{
    RasterSource source;
    RasterStroke stroke;
    RasterLine line;
    RasterLine outline;
    DcStatus status = DC_OK;
    double pattern[2];
    uint32_t rgb = 0;
    int filled;
    int stroked;

    Raster_LineInit(&line, arena, paintTolerance(m));
    Raster_LineInit(&outline, arena, paintTolerance(m));
    paintPathOf(&line, op->segments, op->segmentCount, op->closed);
    filled = paintFill(op, m, theme, arena, &source, &status);

    if (status != DC_OK)
        return status;

    stroked = paintStroke(op, m, theme, arena, &stroke, pattern, &rgb, &status);

    if (status != DC_OK)
        return status;

    if (stroked)
        Raster_Stroke(&line, &stroke, &outline);

    if (line.status != DC_OK || outline.status != DC_OK)
        return DC_ERR_NO_SPACE;

    Raster_LineTransform(&line, m);
    Raster_LineTransform(&outline, m);

    if (filled)
        status = Raster_Fill(canvas, &line, clips, op->clipCount, &source, alpha, arena);

    if (status == DC_OK && stroked)
    {
        paintColourSource(rgb, &source);
        status = Raster_Fill(canvas, &outline, clips, op->clipCount, &source, alpha, arena);
    }

    return status;
}

/* A line of a label, its glyphs' outlines from x0 along its baseline. */
static void paintGlyphs(RasterLine *line, const FontFace *face, DcStr text, double x0, double baseline, double size)
{
    const FontGlyph *glyph;
    const int16_t *p;
    double k = size / face->unitsPerEm;
    double pen = x0;
    uint32_t at = 0;
    uint32_t index;
    uint32_t previous = 0;
    uint32_t o;
    int started = 0;

    while (at < text.length)
    {
        index = Font_Glyph(face, Font_Canvas(Font_Next(text, &at)));

        if (started)
            pen += Font_Kern(face, previous, index) * k;

        glyph = &face->glyphs[index];
        p = &face->points[glyph->firstPoint];

        for (o = 0; o < glyph->opCount; o++)
        {
            if (face->ops[glyph->firstOp + o] == FONT_OP_MOVE)
            {
                Raster_LineMove(line, pen + p[0] * k, baseline - p[1] * k);
                p += 2;
            }
            else if (face->ops[glyph->firstOp + o] == FONT_OP_LINE)
            {
                Raster_LineTo(line, pen + p[0] * k, baseline - p[1] * k);
                p += 2;
            }
            else
            {
                Raster_LineQuad(line, pen + p[0] * k, baseline - p[1] * k, pen + p[2] * k, baseline - p[3] * k);
                p += 4;
            }
        }

        pen += glyph->advance * k;
        previous = index;
        started = 1;
    }
}

/* A line of a label drawn, aligned to its anchor. */
static void paintRow(RasterLine *line, const PoseOp *op, const FontFace *face, DcStr row, uint32_t index)
{
    double width = Font_Width(face, row, op->size);
    double x0 = op->x;

    if (op->align == GRPH_ALIGN_CENTRE)
        x0 = op->x - width / 2.0;
    else if (op->align == GRPH_ALIGN_RIGHT)
        x0 = op->x - width;

    paintGlyphs(line, face, row, x0, op->y + index * op->size * PAINT_LINE_HEIGHT + Font_TopToBaseline(face, op->size),
                op->size);
}

uint32_t PaintLabel_LinesMax(DcStr text)
{
    uint32_t count = 1;
    uint32_t i;

    for (i = 0; i < text.length; i++)
    {
        if (text.text[i] == ' ' || text.text[i] == '\n')
            count++;
    }

    return count;
}

/* A paragraph's lines broken between words where the next word would pass max width: each
   line grown by what follows its end, its kerning across the join, so in linear time. */
static uint32_t paintParagraph(const FontFace *face, DcStr paragraph, double size, double maxWidth, DcStr *lines)
{
    uint32_t start = 0;
    uint32_t end = 0;
    uint32_t word = 0;
    uint32_t first;
    uint32_t last;
    uint32_t lineLast = 0;
    uint32_t count = 0;
    uint32_t i;
    int32_t units = 0;
    int32_t joined;
    int isEmpty = 1;

    for (i = 0; i <= paragraph.length; i++)
    {
        if (i < paragraph.length && paragraph.text[i] != ' ')
            continue;

        if (!isEmpty)
        {
            joined = Font_Units(face, DcStr_Make(paragraph.text + end, i - end), &first, &last);
            joined += units + Font_Kern(face, lineLast, first);

            if (joined * size / face->unitsPerEm <= maxWidth)
            {
                end = i;
                units = joined;
                lineLast = last;
                word = i + 1u;
                continue;
            }

            lines[count] = DcStr_Make(paragraph.text + start, end - start);
            count++;
        }

        start = word;
        end = i;
        units = Font_Units(face, DcStr_Make(paragraph.text + start, end - start), &first, &lineLast);
        isEmpty = end == start;
        word = i + 1u;
    }

    lines[count] = DcStr_Make(paragraph.text + start, end - start);
    return count + 1u;
}

uint32_t PaintLabel_Lines(const FontFace *face, DcStr text, double size, double maxWidth, DcStr *lines)
{
    DcStr paragraph;
    uint32_t from = 0;
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i <= text.length; i++)
    {
        if (i < text.length && text.text[i] != '\n')
            continue;

        paragraph = DcStr_Make(text.text + from, i - from);
        from = i + 1u;

        if (maxWidth > 0.0)
        {
            count += paintParagraph(face, paragraph, size, maxWidth, lines + count);
        }
        else
        {
            lines[count] = paragraph;
            count++;
        }
    }

    return count;
}

static DcStatus paintText(RasterCanvas *canvas, const PoseOp *op, const double m[6], const PaintTheme *theme,
                          const RasterLine *const *clips, double alpha, Arena *arena)
{
    const FontFace *face;
    PoseColour colour;
    RasterSource source;
    RasterLine line;
    DcStr *lines;
    uint32_t rgb;
    uint32_t count;
    uint32_t i;
    double weight = op->weight;

    if (!(weight > 0.0))
        weight = PAINT_WEIGHT;

    face = Font_ForWeight(weight);
    lines = Arena_Alloc(arena, PaintLabel_LinesMax(op->text) * (uint32_t)sizeof(DcStr), sizeof(void *));

    if (!lines)
        return DC_ERR_NO_SPACE;

    Dc_memset(&colour, 0, sizeof(colour));
    colour.kind = POSE_COLOUR_INDEX;
    colour.index = op->colour;
    PaintColour_Of(&colour, theme, &rgb);
    Raster_LineInit(&line, arena, paintTolerance(m));
    count = PaintLabel_Lines(face, op->text, op->size, op->maxWidth, lines);

    for (i = 0; i < count; i++)
        paintRow(&line, op, face, lines[i], i);

    if (line.status != DC_OK)
        return line.status;

    Raster_LineTransform(&line, m);
    paintColourSource(rgb, &source);
    return Raster_Fill(canvas, &line, clips, op->clipCount, &source, alpha, arena);
}

DcStatus Paint_Ops(RasterCanvas *canvas, const PoseOps *ops, const double view[6], const PaintTheme *theme,
                   Arena *arena)
{
    const RasterLine **clips;
    RasterLine *clipLines;
    const PoseOp *op;
    ArenaMark mark;
    DcStatus status = DC_OK;
    double m[6];
    double alpha;
    uint32_t i;
    uint32_t c;

    for (i = 0; i < ops->count && status == DC_OK; i++)
    {
        op = &ops->ops[i];

        if (!(op->opacity > 0.0))
            continue;

        mark = Arena_Mark(arena);
        clips = Arena_Alloc(arena, (op->clipCount + 1u) * (uint32_t)sizeof(RasterLine *), sizeof(void *));
        clipLines = Arena_Alloc(arena, (op->clipCount + 1u) * (uint32_t)sizeof(RasterLine), sizeof(double));

        if (!clips || !clipLines)
        {
            Arena_Rewind(arena, mark);
            return DC_ERR_NO_SPACE;
        }

        for (c = 0; c < op->clipCount; c++)
        {
            PaintMatrix_Multiply(view, op->clips[c].matrix, m);
            Raster_LineInit(&clipLines[c], arena, paintTolerance(m));
            paintPathOf(&clipLines[c], op->clips[c].segments, op->clips[c].segmentCount, 1);
            Raster_LineTransform(&clipLines[c], m);
            clips[c] = &clipLines[c];
        }

        PaintMatrix_Multiply(view, op->matrix, m);
        alpha = op->opacity;

        if (alpha > 1.0)
            alpha = 1.0;

        if (op->kind == POSE_OP_PATH)
            status = paintPath(canvas, op, m, theme, clips, alpha, arena);
        else
            status = paintText(canvas, op, m, theme, clips, alpha, arena);

        Arena_Rewind(arena, mark);
    }

    return status;
}
