/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The raster, by area: a canvas's alpha summed is the area painted, which geometry gives.
   Fills by the nonzero rule, through clips; strokes capped, joined, mitered up to their
   limit, dashed and dotted; a gradient's and a tile's colours; a transformed line; a
   canvas's arcs; and the room a fill takes the same however tall the canvas. */

#include "check.h"
#include "dc_mem.h"
#include "raster.h"

#define TEST_ARENA_SIZE (8u * 1024u * 1024u)
#define TEST_SIZE 64u
#define TEST_PI 3.141592653589793
#define TEST_TOLERANCE 0.02

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
ARENA_STORAGE(s_scratchStorage, 64u * 1024u);
static Arena s_arena;
static Arena s_scratch;
static RasterCanvas s_canvas;

static const double s_clear[4] = { 0.0, 0.0, 0.0, 0.0 };

static double testNaN(void)
{
    double zero = 0.0;

    return zero / zero;
}

static void testCanvas(uint32_t width, uint32_t height)
{
    Arena_Reset(&s_arena);
    CHECK(Raster_CanvasInit(&s_canvas, width, height, &s_arena) == DC_OK, "a canvas");
    Raster_Clear(&s_canvas, s_clear);
}

static RasterSource testWhite(void)
{
    RasterSource source;

    Dc_memset(&source, 0, sizeof(source));
    source.kind = RASTER_SOURCE_COLOUR;
    source.rgba[0] = 1.0;
    source.rgba[1] = 1.0;
    source.rgba[2] = 1.0;
    source.rgba[3] = 1.0;
    return source;
}

static double testArea(void)
{
    double area = 0.0;
    uint32_t i;

    for (i = 0; i < s_canvas.width * s_canvas.height; i++)
        area += s_canvas.pixels[i * 4u + 3u] / 255.0;

    return area;
}

static uint8_t testAlpha(uint32_t x, uint32_t y)
{
    return s_canvas.pixels[(y * s_canvas.width + x) * 4u + 3u];
}

static int testNear(double value, double expected, double within)
{
    return value - expected <= within && expected - value <= within;
}

static void testFill(const RasterLine *shape, const RasterLine *const *clips, uint32_t clipCount)
{
    RasterSource white = testWhite();

    CHECK(Raster_Fill(&s_canvas, shape, clips, clipCount, &white, 1.0, &s_scratch) == DC_OK, "filled");
}

static void testRect(RasterLine *line, double x0, double y0, double x1, double y1, int reversed)
{
    Raster_LineMove(line, x0, y0);

    if (reversed)
    {
        Raster_LineTo(line, x0, y1);
        Raster_LineTo(line, x1, y1);
        Raster_LineTo(line, x1, y0);
    }
    else
    {
        Raster_LineTo(line, x1, y0);
        Raster_LineTo(line, x1, y1);
        Raster_LineTo(line, x0, y1);
    }

    Raster_LineClose(line);
}

static void testFills(void)
{
    RasterLine line;
    RasterLine clip;
    const RasterLine *clips[1];

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 10.5, 10.5, 20.5, 30.5, 0);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 200.0, 0.5), "a rectangle's area, its edges half pixels");
    CHECK(testAlpha(15, 15) == 255 && testAlpha(10, 15) == 128 && testAlpha(10, 10) == 64 && testAlpha(9, 15) == 0,
          "inside whole, an edge half, a corner a quarter, outside none");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineArc(&line, 32.0, 32.0, 10.0, 0.0, 2.0 * TEST_PI, 0);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), TEST_PI * 100.0, 1.0), "a circle's area");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 10, 10, 20, 20, 0);
    testRect(&line, 15, 15, 25, 25, 0);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 175.0, 0.5), "two overlapping the same way, their union");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 10, 10, 30, 30, 0);
    testRect(&line, 15, 15, 25, 25, 1);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 300.0, 0.5), "one inside the other the other way, a hole");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineInit(&clip, &s_arena, 0.01);
    testRect(&line, 10, 10, 30, 30, 0);
    testRect(&clip, 0, 0, 20, 64, 1);
    clips[0] = &clip;
    testFill(&line, clips, 1);
    CHECK(testNear(testArea(), 200.0, 0.5), "a clip, either way round");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, -100, -100, 200, 20, 0);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 64.0 * 20.0, 0.5), "a shape past the canvas, its part on it");
}

