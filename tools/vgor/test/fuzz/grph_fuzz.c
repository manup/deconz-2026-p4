/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* grph's reader fed library files and conformance cases with octets changed, cut short
   and spliced, from a fixed seed. It holds: a file is read or refused for a fault, never
   read past; a file read is checked without running out; and what it is written as reads
   again and writes back to the same octets. */

#include "check.h"
#include "dc_mem.h"
#include "grph.h"
#include "pl.h"

#define TEST_ARENA_SIZE (16u * 1024u * 1024u)
#define TEST_ROUNDS 20000
#define TEST_SOURCES_MAX 8

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static CheckCases s_cases;
static uint8_t s_sources[TEST_SOURCES_MAX][GRPH_FILE_MAX / 16];
static uint32_t s_sourceLengths[TEST_SOURCES_MAX];
static uint32_t s_sourceCount;
static uint8_t s_input[GRPH_FILE_MAX / 8];
static uint8_t s_first[GRPH_FILE_MAX];
static uint8_t s_second[GRPH_FILE_MAX];
static uint32_t s_seed = 12345;

static uint32_t testRandom(uint32_t below)
{
    s_seed = s_seed * 1103515245u + 12345u;
    return ((s_seed >> 8) & 0x00FFFFFFu) % below;
}

static void testSkip(void *context, const GrphProblem *problem)
{
    (void)context;
    (void)problem;
}

static void testSource(const char *path)
{
    if (s_sourceCount < TEST_SOURCES_MAX &&
        Check_ReadFile(path, s_sources[s_sourceCount], sizeof(s_sources[0]), &s_sourceLengths[s_sourceCount]))
        s_sourceCount++;
}

/* A source changed at random: octets set, cut short, or a piece of another laid in. */
static uint32_t testMutate(void)
{
    uint32_t source = testRandom(s_sourceCount);
    uint32_t length = s_sourceLengths[source];
    uint32_t other = testRandom(s_sourceCount);
    uint32_t changes = 1 + testRandom(4);
    uint32_t from;
    uint32_t to;
    uint32_t span;
    uint32_t i;

    Dc_memcpy(s_input, s_sources[source], length);

    for (i = 0; i < changes && length > 0; i++)
        s_input[testRandom(length)] = (uint8_t)testRandom(256);

    if (testRandom(5) == 0 && length > 0)
        length = testRandom(length);

    if (testRandom(5) == 0 && length > 0 && s_sourceLengths[other] > 0)
    {
        from = testRandom(s_sourceLengths[other]);
        to = testRandom(length);
        span = testRandom(64);

        if (from + span > s_sourceLengths[other])
            span = s_sourceLengths[other] - from;

        if (to + span > length)
            span = length - to;

        Dc_memcpy(s_input + to, s_sources[other] + from, span);
    }

    return length;
}

static int testRound(uint32_t length)
{
    GrphFaultAt fault;
    GrphDoc doc;
    GrphDoc again;
    uint32_t problems;
    uint32_t first;
    uint32_t second;
    DcStatus status;

    Arena_Reset(&s_arena);
    status = Grph_Read(s_input, length, &s_arena, &doc, &fault);

    if (status == DC_ERR_INVALID)
        return fault.fault != GRPH_FAULT_NONE && fault.at <= length;

    if (status != DC_OK || Grph_Check(&doc, &s_arena, testSkip, 0, &problems) != DC_OK)
        return 0;

    if (Grph_Write(&doc, &s_arena, s_first, GRPH_FILE_MAX, &first) != DC_OK)
        return 0;

    if (Grph_Read(s_first, first, &s_arena, &again, &fault) != DC_OK)
        return 0;

    if (Grph_Write(&again, &s_arena, s_second, GRPH_FILE_MAX, &second) != DC_OK)
        return 0;

    return second == first && Dc_memcmp(s_first, s_second, first) == 0;
}

int main(void)
{
    uint32_t held = 0;
    uint32_t i;

    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testSource("graphics/light/bulb-e27.grph");
    testSource("graphics/switch/dimmer.grph");
    testSource("graphics/plug/power-strip.grph");
    testSource("graphics/thermostat/radiator-valve.grph");
    testSource("graphics/cover/venetian-blind.grph");
    CHECK(Check_Cases("problems.txt", &s_cases), "the problems' files");

    for (i = 0; i < s_cases.count && s_sourceCount < TEST_SOURCES_MAX; i++)
    {
        Dc_memcpy(s_sources[s_sourceCount], s_cases.cases[i].octets, s_cases.cases[i].length);
        s_sourceLengths[s_sourceCount] = s_cases.cases[i].length;
        s_sourceCount++;
    }

    CHECK(s_sourceCount == TEST_SOURCES_MAX, "the sources read");

    for (i = 0; i < TEST_ROUNDS; i++)
    {
        if (testRound(testMutate()))
            held++;
    }

    CHECK(held == TEST_ROUNDS, "every changed file read or refused, and what is read written back alike");
    return Check_Finish("vgor.grph_fuzz");
}
