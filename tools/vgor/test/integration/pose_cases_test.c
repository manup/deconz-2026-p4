/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The format's conformance poses: each file of the library and the feature sheet posed at
   its inputs and time gives the draw ops the browser's pose gave, written as it writes
   them; a number within a billionth, as two maths libraries may differ in the last bit. */

#include "check.h"
#include "dc_mem.h"
#include "jsjson.h"
#include "pl.h"
#include "pose.h"
#include "u_sstream_ex.h"

#define TEST_ARENA_SIZE (16u * 1024u * 1024u)
#define TEST_CASES_MAX (1024u * 1024u)
#define TEST_JSON_MAX (1024u * 1024u)
#define TEST_GIVEN_MAX 16
#define TEST_TOLERANCE 1e-9
#define TEST_MESSAGE_MAX 256
#define TEST_SHOWN 100u          /* octets of each text shown where they differ */

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static char s_cases[TEST_CASES_MAX];
static uint8_t s_file[GRPH_FILE_MAX];
static char s_json[TEST_JSON_MAX];
static char s_message[TEST_MESSAGE_MAX];
static Library s_library;
static uint32_t s_posed;

static const char *const s_kinds[] = { "path", "text" };
static const char *const s_fillKinds[] = { "none", "solid", "hatched", "ramp", "glow" };
static const char *const s_lines[] = { "solid", "dashed", "dotted", "none" };
static const char *const s_caps[] = { "butt", "round", "square" };
static const char *const s_joins[] = { "miter", "round", "bevel" };
static const char *const s_aligns[] = { "left", "centre", "right" };

/* A field of DcStr's tab separated line: its text, line advanced past it. */
static DcStr testField(DcStr *line)
{
    uint32_t i = 0;
    DcStr field;

    while (i < line->length && line->text[i] != '\t')
        i++;

    field = DcStr_Make(line->text, i);

    if (i < line->length)
        i++;

    *line = DcStr_Make(line->text + i, line->length - i);
    return field;
}

/* A file of the tree read into the arena, where its texts stay. */
static const GrphDoc *testRead(const char *path)
{
    GrphDoc *doc = Arena_Alloc(&s_arena, sizeof(GrphDoc), sizeof(void *));
    GrphFaultAt fault;
    uint32_t length = 0;
    uint8_t *octets;

    if (!doc || !Check_ReadFile(path, s_file, GRPH_FILE_MAX, &length))
        return 0;

    octets = Arena_Alloc(&s_arena, length + 1u, 1);

    if (!octets)
        return 0;

    Dc_memcpy(octets, s_file, length);

    if (Grph_Read(octets, length, &s_arena, doc, &fault) != DC_OK)
        return 0;

    return doc;
}

/* Every file the drawing names and theirs, from graphics/, held by name. */
static void testLibrary(const GrphDoc *doc)
{
    char path[PL_PATH_MAX];
    const GrphDoc *found;
    DcStr name;
    uint32_t i;
    U_SStream ss;

    Library_Init(&s_library);

    for (i = 0; i <= s_library.count; i++)
    {
        while (Library_Missing(&s_library, doc, &name))
        {
            U_sstream_init(&ss, path, sizeof(path));
            U_sstream_put_str(&ss, "graphics/");
            U_sstream_put_strn(&ss, name.text, name.length);
            U_sstream_put_str(&ss, ".grph");
            found = testRead(path);
            CHECK(Library_Add(&s_library, name, found) == DC_OK, path);
        }

        if (i < s_library.count)
            doc = s_library.entries[i].doc;

        if (!doc)
            break;
    }
}

static void testKey(U_SStream *ss, const char *key)
{
    if (ss->str[ss->pos - 1u] != '{')
        U_sstream_put_str(ss, ",");

    JsJson_PutString(ss, DcStr_Make(key, Dc_strnlen(key, 64)));
    U_sstream_put_str(ss, ":");
}

static void testNumber(U_SStream *ss, const char *key, double value)
{
    testKey(ss, key);
    JsJson_PutNumber(ss, value);
}

static void testText(U_SStream *ss, const char *key, const char *text)
{
    testKey(ss, key);
    JsJson_PutString(ss, DcStr_Make(text, Dc_strnlen(text, 64)));
}

