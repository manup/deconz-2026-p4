/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The pose's pieces, each as the browser's gives it: a label's number to its decimals
   exactly, an input given on a command line, a track's value eased between keys, a light's
   colour, a path's length; groups nested past the most drawn left out and said so, and a
   symbol that places itself drawn once. */

#include "check.h"
#include "dc_mem.h"
#include "pose.h"
#include "pose_inner.h"

#define TEST_ARENA_SIZE (1024u * 1024u)
#define TEST_NEST (POSE_NESTING_MAX + 6)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;

static int testNear(double a, double b)
{
    return a - b < 1e-9 && b - a < 1e-9;
}

static int testFixed(double value, uint32_t decimals, const char *expected)
{
    char out[POSE_FIXED_MAX];
    uint32_t length = PoseLabel_Fixed(value, decimals, out);

    return DcStr_EqualText(DcStr_Make(out, length), expected);
}

static void testToFixed(void)
{
    CHECK(testFixed(1.005, 2, "1.00"), "1.005 is a little below its half");
    CHECK(testFixed(99.995, 2, "100.00"), "99.995 a little above");
    CHECK(testFixed(1.45, 1, "1.4") && testFixed(123.456, 2, "123.46"), "rounded as the double is");
    CHECK(testFixed(2.5, 0, "3") && testFixed(-2.5, 0, "-3") && testFixed(0.5, 0, "1"), "a half away from 0");
    CHECK(testFixed(0.000001, 6, "0.000001") && testFixed(5e-7, 6, "0.000000"), "six decimals, the most");
    CHECK(testFixed(-0.04, 1, "-0.0") && testFixed(-1e-10, 3, "-0.000"), "a negative's sign kept");
    CHECK(testFixed(21.5, 1, "21.5") && testFixed(1234.5678, 3, "1234.568"), "a temperature, a reading");
    CHECK(testFixed(4503599627370497.0, 0, "4503599627370497"), "a whole number of 53 bits");
    CHECK(testFixed(1e21, 2, "1e+21") && testFixed(PoseMath_NaN(), 1, "NaN"), "past toFixed's digits, String()'s");
    CHECK(testFixed(21.5, 9, "21.500000"), "decimals past six as six");
}

static int testGiven(const char *text, PoseValueKind kind, double a, double b)
{
    PoseGiven given;

    return Pose_ParseGiven(DcStr_Make(text, Dc_strnlen(text, 64)), &given) == DC_OK && given.value.kind == kind &&
           given.value.a == a && given.value.b == b;
}

static int testRefused(const char *text)
{
    PoseGiven given;

    return Pose_ParseGiven(DcStr_Make(text, Dc_strnlen(text, 64)), &given) == DC_ERR_INVALID;
}

static void testParseGiven(void)
{
    PoseGiven given;

    CHECK(testGiven("state/bri=128", POSE_VALUE_NUMBER, 128.0, 0.0) &&
              testGiven("state/temperature=-12.5", POSE_VALUE_NUMBER, -12.5, 0.0),
          "a number");
    CHECK(testGiven("state/on=true", POSE_VALUE_NUMBER, 1.0, 0.0) &&
              testGiven("state/on=false", POSE_VALUE_NUMBER, 0.0, 0.0),
          "true and false as 1 and 0");
    CHECK(testGiven("c=xy:0.3,0.4", POSE_VALUE_XY, 0.3, 0.4) && testGiven("c=hs:49000,200", POSE_VALUE_HS, 49000.0, 200.0) &&
              testGiven("c=ct:300", POSE_VALUE_CT, 300.0, 0.0),
          "a light's colour");
    CHECK(Pose_ParseGiven(DC_STR("17/4:state/on=1"), &given) == DC_OK && given.chained &&
              DcStr_EqualText(given.chain, "17/4") && DcStr_EqualText(given.name, "state/on"),
          "to one instance by its chain");
    CHECK(Pose_ParseGiven(DC_STR(":state/on=1"), &given) == DC_OK && given.chained && given.chain.length == 0,
          "to the symbol drawn by the empty chain");
    CHECK(Pose_ParseGiven(DC_STR("state/on=1"), &given) == DC_OK && !given.chained, "to every instance unchained");
    CHECK(testRefused("state/on") && testRefused("=1") && testRefused("a=") && testRefused("a=1x") &&
              testRefused("a=foo") && testRefused("a=1e999"),
          "no name, no value, no number");
    CHECK(testRefused("c=xy:1") && testRefused("c=xy:1,2,3") && testRefused("c=ct:") && testRefused("c=zz:1") &&
              testRefused("c=hs:1,x"),
          "nor a colour of the wrong count or kind");
}

