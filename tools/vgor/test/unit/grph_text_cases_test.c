/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The text form held to cases text.mjs, the Node compiler before vgor, decided once: each
   text compiled to the file it gave, its fallbacks for null and empty values, its zeros
   for missing numbers and its rounding among them; each file decompiled to the text it
   wrote, an enumeration's null name and one past its end among them. */

#include "check.h"
#include "dc_mem.h"
#include "grph_text.h"

#define TEST_ARENA_SIZE (4u * 1024u * 1024u)
#define TEST_CASES_MAX (128u * 1024u)
#define TEST_OCTETS_MAX (16u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static char s_cases[TEST_CASES_MAX];
static uint8_t s_expected[TEST_OCTETS_MAX];
static uint8_t s_input[TEST_OCTETS_MAX];
static uint8_t s_out[TEST_OCTETS_MAX];

/* A case's three fields: its name, its input, its output; 0 for a line of none. */
static int testFields(DcStr line, DcStr *name, DcStr *input, DcStr *output)
{
    DcStr rest = line;

    if (line.length == 0 || line.text[0] == '#')
        return 0;

    return DcStr_Split(&rest, '\t', name) && DcStr_Split(&rest, '\t', input) && DcStr_Split(&rest, '\t', output);
}

static uint32_t testLines(const char *path)
{
    uint32_t length = 0;

    if (!Check_ReadFile(path, (uint8_t *)s_cases, TEST_CASES_MAX, &length))
        return 0;

    return length;
}

static void testCompile(void)
{
    GrphTextFaultAt fault;
    GrphDoc doc;
    DcStr rest = DcStr_Make(s_cases, testLines("tools/vgor/test/data/compile_cases.txt"));
    DcStr line;
    DcStr name;
    DcStr text;
    DcStr hex;
    uint32_t expected;
    uint32_t written;
    uint32_t cases = 0;
    int isSame;

    while (DcStr_Split(&rest, '\n', &line))
    {
        if (!testFields(line, &name, &text, &hex))
            continue;

        Arena_Reset(&s_arena);
        isSame = DcStr_HexOctets(hex, s_expected, TEST_OCTETS_MAX, &expected) == DC_OK &&
                 GrphText_Compile(text, &s_arena, &doc, &fault) == DC_OK &&
                 Grph_Write(&doc, &s_arena, s_out, TEST_OCTETS_MAX, &written) == DC_OK && written == expected &&
                 Dc_memcmp(s_out, s_expected, expected) == 0;
        CHECK(isSame, name.text);
        cases++;
    }

    CHECK(cases >= 14, "the compile cases read");
}

static void testDecompile(void)
{
    GrphFaultAt fault;
    GrphDoc doc;
    DcStr rest = DcStr_Make(s_cases, testLines("tools/vgor/test/data/decompile_cases.txt"));
    DcStr line;
    DcStr name;
    DcStr file;
    DcStr hex;
    uint32_t length;
    uint32_t expected;
    uint32_t written;
    uint32_t cases = 0;
    int isSame;

    while (DcStr_Split(&rest, '\n', &line))
    {
        if (!testFields(line, &name, &file, &hex))
            continue;

        Arena_Reset(&s_arena);
        isSame = DcStr_HexOctets(file, s_input, TEST_OCTETS_MAX, &length) == DC_OK &&
                 DcStr_HexOctets(hex, s_expected, TEST_OCTETS_MAX, &expected) == DC_OK &&
                 Grph_Read(s_input, length, &s_arena, &doc, &fault) == DC_OK &&
                 GrphText_Decompile(&doc, &s_arena, (char *)s_out, TEST_OCTETS_MAX, &written) == DC_OK &&
                 written == expected && Dc_memcmp(s_out, s_expected, expected) == 0;
        CHECK(isSame, name.text);
        cases++;
    }

    CHECK(cases >= 2, "the decompile cases read");
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testCompile();
    testDecompile();
    return Check_Finish("vgor.grph_text_cases");
}
