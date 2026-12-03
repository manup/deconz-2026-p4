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
#include "pose_inner.h"

#define POSE_DOCS_MAX (LIBRARY_DOCS_MAX + 1u)
#define POSE_CHAIN_TEXT_MAX (POSE_NESTING_MAX * 11u)    /* ids of 10 digits and their slashes */
#define POSE_OPS_FIRST 64u
#define POSE_CUBIC_CHORDS 32u

/* What a member is drawn in: its frame, its opacity, the clips around it and the groups
   of its file it is inside. */
typedef struct PoseFrame
{
    double matrix[6];
    double opacity;
    const PoseClip *clips;
    uint32_t clipCount;
    const uint32_t *groups;
    uint32_t groupCount;
} PoseFrame;

/* A walk: the instances it is inside, the symbols and files entered and the groups being
   visited, not to be entered again inside themselves. */
typedef struct PoseWalk
{
    const PoseRequest *request;
    Arena *arena;
    PoseOps *ops;
    PoseIndex indexes[POSE_DOCS_MAX];
    uint32_t indexCount;
    uint32_t chain[POSE_NESTING_MAX + 1u];
    uint32_t chainLength;
    const void *entered[POSE_NESTING_MAX + 1u];
    uint32_t enteredCount;
    const void *visiting[POSE_NESTING_MAX + 1u];
    uint32_t visitingCount;
    uint32_t depth;
    uint32_t walked;
    DcStatus status;
} PoseWalk;

static void poseMultiply(const double m[6], const double n[6], double out[6])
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

/* A frame placed at (x, y), turned by degrees clockwise, scaled. */
static void poseFrameAt(double x, double y, double degrees, double sx, double sy, double out[6])
{
    double r = (degrees * POSE_PI) / 180.0;
    double cosine = Pl_Cos(r);
    double sine = Pl_Sin(r);

    out[0] = cosine * sx;
    out[1] = sine * sx;
    out[2] = -sine * sy;
    out[3] = cosine * sy;
    out[4] = x;
    out[5] = y;
}

static int poseHas(const void *const *list, uint32_t count, const void *item)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (list[i] == item)
            return 1;
    }

    return 0;
}

static void *poseAlloc(PoseWalk *walk, uint32_t count, uint32_t size)
{
    void *out;

    if (count == 0)
        return 0;

    if (count > 0xFFFFFFFFu / size)
    {
        walk->status = DC_ERR_NO_SPACE;
        return 0;
    }

    out = Arena_Alloc(walk->arena, count * size, sizeof(double));

    if (!out)
        walk->status = DC_ERR_NO_SPACE;

    return out;
}

static const PoseIndex *poseIndexOf(PoseWalk *walk, const GrphDoc *doc)
{
    uint32_t i;

    for (i = 0; i < walk->indexCount; i++)
    {
        if (walk->indexes[i].doc == doc)
            return &walk->indexes[i];
    }

    if (walk->indexCount == POSE_DOCS_MAX || PoseIndex_Build(doc, walk->arena, &walk->indexes[i]) != DC_OK)
    {
        walk->status = DC_ERR_NO_SPACE;
        return 0;
    }

    walk->indexCount++;
    return &walk->indexes[i];
}

static int poseLookup(const PoseValues *values, uint32_t id, uint16_t property, PoseValue *value)
{
    uint32_t i;

    for (i = 0; i < values->count; i++)
    {
        if (values->sets[i].object == id && values->sets[i].property == property)
        {
            *value = values->sets[i].value;
            return 1;
        }
    }

    return 0;
}

static double poseNumberOf(const PoseValues *values, uint32_t id, uint16_t property, double fallback)
{
    PoseValue value;

    if (!poseLookup(values, id, property, &value))
        return fallback;

    return PoseValue_Number(value);
}

/* The record of an id a value names: none for a value no id is. */
static uint32_t poseFindValue(const PoseIds *ids, double id)
{
    if (!(id >= 0.0 && id <= 4294967295.0) || Pl_Floor(id) != id)
        return POSE_NONE;

    return PoseIndex_Find(ids, (uint32_t)id);
}