static void testStroked(const RasterStroke *stroke, double x0, double y0, double x1, double y1, double expected,
                        const char *what)
{
    RasterLine line;
    RasterLine outline;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineInit(&outline, &s_arena, 0.01);
    Raster_LineMove(&line, x0, y0);
    Raster_LineTo(&line, x1, y1);
    Raster_Stroke(&line, stroke, &outline);
    testFill(&outline, 0, 0);
    CHECK(testNear(testArea(), expected, expected * TEST_TOLERANCE + 0.5), what);
}

static RasterStroke testStroke(double width, RasterCap cap, RasterJoin join)
{
    RasterStroke stroke;

    Dc_memset(&stroke, 0, sizeof(stroke));
    stroke.width = width;
    stroke.cap = cap;
    stroke.join = join;
    stroke.miterLimit = 10.0;
    return stroke;
}

static void testStrokes(void)
{
    static const double dashed[2] = { 4.0, 4.0 };
    static const double dotted[2] = { 0.0, 8.0 };
    RasterStroke stroke = testStroke(4.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);

    testStroked(&stroke, 10, 20, 30, 20, 80.0, "a butt line, its length by its width");
    stroke.cap = RASTER_CAP_SQUARE;
    testStroked(&stroke, 10, 20, 30, 20, 96.0, "square caps half its width further each end");
    stroke.cap = RASTER_CAP_ROUND;
    testStroked(&stroke, 10, 20, 30, 20, 80.0 + TEST_PI * 4.0, "round caps a half circle each end");
    testStroked(&stroke, 10, 10, 30, 40, 4.0 * 36.0555 + TEST_PI * 4.0, "a slant");

    stroke = testStroke(2.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);
    stroke.dashes = dashed;
    stroke.dashCount = 2;
    testStroked(&stroke, 10, 20, 50, 20, 40.0, "dashes, on half the length");
    CHECK(testAlpha(12, 20) == 255 && testAlpha(16, 20) == 0 && testAlpha(20, 20) == 255, "on, off, on");
    stroke.dashOffset = 2.0;
    testStroked(&stroke, 10, 20, 50, 20, 40.0, "dashes begun along their pattern");
    CHECK(testAlpha(10, 20) == 255 && testAlpha(13, 20) == 0 && testAlpha(17, 20) == 255, "half a dash first");
    stroke.dashCount = 1;
    stroke.dashOffset = 0.0;
    testStroked(&stroke, 10, 20, 50, 20, 40.0, "an odd count given twice");

    stroke = testStroke(4.0, RASTER_CAP_ROUND, RASTER_JOIN_MITER);
    stroke.dashes = dotted;
    stroke.dashCount = 2;
    testStroked(&stroke, 10, 20, 50, 20, 6.0 * TEST_PI * 4.0, "dots: dashes of no length, round");
    stroke.cap = RASTER_CAP_BUTT;
    testStroked(&stroke, 10, 20, 50, 20, 0.0, "nothing of them butt");

    stroke = testStroke(4.0, RASTER_CAP_ROUND, RASTER_JOIN_MITER);
    testStroked(&stroke, 20, 20, 20, 20, TEST_PI * 4.0, "a line of no length a dot of its round cap");
    stroke.cap = RASTER_CAP_BUTT;
    testStroked(&stroke, 20, 20, 20, 20, 0.0, "and nothing of a butt one");
}

static double testJoined(const RasterStroke *stroke, int closed)
{
    RasterLine line;
    RasterLine outline;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineInit(&outline, &s_arena, 0.01);

    if (closed)
    {
        testRect(&line, 20, 20, 40, 40, 0);
    }
    else
    {
        Raster_LineMove(&line, 10, 30);
        Raster_LineTo(&line, 40, 30);
        Raster_LineTo(&line, 10, 42);
    }

    Raster_Stroke(&line, stroke, &outline);
    testFill(&outline, 0, 0);
    return testArea();
}

static void testJoins(void)
{
    RasterStroke stroke = testStroke(2.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);
    double miter;
    double bevel;
    double round;

    CHECK(testNear(testJoined(&stroke, 1), 22.0 * 22.0 - 18.0 * 18.0, 0.5), "a closed square mitered, no gap");
    stroke.join = RASTER_JOIN_BEVEL;
    CHECK(testNear(testJoined(&stroke, 1), 22.0 * 22.0 - 18.0 * 18.0 - 4.0 * 0.5, 0.5), "beveled, a corner off each");
    stroke.join = RASTER_JOIN_ROUND;
    CHECK(testNear(testJoined(&stroke, 1), 22.0 * 22.0 - 18.0 * 18.0 - (4.0 - TEST_PI), 0.5),
          "rounded, a quarter circle each");

    stroke = testStroke(2.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);
    miter = testJoined(&stroke, 0);
    stroke.join = RASTER_JOIN_BEVEL;
    bevel = testJoined(&stroke, 0);
    stroke.join = RASTER_JOIN_ROUND;
    round = testJoined(&stroke, 0);
    CHECK(miter > round + 1.0 && round > bevel + 0.5, "a sharp turn's miter the longest, its bevel the least");
    stroke.join = RASTER_JOIN_MITER;
    stroke.miterLimit = 5.0;
    CHECK(testNear(testJoined(&stroke, 0), bevel, 0.5), "a miter past its limit beveled");
}

