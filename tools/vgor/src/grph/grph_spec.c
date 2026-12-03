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
#include "grph_inner.h"

#define GRPH_ARRAY_COUNT(array) ((uint32_t)(sizeof(array) / sizeof((array)[0])))
#define GRPH_MEMBER(field) { &(field), (uint32_t)sizeof(field) }
#define GRPH_RESERVED { 0, 0 }
#define GRPH_NO_RUN { GRPH_CHUNK_COUNT, 0, 0 }

static const GrphField s_pnts[] = {
    { "id", GRPH_TYPE_U32 }, { "x", GRPH_TYPE_I32 }, { "y", GRPH_TYPE_I32 }, { "z", GRPH_TYPE_I32 }
};

static const GrphField s_styl[] = {
    { "id", GRPH_TYPE_U32 }, { "width", GRPH_TYPE_I32 }, { "stroke", GRPH_TYPE_U16 }, { "fill", GRPH_TYPE_U16 },
    { "fillKind", GRPH_TYPE_U8 }, { "line", GRPH_TYPE_U8 }, { "cap", GRPH_TYPE_U8 }, { "join", GRPH_TYPE_U8 }
};

static const GrphField s_tsty[] = {
    { "id", GRPH_TYPE_U32 }, { "size", GRPH_TYPE_I32 }, { "colour", GRPH_TYPE_U16 }, { "weight", GRPH_TYPE_U8 },
    { "align", GRPH_TYPE_U8 }
};

static const GrphField s_path[] = {
    { "id", GRPH_TYPE_U32 }, { "group", GRPH_TYPE_U32 }, { "style", GRPH_TYPE_U32 }, { "start", GRPH_TYPE_U32 },
    { "flags", GRPH_TYPE_U16 }, { "order", GRPH_TYPE_I16 }, { "first", GRPH_TYPE_U32 }, { "count", GRPH_TYPE_U32 }
};

static const GrphField s_segs[] = {
    { "kind", GRPH_TYPE_U8 }, { "flags", GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U16 }, { "p1", GRPH_TYPE_U32 },
    { "p2", GRPH_TYPE_U32 }, { "p3", GRPH_TYPE_U32 }
};

static const GrphField s_grup[] = {
    { "id", GRPH_TYPE_U32 }, { "parent", GRPH_TYPE_U32 }, { "origin", GRPH_TYPE_U32 }, { "clip", GRPH_TYPE_U32 },
    { "rotation", GRPH_TYPE_I32 }, { "scaleX", GRPH_TYPE_I32 }, { "scaleY", GRPH_TYPE_I32 },
    { "opacity", GRPH_TYPE_I32 }, { "order", GRPH_TYPE_I16 }, { "flags", GRPH_TYPE_U16 }
};

static const GrphField s_text[] = {
    { "id", GRPH_TYPE_U32 }, { "group", GRPH_TYPE_U32 }, { "style", GRPH_TYPE_U32 }, { "anchor", GRPH_TYPE_U32 },
    { "maxWidth", GRPH_TYPE_I32 }, { "text", GRPH_TYPE_TEXT }, { "order", GRPH_TYPE_I16 },
    { "decimals", GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U8 }, { "input", GRPH_TYPE_U32 }, { "divisor", GRPH_TYPE_I32 }
};

static const GrphField s_symb[] = {
    { "id", GRPH_TYPE_U32 }, { "name", GRPH_TYPE_TEXT }, { "root", GRPH_TYPE_U32 }, { "first", GRPH_TYPE_U32 },
    { "count", GRPH_TYPE_U32 }
};

static const GrphField s_inpt[] = {
    { "id", GRPH_TYPE_U32 }, { "name", GRPH_TYPE_TEXT }, { "kind", GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U8 },
    { 0, GRPH_TYPE_U16 }, { "min", GRPH_TYPE_I32 }, { "max", GRPH_TYPE_I32 }, { "initial", GRPH_TYPE_I32 }
};

