/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* grph_text: JSON's strings and numbers read and written as JavaScript reads and writes
   them; a text refused for each fault, where the fault is; ids given as the form gives
   them, explicit ones kept and the rest the lowest free in order met; the defaults of a
   style, a text style and a group; points given as coordinates made points of their own;
   lengths rounded as Math.round rounds; one event for a name and value sent twice; a track
   turning an instance or a group, and refused for a point; names that look like numbers
   given their ids in the text's order, not first as JavaScript lists them. */

#include "check.h"
#include "dc_mem.h"
#include "grph_text.h"
#include "grph_text_inner.h"
#include "jsjson.h"
#include "u_sstream_ex.h"

#define TEST_ARENA_SIZE (4u * 1024u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;

static int testJson(const char *text, JsJson *json)
{
    Arena_Reset(&s_arena);
    return JsJson_Parse(json, DcStr_Bounded(text, 4096), &s_arena) == DC_OK;
}

static int testStringIs(const char *json, const char *expected)
{
    JsJson parsed;
    DcStr out;

    return testJson(json, &parsed) &&
           JsJson_String(&parsed, JsJson_At(&parsed, 0, 0), &s_arena, &out) == DC_OK &&
           DcStr_EqualText(out, expected);
}

static void testStrings(void)
{
    CHECK(testStringIs("[\"plain\"]", "plain"), "a string without escapes");
    CHECK(testStringIs("[\"a\\\"b\\\\c\\/d\\n\\t\"]", "a\"b\\c/d\n\t"), "the short escapes");
    CHECK(testStringIs("[\"\\u00b0C\"]", "\xc2\xb0" "C"), "a \\u escape written as UTF-8");
    CHECK(testStringIs("[\"\\ud83d\\ude00\"]", "\xf0\x9f\x98\x80"), "a surrogate pair as one code point");
    CHECK(testStringIs("[\"\\ud83d!\"]", "\xef\xbf\xbd!"), "a lone surrogate as U+FFFD, as TextEncoder writes it");
}

static void testValues(void)
{
    JsJson json;
    double number;
    uint32_t object;

    CHECK(testJson("{\"a\": 0, \"b\": \"\", \"c\": [], \"d\": null, \"e\": 2.5, \"f\": false, \"g\": \"x\"}", &json),
          "an object of each kind of value");
    object = JsJson_Root(&json);
    CHECK(!JsJson_IsTruthy(&json, JsJson_Member(&json, object, "a")) &&
              !JsJson_IsTruthy(&json, JsJson_Member(&json, object, "b")) &&
              JsJson_IsTruthy(&json, JsJson_Member(&json, object, "c")) &&
              !JsJson_IsTruthy(&json, JsJson_Member(&json, object, "d")) &&
              !JsJson_IsTruthy(&json, JsJson_Member(&json, object, "f")) &&
              !JsJson_IsTruthy(&json, JsJson_Member(&json, object, "z")),
          "0, \"\", null, false and a missing member false; an empty array true");
    CHECK(JsJson_Number(&json, JsJson_Member(&json, object, "e"), &number) && number == 2.5,
          "a number read");
    CHECK(JsJson_Count(&json, object) == 7 && JsJson_Type(&json, JsJson_Member(&json, object, "c")) ==
                                                         JSJSON_ARRAY,
          "members counted, their types");
    CHECK(!testJson("{\"a\": }", &json) && !testJson("[1, 2", &json), "a text that is no JSON refused");
}

static int testNumberIs(double value, const char *expected)
{
    char text[64];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    JsJson_PutNumber(&ss, value);
    return DcStr_Equal(DcStr_Make(text, U_sstream_pos(&ss)), DcStr_Bounded(expected, 64));
}

static void testNumbers(void)
{
    CHECK(testNumberIs(0.0, "0") && testNumberIs(100.0, "100") && testNumberIs(-2.5, "-2.5"), "plain numbers");
    CHECK(testNumberIs(0.1 + 0.2, "0.30000000000000004"), "the shortest digits that read back");
    CHECK(testNumberIs(1e21, "1e+21") && testNumberIs(1e20, "100000000000000000000"), "an exponent from 1e21");
    CHECK(testNumberIs(1e-7, "1e-7") && testNumberIs(0.000001, "0.000001"), "an exponent below 1e-6");
    CHECK(testNumberIs(1.5e300, "1.5e+300") && testNumberIs(-1.25e-9, "-1.25e-9"), "exponents with digits");
}