static void testBool(U_SStream *ss, const char *key, int value)
{
    testKey(ss, key);

    if (value)
        U_sstream_put_str(ss, "true");
    else
        U_sstream_put_str(ss, "false");
}

static void testNumbers(U_SStream *ss, const char *key, const double *values, uint32_t count)
{
    uint32_t i;

    testKey(ss, key);
    U_sstream_put_str(ss, "[");

    for (i = 0; i < count; i++)
    {
        if (i > 0)
            U_sstream_put_str(ss, ",");

        JsJson_PutNumber(ss, values[i]);
    }

    U_sstream_put_str(ss, "]");
}

static void testIds(U_SStream *ss, const char *key, const uint32_t *ids, uint32_t count)
{
    uint32_t i;

    testKey(ss, key);
    U_sstream_put_str(ss, "[");

    for (i = 0; i < count; i++)
    {
        if (i > 0)
            U_sstream_put_str(ss, ",");

        JsJson_PutNumber(ss, ids[i]);
    }

    U_sstream_put_str(ss, "]");
}

static void testSegments(U_SStream *ss, const char *key, const PoseSegment *segments, uint32_t count)
{
    static const char *const types[] = { "M", "L", "A", "C" };
    const PoseSegment *s;
    uint32_t i;

    testKey(ss, key);
    U_sstream_put_str(ss, "[");

    for (i = 0; i < count; i++)
    {
        s = &segments[i];

        if (i > 0)
            U_sstream_put_str(ss, ",");

        U_sstream_put_str(ss, "{");
        testText(ss, "type", types[s->kind]);

        if (s->kind == POSE_SEGMENT_ARC)
        {
            testNumber(ss, "cx", s->cx);
            testNumber(ss, "cy", s->cy);
            testNumber(ss, "r", s->r);
            testNumber(ss, "a0", s->a0);
            testNumber(ss, "a1", s->a1);
            testBool(ss, "cw", s->clockwise);
        }
        else if (s->kind == POSE_SEGMENT_CUBIC)
        {
            testNumber(ss, "x1", s->x1);
            testNumber(ss, "y1", s->y1);
            testNumber(ss, "x2", s->x2);
            testNumber(ss, "y2", s->y2);
        }

        testNumber(ss, "x", s->x);
        testNumber(ss, "y", s->y);
        U_sstream_put_str(ss, "}");
    }

    U_sstream_put_str(ss, "]");
}

static void testColour(U_SStream *ss, const char *key, const PoseColour *colour)
{
    testKey(ss, key);
    U_sstream_put_str(ss, "{");

    if (colour->kind == POSE_COLOUR_INDEX)
    {
        testNumber(ss, "index", colour->index);
    }
    else if (colour->kind == POSE_COLOUR_RAMP)
    {
        testNumber(ss, "ramp", colour->index);
        testNumber(ss, "place", colour->place);
    }
    else if (colour->kind == POSE_COLOUR_RGB)
    {
        testNumbers(ss, "rgb", colour->rgb, 3);
    }
    else
    {
        testKey(ss, "rgb");
        U_sstream_put_str(ss, "null");
    }

    U_sstream_put_str(ss, "}");
}

