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
#include "paint_inner.h"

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

static int testLines(const char *text, double maxWidth, const char *const *expected, uint32_t count)
{
    DcStr lines[16];
    DcStr all = DcStr_Make(text, Dc_strnlen(text, 256));
    uint32_t made;
    uint32_t i;

    if (PaintLabel_LinesMax(all) > 16)
        return 0;

    made = PaintLabel_Lines(Font_ForWeight(400), all, 10.0, maxWidth, lines);

    if (made != count)
        return 0;

    for (i = 0; i < count; i++)
    {
        if (!DcStr_EqualText(lines[i], expected[i]))
            return 0;
    }

    return 1;
}

static void testBreaking(void)
{
    static const char *const two[] = { "a label", "broken" };
    static const char *const word[] = { "unbreakable" };
    static const char *const feeds[] = { "one", "two", "" };
    static const char *const spaces[] = { "a  b" };
    static const char *const leading[] = { "a", "b" };
    static const char *const each[] = { "a", "label", "broken" };
    static const char *const whole[] = { "a label broken" };
    const FontFace *face = Font_ForWeight(400);
    double width = Font_Width(face, DC_STR("a label"), 10.0);
    DcStr *many;
    DcStr text;
    char *words;
    uint32_t i;

    CHECK(testLines("a label broken", width, two, 2), "broken between words, a line up to its width");
    CHECK(testLines("a label broken", width - 0.01, each, 3), "a word past the width on a line of its own");
    CHECK(testLines("unbreakable", 1.0, word, 1), "a word wider than the width not broken");
    CHECK(testLines("one\ntwo\n", 0.0, feeds, 3), "no width: at line feeds alone");
    CHECK(testLines("a label broken", -5.0, whole, 1), "a width below 0 none");
    CHECK(testLines(" a  b", 1000.0, spaces, 1), "a leading space dropped, spaces inside a line kept");
    CHECK(testLines(" a b", Font_Width(face, DC_STR("a"), 10.0), leading, 2), "a leading space no line of its own");

    Arena_Reset(&s_arena);
    words = Arena_Alloc(&s_arena, 20000u * 4u, 1);
    CHECK(words != 0, "room for 20000 words");

    for (i = 0; i < 20000u; i++)
        Dc_memcpy(words + i * 4u, "abc ", 4);

    text = DcStr_Make(words, 20000u * 4u - 1u);
    many = Arena_Alloc(&s_arena, PaintLabel_LinesMax(text) * (uint32_t)sizeof(DcStr), sizeof(void *));
    CHECK(many && PaintLabel_Lines(face, text, 10.0, 1e9, many) == 1 && many[0].length == text.length,
          "a label of 20000 words on one line, measured in passing");
}

/* The feature sheet's pose painted at each arena size from the least that holds it: no
   room, or the same pixels, never a picture silently short. */
static void testRoom(void)
{
    static const double view[6] = { 0.5, 0.0, 0.0, 0.5, 0.0, 0.0 };
    static uint8_t reference[160u * 120u * 4u];
    static uint8_t file[GRPH_FILE_MAX];
    double ground[4];
    GrphFaultAt fault;
    PoseRequest request;
    PoseOps ops;
    RasterCanvas canvas;
    GrphDoc doc;
    Arena room;
    ArenaMark mark;
    uint32_t length = 0;
    uint32_t size;
    uint32_t shortOnes = 0;
    uint32_t wrong = 0;
    void *rest;
    DcStatus status;

    Arena_Reset(&s_arena);
    CHECK(Check_ReadFile("docs/formats/graphics/conformance/features.grph", file, GRPH_FILE_MAX, &length) &&
              Grph_Read(file, length, &s_arena, &doc, &fault) == DC_OK,
          "the feature sheet read");
    Dc_memset(&request, 0, sizeof(request));
    request.doc = &doc;
    CHECK(Pose_Root(&doc, DC_STR(""), &request.symbol) == DC_OK &&
              Pose_Make(&request, &s_arena, &ops) == DC_OK,
          "posed");
    Paint_Ground(Paint_Theme(0), ground);
    CHECK(Raster_CanvasInit(&canvas, 160, 120, &s_arena) == DC_OK, "a canvas");
    Raster_Clear(&canvas, ground);
    mark = Arena_Mark(&s_arena);
    CHECK(Paint_Ops(&canvas, &ops, view, Paint_Theme(0), &s_arena) == DC_OK, "painted with room");
    Dc_memcpy(reference, canvas.pixels, sizeof(reference));

    for (size = 4096; size < 256u * 1024u; size += 1531u)
    {
        Arena_Rewind(&s_arena, mark);
        rest = Arena_Alloc(&s_arena, size, sizeof(double));

        if (!rest || Arena_Init(&room, rest, size) != DC_OK)
            continue;

        Raster_Clear(&canvas, ground);
        status = Paint_Ops(&canvas, &ops, view, Paint_Theme(0), &room);

        if (status == DC_ERR_NO_SPACE)
            shortOnes++;
        else if (status != DC_OK || Dc_memcmp(canvas.pixels, reference, sizeof(reference)) != 0)
            wrong++;
    }

    CHECK(shortOnes > 0 && wrong == 0, "at every arena size no room said, or the whole picture");
}

