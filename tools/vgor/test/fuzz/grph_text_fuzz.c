/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The text form fed library texts with octets changed and cut short, and the decompiler
   fed library files changed alike, from a fixed seed. It holds: a text is compiled or
   refused for a fault, never read past; a file read decompiles; and once a file has been
   through its text, a second pass through it gives the same file. A first pass may change
   it: a value the text form has no word for, out of its enumeration or a flag it does not
   name, is left out or written null. */

#include "check.h"
#include "dc_mem.h"
#include "grph_text.h"

#define TEST_ARENA_SIZE (16u * 1024u * 1024u)
#define TEST_ROUNDS 3000
#define TEST_SOURCE_MAX (32u * 1024u)
#define TEST_TEXT_MAX (1024u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static uint8_t s_texts[2][TEST_SOURCE_MAX];
static uint32_t s_textLengths[2];
static uint8_t s_files[2][TEST_SOURCE_MAX];
static uint32_t s_fileLengths[2];
static uint8_t s_input[TEST_SOURCE_MAX];
static char s_decompiled[TEST_TEXT_MAX];
static uint8_t s_first[GRPH_FILE_MAX];
static uint8_t s_second[GRPH_FILE_MAX];
static uint32_t s_seed = 4242;

static uint32_t testRandom(uint32_t below)
{
    s_seed = s_seed * 1103515245u + 12345u;
    return ((s_seed >> 8) & 0x00FFFFFFu) % below;
}

static uint32_t testMutate(const uint8_t *source, uint32_t length)
{
    static const char printable[] = "0123456789-.,:[]{}\" aeinrstz";
    uint32_t changes = 1 + testRandom(3);
    uint32_t i;

    Dc_memcpy(s_input, source, length);

    for (i = 0; i < changes && length > 0; i++)
        s_input[testRandom(length)] = (uint8_t)printable[testRandom(sizeof(printable) - 1)];

    if (testRandom(6) == 0 && length > 0)
        length = testRandom(length);

    return length;
}

static int testText(uint32_t length)
{
    GrphTextFaultAt fault;
    GrphDoc doc;
    uint32_t written;
    DcStatus status;

    Arena_Reset(&s_arena);
    status = GrphText_Compile(DcStr_Make((const char *)s_input, length), &s_arena, &doc, &fault);

    if (status != DC_OK)
        return fault.fault != GRPH_TEXT_FAULT_NONE && fault.at <= length;

    return Grph_Write(&doc, &s_arena, s_first, GRPH_FILE_MAX, &written) == DC_OK;
}

/* A document through its text and back to a file: DC_OK, DC_ERR_INVALID when the text is
   refused, anything else a failure. */
static DcStatus testThroughText(const GrphDoc *doc, uint8_t *out, uint32_t *length)
{
    GrphTextFaultAt fault;
    GrphDoc again;
    uint32_t decompiled;

    if (GrphText_Decompile(doc, &s_arena, s_decompiled, TEST_TEXT_MAX, &decompiled) != DC_OK)
        return DC_ERR_IO;

    if (GrphText_Compile(DcStr_Make(s_decompiled, decompiled), &s_arena, &again, &fault) != DC_OK)
        return DC_ERR_INVALID;

    if (Grph_Write(&again, &s_arena, out, GRPH_FILE_MAX, length) != DC_OK)
        return DC_ERR_IO;

    return DC_OK;
}

static int testFile(uint32_t length)
{
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t first;
    uint32_t second;
    DcStatus status;

    Arena_Reset(&s_arena);

    if (Grph_Read(s_input, length, &s_arena, &doc, &fault) != DC_OK)
        return 1;

    status = testThroughText(&doc, s_first, &first);

    if (status == DC_ERR_INVALID)
        return 1;

    if (status != DC_OK || Grph_Read(s_first, first, &s_arena, &doc, &fault) != DC_OK)
        return 0;

    if (testThroughText(&doc, s_second, &second) != DC_OK)
        return 0;

    return first == second && Dc_memcmp(s_first, s_second, first) == 0;
}

int main(void)
{
    uint32_t held = 0;
    uint32_t i;
    uint32_t which;

    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    CHECK(Check_ReadFile("graphics/switch/dimmer.json", s_texts[0], TEST_SOURCE_MAX, &s_textLengths[0]) &&
              Check_ReadFile("graphics/thermostat/radiator-valve.json", s_texts[1], TEST_SOURCE_MAX, &s_textLengths[1]) &&
              Check_ReadFile("graphics/switch/dimmer.grph", s_files[0], TEST_SOURCE_MAX, &s_fileLengths[0]) &&
              Check_ReadFile("graphics/plug/power-strip.grph", s_files[1], TEST_SOURCE_MAX, &s_fileLengths[1]),
          "the sources read");

    for (i = 0; i < TEST_ROUNDS; i++)
    {
        which = testRandom(2);

        if (testText(testMutate(s_texts[which], s_textLengths[which])))
            held++;

        if (testFile(testMutate(s_files[which], s_fileLengths[which])))
            held++;
    }

    CHECK(held == 2 * TEST_ROUNDS, "every changed text compiled or refused, every file through its text twice the same");
    return Check_Finish("vgor.grph_text_fuzz");
}