static int posePointAt(const PoseIndex *index, const PoseValues *values, uint32_t id, double at[2])
{
    const GrphPoint *points = index->doc->chunks[GRPH_PNTS].records;
    uint32_t record = PoseIndex_Find(&index->points, id);

    if (record == POSE_NONE)
        return 0;

    at[0] = poseNumberOf(values, id, GRPH_PROPERTY_X, points[record].x);
    at[1] = poseNumberOf(values, id, GRPH_PROPERTY_Y, points[record].y);
    return 1;
}

/* A path's segments in its frame, an arc's radius from where it starts, a whole circle
   back to there. A segment whose point is missing ends the path where it is. */
static void poseSegmentsOf(PoseWalk *walk, const PoseIndex *index, const GrphPath *path, const PoseValues *values,
                           const PoseSegment **segments, uint32_t *count)
{
    const GrphSegment *run;
    const void *records;
    PoseSegment *out;
    double here[2];
    double p1[2];
    double p2[2];
    double p3[2];
    uint32_t runCount = PoseIndex_Run(index->doc, GRPH_SEGS, path->first, path->count, &records);
    uint32_t n = 1;
    uint32_t i;

    run = records;
    *segments = 0;
    *count = 0;

    if (!posePointAt(index, values, path->start, here))
        return;

    out = poseAlloc(walk, runCount + 1u, (uint32_t)sizeof(PoseSegment));

    if (!out)
        return;

    Dc_memset(out, 0, (runCount + 1u) * (uint32_t)sizeof(PoseSegment));
    out[0].kind = POSE_SEGMENT_MOVE;
    out[0].x = here[0];
    out[0].y = here[1];

    for (i = 0; i < runCount; i++)
    {
        if (!posePointAt(index, values, run[i].p1, p1))
            break;

        if (run[i].kind == GRPH_SEGMENT_LINE || run[i].kind == GRPH_SEGMENT_MOVE)
        {
            out[n].kind = POSE_SEGMENT_LINE;

            if (run[i].kind == GRPH_SEGMENT_MOVE)
                out[n].kind = POSE_SEGMENT_MOVE;

            out[n].x = p1[0];
            out[n].y = p1[1];
            here[0] = p1[0];
            here[1] = p1[1];
            n++;
        }
        else if (run[i].kind == GRPH_SEGMENT_ARC)
        {
            if (!posePointAt(index, values, run[i].p2, p2))
                break;

            out[n].kind = POSE_SEGMENT_ARC;
            out[n].clockwise = (run[i].flags & GRPH_ARC_CLOCKWISE) != 0;
            out[n].cx = p2[0];
            out[n].cy = p2[1];
            out[n].r = Pl_Hypot(here[0] - p2[0], here[1] - p2[1]);
            out[n].a0 = Pl_Atan2(here[1] - p2[1], here[0] - p2[0]);
            out[n].a1 = Pl_Atan2(p1[1] - p2[1], p1[0] - p2[0]);
            out[n].x = p1[0];
            out[n].y = p1[1];

            if (run[i].flags & GRPH_ARC_CIRCLE)
            {
                out[n].a1 = out[n].a0 - 2.0 * POSE_PI;

                if (out[n].clockwise)
                    out[n].a1 = out[n].a0 + 2.0 * POSE_PI;
            }
            else
            {
                here[0] = p1[0];
                here[1] = p1[1];
            }

            n++;
        }
        else if (run[i].kind == GRPH_SEGMENT_CUBIC)
        {
            if (!posePointAt(index, values, run[i].p2, p2) || !posePointAt(index, values, run[i].p3, p3))
                break;

            out[n].kind = POSE_SEGMENT_CUBIC;
            out[n].x1 = p1[0];
            out[n].y1 = p1[1];
            out[n].x2 = p2[0];
            out[n].y2 = p2[1];
            out[n].x = p3[0];
            out[n].y = p3[1];
            here[0] = p3[0];
            here[1] = p3[1];
            n++;
        }
    }

    *segments = out;
    *count = n;
}