static void testBoundsAndColours(void)
{
    const PaintTheme *dark = Paint_Theme(1);
    const PaintTheme *light = Paint_Theme(0);
    PoseSegment segments[2];
    PoseColour colour;
    PoseOps ops;
    PoseOp op[2];
    double box[4];
    uint32_t rgb = 0;

    Dc_memset(segments, 0, sizeof(segments));
    Dc_memset(op, 0, sizeof(op));
    segments[0].kind = POSE_SEGMENT_MOVE;
    segments[0].x = 10;
    segments[0].y = 20;
    segments[1].kind = POSE_SEGMENT_LINE;
    segments[1].x = 30;
    segments[1].y = 20;
    op[0].kind = POSE_OP_PATH;
    op[0].matrix[0] = 1.0;
    op[0].matrix[3] = 1.0;
    op[0].segments = segments;
    op[0].segmentCount = 2;
    op[0].style.width = 4.0;
    op[1].kind = POSE_OP_TEXT;
    op[1].matrix[0] = 2.0;
    op[1].matrix[3] = 2.0;
    op[1].x = 100;
    op[1].y = 100;
    op[1].size = 10;
    op[1].text = DC_STR("ab");
    op[1].align = GRPH_ALIGN_RIGHT;
    ops.ops = op;
    ops.count = 2;
    CHECK(Paint_Bounds(&ops, box) && box[0] == 8.0 && box[1] == 18.0 && box[2] == 200.0 && box[3] == 225.0,
          "a path's box widened by half its width, a label's guessed, right aligned, through its frame");
    ops.count = 0;
    CHECK(!Paint_Bounds(&ops, box), "no ops, no box");

    Dc_memset(&colour, 0, sizeof(colour));
    colour.kind = POSE_COLOUR_INDEX;
    colour.index = 8;
    CHECK(PaintColour_Of(&colour, dark, &rgb) && rgb == 0xff6b6b, "a colour by number");
    colour.index = 3.5;
    CHECK(PaintColour_Of(&colour, light, &rgb) && rgb == light->colours[0], "a number of no colour the first");
    colour.kind = POSE_COLOUR_NO_RGB;
    CHECK(PaintColour_Of(&colour, light, &rgb) && rgb == light->colours[0], "a light's colour of none the first");
    colour.kind = POSE_COLOUR_RGB;
    colour.rgb[0] = 300.0;
    colour.rgb[1] = -40.0;
    colour.rgb[2] = 127.5;
    CHECK(PaintColour_Of(&colour, light, &rgb) && rgb == 0xff0080, "a light's colour clamped to its octets");
    colour.kind = POSE_COLOUR_RAMP;
    colour.index = 0;
    CHECK(!PaintColour_Of(&colour, light, &rgb), "ramp 0 paints nothing");
    colour.index = 2;
    colour.place = 1.0;
    CHECK(PaintColour_Of(&colour, dark, &rgb) && rgb == 0x2f6f9f, "the dark theme's ramps the light one's");
    CHECK(Paint_RampColour(light->ramps[1], 0, 0.5) == 0, "a ramp of no stops black");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testThemes();
    testRamps();
    testFit();
    testHairlineGlowHatch();
    testBreaking();
    testRoom();
    testBoundsAndColours();
    return Check_Finish("vgor.paint");
}