static void testStringOut(void)
{
    char text[64];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    JsJson_PutString(&ss, DC_STR("a\"\\\n\x01\xc2\xb0"));
    CHECK(DcStr_Equal(DcStr_Make(text, U_sstream_pos(&ss)), DC_STR("\"a\\\"\\\\\\n\\u0001\xc2\xb0\"")),
          "a string escaped as JSON.stringify escapes it, UTF-8 left as it is");
}

typedef struct TestFault
{
    const char *text;
    GrphTextFault fault;
    const char *at;             /* the text the fault is found at */
} TestFault;

static void testFaults(void)
{
    static const TestFault faults[] = {
        { "{\"grph\": 0,", GRPH_TEXT_FAULT_JSON, 0 },
        { "{\"grph\": 1}", GRPH_TEXT_FAULT_VERSION, 0 },
        { "{\"grph\": 0, \"pionts\": {}}", GRPH_TEXT_FAULT_KEY_UNKNOWN, "\"pionts\"" },
        { "{\"grph\": 0, \"styles\": {\"s\": {\"cap\": \"round\", \"cap\": \"butt\"}}}", GRPH_TEXT_FAULT_KEY_TWICE,
          "\"cap\": \"butt\"" },
        { "{\"grph\": 0, \"styles\": {\"s\": [1]}}", GRPH_TEXT_FAULT_TYPE, "[1]" },
        { "{\"grph\": 0, \"styles\": {\"s\": {\"stroke\": 1.5}}}", GRPH_TEXT_FAULT_RANGE, "1.5" },
        { "{\"grph\": 0, \"points\": {\"a\": {\"id\": 0, \"at\": [0, 0]}}}", GRPH_TEXT_FAULT_ID, "0, \"at\"" },
        { "{\"grph\": 0, \"points\": {\"a\": {\"id\": 3, \"at\": [0, 0]}, \"b\": {\"id\": 3, \"at\": [1, 1]}}}",
          GRPH_TEXT_FAULT_ID_TWICE, "3, \"at\": [1" },
        { "{\"grph\": 0, \"paths\": {\"p\": {\"style\": \"nope\"}}}", GRPH_TEXT_FAULT_NAME_UNKNOWN, "\"nope\"" },
        { "{\"grph\": 0, \"points\": {\"x\": [0, 0]}, \"styles\": {\"x\": {}}, \"tags\": [[\"x\", \"k\", \"v\"]]}",
          GRPH_TEXT_FAULT_NAME_AMBIGUOUS, "\"x\", \"k\"" },
        { "{\"grph\": 0, \"styles\": {\"s\": {\"cap\": \"pointed\"}}}", GRPH_TEXT_FAULT_ENUM, "\"pointed\"" },
        { "{\"grph\": 0, \"paths\": {\"p\": {\"segments\": [[\"spline\", [0, 0]]]}}}", GRPH_TEXT_FAULT_SEGMENT,
          "\"spline\"" },
        { "{\"grph\": 0, \"groups\": {\"g\": {}}, \"symbols\": {\"s\": {\"root\": \"g\", \"drives\": [[\"i\", \"g\", "
          "\"spin\"]]}}}",
          GRPH_TEXT_FAULT_PROPERTY, "\"spin\"" },
        { "{\"grph\": 0, \"groups\": {\"g\": {}}, \"symbols\": {\"s\": {\"root\": \"g\", \"drives\": [[\"on\", \"g\", "
          "\"visible\"]]}}}",
          GRPH_TEXT_FAULT_INPUT, "\"on\", \"g\"" },
        { "{\"grph\": 0, \"symbols\": {\"s\": {\"machines\": {\"m\": {\"initial\": \"off\", \"states\": {\"on\": "
          "{}}}}}}}",
          GRPH_TEXT_FAULT_STATE, "\"off\"" },
        { "{\"grph\": 0, \"symbols\": {\"s\": {\"machines\": {\"m\": {\"initial\": \"on\", \"states\": {\"on\": "
          "{\"timeline\": \"spin\"}}}}}}}",
          GRPH_TEXT_FAULT_TIMELINE, "\"spin\"" },
        { "{\"grph\": 0, \"symbols\": {\"s\": {\"machines\": {\"m\": {\"states\": {\"on\": {}}}}}}}",
          GRPH_TEXT_FAULT_NO_INITIAL, "{\"states\"" },
        { "{\"grph\": 0, \"points\": {\"a\": [0, 0], \"a\": [1, 1]}}", GRPH_TEXT_FAULT_NAME_TWICE, "\"a\": [1" }
    };
    GrphTextFaultAt fault;
    GrphDoc doc;
    DcStr text;
    DcStr at;
    uint32_t i;
    int isFound;

    for (i = 0; i < sizeof(faults) / sizeof(faults[0]); i++)
    {
        Arena_Reset(&s_arena);
        text = DcStr_Bounded(faults[i].text, 4096);
        isFound = GrphText_Compile(text, &s_arena, &doc, &fault) == DC_ERR_INVALID && fault.fault == faults[i].fault;

        if (isFound && faults[i].at)
        {
            at = DcStr_Bounded(faults[i].at, 256);
            isFound = fault.at + at.length <= text.length && DcStr_StartsWith(DcStr_Make(text.text + fault.at,
                                                                                         text.length - fault.at), at);
        }

        CHECK(isFound, faults[i].text);
    }
}

