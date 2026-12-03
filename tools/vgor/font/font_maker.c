/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* vgor's font made from a font's TrueType files by HarfBuzz: each weight's glyphs of the
   characters labels use, their outlines and advances in the font's units, and the kerning
   of each pair as HarfBuzz shapes the two, written as the C source of the font part's data.

     vgor_font_maker tools/vgor/font/inter.c 400=Inter-Regular.ttf 500=Inter-Medium.ttf 600=Inter-SemiBold.ttf

   Run by hand when the font changes; the data it writes is kept in the tree. */

#include <hb.h>
#include <hb-ot.h>
#include "dc_mem.h"
#include "pl.h"
#include "u_sstream_ex.h"

#define MAKER_FILE_MAX (4u * 1024u * 1024u)
#define MAKER_OUT_MAX (16u * 1024u * 1024u)
#define MAKER_GLYPHS_MAX 512u
#define MAKER_OPS_MAX (256u * 1024u)
#define MAKER_POINTS_MAX (1024u * 1024u)
#define MAKER_KERNS_MAX (128u * 1024u)
#define MAKER_FACES_MAX 4u
#define MAKER_PER_LINE 16u

/* ASCII, Latin-1 and Windows-1252's others, dashes, quotes, the thin spaces, arrows and the
   minus: ranges of characters, first and last. */
static const uint32_t s_ranges[][2] = {
    { 0x20, 0x7E }, { 0xA0, 0xFF }, { 0x152, 0x153 }, { 0x160, 0x161 }, { 0x178, 0x178 }, { 0x17D, 0x17E },
    { 0x192, 0x192 }, { 0x2C6, 0x2C6 }, { 0x2DC, 0x2DC }, { 0x2009, 0x2009 }, { 0x2013, 0x2014 },
    { 0x2018, 0x201A }, { 0x201C, 0x201E }, { 0x2020, 0x2022 }, { 0x2026, 0x2026 }, { 0x202F, 0x202F },
    { 0x2030, 0x2030 }, { 0x2039, 0x203A }, { 0x20AC, 0x20AC }, { 0x2122, 0x2122 }, { 0x2190, 0x2193 },
    { 0x2212, 0x2212 }
};

typedef struct MakerGlyph
{
    uint32_t codepoint;
    hb_codepoint_t id;
    uint32_t advance;
    uint32_t firstOp;
    uint32_t opCount;
    uint32_t firstPoint;
} MakerGlyph;

typedef struct MakerKern
{
    uint32_t left;
    uint32_t right;
    int32_t value;
} MakerKern;

typedef struct MakerFace
{
    uint32_t weight;
    int32_t unitsPerEm;
    int32_t ascent;
    int32_t descent;
    MakerGlyph glyphs[MAKER_GLYPHS_MAX];
    uint32_t glyphCount;
    MakerKern kerns[MAKER_KERNS_MAX];
    uint32_t kernCount;
    uint8_t ops[MAKER_OPS_MAX];
    uint32_t opCount;
    int16_t points[MAKER_POINTS_MAX];
    uint32_t pointCount;
    int failed;
} MakerFace;

static uint8_t s_file[MAKER_FILE_MAX];
static char s_out[MAKER_OUT_MAX];
static MakerFace s_faces[MAKER_FACES_MAX];

static void makerSay(const char *text)
{
    (void)Pl_ConsoleWrite(text, Dc_strnlen(text, 256));
}

static void makerOp(MakerFace *face, uint8_t op, const float *xy, uint32_t count)
{
    uint32_t i;
    float v;

    if (face->opCount == MAKER_OPS_MAX || face->pointCount + 2u * count > MAKER_POINTS_MAX)
    {
        face->failed = 1;
        return;
    }

    face->ops[face->opCount] = op;
    face->opCount++;

    for (i = 0; i < 2u * count; i++)
    {
        v = xy[i];

        if (v >= 0.0f)
            v += 0.5f;
        else
            v -= 0.5f;

        face->points[face->pointCount] = (int16_t)v;
        face->pointCount++;
    }
}