static void testTrack(void)
{
    static const GrphKey keys[] = {
        { 100, 0, GRPH_EASING_LINEAR, 0, 0, 0, 0 },
        { 300, 1000, GRPH_EASING_CUBIC, 420, 0, 580, 1000 },
        { 500, 0, GRPH_EASING_STEP, 0, 0, 0, 0 },
        { 600, 500, GRPH_EASING_LINEAR, 0, 0, 0, 0 }
    };
    static const double at[] = { 0, 100, 150, 200, 299, 300, 400, 550, 600, 700 };
    static const double eased[] = { 0, 0, 250, 500, 995, 1000, 500, 0, 500, 500 };
    static const double stepped[] = { 0, 0, 0, 0, 0, 1000, 1000, 0, 500, 500 };
    double value = -1.0;
    uint32_t i;

    for (i = 0; i < sizeof(at) / sizeof(at[0]); i++)
    {
        CHECK(PoseTrack_Value(keys, 4, at[i], 0, &value) && value == eased[i], "eased as the browser eases");
        CHECK(PoseTrack_Value(keys, 4, at[i], 1, &value) && value == stepped[i], "stepped, a key's until the next");
    }

    CHECK(!PoseTrack_Value(keys, 0, 10.0, 0, &value), "no keys, no value");
}

static int testColour(PoseValue value, double r, double g, double b)
{
    double rgb[3];

    return Pose_LightColour(value, rgb) && rgb[0] == r && rgb[1] == g && rgb[2] == b;
}

static PoseValue testValue(PoseValueKind kind, double a, double b)
{
    PoseValue value;

    value.kind = kind;
    value.a = a;
    value.b = b;
    return value;
}

static void testLightColour(void)
{
    double rgb[3];

    CHECK(testColour(testValue(POSE_VALUE_XY, 0.458, 0.41), 255, 173, 90), "xy");
    CHECK(!Pose_LightColour(testValue(POSE_VALUE_XY, 0.3, 0.0), rgb), "xy of no y gives none");
    CHECK(testColour(testValue(POSE_VALUE_CT, 175, 0), 255, 241, 229) &&
              testColour(testValue(POSE_VALUE_CT, 500, 0), 255, 137, 14) &&
              testColour(testValue(POSE_VALUE_CT, 153, 0), 255, 255, 251),
          "a colour temperature, warm to cold");
    CHECK(!Pose_LightColour(testValue(POSE_VALUE_CT, 0, 0), rgb), "ct 0 gives none");
    CHECK(testColour(testValue(POSE_VALUE_HS, 49000, 200), 152, 54, 255) &&
              testColour(testValue(POSE_VALUE_HS, 0, 254), 255, 0, 0),
          "hue and saturation");
    CHECK(testColour(testValue(POSE_VALUE_HS, 30000, 300), -46, 255, 179), "a saturation past 254 not clamped");
    CHECK(!Pose_LightColour(testValue(POSE_VALUE_HS, -10, 100), rgb), "a hue below 0 gives none");
    CHECK(!Pose_LightColour(PoseValue_Of(3.0), rgb), "a number is no light's colour");
}

static void testLength(void)
{
    PoseSegment segments[4];

    Dc_memset(segments, 0, sizeof(segments));
    segments[0].kind = POSE_SEGMENT_MOVE;
    segments[1].kind = POSE_SEGMENT_LINE;
    segments[1].x = 30;
    segments[1].y = 40;
    segments[2].kind = POSE_SEGMENT_ARC;
    segments[2].cx = 30;
    segments[2].r = 40;
    segments[2].a0 = POSE_PI / 2.0;
    segments[2].x = 70;
    segments[3].kind = POSE_SEGMENT_CUBIC;
    segments[3].x1 = 80;
    segments[3].x2 = 90;
    segments[3].y2 = 10;
    segments[3].x = 90;
    segments[3].y = 20;
    CHECK(testNear(Pose_LengthOf(segments, 4, 1), 236.0015111486012), "a line, an arc the long way, a cubic, closed");
    CHECK(testNear(Pose_LengthOf(segments, 2, 0), 50.0), "a line alone");
}

