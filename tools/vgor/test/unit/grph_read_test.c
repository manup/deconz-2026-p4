/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* grph's reader: every file the format's conformance cases refuse, refused for its fault;
   a file read into typed records and texts that are views of its octets; a document past
   its arena refused for room, not as a fault. */

#include "check.h"
#include "grph.h"

#define TEST_ARENA_SIZE (1024u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static CheckCases s_cases;

static void testRefused(void)
{
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t i;
    int isRefused;

    CHECK(Check_Cases("refused.txt", &s_cases) && s_cases.count == GRPH_FAULT_COUNT - 1,
          "a refused file for every fault");

    for (i = 0; i < s_cases.count; i++)
    {
        Arena_Reset(&s_arena);
        isRefused = Grph_Read(s_cases.cases[i].octets, s_cases.cases[i].length, &s_arena, &doc, &fault) ==
                    DC_ERR_INVALID && DcStr_EqualText(s_cases.cases[i].name, Grph_FaultName(fault.fault));
        CHECK(isRefused, "a conformance case refused for its fault");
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
    testRead();
    testNoRoom();
    return Check_Finish("vgor.grph_read");
}