static void makerMove(hb_draw_funcs_t *funcs, void *data, hb_draw_state_t *state, float x, float y, void *user)
{
    float xy[2];

    (void)funcs;
    (void)state;
    (void)user;
    xy[0] = x;
    xy[1] = y;
    makerOp(data, 0, xy, 1);
}

static void makerLine(hb_draw_funcs_t *funcs, void *data, hb_draw_state_t *state, float x, float y, void *user)
{
    float xy[2];

    (void)funcs;
    (void)state;
    (void)user;
    xy[0] = x;
    xy[1] = y;
    makerOp(data, 1, xy, 1);
}

static void makerQuad(hb_draw_funcs_t *funcs, void *data, hb_draw_state_t *state, float cx, float cy, float x, float y,
                      void *user)
{
    float xy[4];

    (void)funcs;
    (void)state;
    (void)user;
    xy[0] = cx;
    xy[1] = cy;
    xy[2] = x;
    xy[3] = y;
    makerOp(data, 2, xy, 2);
}

/* A cubic, which TrueType outlines have none of, refused. */
static void makerCubic(hb_draw_funcs_t *funcs, void *data, hb_draw_state_t *state, float c1x, float c1y, float c2x,
                       float c2y, float x, float y, void *user)
{
    MakerFace *face = data;

    (void)funcs;
    (void)state;
    (void)c1x;
    (void)c1y;
    (void)c2x;
    (void)c2y;
    (void)x;
    (void)y;
    (void)user;
    face->failed = 1;
}

static void makerGlyph(MakerFace *face, hb_font_t *font, hb_draw_funcs_t *draw, uint32_t codepoint,
                       hb_codepoint_t id)
{
    MakerGlyph *glyph = &face->glyphs[face->glyphCount];

    glyph->codepoint = codepoint;
    glyph->id = id;
    glyph->advance = (uint32_t)hb_font_get_glyph_h_advance(font, id);
    glyph->firstOp = face->opCount;
    glyph->firstPoint = face->pointCount;
    hb_font_draw_glyph(font, id, draw, face);
    glyph->opCount = face->opCount - glyph->firstOp;
    face->glyphCount++;
}

/* What the second of a pair moves along as HarfBuzz shapes them, when it shapes them as
   themselves. */
static int makerPair(hb_font_t *font, hb_buffer_t *buffer, const MakerGlyph *a, const MakerGlyph *b, int32_t *value)
{
    hb_codepoint_t text[2];
    hb_glyph_info_t *infos;
    hb_glyph_position_t *positions;
    unsigned int count;

    text[0] = a->codepoint;
    text[1] = b->codepoint;
    hb_buffer_clear_contents(buffer);
    hb_buffer_add_codepoints(buffer, text, 2, 0, 2);
    hb_buffer_guess_segment_properties(buffer);
    hb_shape(font, buffer, 0, 0);
    infos = hb_buffer_get_glyph_infos(buffer, &count);
    positions = hb_buffer_get_glyph_positions(buffer, &count);

    if (count != 2 || infos[0].codepoint != a->id || infos[1].codepoint != b->id)
        return 0;

    *value = positions[0].x_advance + positions[1].x_advance - (int32_t)a->advance - (int32_t)b->advance;
    return 1;
}