static int testCompile(const char *text, GrphDoc *doc)
{
    GrphTextFaultAt fault;

    Arena_Reset(&s_arena);
    return GrphText_Compile(DcStr_Bounded(text, 4096), &s_arena, doc, &fault) == DC_OK;
}

static void testIds(void)
{
    const GrphPoint *points;
    const GrphPath *path;
    const GrphSegment *segments;
    GrphDoc doc;

    CHECK(testCompile("{\"grph\": 0, \"points\": {\"a\": [0, 0], \"b\": {\"id\": 1, \"at\": [1, 2]}, \"c\": [0.05, -0.05]},"
                      "\"styles\": {\"s\": {\"id\": 2}}, \"paths\": {\"p\": {\"style\": \"s\", \"start\": \"a\","
                      "\"segments\": [[\"line\", [3, 4]], [\"circle\", \"c\", \"ccw\"]]}}}",
                      &doc),
          "points named and given as coordinates, a path of a line and a circle");
    points = doc.chunks[GRPH_PNTS].records;
    path = doc.chunks[GRPH_PATH].records;
    segments = doc.chunks[GRPH_SEGS].records;
    CHECK(doc.chunks[GRPH_PNTS].count == 4 && points[3].x == 30 && points[3].y == 40,
          "a point given as coordinates made one of its own, after the named");
    CHECK(points[1].id == 1 && points[0].id == 3 && points[2].id == 4 && path->id == 5 && points[3].id == 6,
          "explicit ids kept, the others the lowest free in the order met");
    CHECK(points[2].x == 1 && points[2].y == 0, "0.05 mm rounded up to a tenth, -0.05 to 0, as Math.round");
    CHECK(path->style == 2 && path->start == 3 && segments[0].p1 == 6, "references by name made ids");
    CHECK(segments[1].kind == GRPH_SEGMENT_ARC && segments[1].flags == GRPH_ARC_CIRCLE && segments[1].p1 == 3 &&
              segments[1].p2 == 4,
          "a circle about its point, counter-clockwise, from the path's start");
}