static const GrphField s_inst[] = {
    { "id", GRPH_TYPE_U32 }, { "group", GRPH_TYPE_U32 }, { "symbol", GRPH_TYPE_U32 }, { "file", GRPH_TYPE_TEXT },
    { "symbolName", GRPH_TYPE_TEXT }, { "position", GRPH_TYPE_U32 }, { "rotation", GRPH_TYPE_I32 },
    { "scaleX", GRPH_TYPE_I32 }, { "scaleY", GRPH_TYPE_I32 }, { "flags", GRPH_TYPE_U16 }, { "order", GRPH_TYPE_I16 }
};

static const GrphField s_tags[] = {
    { "object", GRPH_TYPE_U32 }, { "key", GRPH_TYPE_TEXT }, { "value", GRPH_TYPE_TEXT }
};

static const GrphField s_hits[] = {
    { "object", GRPH_TYPE_U32 }, { "gesture", GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U16 },
    { "input", GRPH_TYPE_U32 }
};

static const GrphField s_emit[] = {
    { "id", GRPH_TYPE_U32 }, { "name", GRPH_TYPE_TEXT }, { "value", GRPH_TYPE_I32 }
};

static const GrphField s_time[] = {
    { "id", GRPH_TYPE_U32 }, { "symbol", GRPH_TYPE_U32 }, { "length", GRPH_TYPE_U32 }, { "first", GRPH_TYPE_U32 },
    { "count", GRPH_TYPE_U32 }
};

static const GrphField s_trak[] = {
    { "object", GRPH_TYPE_U32 }, { "property", GRPH_TYPE_U16 }, { 0, GRPH_TYPE_U16 }, { "first", GRPH_TYPE_U32 },
    { "count", GRPH_TYPE_U32 }
};

static const GrphField s_keys[] = {
    { "time", GRPH_TYPE_U32 }, { "value", GRPH_TYPE_I32 }, { "easing", GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U8 },
    { 0, GRPH_TYPE_U16 }, { "e1", GRPH_TYPE_I16 }, { "e2", GRPH_TYPE_I16 }, { "e3", GRPH_TYPE_I16 },
    { "e4", GRPH_TYPE_I16 }
};

static const GrphField s_stmc[] = {
    { "id", GRPH_TYPE_U32 }, { "symbol", GRPH_TYPE_U32 }, { "initial", GRPH_TYPE_U32 }, { "first", GRPH_TYPE_U32 },
    { "count", GRPH_TYPE_U32 }, { "firstTransition", GRPH_TYPE_U32 }, { "transitionCount", GRPH_TYPE_U32 }
};

static const GrphField s_stat[] = {
    { "id", GRPH_TYPE_U32 }, { "timeline", GRPH_TYPE_U32 }, { "mode", GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U8 },
    { 0, GRPH_TYPE_U16 }, { "input", GRPH_TYPE_U32 }, { "speed", GRPH_TYPE_I32 }, { "next", GRPH_TYPE_U32 },
    { "event", GRPH_TYPE_U32 }
};

static const GrphField s_tran[] = {
    { "from", GRPH_TYPE_U32 }, { "to", GRPH_TYPE_U32 }, { "input", GRPH_TYPE_U32 }, { "test", GRPH_TYPE_U8 },
    { 0, GRPH_TYPE_U8 }, { 0, GRPH_TYPE_U16 }, { "a", GRPH_TYPE_I32 }, { "b", GRPH_TYPE_I32 },
    { "crossfade", GRPH_TYPE_U32 }, { "event", GRPH_TYPE_U32 }
};

static const GrphField s_driv[] = {
    { "input", GRPH_TYPE_U32 }, { "object", GRPH_TYPE_U32 }, { "property", GRPH_TYPE_U16 }, { 0, GRPH_TYPE_U16 }
};