/* The ops as the browser's JSON.stringify writes its own. */
static uint32_t testWrite(const PoseOps *ops)
{
    const PoseOp *op;
    U_SStream ss;
    uint32_t i;
    uint32_t c;

    U_sstream_init(&ss, s_json, TEST_JSON_MAX);
    U_sstream_put_str(&ss, "[");

    for (i = 0; i < ops->count; i++)
    {
        op = &ops->ops[i];

        if (i > 0)
            U_sstream_put_str(&ss, ",");

        U_sstream_put_str(&ss, "{");
        testText(&ss, "kind", s_kinds[op->kind]);
        testNumber(&ss, "id", op->id);
        testIds(&ss, "groups", op->groups, op->groupCount);
        testIds(&ss, "instance", op->instance, op->instanceCount);
        testNumbers(&ss, "matrix", op->matrix, 6);
        testNumber(&ss, "opacity", op->opacity);
        testKey(&ss, "clips");
        U_sstream_put_str(&ss, "[");

        for (c = 0; c < op->clipCount; c++)
        {
            if (c > 0)
                U_sstream_put_str(&ss, ",");

            U_sstream_put_str(&ss, "{");
            testNumbers(&ss, "matrix", op->clips[c].matrix, 6);
            testSegments(&ss, "segments", op->clips[c].segments, op->clips[c].segmentCount);
            U_sstream_put_str(&ss, "}");
        }

        U_sstream_put_str(&ss, "]");

        if (op->kind == POSE_OP_PATH)
        {
            testBool(&ss, "closed", op->closed);
            testSegments(&ss, "segments", op->segments, op->segmentCount);
            testKey(&ss, "style");
            U_sstream_put_str(&ss, "{");
            testNumber(&ss, "width", op->style.width);
            testColour(&ss, "stroke", &op->style.stroke);
            testColour(&ss, "fill", &op->style.fill);
            testText(&ss, "fillKind", s_fillKinds[op->style.fillKind]);
            testText(&ss, "line", s_lines[op->style.line]);
            testText(&ss, "cap", s_caps[op->style.cap]);
            testText(&ss, "join", s_joins[op->style.join]);
            U_sstream_put_str(&ss, "}");
            testNumbers(&ss, "trim", op->trim, 2);
        }
        else
        {
            testNumber(&ss, "x", op->x);
            testNumber(&ss, "y", op->y);
            testKey(&ss, "text");
            JsJson_PutString(&ss, op->text);
            testNumber(&ss, "size", op->size);
            testKey(&ss, "colour");
            U_sstream_put_str(&ss, "{");
            testNumber(&ss, "index", op->colour);
            U_sstream_put_str(&ss, "}");
            testNumber(&ss, "weight", op->weight);
            testText(&ss, "align", s_aligns[op->align]);
            testNumber(&ss, "maxWidth", op->maxWidth);
        }

        U_sstream_put_str(&ss, "}");
    }

    U_sstream_put_str(&ss, "]");
    CHECK(ss.status == U_SSTREAM_OK, "the ops written");
    return ss.pos;
}

static uint32_t testLesser(uint32_t a, uint32_t b)
{
    if (a < b)
        return a;

    return b;
}

static int testNear(double a, double b)
{
    double scale = 1.0;

    if (a > scale)
        scale = a;
    else if (-a > scale)
        scale = -a;

    return a - b <= TEST_TOLERANCE * scale && b - a <= TEST_TOLERANCE * scale;
}

/* a of one text and b of the other alike, each member found by its key; where they differ
   first in *at, the octet of a's text. */
static int testAlike(const JsJson *ja, uint32_t a, const JsJson *jb, uint32_t b, uint32_t *at)
{
    JsJsonType type = JsJson_Type(ja, a);
    uint32_t ka;
    uint32_t kb;
    DcStr sa;
    DcStr sb;
    double na;
    double nb;

    *at = JsJson_Offset(ja, a);

    if (type != JsJson_Type(jb, b))
        return 0;

    switch (type)
    {
    case JSJSON_NUMBER:
        return JsJson_Number(ja, a, &na) && JsJson_Number(jb, b, &nb) && testNear(na, nb);
    case JSJSON_STRING:
        return JsJson_String(ja, a, &s_arena, &sa) == DC_OK && JsJson_String(jb, b, &s_arena, &sb) == DC_OK &&
               DcStr_Equal(sa, sb);
    case JSJSON_ARRAY:
        if (JsJson_Count(ja, a) != JsJson_Count(jb, b))
            return 0;

        for (ka = JsJson_First(ja, a), kb = JsJson_First(jb, b); ka != JSJSON_NONE;
             ka = JsJson_Next(ja, a, ka), kb = JsJson_Next(jb, b, kb))
        {
            if (!testAlike(ja, ka, jb, kb, at))
                return 0;
        }

        return 1;
    case JSJSON_OBJECT:
        if (JsJson_Count(ja, a) != JsJson_Count(jb, b))
            return 0;

        for (ka = JsJson_First(ja, a); ka != JSJSON_NONE; ka = JsJson_Next(ja, a, ka))
        {
            if (JsJson_String(ja, ka, &s_arena, &sa) != DC_OK)
                return 0;

            for (kb = JsJson_First(jb, b); kb != JSJSON_NONE; kb = JsJson_Next(jb, b, kb))
            {
                if (JsJson_String(jb, kb, &s_arena, &sb) == DC_OK && DcStr_Equal(sa, sb))
                    break;
            }

            if (kb == JSJSON_NONE)
            {
                *at = JsJson_Offset(ja, ka);
                return 0;
            }

            if (!testAlike(ja, JsJson_Value(ja, ka), jb, JsJson_Value(jb, kb), at))
                return 0;
        }

        return 1;
    default:
        return 1;
    }
}