static PoseOp *posePush(PoseWalk *walk, const PoseFrame *frame, PoseOpKind kind, uint32_t id)
{
    PoseOps *ops = walk->ops;
    PoseOp *grown;
    PoseOp *op;
    uint32_t cap = POSE_OPS_FIRST;

    if (ops->count == ops->cap)
    {
        if (ops->cap > 0)
            cap = ops->cap * 2u;

        grown = poseAlloc(walk, cap, (uint32_t)sizeof(PoseOp));

        if (!grown)
            return 0;

        if (ops->count > 0)
            Dc_memcpy(grown, ops->ops, ops->count * (uint32_t)sizeof(PoseOp));

        ops->ops = grown;
        ops->cap = cap;
    }

    op = &ops->ops[ops->count];
    Dc_memset(op, 0, sizeof(*op));
    op->kind = kind;
    op->id = id;
    op->groups = frame->groups;
    op->groupCount = frame->groupCount;
    Dc_memcpy(op->matrix, frame->matrix, sizeof(op->matrix));
    op->opacity = frame->opacity;
    op->clips = frame->clips;
    op->clipCount = frame->clipCount;
    op->instanceCount = walk->chainLength;
    op->instance = poseAlloc(walk, walk->chainLength, (uint32_t)sizeof(uint32_t));

    if (walk->status != DC_OK)
        return 0;

    if (walk->chainLength > 0)
        Dc_memcpy((uint32_t *)op->instance, walk->chain, walk->chainLength * (uint32_t)sizeof(uint32_t));

    ops->count++;
    return op;
}

static void poseColourOf(PoseValue value, PoseColour *colour)
{
    Dc_memset(colour, 0, sizeof(*colour));

    if (value.kind == POSE_VALUE_XY || value.kind == POSE_VALUE_CT || value.kind == POSE_VALUE_HS)
    {
        colour->kind = POSE_COLOUR_NO_RGB;

        if (Pose_LightColour(value, colour->rgb))
            colour->kind = POSE_COLOUR_RGB;

        return;
    }

    colour->kind = POSE_COLOUR_INDEX;
    colour->index = PoseValue_Number(value);
}

static uint8_t poseEnum(uint8_t value, uint8_t last, uint8_t fallback)
{
    if (value > last)
        return fallback;

    return value;
}

static void poseStyleOf(const GrphStyle *style, const PoseValues *values, PoseStyle *out)
{
    PoseValue value;

    out->width = poseNumberOf(values, style->id, GRPH_PROPERTY_WIDTH, style->width);
    out->fillKind = poseEnum(style->fillKind, GRPH_FILL_GLOW, GRPH_FILL_NONE);
    out->line = poseEnum(style->line, GRPH_LINE_NONE, GRPH_LINE_SOLID);
    out->cap = poseEnum(style->cap, GRPH_CAP_SQUARE, GRPH_CAP_BUTT);
    out->join = poseEnum(style->join, GRPH_JOIN_BEVEL, GRPH_JOIN_MITER);

    if (!poseLookup(values, style->id, GRPH_PROPERTY_STROKE, &value))
        value = PoseValue_Of(style->stroke);

    poseColourOf(value, &out->stroke);

    if (out->fillKind == GRPH_FILL_RAMP)
    {
        Dc_memset(&out->fill, 0, sizeof(out->fill));
        out->fill.kind = POSE_COLOUR_RAMP;
        out->fill.index = style->fill;
        out->fill.place = poseNumberOf(values, style->id, GRPH_PROPERTY_PLACE, 0.0) / 1000.0;
        return;
    }

    if (!poseLookup(values, style->id, GRPH_PROPERTY_FILL, &value))
        value = PoseValue_Of(style->fill);

    poseColourOf(value, &out->fill);
}

static void poseGroup(PoseWalk *walk, const PoseIndex *index, uint32_t group, const PoseValues *values,
                      const PoseFrame *frame, PoseRunner *runner);
static void poseInstance(PoseWalk *walk, const PoseIndex *index, const GrphInstance *instance,
                         const PoseValues *values, const PoseFrame *frame);