/* A drawing of groups nested count deep, a path in the deepest. */
static void testNesting(uint32_t count, uint32_t expectedOps, int expectedTooDeep)
{
    static GrphGroup groups[TEST_NEST];
    static DcStr texts[1];
    GrphPoint point = { 1, 0, 0, 0 };
    GrphStyle style = { 2, 10, 0, 0, 0, 0, 0, 0 };
    GrphPath path = { 3, 0, 2, 1, 0, 0, 0, 0 };
    PoseRequest request;
    PoseOps ops;
    GrphDoc doc;
    uint32_t i;

    Dc_memset(&doc, 0, sizeof(doc));
    Dc_memset(groups, 0, sizeof(groups));
    Dc_memset(&request, 0, sizeof(request));
    texts[0] = DC_STR("");

    for (i = 0; i < count; i++)
    {
        groups[i].id = 100 + i;
        groups[i].parent = 99 + i;
        groups[i].scaleX = 1000;
        groups[i].scaleY = 1000;
        groups[i].opacity = 1000;
    }

    groups[0].parent = 0;
    path.group = 99 + count;
    doc.texts = texts;
    doc.textCount = 1;
    doc.chunks[GRPH_PNTS].records = &point;
    doc.chunks[GRPH_PNTS].count = 1;
    doc.chunks[GRPH_STYL].records = &style;
    doc.chunks[GRPH_STYL].count = 1;
    doc.chunks[GRPH_PATH].records = &path;
    doc.chunks[GRPH_PATH].count = 1;
    doc.chunks[GRPH_GRUP].records = groups;
    doc.chunks[GRPH_GRUP].count = count;
    request.doc = &doc;
    Arena_Reset(&s_arena);
    CHECK(Pose_Make(&request, &s_arena, &ops) == DC_OK && ops.count == expectedOps && ops.tooDeep == expectedTooDeep,
          "nested groups");
    CHECK(ops.count == 0 || ops.ops[0].groupCount == count, "every group around the path named");
}

static void testPlacesItself(void)
{
    DcStr texts[1];
    GrphPoint point = { 1, 0, 0, 0 };
    GrphStyle style = { 2, 10, 0, 0, 0, 0, 0, 0 };
    GrphPath path = { 3, 11, 2, 1, 0, 0, 0, 0 };
    GrphGroup root = { 11, 0, 0, 0, 0, 1000, 1000, 1000, 0, GRPH_GROUP_SYMBOL };
    GrphSymbol symbol = { 10, 0, 11, 0, 0 };
    GrphInstance instances[2] = {
        { 12, 11, 10, 0, 0, 1, 0, 1000, 1000, 0, 0 },
        { 13, 0, 10, 0, 0, 1, 0, 1000, 1000, 0, 0 }
    };
    PoseRequest request;
    PoseOps ops;
    GrphDoc doc;

    Dc_memset(&doc, 0, sizeof(doc));
    Dc_memset(&request, 0, sizeof(request));
    texts[0] = DC_STR("");
    doc.texts = texts;
    doc.textCount = 1;
    doc.chunks[GRPH_PNTS].records = &point;
    doc.chunks[GRPH_PNTS].count = 1;
    doc.chunks[GRPH_STYL].records = &style;
    doc.chunks[GRPH_STYL].count = 1;
    doc.chunks[GRPH_PATH].records = &path;
    doc.chunks[GRPH_PATH].count = 1;
    doc.chunks[GRPH_GRUP].records = &root;
    doc.chunks[GRPH_GRUP].count = 1;
    doc.chunks[GRPH_SYMB].records = &symbol;
    doc.chunks[GRPH_SYMB].count = 1;
    doc.chunks[GRPH_INST].records = instances;
    doc.chunks[GRPH_INST].count = 2;
    request.doc = &doc;
    Arena_Reset(&s_arena);
    CHECK(Pose_Make(&request, &s_arena, &ops) == DC_OK && ops.count == 1 && !ops.tooDeep &&
              ops.ops[0].instanceCount == 1 && ops.ops[0].instance[0] == 13,
          "a symbol inside itself drawn once, through the drawing's instance");
}

/* Files each placing the next whole ten times, ten to the depth of members walked. */
static void testWalkedMax(void)
{
    static GrphDoc docs[8];
    static DcStr texts[8][2];
    static char names[8][8];
    static GrphInstance instances[10];
    static Library library;
    PoseRequest request;
    PoseOps ops;
    uint32_t d;
    uint32_t i;

    Dc_memset(docs, 0, sizeof(docs));
    Dc_memset(instances, 0, sizeof(instances));
    Library_Init(&library);

    for (i = 0; i < 10; i++)
    {
        instances[i].id = 1 + i;
        instances[i].file = 1;
        instances[i].scaleX = 1000;
        instances[i].scaleY = 1000;
    }

    for (d = 0; d < 8; d++)
    {
        Dc_memcpy(names[d], "t/d0", 4);
        names[d][3] = (char)('0' + d + 1u);
        texts[d][0] = DC_STR("");
        texts[d][1] = DcStr_Make(names[d], 4);
        docs[d].texts = texts[d];
        docs[d].textCount = 2;

        if (d < 7)
        {
            docs[d].chunks[GRPH_INST].records = instances;
            docs[d].chunks[GRPH_INST].count = 10;
        }

        if (d > 0)
            CHECK(Library_Add(&library, DcStr_Make(names[d - 1u], 4), &docs[d]) == DC_OK, "a file held");
    }

    Dc_memset(&request, 0, sizeof(request));
    request.doc = &docs[0];
    request.library = &library;
    Arena_Reset(&s_arena);
    CHECK(Pose_Make(&request, &s_arena, &ops) == DC_OK && ops.tooMany && ops.count == 0,
          "a file placed whole in many walked no further than the most, and said so");
}