static const GrphChunkSpec s_chunks[GRPH_CHUNK_COUNT] = {
    { "PNTS", s_pnts, GRPH_ARRAY_COUNT(s_pnts), 16, sizeof(GrphPoint), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "STYL", s_styl, GRPH_ARRAY_COUNT(s_styl), 16, sizeof(GrphStyle), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "TSTY", s_tsty, GRPH_ARRAY_COUNT(s_tsty), 12, sizeof(GrphTextStyle), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "PATH", s_path, GRPH_ARRAY_COUNT(s_path), 28, sizeof(GrphPath), { { GRPH_SEGS, 6, 7 }, GRPH_NO_RUN }, 1 },
    { "SEGS", s_segs, GRPH_ARRAY_COUNT(s_segs), 16, sizeof(GrphSegment), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "GRUP", s_grup, GRPH_ARRAY_COUNT(s_grup), 36, sizeof(GrphGroup), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "TEXT", s_text, GRPH_ARRAY_COUNT(s_text), 36, sizeof(GrphLabel), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "SYMB", s_symb, GRPH_ARRAY_COUNT(s_symb), 20, sizeof(GrphSymbol), { { GRPH_INPT, 3, 4 }, GRPH_NO_RUN }, 1 },
    { "INPT", s_inpt, GRPH_ARRAY_COUNT(s_inpt), 24, sizeof(GrphInput), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "INST", s_inst, GRPH_ARRAY_COUNT(s_inst), 40, sizeof(GrphInstance), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "TAGS", s_tags, GRPH_ARRAY_COUNT(s_tags), 12, sizeof(GrphTag), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "HITS", s_hits, GRPH_ARRAY_COUNT(s_hits), 12, sizeof(GrphHit), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "EMIT", s_emit, GRPH_ARRAY_COUNT(s_emit), 12, sizeof(GrphEvent), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "TIME", s_time, GRPH_ARRAY_COUNT(s_time), 20, sizeof(GrphTimeline), { { GRPH_TRAK, 3, 4 }, GRPH_NO_RUN }, 1 },
    { "TRAK", s_trak, GRPH_ARRAY_COUNT(s_trak), 16, sizeof(GrphTrack), { { GRPH_KEYS, 3, 4 }, GRPH_NO_RUN }, 1 },
    { "KEYS", s_keys, GRPH_ARRAY_COUNT(s_keys), 20, sizeof(GrphKey), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "STMC", s_stmc, GRPH_ARRAY_COUNT(s_stmc), 28, sizeof(GrphMachine), { { GRPH_STAT, 3, 4 }, { GRPH_TRAN, 5, 6 } }, 2 },
    { "STAT", s_stat, GRPH_ARRAY_COUNT(s_stat), 28, sizeof(GrphState), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "TRAN", s_tran, GRPH_ARRAY_COUNT(s_tran), 32, sizeof(GrphTransition), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 },
    { "DRIV", s_driv, GRPH_ARRAY_COUNT(s_driv), 12, sizeof(GrphDrive), { GRPH_NO_RUN, GRPH_NO_RUN }, 0 }
};

static const char *const s_fillKinds[] = { "none", "solid", "hatched", "ramp", "glow" };
static const char *const s_lines[] = { "solid", "dashed", "dotted", "none" };
static const char *const s_caps[] = { "butt", "round", "square" };
static const char *const s_joins[] = { "miter", "round", "bevel" };
static const char *const s_aligns[] = { "left", "centre", "right" };
static const char *const s_segments[] = { 0, "line", "arc", "cubic", "move" };
static const char *const s_inputKinds[] = { 0, "bool", "number", "trigger", "colour" };
static const char *const s_gestures[] = { 0, "press", "release", "click", "enter", "leave" };
static const char *const s_easings[] = { "step", "linear", "cubic" };
static const char *const s_modes[] = { "once", "loop", "scrub" };
static const char *const s_tests[] = { 0, "equal", "unequal", "below", "above", "within", "any" };