/* A group entered: its frame in its parent's, its opacity, its clip in the frame it is
   placed in, so one room's outline clips every lamp's glow wherever the lamp's own origin
   is. */
static void poseEnterGroup(PoseWalk *walk, const PoseIndex *index, const GrphGroup *group, const PoseValues *values,
                           const PoseFrame *frame, PoseRunner *runner)
{
    const GrphPath *paths = index->doc->chunks[GRPH_PATH].records;
    double origin[2] = { 0.0, 0.0 };
    double local[6];
    PoseFrame child = *frame;
    PoseClip *clips;
    uint32_t *groups;
    uint32_t clip = POSE_NONE;

    if (group->origin != 0 && !posePointAt(index, values, group->origin, origin))
    {
        origin[0] = 0.0;
        origin[1] = 0.0;
    }

    poseFrameAt(origin[0], origin[1], poseNumberOf(values, group->id, GRPH_PROPERTY_ROTATION, group->rotation) / 1000.0,
                poseNumberOf(values, group->id, GRPH_PROPERTY_SCALE_X, group->scaleX) / 1000.0,
                poseNumberOf(values, group->id, GRPH_PROPERTY_SCALE_Y, group->scaleY) / 1000.0, local);
    poseMultiply(frame->matrix, local, child.matrix);
    child.opacity = frame->opacity * poseNumberOf(values, group->id, GRPH_PROPERTY_OPACITY, group->opacity) / 1000.0;

    if (group->clip != 0)
        clip = PoseIndex_Find(&index->paths, group->clip);

    if (clip != POSE_NONE)
    {
        clips = poseAlloc(walk, frame->clipCount + 1u, (uint32_t)sizeof(PoseClip));

        if (!clips)
            return;

        if (frame->clipCount > 0)
            Dc_memcpy(clips, frame->clips, frame->clipCount * (uint32_t)sizeof(PoseClip));

        Dc_memcpy(clips[frame->clipCount].matrix, frame->matrix, sizeof(clips[frame->clipCount].matrix));
        poseSegmentsOf(walk, index, &paths[clip], values, &clips[frame->clipCount].segments,
                       &clips[frame->clipCount].segmentCount);
        child.clips = clips;
        child.clipCount = frame->clipCount + 1u;
    }

    groups = poseAlloc(walk, frame->groupCount + 1u, (uint32_t)sizeof(uint32_t));

    if (!groups)
        return;

    if (frame->groupCount > 0)
        Dc_memcpy(groups, frame->groups, frame->groupCount * (uint32_t)sizeof(uint32_t));

    groups[frame->groupCount] = group->id;
    child.groups = groups;
    child.groupCount = frame->groupCount + 1u;

    walk->visiting[walk->visitingCount] = group;
    walk->visitingCount++;
    walk->depth++;
    poseGroup(walk, index, group->id, values, &child, runner);
    walk->depth--;
    walk->visitingCount--;
}

static void posePath(PoseWalk *walk, const PoseIndex *index, const GrphPath *path, const PoseValues *values,
                     const PoseFrame *frame)
{
    const GrphStyle *styles = index->doc->chunks[GRPH_STYL].records;
    uint32_t style = poseFindValue(&index->styles, poseNumberOf(values, path->id, GRPH_PROPERTY_STYLE, path->style));
    PoseOp *op;

    if (style == POSE_NONE)
        return;

    op = posePush(walk, frame, POSE_OP_PATH, path->id);

    if (!op)
        return;

    op->closed = (path->flags & GRPH_PATH_CLOSED) != 0;
    poseSegmentsOf(walk, index, path, values, &op->segments, &op->segmentCount);
    poseStyleOf(&styles[style], values, &op->style);
    op->trim[0] = poseNumberOf(values, path->id, GRPH_PROPERTY_TRIM_START, 0.0) / 1000.0;
    op->trim[1] = poseNumberOf(values, path->id, GRPH_PROPERTY_TRIM_END, 1000.0) / 1000.0;
}