static void testSources(void)
{
    static const uint8_t tile[16] = { 255, 0, 0, 255, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0, 0, 255 };
    RasterSource source;
    RasterLine line;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 0, 0, 64, 64, 0);
    Dc_memset(&source, 0, sizeof(source));
    source.kind = RASTER_SOURCE_RADIAL;
    source.inverse[0] = 1.0;
    source.inverse[3] = 1.0;
    source.cx = 32.0;
    source.cy = 32.0;
    source.radius = 20.0;
    source.stopCount = 2;
    source.stops[0].rgba[0] = 1.0;
    source.stops[0].rgba[3] = 1.0;
    source.stops[1].offset = 1.0;
    source.stops[1].rgba[0] = 1.0;
    CHECK(Raster_Fill(&s_canvas, &line, 0, 0, &source, 1.0, &s_scratch) == DC_OK, "a gradient filled");
    CHECK(testAlpha(32, 32) > 245 && testNear(testAlpha(42, 32), 255.0 * 0.475, 2.0) && testAlpha(60, 32) == 0 &&
              testAlpha(0, 0) == 0,
          "opaque at its middle, half way half, nothing past its radius");
    CHECK(s_canvas.pixels[(32u * TEST_SIZE + 42u) * 4u] == testAlpha(42, 32) && s_canvas.pixels[(32u * TEST_SIZE + 42u) * 4u + 1u] == 0,
          "premultiplied");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Dc_memset(&source, 0, sizeof(source));
    source.kind = RASTER_SOURCE_TILE;
    source.inverse[0] = 1.0;
    source.inverse[3] = 1.0;
    source.tile = tile;
    source.tileWidth = 2;
    source.tileHeight = 2;
    CHECK(Raster_Fill(&s_canvas, &line, 0, 0, &source, 1.0, &s_scratch) == DC_OK, "a tile filled");
    CHECK(testAlpha(0, 0) == 255 && testAlpha(1, 0) == 0 && testAlpha(0, 1) == 0 && testAlpha(1, 1) == 255 &&
              testAlpha(62, 62) == 255 && testAlpha(63, 62) == 0,
          "repeated, its pixels on the canvas's");

    testCanvas(TEST_SIZE, TEST_SIZE);
    source = testWhite();
    CHECK(Raster_Fill(&s_canvas, &line, 0, 0, &source, 0.5, &s_scratch) == DC_OK &&
              Raster_Fill(&s_canvas, &line, 0, 0, &source, 0.5, &s_scratch) == DC_OK,
          "at half its alpha, twice");
    CHECK(testNear(testAlpha(10, 10), 191.25, 1.0), "blended over itself");
}

static void testTransformsAndArcs(void)
{
    static const double doubled[6] = { 2.0, 0.0, 0.0, 2.0, 10.0, 10.0 };
    static const double turned[6] = { 0.0, 1.0, -1.0, 0.0, 40.0, 10.0 };
    RasterLine line;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 0, 0, 10, 5, 0);
    Raster_LineTransform(&line, doubled);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 200.0, 0.5) && testAlpha(28, 18) == 255 && testAlpha(31, 18) == 0, "scaled and moved");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 0, 0, 20, 5, 0);
    Raster_LineTransform(&line, turned);
    testFill(&line, 0, 0);
    CHECK(testAlpha(37, 25) == 255 && testAlpha(37, 32) == 0 && testAlpha(41, 25) == 0, "turned a quarter");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineMove(&line, 32, 32);
    Raster_LineArc(&line, 32, 32, 20, 0.0, TEST_PI / 2.0, 0);
    Raster_LineClose(&line);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), TEST_PI * 100.0, 1.5) && testAlpha(40, 40) == 255 && testAlpha(24, 40) == 0,
          "a quarter clockwise, down and right on the canvas");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineMove(&line, 32, 32);
    Raster_LineArc(&line, 32, 32, 20, 0.0, TEST_PI / 2.0, 1);
    Raster_LineClose(&line);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 3.0 * TEST_PI * 100.0, 3.0), "three quarters anticlockwise");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineArc(&line, 32, 32, 20, 1.0, 1.0 + 2.0 * TEST_PI, 0);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 4.0 * TEST_PI * 100.0, 4.0), "angles 2 pi apart the whole circle");
}