static const GrphEnum s_enums[] = {
    { GRPH_STYL, "fillKind", s_fillKinds, GRPH_ARRAY_COUNT(s_fillKinds) },
    { GRPH_STYL, "line", s_lines, GRPH_ARRAY_COUNT(s_lines) },
    { GRPH_STYL, "cap", s_caps, GRPH_ARRAY_COUNT(s_caps) },
    { GRPH_STYL, "join", s_joins, GRPH_ARRAY_COUNT(s_joins) },
    { GRPH_TSTY, "align", s_aligns, GRPH_ARRAY_COUNT(s_aligns) },
    { GRPH_SEGS, "kind", s_segments, GRPH_ARRAY_COUNT(s_segments) },
    { GRPH_INPT, "kind", s_inputKinds, GRPH_ARRAY_COUNT(s_inputKinds) },
    { GRPH_HITS, "gesture", s_gestures, GRPH_ARRAY_COUNT(s_gestures) },
    { GRPH_KEYS, "easing", s_easings, GRPH_ARRAY_COUNT(s_easings) },
    { GRPH_STAT, "mode", s_modes, GRPH_ARRAY_COUNT(s_modes) },
    { GRPH_TRAN, "test", s_tests, GRPH_ARRAY_COUNT(s_tests) }
};

static const GrphFlag s_flags[] = {
    { GRPH_PATH, "flags", GRPH_PATH_CLOSED },
    { GRPH_SEGS, "flags", GRPH_ARC_CLOCKWISE },
    { GRPH_SEGS, "flags", GRPH_ARC_CIRCLE },
    { GRPH_GRUP, "flags", GRPH_GROUP_SYMBOL },
    { GRPH_INST, "flags", GRPH_INSTANCE_MIRROR_X },
    { GRPH_INST, "flags", GRPH_INSTANCE_MIRROR_Y }
};

static const GrphProperty s_properties[] = {
    { GRPH_PROPERTY_X, "x", GRPH_KIND_BIT(GRPH_KIND_POINT), GRPH_UNIT_MM },
    { GRPH_PROPERTY_Y, "y", GRPH_KIND_BIT(GRPH_KIND_POINT), GRPH_UNIT_MM },
    { GRPH_PROPERTY_Z, "z", GRPH_KIND_BIT(GRPH_KIND_POINT), GRPH_UNIT_MM },
    { GRPH_PROPERTY_ROTATION, "rotation", GRPH_PLACED, GRPH_UNIT_DEG },
    { GRPH_PROPERTY_SCALE_X, "scaleX", GRPH_PLACED, GRPH_UNIT_FRAC },
    { GRPH_PROPERTY_SCALE_Y, "scaleY", GRPH_PLACED, GRPH_UNIT_FRAC },
    { GRPH_PROPERTY_OPACITY, "opacity", GRPH_KIND_BIT(GRPH_KIND_GROUP), GRPH_UNIT_FRAC },
    { GRPH_PROPERTY_TRIM_START, "trimStart", GRPH_KIND_BIT(GRPH_KIND_PATH), GRPH_UNIT_FRAC },
    { GRPH_PROPERTY_TRIM_END, "trimEnd", GRPH_KIND_BIT(GRPH_KIND_PATH), GRPH_UNIT_FRAC },
    { GRPH_PROPERTY_STYLE, "style", GRPH_KIND_BIT(GRPH_KIND_PATH), GRPH_UNIT_ID },
    { GRPH_PROPERTY_TEXT_STYLE, "textStyle", GRPH_KIND_BIT(GRPH_KIND_LABEL), GRPH_UNIT_ID },
    { GRPH_PROPERTY_VISIBLE, "visible", GRPH_DRAWN, GRPH_UNIT_FLAG },
    { GRPH_PROPERTY_STROKE, "stroke", GRPH_KIND_BIT(GRPH_KIND_STYLE), GRPH_UNIT_INDEX },
    { GRPH_PROPERTY_FILL, "fill", GRPH_KIND_BIT(GRPH_KIND_STYLE), GRPH_UNIT_INDEX },
    { GRPH_PROPERTY_WIDTH, "width", GRPH_KIND_BIT(GRPH_KIND_STYLE), GRPH_UNIT_MM },
    { GRPH_PROPERTY_PLACE, "place", GRPH_KIND_BIT(GRPH_KIND_STYLE), GRPH_UNIT_FRAC }
};

typedef struct GrphWords
{
    const char *name;
    const char *text;
} GrphWords;