static void poseLabel(PoseWalk *walk, const PoseIndex *index, const GrphLabel *label, const PoseValues *values,
                      const PoseFrame *frame, const PoseRunner *runner)
{
    const GrphTextStyle *styles = index->doc->chunks[GRPH_TSTY].records;
    const GrphTextStyle *style;
    uint32_t record = poseFindValue(&index->textStyles,
                                    poseNumberOf(values, label->id, GRPH_PROPERTY_TEXT_STYLE, label->style));
    PoseValue value;
    double anchor[2];
    int hasValue = 0;
    PoseOp *op;

    if (record == POSE_NONE || !posePointAt(index, values, label->anchor, anchor))
        return;

    style = &styles[record];
    value = PoseValue_Of(0.0);

    if (runner && label->input != 0 && PoseRunner_Input(runner, label->input, &value))
        hasValue = value.kind != POSE_VALUE_NONE;

    op = posePush(walk, frame, POSE_OP_TEXT, label->id);

    if (!op)
        return;

    op->x = anchor[0];
    op->y = anchor[1];
    op->size = style->size;
    op->colour = style->colour;
    op->weight = 400.0;

    if (style->weight != 0)
        op->weight = style->weight * 100.0;

    op->align = poseEnum(style->align, GRPH_ALIGN_RIGHT, GRPH_ALIGN_LEFT);
    op->maxWidth = label->maxWidth;

    if (PoseLabel_Text(index->doc, label, hasValue, PoseValue_Number(value), walk->arena, &op->text) != DC_OK)
        walk->status = DC_ERR_NO_SPACE;
}

static uint32_t poseMemberId(const GrphDoc *doc, const PoseKey *member)
{
    const GrphPath *paths = doc->chunks[GRPH_PATH].records;
    const GrphLabel *labels = doc->chunks[GRPH_TEXT].records;
    const GrphGroup *groups = doc->chunks[GRPH_GRUP].records;
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;

    switch (member->kind)
    {
    case POSE_MEMBER_PATH:
        return paths[member->record].id;
    case POSE_MEMBER_LABEL:
        return labels[member->record].id;
    case POSE_MEMBER_GROUP:
        return groups[member->record].id;
    default:
        return instances[member->record].id;
    }
}

static void poseMember(PoseWalk *walk, const PoseIndex *index, const PoseKey *member, const PoseValues *values,
                       const PoseFrame *frame, PoseRunner *runner, int isRoot)
{
    const GrphDoc *doc = index->doc;
    const GrphGroup *group;

    if (walk->status != DC_OK || walk->ops->tooMany)
        return;

    if (walk->walked == POSE_WALKED_MAX)
    {
        walk->ops->tooMany = 1;
        return;
    }

    walk->walked++;

    if (poseNumberOf(values, poseMemberId(doc, member), GRPH_PROPERTY_VISIBLE, 1.0) == 0.0)
        return;

    switch (member->kind)
    {
    case POSE_MEMBER_GROUP:
        group = &((const GrphGroup *)doc->chunks[GRPH_GRUP].records)[member->record];

        if (((group->flags & GRPH_GROUP_SYMBOL) && !isRoot) ||
            poseHas(walk->visiting, walk->visitingCount, group))
            return;

        if (walk->depth >= POSE_NESTING_MAX)
        {
            walk->ops->tooDeep = 1;
            return;
        }

        poseEnterGroup(walk, index, group, values, frame, runner);
        return;
    case POSE_MEMBER_PATH:
        posePath(walk, index, &((const GrphPath *)doc->chunks[GRPH_PATH].records)[member->record], values, frame);
        return;
    case POSE_MEMBER_LABEL:
        poseLabel(walk, index, &((const GrphLabel *)doc->chunks[GRPH_TEXT].records)[member->record], values, frame,
                  runner);
        return;
    default:
        poseInstance(walk, index, &((const GrphInstance *)doc->chunks[GRPH_INST].records)[member->record], values,
                     frame);
        return;
    }
}

