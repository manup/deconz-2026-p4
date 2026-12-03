/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The text form at the sizes vgor holds, in vgor's memory: a text of 30,000 points and a
   path through them, some 1.2 MB, compiled to a file just under 1 MiB; and a file of
   10,000 points and a path through them decompiled to a text under 2 MiB that compiles
   back to the same file. */

#include "check.h"
#include "dc_mem.h"
#include "grph_text.h"
#include "u_sstream_ex.h"

#define TEST_ARENA_SIZE (32u * 1024u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static char s_text[GRPH_TEXT_MAX];
static char s_decompiled[GRPH_TEXT_MAX];
static uint8_t s_file[GRPH_FILE_MAX];
static uint8_t s_again[GRPH_FILE_MAX];

/* A text of count points in a row and one path through them all. */
static uint32_t testText(uint32_t count)
{
    U_SStream ss;
    uint32_t i;

    U_sstream_init(&ss, s_text, GRPH_TEXT_MAX);
    U_sstream_put_str(&ss, "{\"grph\": 0, \"styles\": {\"s\": {\"width\": 0.5, \"stroke\": 1}}, \"points\": {");

    for (i = 0; i < count; i++)
    {
        if (i > 0)
            U_sstream_put_char(&ss, ',');

        U_sstream_put_str(&ss, "\"p");
        U_sstream_put_ulonglong(&ss, i);
        U_sstream_put_str(&ss, "\": [");
        U_sstream_put_ulonglong(&ss, i % 1000);
        U_sstream_put_str(&ss, ".5, ");
        U_sstream_put_ulonglong(&ss, i / 1000);
        U_sstream_put_char(&ss, ']');
    }

    U_sstream_put_str(&ss, "}, \"paths\": {\"all\": {\"style\": \"s\", \"start\": \"p0\", \"segments\": [");

    for (i = 1; i < count; i++)
    {
        if (i > 1)
            U_sstream_put_char(&ss, ',');

        U_sstream_put_str(&ss, "[\"line\", \"p");
        U_sstream_put_ulonglong(&ss, i);
        U_sstream_put_str(&ss, "\"]");
    }

    U_sstream_put_str(&ss, "]}}}");
    return U_sstream_pos(&ss);
}

int main(void)
{
    GrphTextFaultAt textFault;
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t length;
    uint32_t written = 0;
    uint32_t again = 0;
    uint32_t decompiled = 0;

    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");

    length = testText(30000);
    CHECK(length > 1100u * 1000u, "a text of 30,000 points");
    CHECK(GrphText_Compile(DcStr_Make(s_text, length), &s_arena, &doc, &textFault) == DC_OK &&
              Grph_Write(&doc, &s_arena, s_file, GRPH_FILE_MAX, &written) == DC_OK && written > 900u * 1000u,
          "compiled in vgor's memory to a file just under 1 MiB");

    Arena_Reset(&s_arena);
    length = testText(10000);
    CHECK(GrphText_Compile(DcStr_Make(s_text, length), &s_arena, &doc, &textFault) == DC_OK &&
              Grph_Write(&doc, &s_arena, s_file, GRPH_FILE_MAX, &written) == DC_OK,
          "a file of 10,000 points");

    Arena_Reset(&s_arena);
    CHECK(Grph_Read(s_file, written, &s_arena, &doc, &fault) == DC_OK &&
              GrphText_Decompile(&doc, &s_arena, s_decompiled, GRPH_TEXT_MAX, &decompiled) == DC_OK &&
              decompiled > 1000u * 1000u,
          "decompiled to a text of over 1 MB, under 2 MiB");
    CHECK(GrphText_Compile(DcStr_Make(s_decompiled, decompiled), &s_arena, &doc, &textFault) == DC_OK &&
              Grph_Write(&doc, &s_arena, s_again, GRPH_FILE_MAX, &again) == DC_OK && again == written &&
              Dc_memcmp(s_again, s_file, written) == 0,
          "which compiles back to the same file");
    return Check_Finish("vgor.grph_text_large");
}