static void testCase(DcStr line)
{
    char path[PL_PATH_MAX];
    PoseGiven given[TEST_GIVEN_MAX];
    PoseRequest request;
    PoseOps ops;
    JsJson expected;
    JsJson made;
    DcStr name = testField(&line);
    DcStr file = testField(&line);
    DcStr inputs = testField(&line);
    DcStr time = testField(&line);
    DcStr pair;
    const GrphDoc *doc;
    uint32_t madeLength;
    uint32_t used;
    uint32_t at = 0;
    uint32_t from = 0;
    uint32_t i;
    double ms = 0.0;
    U_SStream ss;
    int alike;

    Arena_Reset(&s_arena);
    Dc_memset(&request, 0, sizeof(request));
    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_strn(&ss, file.text, file.length);
    doc = testRead(path);
    CHECK(doc != 0, path);

    if (!doc)
        return;

    testLibrary(doc);
    CHECK(Pl_ParseDecimal(time.text, time.length, &ms, &used) == DC_OK, "a time");

    for (i = 0; i <= inputs.length && !DcStr_EqualText(inputs, "-"); i++)
    {
        if (i < inputs.length && inputs.text[i] != ' ')
            continue;

        pair = DcStr_Make(inputs.text + from, i - from);
        CHECK(request.givenCount < TEST_GIVEN_MAX &&
                  Pose_ParseGiven(pair, &given[request.givenCount]) == DC_OK,
              "an input given");
        request.givenCount++;
        from = i + 1u;
    }

    request.doc = doc;
    request.library = &s_library;
    request.given = given;
    request.time = ms;
    CHECK(Pose_Root(doc, DC_STR(""), &request.symbol) == DC_OK, "its root");
    CHECK(Pose_Make(&request, &s_arena, &ops) == DC_OK && !ops.tooDeep, "posed");
    madeLength = testWrite(&ops);
    alike = JsJson_Parse(&expected, line, &s_arena) == DC_OK &&
            JsJson_Parse(&made, DcStr_Make(s_json, madeLength), &s_arena) == DC_OK &&
            testAlike(&expected, JsJson_Root(&expected), &made, JsJson_Root(&made), &at);

    U_sstream_init(&ss, s_message, sizeof(s_message));
    U_sstream_put_strn(&ss, name.text, name.length);
    U_sstream_put_str(&ss, ": the browser's ops differ at octet ");
    U_sstream_put_ulonglong(&ss, at);
    U_sstream_put_str(&ss, ": ");
    U_sstream_put_strn(&ss, line.text + at, testLesser(TEST_SHOWN, line.length - at));
    CHECK(alike, s_message);

    if (!alike)
    {
        U_sstream_init(&ss, s_message, sizeof(s_message));
        U_sstream_put_str(&ss, "  vgor's: ");
        U_sstream_put_strn(&ss, s_json, testLesser(TEST_SHOWN, madeLength));
        CHECK(0, s_message);
    }

    s_posed++;
}

int main(void)
{
    uint32_t length = 0;
    uint32_t from = 0;
    uint32_t i;
    DcStr line;

    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    CHECK(Check_ReadFile("docs/formats/graphics/conformance/poses.txt", (uint8_t *)s_cases, TEST_CASES_MAX, &length),
          "the poses read");

    for (i = 0; i < length; i++)
    {
        if (s_cases[i] != '\n')
            continue;

        line = DcStr_Make(s_cases + from, i - from);
        from = i + 1u;

        if (line.length > 0 && line.text[0] != '#')
            testCase(line);
    }

    CHECK(s_posed >= 40, "every case posed");
    return Check_Finish("vgor.pose_cases");
}