static void poseGroup(PoseWalk *walk, const PoseIndex *index, uint32_t group, const PoseValues *values,
                      const PoseFrame *frame, PoseRunner *runner)
{
    const PoseKey *members;
    uint32_t count = PoseIndex_Members(index, group, &members);
    uint32_t i;

    for (i = 0; i < count && walk->status == DC_OK; i++)
        poseMember(walk, index, &members[i], values, frame, runner, 0);
}

/* The chain of instances the walk is inside as given names it: ids joined by '/'. */
static DcStr poseChainText(const PoseWalk *walk, char *out)
{
    uint32_t length = 0;
    uint32_t i;
    uint32_t id;
    char digits[10];
    uint32_t count;

    for (i = 0; i < walk->chainLength; i++)
    {
        if (i > 0)
        {
            out[length] = '/';
            length++;
        }

        id = walk->chain[i];
        count = 0;

        do
        {
            digits[count] = (char)('0' + id % 10u);
            count++;
            id /= 10u;
        } while (id > 0);

        while (count > 0)
        {
            count--;
            out[length] = digits[count];
            length++;
        }
    }

    return DcStr_Make(out, length);
}

/* The runner of a symbol drawn where the walk is: its inputs given, time moved on. */
static PoseRunner *poseRunnerFor(PoseWalk *walk, const GrphDoc *doc, const GrphSymbol *symbol)
{
    const PoseRequest *request = walk->request;
    char text[POSE_CHAIN_TEXT_MAX];
    DcStr chain = poseChainText(walk, text);
    PoseRunner *runner = poseAlloc(walk, 1, (uint32_t)sizeof(PoseRunner));
    uint32_t i;

    if (!runner || PoseRunner_Init(runner, doc, symbol, 0.0, walk->arena) != DC_OK)
    {
        walk->status = DC_ERR_NO_SPACE;
        return 0;
    }

    for (i = 0; i < request->givenCount; i++)
    {
        if ((!request->given[i].chained || DcStr_Equal(request->given[i].chain, chain)) &&
            PoseRunner_SetInput(runner, request->given[i].name, request->given[i].value, 0.0) && request->used)
            request->used[i] = 1;
    }

    PoseRunner_Tick(runner, request->time);
    return runner;
}

static void poseSymbol(PoseWalk *walk, const GrphDoc *doc, const GrphSymbol *symbol, PoseRunner *runner,
                       const PoseFrame *frame)
{
    const PoseIndex *index;
    PoseValues values;
    PoseKey root;
    uint32_t record;

    if (walk->status != DC_OK || poseHas(walk->entered, walk->enteredCount, symbol))
        return;

    index = poseIndexOf(walk, doc);

    if (!index)
        return;

    record = PoseIndex_Find(&index->groups, symbol->root);

    if (record == POSE_NONE)
        return;

    values.sets = 0;
    values.count = 0;

    if (runner && PoseRunner_Values(runner, walk->request->time, walk->arena, &values) != DC_OK)
    {
        walk->status = DC_ERR_NO_SPACE;
        return;
    }

    Dc_memset(&root, 0, sizeof(root));
    root.kind = POSE_MEMBER_GROUP;
    root.record = record;
    walk->entered[walk->enteredCount] = symbol;
    walk->enteredCount++;
    poseMember(walk, index, &root, &values, frame, runner, 1);
    walk->enteredCount--;
}

/* The symbol of a file by name, the first of it. */
static const GrphSymbol *poseSymbolNamed(const GrphDoc *doc, DcStr name)
{
    const GrphSymbol *symbols = doc->chunks[GRPH_SYMB].records;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_SYMB].count; i++)
    {
        if (DcStr_Equal(doc->texts[symbols[i].name], name))
            return &symbols[i];
    }

    return 0;
}