static void testDefaults(void)
{
    const GrphStyle *style;
    const GrphTextStyle *textStyle;
    const GrphGroup *group;
    GrphDoc doc;

    CHECK(testCompile("{\"grph\": 0, \"styles\": {\"s\": {}}, \"textStyles\": {\"t\": {\"weight\": 650}},"
                      "\"groups\": {\"g\": {\"scale\": [0.5, 2], \"opacity\": null}}}",
                      &doc),
          "a style, a text style and a group of few keys");
    style = doc.chunks[GRPH_STYL].records;
    textStyle = doc.chunks[GRPH_TSTY].records;
    group = doc.chunks[GRPH_GRUP].records;
    CHECK(style->fillKind == GRPH_FILL_NONE && style->line == GRPH_LINE_SOLID && style->cap == GRPH_CAP_BUTT &&
              style->join == GRPH_JOIN_MITER,
          "a style's enumerations at their defaults");
    CHECK(textStyle->size == 40 && textStyle->weight == 7 && textStyle->align == GRPH_ALIGN_LEFT,
          "a text style 4 mm, its weight in hundreds rounded");
    CHECK(group->scaleX == 500 && group->scaleY == 2000 && group->opacity == 1000,
          "a group's scale per axis, a null opacity whole");
}

static void testEvents(void)
{
    GrphDoc doc;

    CHECK(testCompile("{\"grph\": 0, \"symbols\": {\"s\": {\"inputs\": {\"on\": {\"kind\": \"bool\"}}, \"machines\": "
                      "{\"m\": {\"initial\": \"a\", \"states\": {\"a\": {\"event\": [\"lit\", 1]}, \"b\": {\"event\": "
                      "[\"lit\", 1]}}, \"transitions\": [{\"to\": \"b\", \"input\": \"on\", \"event\": [\"lit\", 2]}]}}}}}",
                      &doc),
          "a machine whose states send one event and its transition another");
    CHECK(doc.chunks[GRPH_EMIT].count == 2, "an event sent twice made once");
}

/* A symbol whose timeline turns object: a group, an instance of another symbol, or a
   point. */
static const char *testTurning(const char *object, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "{\"grph\": 0, \"points\": {\"o\": [0, 0], \"p\": [10, 0]}, \"groups\": {\"g\": "
                           "{\"symbol\": true}, \"room\": {}}, \"instances\": {\"lamp\": {\"group\": \"room\", "
                           "\"symbol\": \"s\", \"at\": \"o\"}}, \"symbols\": {\"s\": {\"root\": \"g\"}, \"t\": "
                           "{\"root\": \"room\", \"timelines\": {\"spin\": {\"length\": 1000, \"tracks\": [[\"");
    U_sstream_put_str(&ss, object);
    U_sstream_put_str(&ss, "\", \"rotation\", [[0, 0], [1000, 90]]]]}}}}}");
    return out;
}

static void testIgnore(void *context, const GrphProblem *problem)
{
    (void)context;
    (void)problem;
}

static void testTracks(void)
{
    char text[1024];
    GrphTextFaultAt fault;
    GrphDoc doc;
    uint32_t problems = 1;

    CHECK(testCompile(testTurning("lamp", text, sizeof(text)), &doc) &&
              Grph_Check(&doc, &s_arena, testIgnore, 0, &problems) == DC_OK && problems == 0,
          "a track turning an instance");
    problems = 1;
    CHECK(testCompile(testTurning("room", text, sizeof(text)), &doc) &&
              Grph_Check(&doc, &s_arena, testIgnore, 0, &problems) == DC_OK && problems == 0,
          "a track turning a group");
    Arena_Reset(&s_arena);
    CHECK(GrphText_Compile(DcStr_Bounded(testTurning("p", text, sizeof(text)), sizeof(text)), &s_arena, &doc, &fault) ==
                  DC_ERR_INVALID &&
              fault.fault == GRPH_TEXT_FAULT_NAME_UNKNOWN,
          "a track turning a point refused: a point has no rotation");
}

static void testNumberNames(void)
{
    const GrphPoint *points;
    GrphDoc doc;

    CHECK(testCompile("{\"grph\": 0, \"points\": {\"b\": [0, 0], \"10\": [1, 0], \"2\": [2, 0]}}", &doc),
          "points named b, 10 and 2");
    points = doc.chunks[GRPH_PNTS].records;
    CHECK(points[0].id == 1 && points[0].x == 0 && points[1].id == 2 && points[1].x == 10 && points[2].id == 3 &&
              points[2].x == 20,
          "their ids in the text's order");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testStrings();
    testValues();
    testNumbers();
    testStringOut();
    testFaults();
    testIds();
    testDefaults();
    testEvents();
    testTracks();
    testNumberNames();
    return Check_Finish("vgor.grph_text");
}
