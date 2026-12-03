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
#include "font.h"
#include "pl.h"
#include "paint_inner.h"

#define PAINT_ARC_STEP (PAINT_PI / 32.0)
#define PAINT_GUESSED_LETTER 0.6    /* a letter's width guessed, of its size */
#define PAINT_LINE_HEIGHT 1.25

void PaintMatrix_Multiply(const double m[6], const double n[6], double out[6])
{
    double r[6];

    r[0] = m[0] * n[0] + m[2] * n[1];
    r[1] = m[1] * n[0] + m[3] * n[1];
    r[2] = m[0] * n[2] + m[2] * n[3];
    r[3] = m[1] * n[2] + m[3] * n[3];
    r[4] = m[0] * n[4] + m[2] * n[5] + m[4];
    r[5] = m[1] * n[4] + m[3] * n[5] + m[5];
    Dc_memcpy(out, r, sizeof(r));
}

double PaintMatrix_Stretch(const double m[6])
{
    double t = m[0] * m[0] + m[1] * m[1] + m[2] * m[2] + m[3] * m[3];
    double d = m[0] * m[3] - m[1] * m[2];
    double root = t * t - 4.0 * d * d;

    if (root < 0.0)
        root = 0.0;

    return Pl_Sqrt((t + Pl_Sqrt(root)) / 2.0);
}

typedef struct PaintBox
{
    double box[4];
    int any;
} PaintBox;

static void paintAdd(PaintBox *b, const double m[6], double x, double y)
{
    double px = m[0] * x + m[2] * y + m[4];
    double py = m[1] * x + m[3] * y + m[5];

    if (!b->any)
    {
        b->box[0] = px;
        b->box[1] = py;
        b->box[2] = px;
        b->box[3] = py;
        b->any = 1;
        return;
    }

    if (px < b->box[0])
        b->box[0] = px;

    if (py < b->box[1])
        b->box[1] = py;

    if (px > b->box[2])
        b->box[2] = px;

    if (py > b->box[3])
        b->box[3] = py;
}

/* An arc's box made of its ends and 16 steps a quarter between them, placed one by one, so
   it holds under any turn or skew of its frame. */
static void paintArc(PaintBox *b, const double m[6], const PoseSegment *s, double pad)
{
    double to = s->a1;
    double steps;
    double a;
    double inner = s->r - pad;
    uint32_t count;
    uint32_t i;

    if (s->clockwise && to < s->a0)
        to += 2.0 * PAINT_PI;

    if (!s->clockwise && to > s->a0)
        to -= 2.0 * PAINT_PI;

    steps = to - s->a0;

    if (steps < 0.0)
        steps = -steps;

    steps = Pl_Ceil(steps / PAINT_ARC_STEP);

    if (!(steps >= 1.0))
        steps = 1.0;

    count = (uint32_t)steps;

    if (inner < 0.0)
        inner = 0.0;

    for (i = 0; i <= count; i++)
    {
        a = s->a0 + (to - s->a0) * ((double)i / count);
        paintAdd(b, m, s->cx + (s->r + pad) * Pl_Cos(a), s->cy + (s->r + pad) * Pl_Sin(a));
        paintAdd(b, m, s->cx + inner * Pl_Cos(a), s->cy + inner * Pl_Sin(a));
    }
}

int PaintBox_Of(const double m[6], const PoseSegment *segments, uint32_t count, double pad, double box[4])
{
    PaintBox b;
    uint32_t i;

    b.any = 0;

    for (i = 0; i < count; i++)
    {
        if (segments[i].kind == POSE_SEGMENT_ARC)
        {
            paintArc(&b, m, &segments[i], pad);
            continue;
        }

        paintAdd(&b, m, segments[i].x - pad, segments[i].y - pad);
        paintAdd(&b, m, segments[i].x + pad, segments[i].y + pad);

        if (segments[i].kind == POSE_SEGMENT_CUBIC)
        {
            paintAdd(&b, m, segments[i].x1, segments[i].y1);
            paintAdd(&b, m, segments[i].x2, segments[i].y2);
        }
    }

    if (b.any)
        Dc_memcpy(box, b.box, sizeof(b.box));

    return b.any;
}

/* A text's length as JavaScript counts it: in UTF-16 code units. */
static uint32_t paintUtf16Length(DcStr text)
{
    uint32_t at = 0;
    uint32_t length = 0;

    while (at < text.length)
    {
        if (Font_Next(text, &at) >= 0x10000u)
            length++;

        length++;
    }

    return length;
}

/* An op's box, of a label's guessed width, within its clips: 0 for none. */
static int paintOpBox(const PoseOp *op, double box[4])
{
    PoseSegment corners[2];
    double clip[4];
    double w;
    double x0;
    uint32_t c;
    int any;

    if (op->kind == POSE_OP_TEXT)
    {
        w = paintUtf16Length(op->text) * op->size * PAINT_GUESSED_LETTER;

        if (op->maxWidth > 0.0)
            w = op->maxWidth;

        x0 = op->x;

        if (op->align == GRPH_ALIGN_CENTRE)
            x0 = op->x - w / 2.0;
        else if (op->align == GRPH_ALIGN_RIGHT)
            x0 = op->x - w;

        Dc_memset(corners, 0, sizeof(corners));
        corners[0].kind = POSE_SEGMENT_MOVE;
        corners[0].x = x0;
        corners[0].y = op->y;
        corners[1].kind = POSE_SEGMENT_LINE;
        corners[1].x = x0 + w;
        corners[1].y = op->y + op->size * PAINT_LINE_HEIGHT;
        any = PaintBox_Of(op->matrix, corners, 2, 0.0, box);
    }
    else
    {
        any = PaintBox_Of(op->matrix, op->segments, op->segmentCount, op->style.width / 2.0, box);
    }

    for (c = 0; c < op->clipCount && any; c++)
    {
        if (!PaintBox_Of(op->clips[c].matrix, op->clips[c].segments, op->clips[c].segmentCount, 0.0, clip))
            continue;

        if (clip[0] > box[0])
            box[0] = clip[0];

        if (clip[1] > box[1])
            box[1] = clip[1];

        if (clip[2] < box[2])
            box[2] = clip[2];

        if (clip[3] < box[3])
            box[3] = clip[3];
    }

    return any && box[0] <= box[2] && box[1] <= box[3];
}

int Paint_Bounds(const PoseOps *ops, double box[4])
{
    double b[4];
    uint32_t i;
    int any = 0;

    for (i = 0; i < ops->count; i++)
    {
        if (!paintOpBox(&ops->ops[i], b))
            continue;

        if (!any)
        {
            Dc_memcpy(box, b, sizeof(b));
            any = 1;
            continue;
        }

        if (b[0] < box[0])
            box[0] = b[0];

        if (b[1] < box[1])
            box[1] = b[1];

        if (b[2] > box[2])
            box[2] = b[2];

        if (b[3] > box[3])
            box[3] = b[3];
    }

    return any;
}

void Paint_Fit(const double box[4], double width, double height, double pad, double view[6])
{
    double bw = box[2] - box[0];
    double bh = box[3] - box[1];
    double s;

    if (!(bw > 1.0))
        bw = 1.0;

    if (!(bh > 1.0))
        bh = 1.0;

    s = (width - 2.0 * pad) / bw;

    if ((height - 2.0 * pad) / bh < s)
        s = (height - 2.0 * pad) / bh;

    view[0] = s;
    view[1] = 0.0;
    view[2] = 0.0;
    view[3] = s;
    view[4] = (width - bw * s) / 2.0 - box[0] * s;
    view[5] = (height - bh * s) / 2.0 - box[1] * s;
}