/* A drawing placing another file's symbol by name, and one its file has none of. */
static void testUsedAndMissing(void)
{
    static DcStr texts[4];
    static DcStr markTexts[3];
    static GrphInstance instances[2];
    static GrphInput input;
    static GrphGroup root;
    static GrphSymbol symbol;
    static GrphDoc doc;
    static GrphDoc mark;
    static Library library;
    PoseGiven given[3];
    uint8_t used[3] = { 0, 0, 0 };
    PoseRequest request;
    PoseOps ops;

    Dc_memset(&doc, 0, sizeof(doc));
    Dc_memset(&mark, 0, sizeof(mark));
    Dc_memset(instances, 0, sizeof(instances));
    texts[0] = DC_STR("");
    texts[1] = DC_STR("mark/light");
    texts[2] = DC_STR("light");
    texts[3] = DC_STR("lamp");
    markTexts[0] = DC_STR("");
    markTexts[1] = DC_STR("light");
    markTexts[2] = DC_STR("state/on");
    instances[0].id = 20;
    instances[0].file = 1;
    instances[0].symbolName = 2;
    instances[0].scaleX = 1000;
    instances[0].scaleY = 1000;
    instances[1] = instances[0];
    instances[1].id = 21;
    instances[1].symbolName = 3;
    doc.texts = texts;
    doc.textCount = 4;
    doc.chunks[GRPH_INST].records = instances;
    doc.chunks[GRPH_INST].count = 2;
    root.id = 2;
    root.flags = GRPH_GROUP_SYMBOL;
    root.scaleX = 1000;
    root.scaleY = 1000;
    root.opacity = 1000;
    symbol.id = 1;
    symbol.name = 1;
    symbol.root = 2;
    symbol.first = 0;
    symbol.count = 1;
    input.id = 3;
    input.name = 2;
    input.kind = GRPH_INPUT_BOOL;
    input.max = 1;
    mark.texts = markTexts;
    mark.textCount = 3;
    mark.chunks[GRPH_GRUP].records = &root;
    mark.chunks[GRPH_GRUP].count = 1;
    mark.chunks[GRPH_SYMB].records = &symbol;
    mark.chunks[GRPH_SYMB].count = 1;
    mark.chunks[GRPH_INPT].records = &input;
    mark.chunks[GRPH_INPT].count = 1;
    Library_Init(&library);
    CHECK(Library_Add(&library, DC_STR("mark/light"), &mark) == DC_OK, "the mark held");
    CHECK(Pose_ParseGiven(DC_STR("20:state/on=1"), &given[0]) == DC_OK &&
              Pose_ParseGiven(DC_STR("state/presence=1"), &given[1]) == DC_OK &&
              Pose_ParseGiven(DC_STR("99:state/on=1"), &given[2]) == DC_OK,
          "inputs given");
    Dc_memset(&request, 0, sizeof(request));
    request.doc = &doc;
    request.library = &library;
    request.given = given;
    request.givenCount = 3;
    request.used = used;
    Arena_Reset(&s_arena);
    CHECK(Pose_Make(&request, &s_arena, &ops) == DC_OK, "posed");
    CHECK(used[0] == 1 && used[1] == 0 && used[2] == 0,
          "an input set marked, one of no such input and one of no such instance not");
    CHECK(DcStr_EqualText(ops.missingSymbol, "lamp") && DcStr_EqualText(ops.missingFile, "mark/light"),
          "a symbol its file has none of told");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testToFixed();
    testParseGiven();
    testTrack();
    testLightColour();
    testLength();
    testNesting(POSE_NESTING_MAX, 1, 0);
    testNesting(TEST_NEST, 0, 1);
    testPlacesItself();
    testWalkedMax();
    testUsedAndMissing();
    return Check_Finish("vgor.pose");
}
