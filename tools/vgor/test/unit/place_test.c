/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* place: a room's floor, a table and seven marks of a mark whose rays show only while it is
   on. Posed at their reach, a mark lying over the table is not said, one reaching over its
   edge is, one reaching past the floor is, one past it only once lit is, and two marks on
   each other are said once. */

#include "check.h"
#include "dc_mem.h"
#include "grph_text.h"
#include "place.h"

#define TEST_ARENA_SIZE (4u * 1024u * 1024u)
#define TEST_SAID_MAX 16

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;

static const char s_mark[] =
    "{\"grph\": 0, \"styles\": {\"ink\": {\"width\": 0, \"stroke\": 1}},"
    " \"groups\": {\"dot\": {\"symbol\": true}, \"rays\": {\"parent\": \"dot\", \"opacity\": 0}},"
    " \"paths\": {\"rest\": {\"group\": \"dot\", \"style\": \"ink\", \"start\": [5, 0], \"segments\": [[\"circle\", [0, 0]]]},"
    "  \"ray\": {\"group\": \"rays\", \"style\": \"ink\", \"start\": [20, 0], \"segments\": [[\"circle\", [0, 0]]]}},"
    " \"symbols\": {\"dot\": {\"root\": \"dot\","
    "  \"inputs\": {\"state/on\": {\"kind\": \"bool\", \"min\": 0, \"max\": 1, \"initial\": 0}},"
    "  \"timelines\": {\"on\": {\"length\": 1000, \"tracks\": [[\"rays\", \"opacity\", [[0, 0], [1000, 1]]]]}},"
    "  \"machines\": {\"on\": {\"initial\": \"s\", \"states\": {\"s\": {\"timeline\": \"on\", \"mode\": \"scrub\","
    "   \"input\": \"state/on\"}}}}}}}";

static const char s_plan[] =
    "{\"grph\": 0, \"styles\": {\"ground\": {\"fill\": 4, \"fillKind\": \"solid\", \"line\": \"none\"},"
    "  \"piece\": {\"width\": 0, \"stroke\": 2, \"fill\": 4, \"fillKind\": \"solid\"}},"
    " \"groups\": {\"table\": {\"symbol\": true}},"
    " \"paths\": {\"floor\": {\"style\": \"ground\", \"closed\": true, \"start\": [0, 100],"
    "   \"segments\": [[\"line\", [1000, 100]], [\"line\", [1000, 900]], [\"line\", [0, 900]]]},"
    "  \"top\": {\"group\": \"table\", \"style\": \"piece\", \"closed\": true, \"start\": [-150, -100],"
    "   \"segments\": [[\"line\", [150, -100]], [\"line\", [150, 100]], [\"line\", [-150, 100]]]}},"
    " \"instances\": {\"table\": {\"id\": 100, \"symbol\": \"table\", \"at\": [500, 500]},"
    "  \"over\": {\"id\": 1, \"file\": \"mark/dot\", \"symbol\": \"dot\", \"at\": [500, 500]},"
    "  \"by-wall\": {\"id\": 2, \"file\": \"mark/dot\", \"symbol\": \"dot\", \"at\": [500, 110]},"
    "  \"at-edge\": {\"id\": 3, \"file\": \"mark/dot\", \"symbol\": \"dot\", \"at\": [660, 500]},"
    "  \"lit-wall\": {\"id\": 4, \"file\": \"mark/dot\", \"symbol\": \"dot\", \"at\": [800, 885]},"
    "  \"first\": {\"id\": 5, \"file\": \"mark/dot\", \"symbol\": \"dot\", \"at\": [200, 500]},"
    "  \"second\": {\"id\": 6, \"file\": \"mark/dot\", \"symbol\": \"dot\", \"at\": [230, 500]},"
    "  \"clear\": {\"id\": 7, \"file\": \"mark/dot\", \"symbol\": \"dot\", \"at\": [850, 500]}},"
    " \"tags\": [[\"floor\", \"room\", \"Room\"]],"
    " \"symbols\": {\"table\": {\"root\": \"table\"}}}";

typedef struct TestSaid
{
    uint32_t count;
    uint32_t mark[TEST_SAID_MAX];
    uint32_t other[TEST_SAID_MAX];
} TestSaid;

static void testSink(void *context, const GrphInstance *mark, const GrphInstance *other)
{
    TestSaid *said = context;

    if (said->count == TEST_SAID_MAX)
        return;

    said->mark[said->count] = mark->id;
    said->other[said->count] = 0;

    if (other)
        said->other[said->count] = other->id;

    said->count++;
}

static int testHas(const TestSaid *said, uint32_t mark, uint32_t other)
{
    uint32_t i;

    for (i = 0; i < said->count; i++)
    {
        if (said->mark[i] == mark && said->other[i] == other)
            return 1;
    }

    return 0;
}

static int testSaidOf(const TestSaid *said, uint32_t mark)
{
    uint32_t i;
    uint32_t n = 0;

    for (i = 0; i < said->count; i++)
    {
        if (said->mark[i] == mark || said->other[i] == mark)
            n++;
    }

    return (int)n;
}

int main(void)
{
    GrphTextFaultAt fault;
    GrphDoc mark;
    GrphDoc plan;
    Library library;
    PoseRequest request;
    PoseOps ops;
    PoseGiven *given = 0;
    uint8_t used[16];
    TestSaid said;
    uint32_t givenCount = 0;
    uint32_t count = 0;

    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    CHECK(GrphText_Compile(DcStr_Make(s_mark, sizeof(s_mark) - 1), &s_arena, &mark, &fault) == DC_OK &&
              GrphText_Compile(DcStr_Make(s_plan, sizeof(s_plan) - 1), &s_arena, &plan, &fault) == DC_OK,
          "the mark and the plan compiled");
    Library_Init(&library);
    CHECK(Library_Add(&library, DC_STR("mark/dot"), &mark) == DC_OK, "the mark in the library");

    CHECK(Place_Reach(&plan, &library, &s_arena, &given, &givenCount) == DC_OK && givenCount == 7,
          "each mark's one input at its reach, none of the table");
    CHECK(given[0].chained && DcStr_EqualText(given[0].name, "state/on") && given[0].value.a == 1.0,
          "a bool at 1, by its instance's chain");

    Dc_memset(&request, 0, sizeof(request));
    Dc_memset(used, 0, sizeof(used));
    request.doc = &plan;
    request.library = &library;
    request.given = given;
    request.givenCount = givenCount;
    request.used = used;
    request.time = PLACE_TIME;
    CHECK(Pose_Make(&request, &s_arena, &ops) == DC_OK, "the plan posed at its reach");

    Dc_memset(&said, 0, sizeof(said));
    CHECK(Place_Find(&plan, &ops, &s_arena, testSink, &said, &count) == DC_OK && count == said.count, "the marks found");
    CHECK(testSaidOf(&said, 1) == 0, "a mark lying wholly over the table is not said");
    CHECK(testHas(&said, 2, 0), "a mark reaching past its room's floor");
    CHECK(testHas(&said, 3, 100), "a mark reaching over the table's edge");
    CHECK(testHas(&said, 4, 0), "a mark that reaches past the floor only once lit");
    CHECK(testHas(&said, 5, 6) && !testHas(&said, 6, 5), "two marks on each other, said once");
    CHECK(testSaidOf(&said, 7) == 0, "a mark with room about it");
    CHECK(count == 4, "nothing else said");

    return Check_Finish("vgor.place");
}
