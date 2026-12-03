/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The font: a text's width as Chrome measured it with Inter at 100 px, kerning in it; the
   face a weight picks; a character found or the glyph of none; UTF-8 read, a broken
   sequence as U+FFFD; and every glyph's outline inside the face's data. */

#include "check.h"
#include "font.h"

static int testWidth(double weight, const char *text, uint32_t length, double expected)
{
    double width = Font_Width(Font_ForWeight(weight), DcStr_Make(text, length), 100.0);

    return width - expected < 1e-3 && expected - width < 1e-3;
}

static void testWidths(void)
{
    CHECK(testWidth(400, "AV", 2, 131.1523) && testWidth(600, "AV", 2, 137.9883), "a pair kerned");
    CHECK(testWidth(400, "A", 1, 68.9941) && testWidth(400, "To", 2, 116.6992) && testWidth(400, "Wa", 2, 149.6094),
          "letters, and pairs");
    CHECK(testWidth(400, "K\xC3\xBC" "che left", 11, 474.4629) && testWidth(600, "K\xC3\xBC" "che left", 11, 487.6953),
          "a word of Latin-1 in two weights");
    CHECK(testWidth(400, "12:30", 5, 255.3223) && testWidth(400, "21.5 \xC2\xB0" "C", 8, 333.9844) &&
              testWidth(600, "21.5 \xC2\xB0" "C", 8, 339.9414),
          "a time, a temperature");
    CHECK(testWidth(400, "", 0, 0.0), "nothing, no width");
}

static void testFaces(void)
{
    uint32_t count;
    const FontFace *faces = FontData_Faces(&count);

    CHECK(count == 3 && faces[0].weight == 400 && faces[1].weight == 500 && faces[2].weight == 600, "three weights");
    CHECK(Font_ForWeight(100)->weight == 400 && Font_ForWeight(400)->weight == 400, "up to 400 the regular");
    CHECK(Font_ForWeight(450)->weight == 500 && Font_ForWeight(500)->weight == 500, "to 500 the medium");
    CHECK(Font_ForWeight(600)->weight == 600 && Font_ForWeight(900)->weight == 600, "past it the semi-bold");
    CHECK(Font_TopToBaseline(&faces[0], 100.0) > 80.06 && Font_TopToBaseline(&faces[0], 100.0) < 80.07,
          "the baseline where Chrome's top baseline puts it");
}

static void testGlyphs(void)
{
    const FontFace *face = Font_ForWeight(400);
    uint32_t g;
    uint32_t points = 0;
    uint32_t ops = 0;

    CHECK(face->glyphs[Font_Glyph(face, 'A')].codepoint == 'A' && Font_Glyph(face, 0x20AC) != 0 &&
              Font_Glyph(face, 0xFF) != 0 && Font_Glyph(face, 0x2212) != 0,
          "ASCII, the euro, Latin-1, the minus");
    CHECK(Font_Glyph(face, 0x4E00) == 0 && Font_Glyph(face, 0x1F600) == 0, "none for a character not carried");
    CHECK(Font_Kern(face, Font_Glyph(face, 'A'), Font_Glyph(face, 'V')) < 0 &&
              Font_Kern(face, Font_Glyph(face, 'H'), Font_Glyph(face, 'H')) == 0 &&
              face->kernCount < face->glyphCount * face->glyphCount / 4u,
          "a pair's kerning, none for most");

    for (g = 0; g < face->glyphCount; g++)
    {
        CHECK(face->glyphs[g].advance > 0 || face->glyphs[g].codepoint >= 0x300, "an advance");
        CHECK(g == 0 || face->glyphs[g].codepoint > face->glyphs[g - 1].codepoint, "by character");
        ops += face->glyphs[g].opCount;
        points = face->glyphs[g].firstPoint;
    }

    CHECK(ops > 0 && points > 0, "outlines");
}

static void testUtf8(void)
{
    static const char text[] = "a\xC3\xBC\xE2\x82\xAC\xF0\x9F\x98\x80\xC3";
    DcStr all = DcStr_Make(text, sizeof(text) - 1u);
    uint32_t at = 0;

    CHECK(Font_Next(all, &at) == 'a' && Font_Next(all, &at) == 0xFC && Font_Next(all, &at) == 0x20AC &&
              Font_Next(all, &at) == 0x1F600,
          "one to four octets");
    CHECK(Font_Next(all, &at) == 0xFFFD && at == all.length, "a sequence cut short");
    at = 0;
    CHECK(Font_Next(DC_STR("\x80" "b"), &at) == 0xFFFD && at == 1, "a continuation alone");
}

int main(void)
{
    testWidths();
    testFaces();
    testGlyphs();
    testUtf8();
    return Check_Finish("vgor.font");
}