static int makerFace(MakerFace *face, const char *path)
{
    hb_draw_funcs_t *draw = hb_draw_funcs_create();
    hb_buffer_t *buffer = hb_buffer_create();
    hb_blob_t *blob;
    hb_face_t *hbFace;
    hb_font_t *font;
    hb_position_t position;
    hb_codepoint_t id;
    uint32_t length = 0;
    uint32_t r;
    uint32_t c;
    uint32_t i;
    uint32_t j;
    int32_t value;

    if (Pl_ReadFile(path, s_file, MAKER_FILE_MAX, &length) != DC_OK)
        return 0;

    blob = hb_blob_create((const char *)s_file, length, HB_MEMORY_MODE_READONLY, 0, 0);
    hbFace = hb_face_create(blob, 0);
    font = hb_font_create(hbFace);
    face->unitsPerEm = (int32_t)hb_face_get_upem(hbFace);
    hb_font_set_scale(font, face->unitsPerEm, face->unitsPerEm);
    hb_draw_funcs_set_move_to_func(draw, makerMove, 0, 0);
    hb_draw_funcs_set_line_to_func(draw, makerLine, 0, 0);
    hb_draw_funcs_set_quadratic_to_func(draw, makerQuad, 0, 0);
    hb_draw_funcs_set_cubic_to_func(draw, makerCubic, 0, 0);

    if (hb_ot_metrics_get_position(font, HB_OT_METRICS_TAG_HORIZONTAL_ASCENDER, &position))
        face->ascent = position;

    if (hb_ot_metrics_get_position(font, HB_OT_METRICS_TAG_HORIZONTAL_DESCENDER, &position))
        face->descent = position;

    makerGlyph(face, font, draw, 0, 0);

    for (r = 0; r < sizeof(s_ranges) / sizeof(s_ranges[0]); r++)
    {
        for (c = s_ranges[r][0]; c <= s_ranges[r][1]; c++)
        {
            if (hb_font_get_nominal_glyph(font, c, &id) && face->glyphCount < MAKER_GLYPHS_MAX)
                makerGlyph(face, font, draw, c, id);
        }
    }

    for (i = 1; i < face->glyphCount; i++)
    {
        for (j = 1; j < face->glyphCount; j++)
        {
            if (makerPair(font, buffer, &face->glyphs[i], &face->glyphs[j], &value) && value != 0 &&
                face->kernCount < MAKER_KERNS_MAX)
            {
                face->kerns[face->kernCount].left = i;
                face->kerns[face->kernCount].right = j;
                face->kerns[face->kernCount].value = value;
                face->kernCount++;
            }
        }
    }

    hb_buffer_destroy(buffer);
    hb_font_destroy(font);
    hb_face_destroy(hbFace);
    hb_blob_destroy(blob);
    hb_draw_funcs_destroy(draw);
    return !face->failed && face->kernCount < MAKER_KERNS_MAX && face->glyphCount < MAKER_GLYPHS_MAX;
}

static void makerNumber(U_SStream *ss, long long value, uint32_t index)
{
    if (index > 0)
        U_sstream_put_str(ss, ",");

    if (index % MAKER_PER_LINE == 0)
        U_sstream_put_str(ss, "\n    ");
    else
        U_sstream_put_str(ss, " ");

    U_sstream_put_longlong(ss, value);
}