static double testPolyline(const RasterStroke *stroke, const double *xy, uint32_t count, int closed)
{
    RasterLine line;
    RasterLine outline;
    uint32_t i;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineInit(&outline, &s_arena, 0.01);
    Raster_LineMove(&line, xy[0], xy[1]);

    for (i = 1; i < count; i++)
        Raster_LineTo(&line, xy[2u * i], xy[2u * i + 1u]);

    if (closed)
        Raster_LineClose(&line);

    Raster_Stroke(&line, stroke, &outline);
    testFill(&outline, 0, 0);
    return testArea();
}

static void testEdges(void)
{
    static const double there[6] = { 20, 32, 40, 32, 20, 32 };
    static const double back[6] = { 40, 32, 20, 32, 40, 32 };
    static const double pair[4] = { 20, 32, 40, 32 };
    static const double square[8] = { 10, 10, 50, 10, 50, 50, 10, 50 };
    static const double dashes[2] = { 30.0, 10.0 };
    static const double tiny[2] = { 1e-9, 1e-9 };
    RasterStroke stroke = testStroke(8.0, RASTER_CAP_BUTT, RASTER_JOIN_ROUND);
    double one;

    one = testPolyline(&stroke, there, 3, 0);
    CHECK(testNear(one, 160.0 + TEST_PI * 8.0, 1.0) && testNear(testPolyline(&stroke, back, 3, 0), one, 0.5),
          "a turn back joined round outside, whichever way it heads");

    stroke = testStroke(8.0, RASTER_CAP_SQUARE, RASTER_JOIN_BEVEL);
    CHECK(testNear(testPolyline(&stroke, pair, 2, 1), 160.0, 0.5), "a closed pair joined, not capped");

    stroke = testStroke(4.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);
    stroke.dashes = dashes;
    stroke.dashCount = 2;
    stroke.dashOffset = 10.0;
    testPolyline(&stroke, square, 4, 1);
    CHECK(testAlpha(9, 9) == 255, "a closed contour's last dash joined to its first, mitered");

    stroke = testStroke(2.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);
    stroke.dashes = tiny;
    stroke.dashCount = 2;
    CHECK(testNear(testPolyline(&stroke, pair, 2, 0), 40.0, 0.5), "dashes too many to walk stroked solid");
}

static void testDashEdges(void)
{
    static const double line[4] = { 10, 32, 50, 32 };
    static const double pattern[2] = { 4.0, 4.0 };
    static const double zeros[2] = { 0.0, 0.0 };
    double nan[2];
    RasterStroke stroke = testStroke(2.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);
    double forward;
    uint8_t first;

    nan[0] = testNaN();
    nan[1] = 4.0;
    stroke.dashes = pattern;
    stroke.dashCount = 2;
    stroke.dashOffset = 6.0;
    forward = testPolyline(&stroke, line, 2, 0);
    first = testAlpha(11, 32);
    stroke.dashOffset = -2.0;
    CHECK(testNear(testPolyline(&stroke, line, 2, 0), forward, 0.5) && testAlpha(11, 32) == first,
          "an offset before the pattern's start as its place in the period");
    stroke.dashOffset = 8000006.0;
    CHECK(testNear(testPolyline(&stroke, line, 2, 0), forward, 0.5), "an offset of many periods the same");
    stroke.dashOffset = 0.0;
    stroke.dashes = zeros;
    CHECK(testNear(testPolyline(&stroke, line, 2, 0), 80.0, 0.5), "dashes all 0 a solid line");
    stroke.dashes = nan;
    CHECK(testNear(testPolyline(&stroke, line, 2, 0), 80.0, 0.5), "a dash of no number a solid line");

    stroke = testStroke(6.0, RASTER_CAP_SQUARE, RASTER_JOIN_MITER);
    CHECK(testNear(testPolyline(&stroke, line, 1, 0), 0.0, 0.5), "a lone point no line");
}

/* An arc begun where the line is: its start a rounding off the point moved to, a segment of
   no way to head that must not join with a spike. */