static const GrphWords s_faults[GRPH_FAULT_COUNT] = {
    { "none", "read" },
    { "not-riff", "not a RIFF of form GRPH" },
    { "riff-size", "the RIFF's size is not the file's" },
    { "chunk-head-past-end", "a chunk's head past the end" },
    { "chunk-past-end", "a chunk past the end" },
    { "head-not-first", "HEAD is not first" },
    { "chunk-twice", "a chunk twice" },
    { "chunks-too-many", "more than 64 chunks" },
    { "head-too-short", "HEAD too short" },
    { "version-unknown", "a version not known" },
    { "strs-too-short", "STRS too short" },
    { "strs-past-size", "STRS past its size" },
    { "strs-not-size", "STRS not its size" },
    { "chunk-too-short", "a chunk too short for its count and record size" },
    { "record-too-short", "a record shorter than version 0's" },
    { "chunk-not-count", "a chunk not its count of records" },
    { "padding-past-end", "the last chunk's padding past the end" },
    { "no-head", "no HEAD" },
    { "text-not-utf8", "a text not UTF-8" },
    { "text-past-strs", "a text past STRS" }
};

static const GrphWords s_problems[GRPH_PROBLEM_KIND_COUNT] = {
    { "run-past-chunk", "its run past its chunk" },
    { "id-zero", "an object of id 0" },
    { "id-twice", "an id given twice" },
    { "reference-none", "names no object, and must" },
    { "reference-wrong-kind", "names no object of a kind it may name" },
    { "segment-kind", "a segment of no kind known" },
    { "property-unknown", "a property not known" },
    { "instance-empty", "an instance of neither a symbol nor a file" },
    { "group-cycle", "a group whose parents go round" },
    { "symbol-places-itself", "a symbol that places itself" }
};

