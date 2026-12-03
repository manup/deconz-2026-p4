/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* grph's check: each of the format's conformance cases found to have its one problem and
   no other, one case for every problem; problems told in the order the format's checker
   finds them; documents of many symbols placing themselves and of a long ring of groups
   checked in a moment; a check past its scratch refused for room. */

#include "check.h"
#include "dc_mem.h"
#include "grph.h"

#define TEST_ARENA_SIZE (16u * 1024u * 1024u)
#define TEST_SYMBOLS 20000
#define TEST_INSTANCES 15000
#define TEST_GROUPS 29000
#define TEST_PROBLEMS_MAX 8

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static CheckCases s_cases;
static GrphSymbol s_symbols[TEST_SYMBOLS];
static GrphInstance s_instances[TEST_INSTANCES];
static GrphGroup s_groups[TEST_GROUPS];
static GrphPoint s_points[5];
static DcStr s_texts[1];
static uint32_t s_kinds[GRPH_PROBLEM_KIND_COUNT];

typedef struct TestFound
{
    GrphProblem problems[TEST_PROBLEMS_MAX];
    uint32_t count;
} TestFound;

static void testKeep(void *context, const GrphProblem *problem)
{
    TestFound *found = context;

    if (found->count < TEST_PROBLEMS_MAX)
        found->problems[found->count] = *problem;

    found->count++;
}

static uint32_t testCheck(const CheckCase *one, TestFound *found)
{
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t count = 0;

    found->count = 0;
    Arena_Reset(&s_arena);

    if (Grph_Read(one->octets, one->length, &s_arena, &doc, &fault) != DC_OK)
        return 0xFFFFFFFFu;

    if (Grph_Check(&doc, &s_arena, testKeep, found, &count) != DC_OK)
        return 0xFFFFFFFFu;

    return count;
}

static void testConformance(void)
{
    TestFound found;
    uint32_t named[GRPH_PROBLEM_KIND_COUNT];
    uint32_t kind;
    uint32_t i;
    int isAlone;
    int isOnce = 1;

    CHECK(Check_Cases("problems.txt", &s_cases), "the problems' files");

    for (kind = 0; kind < GRPH_PROBLEM_KIND_COUNT; kind++)
    {
        named[kind] = 0;

        for (i = 0; i < s_cases.count; i++)
        {
            if (DcStr_EqualText(s_cases.cases[i].name, Grph_ProblemName((GrphProblemKind)kind)))
                named[kind]++;
        }

        isOnce = isOnce && named[kind] == 1;
    }

    CHECK(isOnce && s_cases.count == GRPH_PROBLEM_KIND_COUNT, "one case for every problem");

    for (i = 0; i < s_cases.count; i++)
    {
        isAlone = testCheck(&s_cases.cases[i], &found) == 1 && found.count == 1 &&
                  DcStr_EqualText(s_cases.cases[i].name, Grph_ProblemName(found.problems[0].kind));
        CHECK(isAlone, "a conformance case found to have its one problem");
    }
}

static void testEmptyDoc(GrphDoc *doc)
{
    Dc_memset(doc, 0, sizeof(*doc));
    s_texts[0] = DcStr_Make("", 0);
    doc->texts = s_texts;
    doc->textCount = 1;
}

static void testCountKinds(void *context, const GrphProblem *problem)
{
    (void)context;
    s_kinds[problem->kind]++;
}

static void testOrder(void)
{
    static const uint32_t ids[5] = { 5, 5, 0, 3, 3 };
    TestFound found;
    GrphDoc doc;
    uint32_t count;
    uint32_t i;

    testEmptyDoc(&doc);
    Dc_memset(s_points, 0, sizeof(s_points));

    for (i = 0; i < 5; i++)
        s_points[i].id = ids[i];

    doc.chunks[GRPH_PNTS].records = s_points;
    doc.chunks[GRPH_PNTS].count = 5;
    found.count = 0;
    Arena_Reset(&s_arena);
    CHECK(Grph_Check(&doc, &s_arena, testKeep, &found, &count) == DC_OK && count == 3, "points of ids 5, 5, 0, 3, 3");
    CHECK(found.problems[0].kind == GRPH_PROBLEM_ID_TWICE && found.problems[0].record == 1 &&
              found.problems[1].kind == GRPH_PROBLEM_ID_ZERO && found.problems[1].record == 2 &&
              found.problems[2].kind == GRPH_PROBLEM_ID_TWICE && found.problems[2].record == 4,
          "told in their order: the second 5, the 0, the second 3");
}