static void testArcFromHere(void)
{
    RasterStroke stroke = testStroke(4.0, RASTER_CAP_BUTT, RASTER_JOIN_MITER);
    RasterLine line;
    RasterLine outline;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineInit(&outline, &s_arena, 0.01);
    Raster_LineMove(&line, 20.0 + 15.0 * 0.866025403784, 32.0 - 15.0 * 0.5);
    Raster_LineArc(&line, 20.0, 32.0, 15.0, -TEST_PI / 6.0, TEST_PI / 6.0, 0);
    Raster_Stroke(&line, &stroke, &outline);
    testFill(&outline, 0, 0);
    CHECK(testNear(testArea(), (TEST_PI / 3.0) / 2.0 * (17.0 * 17.0 - 13.0 * 13.0), 1.5),
          "a ring's sixth and nothing more, no spike where the arc began");
}

static void testThreeStops(void)
{
    RasterSource source;
    RasterLine line;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 0, 0, 64, 64, 0);
    Dc_memset(&source, 0, sizeof(source));
    source.kind = RASTER_SOURCE_RADIAL;
    source.inverse[0] = 1.0;
    source.inverse[3] = 1.0;
    source.cx = 32.0;
    source.cy = 32.0;
    source.radius = 20.0;
    source.stopCount = 3;
    source.stops[0].rgba[3] = 1.0;
    source.stops[1].offset = 0.55;
    source.stops[1].rgba[3] = 170.0 / 255.0;
    source.stops[2].offset = 1.0;
    CHECK(Raster_Fill(&s_canvas, &line, 0, 0, &source, 1.0, &s_scratch) == DC_OK, "a glow's gradient filled");
    CHECK(testNear(testAlpha(42, 32), 255.0 - 85.0 * 0.525 / 0.55, 2.0) &&
              testNear(testAlpha(37, 32), 255.0 - 85.0 * 0.275 / 0.55, 2.0) &&
              testNear(testAlpha(48, 32), 170.0 - 170.0 * (0.825 - 0.55) / 0.45, 2.0),
          "its middle stop at 0.55, mixed toward it");
}

static void testCurves(void)
{
    RasterLine line;
    RasterLine clips[20];
    const RasterLine *nested[20];
    uint32_t i;

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineMove(&line, 10, 40);
    Raster_LineQuad(&line, 30, 0, 50, 40);
    Raster_LineClose(&line);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 2.0 / 3.0 * 40.0 * 20.0, 1.0), "a quad's area, two thirds of its box");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    Raster_LineMove(&line, 10, 40);
    Raster_LineCubic(&line, 10, 0, 50, 0, 50, 40);
    Raster_LineClose(&line);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 960.0, 2.0), "a cubic's area");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 0, 0, 64, 64, 0);

    for (i = 0; i < 20; i++)
    {
        Raster_LineInit(&clips[i], &s_arena, 0.01);
        testRect(&clips[i], 10 + i, 10, 50, 50, 0);
        nested[i] = &clips[i];
    }

    testFill(&line, nested, 20);
    CHECK(testNear(testArea(), 21.0 * 40.0, 0.5), "twenty clips, their intersection");

    testCanvas(TEST_SIZE, TEST_SIZE);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 10, 10, 20, 20, 0);
    Raster_LineTo(&line, testNaN(), 5);
    Raster_LineTo(&line, 1e300, -1e300);
    testFill(&line, 0, 0);
    CHECK(testArea() >= 0.0, "points of no number or past any size, no harm");
}

static void testRoom(void)
{
    RasterLine line;

    CHECK(Raster_CanvasInit(&s_canvas, 0, 10, &s_arena) == DC_ERR_INVALID &&
              Raster_CanvasInit(&s_canvas, RASTER_SIZE_MAX + 1u, 10, &s_arena) == DC_ERR_INVALID,
          "no canvas of no size, nor past the most");
    testCanvas(64, 4096);
    Raster_LineInit(&line, &s_arena, 0.01);
    testRect(&line, 0, 0, 64, 4096, 0);
    testFill(&line, 0, 0);
    CHECK(testNear(testArea(), 64.0 * 4096.0, 0.5), "a tall canvas filled in the same small room");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK &&
              Arena_Init(&s_scratch, s_scratchStorage, 64u * 1024u) == DC_OK,
          "the arenas");
    testFills();
    testStrokes();
    testJoins();
    testSources();
    testTransformsAndArcs();
    testEdges();
    testDashEdges();
    testArcFromHere();
    testThreeStops();
    testCurves();
    testRoom();
    return Check_Finish("vgor.raster");
}
