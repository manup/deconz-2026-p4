/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* grph's reader: every file the format's conformance cases refuse, refused for its fault,
   a case for every fault; every file they accept read, clean and written back alike; a
   file read into typed records and texts that are views of its octets; a document past
   its arena refused for room, not as a fault. */

#include "check.h"
#include "dc_mem.h"
#include "grph.h"

#define TEST_ARENA_SIZE (1024u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static CheckCases s_cases;

/* 1 when some case has the name. */
static int testNamed(const char *name)
{
    uint32_t i;

    for (i = 0; i < s_cases.count; i++)
    {
        if (DcStr_EqualText(s_cases.cases[i].name, name))
            return 1;
    }

    return 0;
}

static void testRefused(void)
{
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t f;
    uint32_t i;
    int isRefused;
    int isNamed = 1;

    CHECK(Check_Cases("refused.txt", &s_cases), "the refused files");

    for (f = GRPH_FAULT_NONE + 1; f < GRPH_FAULT_COUNT; f++)
        isNamed = isNamed && testNamed(Grph_FaultName((GrphFault)f));

    CHECK(isNamed, "a refused file for every fault");

    for (i = 0; i < s_cases.count; i++)
    {
        Arena_Reset(&s_arena);
        isRefused = Grph_Read(s_cases.cases[i].octets, s_cases.cases[i].length, &s_arena, &doc, &fault) ==
                    DC_ERR_INVALID && DcStr_EqualText(s_cases.cases[i].name, Grph_FaultName(fault.fault));
        CHECK(isRefused, "a conformance case refused for its fault");
    }
}

static void testIgnore(void *context, const GrphProblem *problem)
{
    (void)context;
    (void)problem;
}

/* Each accepted case read, without a problem, and written back to its own octets. */
static void testAccepted(void)
{
    static uint8_t out[CHECK_CASES_SIZE];
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t problems;
    uint32_t length;
    uint32_t i;
    int isTaken;

    CHECK(Check_Cases("accepted.txt", &s_cases) && s_cases.count > 0, "the accepted files");

    for (i = 0; i < s_cases.count; i++)
    {
        Arena_Reset(&s_arena);
        isTaken = Grph_Read(s_cases.cases[i].octets, s_cases.cases[i].length, &s_arena, &doc, &fault) == DC_OK &&
                  Grph_Check(&doc, &s_arena, testIgnore, 0, &problems) == DC_OK && problems == 0 &&
                  Grph_Write(&doc, &s_arena, out, sizeof(out), &length) == DC_OK &&
                  length == s_cases.cases[i].length && Dc_memcmp(out, s_cases.cases[i].octets, length) == 0;
        CHECK(isTaken, "an accepted case read, clean, and written back alike");
    }
}

static void testRead(void)
{
    const GrphPath *path;
    const GrphSegment *segments;
    const GrphSymbol *symbol;
    const GrphInput *input;
    GrphFaultAt fault;
    GrphDoc doc;
    const CheckCase *good;

    CHECK(Check_Cases("problems.txt", &s_cases) && s_cases.count > 0, "the problems' files");
    good = &s_cases.cases[s_cases.count - 1];
    Arena_Reset(&s_arena);
    CHECK(Grph_Read(good->octets, good->length, &s_arena, &doc, &fault) == DC_OK && fault.fault == GRPH_FAULT_NONE,
          "a file whose problems are its references read");

    path = doc.chunks[GRPH_PATH].records;
    segments = doc.chunks[GRPH_SEGS].records;
    symbol = doc.chunks[GRPH_SYMB].records;
    input = doc.chunks[GRPH_INPT].records;
    CHECK(doc.version == 0 && doc.chunks[GRPH_PNTS].count == 3 && doc.chunks[GRPH_PATH].count == 1,
          "its version and its records counted");
    CHECK(path->id == 5 && path->style == 4 && path->start == 1 && path->first == 0 && path->count == 2,
          "a path's fields, its run among them");
    CHECK(segments[1].kind == GRPH_SEGMENT_LINE && segments[1].p1 == 3, "a segment's fields");
    CHECK(DcStr_EqualText(doc.texts[symbol->name], "s") && DcStr_EqualText(doc.texts[input->name], "on") &&
              doc.texts[0].length == 0,
          "texts by their index, 0 the empty text");
    CHECK(doc.texts[symbol->name].text > (const char *)good->octets &&
              doc.texts[symbol->name].text < (const char *)good->octets + good->length,
          "a text is a view of the file's octets");
}

static void testNoRoom(void)
{
    static uint64_t small[8];
    Arena tiny;
    GrphFaultAt fault;
    GrphDoc doc;
    const CheckCase *good = &s_cases.cases[s_cases.count - 1];

    CHECK(Arena_Init(&tiny, small, sizeof(small)) == DC_OK, "a small arena");
    CHECK(Grph_Read(good->octets, good->length, &tiny, &doc, &fault) == DC_ERR_NO_SPACE &&
              fault.fault == GRPH_FAULT_NONE,
          "a document past its arena: no room, no fault");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testRefused();
    testAccepted();
    testRead();
    testNoRoom();
    return Check_Finish("vgor.grph_read");
}