static void poseInstance(PoseWalk *walk, const PoseIndex *index, const GrphInstance *instance,
                         const PoseValues *values, const PoseFrame *frame)
{
    const GrphDoc *doc = index->doc;
    const GrphSymbol *symbols;
    const GrphSymbol *symbol = 0;
    const PoseIndex *targetIndex;
    const GrphDoc *target = doc;
    DcStr file = doc->texts[instance->file];
    DcStr symbolName = doc->texts[instance->symbolName];
    PoseValues none = { 0, 0 };
    PoseFrame child;
    PoseRunner *runner;
    double at[2] = { 0.0, 0.0 };
    double local[6];
    double mx = 1.0;
    double my = 1.0;
    uint32_t record;
    int whole = file.length > 0 && symbolName.length == 0;

    if (walk->depth >= POSE_NESTING_MAX)
    {
        walk->ops->tooDeep = 1;
        return;
    }

    if (!posePointAt(index, values, instance->position, at))
    {
        at[0] = 0.0;
        at[1] = 0.0;
    }

    if (instance->flags & GRPH_INSTANCE_MIRROR_X)
        mx = -1.0;

    if (instance->flags & GRPH_INSTANCE_MIRROR_Y)
        my = -1.0;

    poseFrameAt(at[0], at[1], poseNumberOf(values, instance->id, GRPH_PROPERTY_ROTATION, instance->rotation) / 1000.0,
                mx * poseNumberOf(values, instance->id, GRPH_PROPERTY_SCALE_X, instance->scaleX) / 1000.0,
                my * poseNumberOf(values, instance->id, GRPH_PROPERTY_SCALE_Y, instance->scaleY) / 1000.0, local);
    Dc_memset(&child, 0, sizeof(child));
    poseMultiply(frame->matrix, local, child.matrix);
    child.opacity = frame->opacity;
    child.clips = frame->clips;
    child.clipCount = frame->clipCount;

    if (file.length > 0)
    {
        target = 0;

        if (walk->request->library)
            target = Library_Find(walk->request->library, file);
    }

    if (!target || (whole && poseHas(walk->entered, walk->enteredCount, target)))
        return;

    targetIndex = poseIndexOf(walk, target);

    if (!targetIndex)
        return;

    walk->chain[walk->chainLength] = instance->id;
    walk->chainLength++;
    walk->depth++;

    if (whole)
    {
        walk->entered[walk->enteredCount] = target;
        walk->enteredCount++;
        poseGroup(walk, targetIndex, 0, &none, &child, 0);
        walk->enteredCount--;
    }
    else
    {
        if (file.length > 0)
        {
            symbol = poseSymbolNamed(target, symbolName);
        }
        else
        {
            record = PoseIndex_Find(&targetIndex->symbols, instance->symbol);
            symbols = target->chunks[GRPH_SYMB].records;

            if (record != POSE_NONE)
                symbol = &symbols[record];
        }

        if (symbol)
        {
            runner = poseRunnerFor(walk, target, symbol);
            poseSymbol(walk, target, symbol, runner, &child);
        }
        else if (file.length > 0 && walk->ops->missingSymbol.length == 0)
        {
            walk->ops->missingSymbol = symbolName;
            walk->ops->missingFile = file;
        }
    }

    walk->depth--;
    walk->chainLength--;
}

static int poseDrawsItself(const GrphDoc *doc)
{
    const GrphPath *paths = doc->chunks[GRPH_PATH].records;
    const GrphLabel *labels = doc->chunks[GRPH_TEXT].records;
    const GrphGroup *groups = doc->chunks[GRPH_GRUP].records;
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_PATH].count; i++)
    {
        if (paths[i].group == 0)
            return 1;
    }

    for (i = 0; i < doc->chunks[GRPH_TEXT].count; i++)
    {
        if (labels[i].group == 0)
            return 1;
    }

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        if (instances[i].group == 0)
            return 1;
    }

    for (i = 0; i < doc->chunks[GRPH_GRUP].count; i++)
    {
        if (groups[i].parent == 0 && !(groups[i].flags & GRPH_GROUP_SYMBOL))
            return 1;
    }

    return 0;
}

DcStatus Pose_Root(const GrphDoc *doc, DcStr name, const GrphSymbol **symbol)
{
    *symbol = 0;

    if (name.length > 0)
    {
        *symbol = poseSymbolNamed(doc, name);

        if (!*symbol)
            return DC_ERR_NOT_FOUND;

        return DC_OK;
    }

    if (!poseDrawsItself(doc) && doc->chunks[GRPH_SYMB].count > 0)
        *symbol = doc->chunks[GRPH_SYMB].records;

    return DC_OK;
}