static void grphBindPoint(GrphPoint *r, GrphMember *m)
{
    GrphMember out[] = { GRPH_MEMBER(r->id), GRPH_MEMBER(r->x), GRPH_MEMBER(r->y), GRPH_MEMBER(r->z) };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindStyle(GrphStyle *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->width), GRPH_MEMBER(r->stroke), GRPH_MEMBER(r->fill),
        GRPH_MEMBER(r->fillKind), GRPH_MEMBER(r->line), GRPH_MEMBER(r->cap), GRPH_MEMBER(r->join)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindTextStyle(GrphTextStyle *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->size), GRPH_MEMBER(r->colour), GRPH_MEMBER(r->weight),
        GRPH_MEMBER(r->align)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindPath(GrphPath *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->group), GRPH_MEMBER(r->style), GRPH_MEMBER(r->start),
        GRPH_MEMBER(r->flags), GRPH_MEMBER(r->order), GRPH_MEMBER(r->first), GRPH_MEMBER(r->count)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindSegment(GrphSegment *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->kind), GRPH_MEMBER(r->flags), GRPH_RESERVED, GRPH_MEMBER(r->p1), GRPH_MEMBER(r->p2),
        GRPH_MEMBER(r->p3)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindGroup(GrphGroup *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->parent), GRPH_MEMBER(r->origin), GRPH_MEMBER(r->clip),
        GRPH_MEMBER(r->rotation), GRPH_MEMBER(r->scaleX), GRPH_MEMBER(r->scaleY), GRPH_MEMBER(r->opacity),
        GRPH_MEMBER(r->order), GRPH_MEMBER(r->flags)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindLabel(GrphLabel *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->group), GRPH_MEMBER(r->style), GRPH_MEMBER(r->anchor),
        GRPH_MEMBER(r->maxWidth), GRPH_MEMBER(r->text), GRPH_MEMBER(r->order), GRPH_MEMBER(r->decimals),
        GRPH_RESERVED, GRPH_MEMBER(r->input), GRPH_MEMBER(r->divisor)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindSymbol(GrphSymbol *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->name), GRPH_MEMBER(r->root), GRPH_MEMBER(r->first),
        GRPH_MEMBER(r->count)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindInput(GrphInput *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->name), GRPH_MEMBER(r->kind), GRPH_RESERVED, GRPH_RESERVED,
        GRPH_MEMBER(r->min), GRPH_MEMBER(r->max), GRPH_MEMBER(r->initial)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindInstance(GrphInstance *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->group), GRPH_MEMBER(r->symbol), GRPH_MEMBER(r->file),
        GRPH_MEMBER(r->symbolName), GRPH_MEMBER(r->position), GRPH_MEMBER(r->rotation), GRPH_MEMBER(r->scaleX),
        GRPH_MEMBER(r->scaleY), GRPH_MEMBER(r->flags), GRPH_MEMBER(r->order)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindTag(GrphTag *r, GrphMember *m)
{
    GrphMember out[] = { GRPH_MEMBER(r->object), GRPH_MEMBER(r->key), GRPH_MEMBER(r->value) };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindHit(GrphHit *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->object), GRPH_MEMBER(r->gesture), GRPH_RESERVED, GRPH_RESERVED, GRPH_MEMBER(r->input)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindEvent(GrphEvent *r, GrphMember *m)
{
    GrphMember out[] = { GRPH_MEMBER(r->id), GRPH_MEMBER(r->name), GRPH_MEMBER(r->value) };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindTimeline(GrphTimeline *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->symbol), GRPH_MEMBER(r->length), GRPH_MEMBER(r->first),
        GRPH_MEMBER(r->count)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindTrack(GrphTrack *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->object), GRPH_MEMBER(r->property), GRPH_RESERVED, GRPH_MEMBER(r->first),
        GRPH_MEMBER(r->count)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindKey(GrphKey *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->time), GRPH_MEMBER(r->value), GRPH_MEMBER(r->easing), GRPH_RESERVED, GRPH_RESERVED,
        GRPH_MEMBER(r->e1), GRPH_MEMBER(r->e2), GRPH_MEMBER(r->e3), GRPH_MEMBER(r->e4)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindMachine(GrphMachine *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->symbol), GRPH_MEMBER(r->initial), GRPH_MEMBER(r->first),
        GRPH_MEMBER(r->count), GRPH_MEMBER(r->firstTransition), GRPH_MEMBER(r->transitionCount)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindState(GrphState *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->id), GRPH_MEMBER(r->timeline), GRPH_MEMBER(r->mode), GRPH_RESERVED, GRPH_RESERVED,
        GRPH_MEMBER(r->input), GRPH_MEMBER(r->speed), GRPH_MEMBER(r->next), GRPH_MEMBER(r->event)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindTransition(GrphTransition *r, GrphMember *m)
{
    GrphMember out[] = {
        GRPH_MEMBER(r->from), GRPH_MEMBER(r->to), GRPH_MEMBER(r->input), GRPH_MEMBER(r->test), GRPH_RESERVED,
        GRPH_RESERVED, GRPH_MEMBER(r->a), GRPH_MEMBER(r->b), GRPH_MEMBER(r->crossfade), GRPH_MEMBER(r->event)
    };

    Dc_memcpy(m, out, sizeof(out));
}

static void grphBindDrive(GrphDrive *r, GrphMember *m)
{
    GrphMember out[] = { GRPH_MEMBER(r->input), GRPH_MEMBER(r->object), GRPH_MEMBER(r->property), GRPH_RESERVED };

    Dc_memcpy(m, out, sizeof(out));
}

const GrphChunkSpec *Grph_ChunkSpec(GrphChunk chunk)
{
    return &s_chunks[chunk];
}

uint32_t Grph_TypeSize(GrphType type)
{
    switch (type)
    {
    case GRPH_TYPE_U8:
        return 1;

    case GRPH_TYPE_U16:
    case GRPH_TYPE_I16:
        return 2;

    case GRPH_TYPE_U32:
    case GRPH_TYPE_I32:
    case GRPH_TYPE_TEXT:
        return 4;
    }

    return 0;
}

const GrphEnum *Grph_Enums(uint32_t *count)
{
    *count = GRPH_ARRAY_COUNT(s_enums);
    return s_enums;
}

const GrphFlag *Grph_Flags(uint32_t *count)
{
    *count = GRPH_ARRAY_COUNT(s_flags);
    return s_flags;
}

const GrphProperty *Grph_Properties(uint32_t *count)
{
    *count = GRPH_ARRAY_COUNT(s_properties);
    return s_properties;
}

const GrphProperty *Grph_PropertyByCode(uint16_t code)
{
    uint32_t i;

    for (i = 0; i < GRPH_ARRAY_COUNT(s_properties); i++)
    {
        if (s_properties[i].code == code)
            return &s_properties[i];
    }

    return 0;
}

const char *Grph_FaultName(GrphFault fault)
{
    return s_faults[fault].name;
}

const char *Grph_FaultText(GrphFault fault)
{
    return s_faults[fault].text;
}

const char *Grph_ProblemName(GrphProblemKind kind)
{
    return s_problems[kind].name;
}

const char *Grph_ProblemText(GrphProblemKind kind)
{
    return s_problems[kind].text;
}

void GrphSpec_Bind(GrphChunk chunk, void *record, GrphMember *members)
{
    switch (chunk)
    {
    case GRPH_PNTS:
        grphBindPoint(record, members);
        break;

    case GRPH_STYL:
        grphBindStyle(record, members);
        break;

    case GRPH_TSTY:
        grphBindTextStyle(record, members);
        break;

    case GRPH_PATH:
        grphBindPath(record, members);
        break;

    case GRPH_SEGS:
        grphBindSegment(record, members);
        break;

    case GRPH_GRUP:
        grphBindGroup(record, members);
        break;

    case GRPH_TEXT:
        grphBindLabel(record, members);
        break;

    case GRPH_SYMB:
        grphBindSymbol(record, members);
        break;

    case GRPH_INPT:
        grphBindInput(record, members);
        break;

    case GRPH_INST:
        grphBindInstance(record, members);
        break;

    case GRPH_TAGS:
        grphBindTag(record, members);
        break;

    case GRPH_HITS:
        grphBindHit(record, members);
        break;

    case GRPH_EMIT:
        grphBindEvent(record, members);
        break;

    case GRPH_TIME:
        grphBindTimeline(record, members);
        break;

    case GRPH_TRAK:
        grphBindTrack(record, members);
        break;

    case GRPH_KEYS:
        grphBindKey(record, members);
        break;

    case GRPH_STMC:
        grphBindMachine(record, members);
        break;

    case GRPH_STAT:
        grphBindState(record, members);
        break;

    case GRPH_TRAN:
        grphBindTransition(record, members);
        break;

    case GRPH_DRIV:
        grphBindDrive(record, members);
        break;

    case GRPH_CHUNK_COUNT:
        break;
    }
}

uint32_t GrphSpec_GetU32(const GrphMember *member)
{
    uint8_t u8;
    uint16_t u16;
    uint32_t u32;

    switch (member->size)
    {
    case 1:
        Dc_memcpy(&u8, member->at, 1);
        return u8;

    case 2:
        Dc_memcpy(&u16, member->at, 2);
        return u16;

    case 4:
        Dc_memcpy(&u32, member->at, 4);
        return u32;
    }

    return 0;
}

void GrphSpec_SetU32(const GrphMember *member, uint32_t value)
{
    uint8_t u8 = (uint8_t)value;
    uint16_t u16 = (uint16_t)value;

    switch (member->size)
    {
    case 1:
        Dc_memcpy(member->at, &u8, 1);
        break;

    case 2:
        Dc_memcpy(member->at, &u16, 2);
        break;

    case 4:
        Dc_memcpy(member->at, &value, 4);
        break;
    }
}

uint32_t GrphSpec_FieldIndex(GrphChunk chunk, const char *name)
{
    const GrphChunkSpec *spec = &s_chunks[chunk];
    uint32_t i;

    for (i = 0; i < spec->fieldCount; i++)
    {
        if (spec->fields[i].name && Dc_streq(spec->fields[i].name, name))
            return i;
    }

    return GRPH_FIELD_NONE;
}

void *GrphSpec_Record(const GrphDoc *doc, GrphChunk chunk, uint32_t index)
{
    return (uint8_t *)doc->chunks[chunk].records + (uint64_t)index * s_chunks[chunk].structSize;
}
