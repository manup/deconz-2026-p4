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
   no other, a clean document none, and a check past its scratch refused for room. */

#include "check.h"
#include "grph.h"

#define TEST_ARENA_SIZE (1024u * 1024u)
#define TEST_PROBLEMS_MAX 8

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static CheckCases s_cases;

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
    uint32_t i;
    int isAlone;

    CHECK(Check_Cases("problems.txt", &s_cases) && s_cases.count == GRPH_PROBLEM_KIND_COUNT,
          "a file for every problem");

    for (i = 0; i < s_cases.count; i++)
    {
        isAlone = testCheck(&s_cases.cases[i], &found) == 1 && found.count == 1 &&
                  DcStr_EqualText(s_cases.cases[i].name, Grph_ProblemName(found.problems[0].kind));
        CHECK(isAlone, "a conformance case found to have its one problem");
    }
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
    static uint64_t small[512];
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
    testNoRoom();
    return Check_Finish("vgor.grph_check");
}
