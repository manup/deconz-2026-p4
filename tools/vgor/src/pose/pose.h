/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef POSE_H
#define POSE_H

/* A graphic's pose: what to paint, where and in what colour, at the inputs given and a
   time, as the browser's pose makes it. Each symbol drawn runs its own machines from their
   initial states: the inputs given are set at time 0, then time moves on once to the time
   asked. The drawing or the symbol is walked and its runner's values laid over the file's
   records. Lengths are the file's, tenths of a millimetre. Pure: memory is the caller's
   arena. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "dc_str.h"
#include "grph.h"
#include "library.h"

#define POSE_NESTING_MAX 64     /* groups and instances inside each other, the most drawn */
#define POSE_WALKED_MAX 1000000u    /* members walked, the most: a file placed whole many times in many */

typedef enum PoseValueKind
{
    POSE_VALUE_NONE = 0,        /* a colour input given nothing */
    POSE_VALUE_NUMBER,
    POSE_VALUE_XY,              /* a light's colour: CIE x and y */
    POSE_VALUE_CT,              /* mired */
    POSE_VALUE_HS               /* hue 0 to 65535, saturation 0 to 254 */
} PoseValueKind;

/* An input's value, a its number or a colour's first, b a colour's second. */
typedef struct PoseValue
{
    PoseValueKind kind;
    double a;
    double b;
} PoseValue;

/* An input given to every instance that has it, or, chained, to the one whose instance ids
   from the drawing down, joined by '/', are chain; the drawn symbol's own chain is empty. */
typedef struct PoseGiven
{
    int chained;
    DcStr chain;
    DcStr name;
    PoseValue value;
} PoseGiven;

/* "[chain:]name=value", its value a number, true, false, xy:x,y, ct:mired or hs:hue,sat;
   the given's texts views of text. DC_ERR_INVALID for anything else. */
DcStatus Pose_ParseGiven(DcStr text, PoseGiven *given);

typedef enum PoseSegmentKind
{
    POSE_SEGMENT_MOVE = 0,
    POSE_SEGMENT_LINE,
    POSE_SEGMENT_ARC,
    POSE_SEGMENT_CUBIC
} PoseSegmentKind;

/* A segment in its path's frame, ending at (x, y): an arc about (cx, cy), r its radius,
   from angle a0 to a1 in radians, a whole circle 2 pi apart; a cubic through its control
   points (x1, y1) and (x2, y2). */
typedef struct PoseSegment
{
    PoseSegmentKind kind;
    int clockwise;
    double x;
    double y;
    double x1;
    double y1;
    double x2;
    double y2;
    double cx;
    double cy;
    double r;
    double a0;
    double a1;
} PoseSegment;

/* A clip: a closed outline in the frame its group is placed in. */
typedef struct PoseClip
{
    double matrix[6];
    const PoseSegment *segments;
    uint32_t segmentCount;
} PoseClip;

typedef enum PoseColourKind
{
    POSE_COLOUR_INDEX = 0,      /* the theme's colour of that number */
    POSE_COLOUR_RGB,            /* a light's, sRGB 0 to 255, not clamped */
    POSE_COLOUR_NO_RGB,         /* a light's colour that gives none */
    POSE_COLOUR_RAMP            /* the theme's ramp of that number, at place 0 to 1 */
} PoseColourKind;

typedef struct PoseColour
{
    PoseColourKind kind;
    double index;
    double rgb[3];
    double place;
} PoseColour;

typedef struct PoseStyle
{
    double width;
    PoseColour stroke;
    PoseColour fill;
    uint8_t fillKind;           /* GRPH_FILL_*, as each is below: none past its end */
    uint8_t line;               /* GRPH_LINE_*, solid */
    uint8_t cap;                /* GRPH_CAP_*, butt */
    uint8_t join;               /* GRPH_JOIN_*, miter */
} PoseStyle;

typedef enum PoseOpKind
{
    POSE_OP_PATH = 0,
    POSE_OP_TEXT
} PoseOpKind;

/* One thing to paint, in its order. groups are the ids of the groups around it in its
   file, outermost first; instance the ids of the instances it is drawn through, outermost
   first. matrix is [a, b, c, d, e, f] as a canvas's setTransform takes them. A path its
   segments, style and trim, fractions of its length; a label its anchor, text and its
   style's size, colour's number, weight, align and the label's widest line, 0 for any. */
typedef struct PoseOp
{
    PoseOpKind kind;
    uint32_t id;
    const uint32_t *groups;
    uint32_t groupCount;
    const uint32_t *instance;
    uint32_t instanceCount;
    double matrix[6];
    double opacity;
    const PoseClip *clips;
    uint32_t clipCount;
    int closed;
    const PoseSegment *segments;
    uint32_t segmentCount;
    PoseStyle style;
    double trim[2];
    double x;
    double y;
    DcStr text;
    double size;
    double colour;
    double weight;
    uint8_t align;              /* GRPH_ALIGN_*, left past its end */
    double maxWidth;
} PoseOp;

/* tooDeep when something nested past POSE_NESTING_MAX was left out, tooMany when the walk
   ended at POSE_WALKED_MAX members; the first instance's symbol its file has none of, and
   that file, when one was left out so. */
typedef struct PoseOps
{
    PoseOp *ops;
    uint32_t count;
    uint32_t cap;
    int tooDeep;
    int tooMany;
    DcStr missingSymbol;
    DcStr missingFile;
} PoseOps;

/* doc drawn as symbol, its drawing for 0; library the files its instances name. used, when
   not 0, of givenCount, each set 1 when its given set an input of a symbol drawn. */
typedef struct PoseRequest
{
    const GrphDoc *doc;
    const GrphSymbol *symbol;
    const Library *library;
    const PoseGiven *given;
    uint32_t givenCount;
    uint8_t *used;
    double time;
} PoseRequest;

/* The symbol doc is drawn as: the one named; with none named, none, its drawing, when it
   draws something outside its symbols, else its first. DC_ERR_NOT_FOUND when no symbol
   has the name. */
DcStatus Pose_Root(const GrphDoc *doc, DcStr name, const GrphSymbol **symbol);

/* DC_OK: ops made in arena. DC_ERR_NO_SPACE when arena is too small. */
DcStatus Pose_Make(const PoseRequest *request, Arena *arena, PoseOps *ops);

/* A path's length in its frame: arcs exact, cubics by 32 chords; a closed path's every
   outline closed. */
double Pose_LengthOf(const PoseSegment *segments, uint32_t count, int closed);

/* A light's colour as sRGB 0 to 255, not clamped; 0 when it gives none. */
int Pose_LightColour(PoseValue value, double rgb[3]);

#endif /* POSE_H */