static void testManySymbols(void)
{
    GrphDoc doc;
    uint32_t count;
    uint32_t i;

    testEmptyDoc(&doc);
    Dc_memset(s_kinds, 0, sizeof(s_kinds));
    Dc_memset(s_groups, 0, sizeof(GrphGroup));
    s_groups[0].id = 2;

    for (i = 0; i < TEST_SYMBOLS; i++)
    {
        Dc_memset(&s_symbols[i], 0, sizeof(GrphSymbol));
        s_symbols[i].id = 1;
        s_symbols[i].root = 2;
    }

    for (i = 0; i < TEST_INSTANCES; i++)
    {
        Dc_memset(&s_instances[i], 0, sizeof(GrphInstance));
        s_instances[i].id = 100 + i;
        s_instances[i].group = 2;
        s_instances[i].symbol = 1;
    }

    doc.chunks[GRPH_GRUP].records = s_groups;
    doc.chunks[GRPH_GRUP].count = 1;
    doc.chunks[GRPH_SYMB].records = s_symbols;
    doc.chunks[GRPH_SYMB].count = TEST_SYMBOLS;
    doc.chunks[GRPH_INST].records = s_instances;
    doc.chunks[GRPH_INST].count = TEST_INSTANCES;
    Arena_Reset(&s_arena);
    CHECK(Grph_Check(&doc, &s_arena, testCountKinds, 0, &count) == DC_OK &&
              s_kinds[GRPH_PROBLEM_SYMBOL_PLACES_ITSELF] == TEST_SYMBOLS,
          "20000 symbols of one id, placed inside themselves by 15000 instances: each found");
}

static void testRingOfGroups(void)
{
    GrphDoc doc;
    uint32_t count;
    uint32_t i;

    testEmptyDoc(&doc);
    Dc_memset(s_kinds, 0, sizeof(s_kinds));

    for (i = 0; i < TEST_GROUPS; i++)
    {
        Dc_memset(&s_groups[i], 0, sizeof(GrphGroup));
        s_groups[i].id = i + 1;
        s_groups[i].parent = i;
    }

    s_groups[0].parent = TEST_GROUPS;
    doc.chunks[GRPH_GRUP].records = s_groups;
    doc.chunks[GRPH_GRUP].count = TEST_GROUPS;
    Arena_Reset(&s_arena);
    CHECK(Grph_Check(&doc, &s_arena, testCountKinds, 0, &count) == DC_OK &&
              s_kinds[GRPH_PROBLEM_GROUP_CYCLE] == TEST_GROUPS,
          "a ring of 29000 groups, each its next one's parent: each found");

    s_groups[0].parent = 0;
    Dc_memset(s_kinds, 0, sizeof(s_kinds));
    Arena_Reset(&s_arena);
    CHECK(Grph_Check(&doc, &s_arena, testCountKinds, 0, &count) == DC_OK && s_kinds[GRPH_PROBLEM_GROUP_CYCLE] == 0,
          "the ring opened into a chain: none");
}

static void testWhere(void)
{
    TestFound found;
    uint32_t i;

    for (i = 0; i < s_cases.count; i++)
    {
        if (!DcStr_EqualText(s_cases.cases[i].name, "reference-wrong-kind"))
            continue;

        CHECK(testCheck(&s_cases.cases[i], &found) == 1 && found.problems[0].chunk == GRPH_PATH &&
                  found.problems[0].record == 0 && found.problems[0].value == 1 &&
                  found.problems[0].field == 2,
              "a path's style naming a point: the path, its style field, the point's id");
    }
}

static void testNoRoom(void)
{
    static uint64_t small[8];
    Arena tiny;
    TestFound found;
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t count;
    const CheckCase *one = &s_cases.cases[0];

    Arena_Reset(&s_arena);
    CHECK(Grph_Read(one->octets, one->length, &s_arena, &doc, &fault) == DC_OK, "a file read");
    CHECK(Arena_Init(&tiny, small, 64) == DC_OK, "a scratch too small");
    found.count = 0;
    CHECK(Grph_Check(&doc, &tiny, testKeep, &found, &count) == DC_ERR_NO_SPACE, "the check refused for room");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testConformance();
    testWhere();
    testOrder();
    testManySymbols();
    testRingOfGroups();
    testNoRoom();
    return Check_Finish("vgor.grph_check");
}
