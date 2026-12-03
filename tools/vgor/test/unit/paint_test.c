/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The painter: its themes the browser's painter's, read from its source; a ramp's colours
   mixed in OKLab as the browser mixes them; a view fitted as the browser fits it; and a
   hairline, a glow and a hatch painted where they belong. */

#include "check.h"
#include "dc_mem.h"
#include "paint.h"

#define TEST_ARENA_SIZE (4u * 1024u * 1024u)
#define TEST_SOURCE_MAX (64u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static char s_source[TEST_SOURCE_MAX];

/* The colours of a theme's array in the browser's painter, '#rrggbb' in turn after its
   name and a key: their count. */
static uint32_t testColoursOf(DcStr source, const char *theme, const char *key, uint32_t *out, uint32_t max)
{
    DcStr name = DcStr_Make(theme, Dc_strnlen(theme, 64));
    DcStr field = DcStr_Make(key, Dc_strnlen(key, 64));
    uint32_t at = 0;
    uint32_t count = 0;
    uint32_t i;
    uint32_t v;
    char c;

    while (at + name.length < source.length && Dc_memcmp(source.text + at, name.text, name.length) != 0)
        at++;

    while (at + field.length < source.length && Dc_memcmp(source.text + at, field.text, field.length) != 0)
        at++;

    while (at < source.length && source.text[at] != ']' && count < max)
    {
        if (source.text[at] == '#' && at + 7u < source.length)
        {
            v = 0;

            for (i = 1; i <= 6; i++)
            {
                c = source.text[at + i];
                v <<= 4;

                if (c >= '0' && c <= '9')
                    v |= (uint32_t)(c - '0');
                else
                    v |= (uint32_t)(c - 'a' + 10);
            }

            out[count] = v;
            count++;
        }

        at++;
    }

    return count;
}

static void testThemes(void)
{
    uint32_t colours[16];
    uint32_t length = 0;
    DcStr source;
    const PaintTheme *light = Paint_Theme(0);
    const PaintTheme *dark = Paint_Theme(1);
    uint32_t i;

    CHECK(Check_ReadFile("webapp/js/grph-paint.js", (uint8_t *)s_source, TEST_SOURCE_MAX, &length), "the painter read");
    source = DcStr_Make(s_source, length);
    CHECK(testColoursOf(source, "THEME_LIGHT = {", "colours:", colours, 16) == PAINT_COLOURS, "ten light colours");

    for (i = 0; i < PAINT_COLOURS; i++)
        CHECK(light->colours[i] == colours[i], "a light colour the browser's");

    CHECK(testColoursOf(source, "THEME_DARK = {", "colours:", colours, 16) == PAINT_COLOURS, "ten dark colours");

    for (i = 0; i < PAINT_COLOURS; i++)
        CHECK(dark->colours[i] == colours[i], "a dark colour the browser's");

    CHECK(testColoursOf(source, "THEME_LIGHT = {", "ramps: [null, [", colours, 4) == 4 &&
              Dc_memcmp(colours, light->ramps[1], sizeof(colours[0]) * 4) == 0,
          "the temperature's ramp the browser's");
    CHECK(light->rampStops[0] == 0 && light->rampStops[2] == 3 && light->rampStops[3] == 3 && dark->rampStops[1] == 4,
          "ramp 0 none, the others their stops");
}

static void testRamps(void)
{
    static const double places[] = { 0, 0.1, 0.25, 0.4, 0.5, 0.66, 0.9, 1, 1.5, -1 };
    static const uint32_t expected[3][10] = {
        { 0x3b6fb6, 0x4583bc, 0x55a0c5, 0x80b5b8, 0xaabc9c, 0xe7c25e, 0xe07939, 0xd9572b, 0xd9572b, 0x3b6fb6 },
        { 0xd8c9a3, 0xc7c5ac, 0xadbeb8, 0x92b7c2, 0x7fb2c9, 0x669cbc, 0x407ca8, 0x2f6f9f, 0x2f6f9f, 0xd8c9a3 },
        { 0x57554f, 0x6c6753, 0x8d8258, 0xb09f5a, 0xc8b25a, 0xd9c160, 0xf4d96a, 0xffe36e, 0xffe36e, 0x57554f }
    };
    const PaintTheme *theme = Paint_Theme(0);
    uint32_t r;
    uint32_t p;

    for (r = 0; r < 3; r++)
    {
        for (p = 0; p < 10; p++)
            CHECK(Paint_RampColour(theme->ramps[r + 1u], theme->rampStops[r + 1u], places[p]) == expected[r][p],
                  "a ramp's colour the browser's, its ends held");
    }

    CHECK(Paint_RampColour(theme->ramps[1], 1, 0.7) == theme->ramps[1][0], "a ramp of one stop that stop");
}