DcStatus Pose_Make(const PoseRequest *request, Arena *arena, PoseOps *ops)
{
    static const double identity[6] = { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 };
    const PoseValues none = { 0, 0 };
    const PoseIndex *index;
    PoseRunner *runner;
    PoseWalk *walk;
    PoseFrame frame;

    Dc_memset(ops, 0, sizeof(*ops));
    walk = Arena_Alloc(arena, (uint32_t)sizeof(PoseWalk), sizeof(double));

    if (!walk)
        return DC_ERR_NO_SPACE;

    Dc_memset(walk, 0, sizeof(*walk));
    walk->request = request;
    walk->arena = arena;
    walk->ops = ops;
    walk->status = DC_OK;
    Dc_memset(&frame, 0, sizeof(frame));
    Dc_memcpy(frame.matrix, identity, sizeof(frame.matrix));
    frame.opacity = 1.0;

    if (request->symbol)
    {
        runner = poseRunnerFor(walk, request->doc, request->symbol);
        poseSymbol(walk, request->doc, request->symbol, runner, &frame);
    }
    else
    {
        index = poseIndexOf(walk, request->doc);

        if (index)
            poseGroup(walk, index, 0, &none, &frame, 0);
    }

    return walk->status;
}

double Pose_LengthOf(const PoseSegment *segments, uint32_t count, int closed)
{
    const PoseSegment *s;
    double total = 0.0;
    double here[2] = { 0.0, 0.0 };
    double first[2] = { 0.0, 0.0 };
    double prev[2];
    double p[2];
    double sweep;
    double t;
    double u;
    int started = 0;
    uint32_t i;
    uint32_t c;

    for (i = 0; i < count; i++)
    {
        s = &segments[i];

        if (s->kind == POSE_SEGMENT_MOVE)
        {
            if (closed && started)
                total += Pl_Hypot(first[0] - here[0], first[1] - here[1]);

            here[0] = s->x;
            here[1] = s->y;
            first[0] = s->x;
            first[1] = s->y;
            started = 1;
        }
        else if (s->kind == POSE_SEGMENT_LINE)
        {
            total += Pl_Hypot(s->x - here[0], s->y - here[1]);
            here[0] = s->x;
            here[1] = s->y;
        }
        else if (s->kind == POSE_SEGMENT_ARC)
        {
            sweep = s->a1 - s->a0;

            if (sweep > -(2.0 * POSE_PI - 1e-9) && sweep < 2.0 * POSE_PI - 1e-9)
            {
                if (s->clockwise && sweep < 0.0)
                    sweep += 2.0 * POSE_PI;

                if (!s->clockwise && sweep > 0.0)
                    sweep -= 2.0 * POSE_PI;
            }

            if (sweep < 0.0)
                sweep = -sweep;

            total += sweep * s->r;
            here[0] = s->cx + s->r * Pl_Cos(s->a1);
            here[1] = s->cy + s->r * Pl_Sin(s->a1);
        }
        else
        {
            prev[0] = here[0];
            prev[1] = here[1];

            for (c = 1; c <= POSE_CUBIC_CHORDS; c++)
            {
                t = (double)c / POSE_CUBIC_CHORDS;
                u = 1.0 - t;
                p[0] = u * u * u * here[0] + 3.0 * u * u * t * s->x1 + 3.0 * u * t * t * s->x2 + t * t * t * s->x;
                p[1] = u * u * u * here[1] + 3.0 * u * u * t * s->y1 + 3.0 * u * t * t * s->y2 + t * t * t * s->y;
                total += Pl_Hypot(p[0] - prev[0], p[1] - prev[1]);
                prev[0] = p[0];
                prev[1] = p[1];
            }

            here[0] = s->x;
            here[1] = s->y;
        }
    }

    if (closed && started)
        total += Pl_Hypot(first[0] - here[0], first[1] - here[1]);

    return total;
}