static void makerWrite(U_SStream *ss, uint32_t faceCount)
{
    const MakerFace *face;
    uint32_t f;
    uint32_t i;

    U_sstream_put_str(ss, "/*\n * Copyright (c) 2016 The Inter Project Authors (https://github.com/rsms/inter)\n"
                          " *\n * This Font Software is licensed under the SIL Open Font License, Version 1.1.\n */\n\n"
                          "/* Inter's outlines, advances and kerning, made by vgor_font_maker; not edited. */\n\n"
                          "#include \"font.h\"\n");

    for (f = 0; f < faceCount; f++)
    {
        face = &s_faces[f];
        U_sstream_put_str(ss, "\nstatic const uint8_t s_ops");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, "[] = {");

        for (i = 0; i < face->opCount; i++)
            makerNumber(ss, face->ops[i], i);

        U_sstream_put_str(ss, "\n};\n\nstatic const int16_t s_points");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, "[] = {");

        for (i = 0; i < face->pointCount; i++)
            makerNumber(ss, face->points[i], i);

        U_sstream_put_str(ss, "\n};\n\nstatic const FontGlyph s_glyphs");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, "[] = {");

        for (i = 0; i < face->glyphCount; i++)
        {
            if (i > 0)
                U_sstream_put_str(ss, ",");

            U_sstream_put_str(ss, "\n    { ");
            U_sstream_put_longlong(ss, face->glyphs[i].codepoint);
            U_sstream_put_str(ss, ", ");
            U_sstream_put_longlong(ss, face->glyphs[i].advance);
            U_sstream_put_str(ss, ", ");
            U_sstream_put_longlong(ss, face->glyphs[i].firstOp);
            U_sstream_put_str(ss, ", ");
            U_sstream_put_longlong(ss, face->glyphs[i].opCount);
            U_sstream_put_str(ss, ", ");
            U_sstream_put_longlong(ss, face->glyphs[i].firstPoint);
            U_sstream_put_str(ss, " }");
        }

        U_sstream_put_str(ss, "\n};\n\nstatic const FontKern s_kerns");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, "[] = {");

        for (i = 0; i < face->kernCount; i++)
        {
            if (i > 0)
                U_sstream_put_str(ss, ",");

            if (i % 4u == 0)
                U_sstream_put_str(ss, "\n    ");
            else
                U_sstream_put_str(ss, " ");

            U_sstream_put_str(ss, "{ ");
            U_sstream_put_longlong(ss, face->kerns[i].left);
            U_sstream_put_str(ss, ", ");
            U_sstream_put_longlong(ss, face->kerns[i].right);
            U_sstream_put_str(ss, ", ");
            U_sstream_put_longlong(ss, face->kerns[i].value);
            U_sstream_put_str(ss, " }");
        }

        U_sstream_put_str(ss, "\n};\n");
    }

    U_sstream_put_str(ss, "\nstatic const FontFace s_faces[] = {");

    for (f = 0; f < faceCount; f++)
    {
        face = &s_faces[f];

        if (f > 0)
            U_sstream_put_str(ss, ",");

        U_sstream_put_str(ss, "\n    { ");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, ", ");
        U_sstream_put_longlong(ss, face->unitsPerEm);
        U_sstream_put_str(ss, ", ");
        U_sstream_put_longlong(ss, face->ascent);
        U_sstream_put_str(ss, ", ");
        U_sstream_put_longlong(ss, face->descent);
        U_sstream_put_str(ss, ", s_glyphs");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, ", ");
        U_sstream_put_longlong(ss, face->glyphCount);
        U_sstream_put_str(ss, ", s_kerns");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, ", ");
        U_sstream_put_longlong(ss, face->kernCount);
        U_sstream_put_str(ss, ", s_ops");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, ", ");
        U_sstream_put_longlong(ss, face->opCount);
        U_sstream_put_str(ss, ", s_points");
        U_sstream_put_longlong(ss, face->weight);
        U_sstream_put_str(ss, ", ");
        U_sstream_put_longlong(ss, face->pointCount);
        U_sstream_put_str(ss, " }");
    }

    U_sstream_put_str(ss, "\n};\n\nconst FontFace *FontData_Faces(uint32_t *count)\n{\n"
                          "    *count = sizeof(s_faces) / sizeof(s_faces[0]);\n    return s_faces;\n}\n");
}

int main(int argc, char **argv)
{
    U_SStream ss;
    uint32_t faceCount = 0;
    uint32_t equals;
    const char *end;
    int error = 0;
    int a;

    if (argc < 3 || argc - 2 > (int)MAKER_FACES_MAX)
    {
        makerSay("vgor_font_maker <out.c> <weight>=<file.ttf>...\n");
        return 2;
    }

    for (a = 2; a < argc; a++)
    {
        for (equals = 0; argv[a][equals] != '\0' && argv[a][equals] != '='; equals++)
            continue;

        s_faces[faceCount].weight = (uint32_t)U_strtol(argv[a], equals, &end, &error);

        if (argv[a][equals] != '=' || error != 0 ||
            (faceCount > 0 && s_faces[faceCount].weight <= s_faces[faceCount - 1u].weight) || !makerFace(&s_faces[faceCount], argv[a] + equals + 1))
        {
            makerSay("vgor_font_maker: a face is not made, or not heavier than the last: ");
            makerSay(argv[a]);
            makerSay("\n");
            return 1;
        }

        faceCount++;
    }

    U_sstream_init(&ss, s_out, MAKER_OUT_MAX);
    makerWrite(&ss, faceCount);
    if (ss.status != U_SSTREAM_OK || Pl_WriteFile(argv[1], (const uint8_t *)s_out, ss.pos, 0) != DC_OK)
    {
        makerSay("vgor_font_maker: the data is not written\n");
        return 1;
    }

    return 0;
}