static int testView(const double box[4], double w, double h, const double *expected)
{
    double view[6];
    uint32_t i;

    Paint_Fit(box, w, h, 16.0, view);

    for (i = 0; i < 6; i++)
    {
        if (view[i] - expected[i] > 1e-9 || expected[i] - view[i] > 1e-9)
            return 0;
    }

    return 1;
}

static void testFit(void)
{
    static const double box[4] = { 10, 20, 110, 70 };
    static const double fitted[6] = { 4.48, 0, 0, 4.48, -28.800000000000033, -41.60000000000002 };
    static const double point[4] = { 0, 0, 0, 0 };
    static const double centred[6] = { 68, 0, 0, 68, 16, 16 };

    CHECK(testView(box, 480, 320, fitted), "a box fitted, its margin kept, the narrower way filled");
    CHECK(testView(point, 100, 100, centred), "a box of no size as one of 1");
}

static uint8_t testAlphaOf(const RasterCanvas *canvas, uint32_t x, uint32_t y, uint32_t channel)
{
    return canvas->pixels[(y * canvas->width + x) * 4u + channel];
}

static void testHairlineGlowHatch(void)
{
    static const double view[6] = { 2.0, 0.0, 0.0, 2.0, 0.0, 0.0 };
    static const double clear[4] = { 0.0, 0.0, 0.0, 0.0 };
    PoseSegment square[5];
    PoseSegment line[2];
    PoseOps ops;
    PoseOp op[3];
    RasterCanvas canvas;

    Dc_memset(square, 0, sizeof(square));
    Dc_memset(line, 0, sizeof(line));
    Dc_memset(op, 0, sizeof(op));
    square[0].kind = POSE_SEGMENT_MOVE;
    square[1].kind = POSE_SEGMENT_LINE;
    square[1].x = 20;
    square[2].kind = POSE_SEGMENT_LINE;
    square[2].x = 20;
    square[2].y = 20;
    square[3].kind = POSE_SEGMENT_LINE;
    square[3].y = 20;
    line[0].kind = POSE_SEGMENT_MOVE;
    line[0].y = 25.25;
    line[1].kind = POSE_SEGMENT_LINE;
    line[1].x = 30;
    line[1].y = 25.25;

    op[0].kind = POSE_OP_PATH;
    op[0].matrix[0] = 1.0;
    op[0].matrix[3] = 1.0;
    op[0].opacity = 1.0;
    op[0].closed = 1;
    op[0].segments = square;
    op[0].segmentCount = 4;
    op[0].style.fillKind = GRPH_FILL_GLOW;
    op[0].style.fill.index = 5;
    op[0].style.line = GRPH_LINE_NONE;
    op[0].trim[1] = 1.0;
    op[1] = op[0];
    op[1].matrix[4] = 30.0;
    op[1].style.fillKind = GRPH_FILL_HATCHED;
    op[1].style.fill.index = 0;
    op[2] = op[0];
    op[2].closed = 0;
    op[2].segments = line;
    op[2].segmentCount = 2;
    op[2].style.fillKind = GRPH_FILL_NONE;
    op[2].style.line = GRPH_LINE_SOLID;
    op[2].style.width = 0.0;
    op[2].style.stroke.index = 8;
    ops.ops = op;
    ops.count = 3;
    ops.cap = 3;
    ops.tooDeep = 0;

    Arena_Reset(&s_arena);
    CHECK(Raster_CanvasInit(&canvas, 120, 60, &s_arena) == DC_OK, "a canvas");
    Raster_Clear(&canvas, clear);
    CHECK(Paint_Ops(&canvas, &ops, view, Paint_Theme(0), &s_arena) == DC_OK, "painted");
    CHECK(testAlphaOf(&canvas, 20, 20, 3) > 240 && testAlphaOf(&canvas, 39, 20, 3) < 20 &&
              testAlphaOf(&canvas, 1, 1, 3) < 5,
          "a glow opaque at its middle, faint toward its edge, none at its corner");
    CHECK(testAlphaOf(&canvas, 20, 20, 0) == testAlphaOf(&canvas, 20, 20, 3) * 0xf8 / 255 ||
              testAlphaOf(&canvas, 20, 20, 0) == testAlphaOf(&canvas, 20, 20, 3) * 0xf8 / 255 + 1,
          "in the amber");
    CHECK(testAlphaOf(&canvas, 70, 20, 3) > 0 || testAlphaOf(&canvas, 71, 20, 3) > 0 || testAlphaOf(&canvas, 72, 20, 3) > 0,
          "a hatch's lines");
    CHECK(testAlphaOf(&canvas, 30, 50, 3) == 255 && testAlphaOf(&canvas, 30, 51, 3) == 0 &&
              testAlphaOf(&canvas, 30, 49, 3) == 0,
          "a line of width 0 a pixel wide, whatever the view");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testThemes();
    testRamps();
    testFit();
    testHairlineGlowHatch();
    return Check_Finish("vgor.paint");
}
