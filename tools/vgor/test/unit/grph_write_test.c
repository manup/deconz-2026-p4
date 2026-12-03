/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* grph's writer: the files grph.js wrote come back to their octets; a run two parents name
   is laid out for each, a run past its chunk written empty, a text the records hold twice
   written once, and a file that does not fit refused. */

#include "check.h"
#include "dc_mem.h"
#include "grph.h"

#define TEST_ARENA_SIZE (1024u * 1024u)
#define TEST_FILE_MAX (64u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static CheckCases s_cases;
static uint8_t s_out[TEST_FILE_MAX];
static uint8_t s_again[TEST_FILE_MAX];

static int testRead(const uint8_t *octets, uint32_t length, GrphDoc *doc)
{
    GrphFaultAt fault;

    return Grph_Read(octets, length, &s_arena, doc, &fault) == DC_OK;
}

static int testWrite(const GrphDoc *doc, uint8_t *out, uint32_t *length)
{
    return Grph_Write(doc, &s_arena, out, TEST_FILE_MAX, length) == DC_OK;
}

static void testSameOctets(void)
{
    GrphDoc doc;
    uint32_t length;
    uint32_t i;
    int isSame;

    CHECK(Check_Cases("problems.txt", &s_cases), "the problems' files, which grph.js wrote");

    for (i = 0; i < s_cases.count; i++)
    {
        if (DcStr_EqualText(s_cases.cases[i].name, "run-past-chunk"))
            continue;

        Arena_Reset(&s_arena);
        isSame = testRead(s_cases.cases[i].octets, s_cases.cases[i].length, &doc) && testWrite(&doc, s_out, &length) &&
                 length == s_cases.cases[i].length && Dc_memcmp(s_out, s_cases.cases[i].octets, length) == 0;
        CHECK(isSame, "a file grph.js wrote, written back to its own octets");
    }
}

static const CheckCase *testCase(const char *name)
{
    uint32_t i;

    for (i = 0; i < s_cases.count; i++)
    {
        if (DcStr_EqualText(s_cases.cases[i].name, name))
            return &s_cases.cases[i];
    }

    return &s_cases.cases[0];
}

static void testRuns(void)
{
    const CheckCase *broken = testCase("run-past-chunk");
    const CheckCase *good = testCase("reference-none");
    const GrphPath *backPaths;
    const GrphPath *paths;
    GrphPath twice[2];
    GrphDoc doc;
    GrphDoc back;
    uint32_t length;
    uint32_t again;

    Arena_Reset(&s_arena);
    CHECK(testRead(broken->octets, broken->length, &doc) && testWrite(&doc, s_out, &length) &&
              testRead(s_out, length, &back),
          "a path whose run leaves its chunk written");
    backPaths = back.chunks[GRPH_PATH].records;
    CHECK(backPaths[0].count == 0 && back.chunks[GRPH_SEGS].count == 0, "its run written empty, its segments gone");

    Arena_Reset(&s_arena);
    CHECK(testRead(good->octets, good->length, &doc), "a path of two segments read");
    paths = doc.chunks[GRPH_PATH].records;
    twice[0] = paths[0];
    twice[1] = paths[0];
    twice[1].id = 99;
    doc.chunks[GRPH_PATH].records = twice;
    doc.chunks[GRPH_PATH].count = 2;
    CHECK(testWrite(&doc, s_out, &length) && testRead(s_out, length, &back), "two paths naming one run written");
    backPaths = back.chunks[GRPH_PATH].records;
    CHECK(back.chunks[GRPH_SEGS].count == 4 && backPaths[0].first == 0 && backPaths[1].first == 2 &&
              backPaths[1].count == 2,
          "the run laid out for each");
    CHECK(testWrite(&back, s_again, &again) && again == length && Dc_memcmp(s_again, s_out, length) == 0,
          "and that file written back to its own octets");
}

static void testTexts(void)
{
    const CheckCase *good = testCase("reference-none");
    GrphDoc doc;
    GrphDoc back;
    GrphInput *input;
    const GrphSymbol *symbol;
    const GrphInput *backInput;
    uint32_t length;

    Arena_Reset(&s_arena);
    CHECK(testRead(good->octets, good->length, &doc), "a symbol and its input read");
    symbol = doc.chunks[GRPH_SYMB].records;
    input = doc.chunks[GRPH_INPT].records;
    input->name = symbol->name;
    CHECK(testWrite(&doc, s_out, &length) && testRead(s_out, length, &back), "the input given the symbol's name");
    backInput = back.chunks[GRPH_INPT].records;
    CHECK(back.textCount == 2 && backInput->name == 1, "the name written once, \"on\" no longer held");

    CHECK(Grph_Write(&doc, &s_arena, s_out, 40, &length) == DC_ERR_NO_SPACE, "a file past its room refused");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testSameOctets();
    testRuns();
    testTexts();
    return Check_Finish("vgor.grph_write");
}
