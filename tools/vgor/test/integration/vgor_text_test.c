/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* vgor compile and decompile, through the run the program's main calls. A library file
   decompiled, and its text compiled, is the library's file again. A text that is no text
   form, or a file the format refuses, makes them answer refused; a file that is not there,
   or a command short of its files, is a wrong command. */

#include "check.h"
#include "dc_mem.h"
#include "pl.h"
#include "vgor.h"

#define TEST_TEXT "vgor_text_test.json"
#define TEST_FILE "vgor_text_test.grph"
#define TEST_BAD "vgor_text_bad.json"

static uint8_t s_library[64 * 1024];
static uint8_t s_compiled[64 * 1024];
static CheckCases s_cases;

int main(void)
{
    char library[PL_PATH_MAX];
    const char *decompile[4];
    const char *compile[4];
    const char *refused[4] = { "vgor", "decompile", "vgor_text_refused.grph", TEST_TEXT };
    const char *badText[4] = { "vgor", "compile", TEST_BAD, TEST_FILE };
    const char *missing[4] = { "vgor", "compile", "no-such-text.json", TEST_FILE };
    const char *short_[3] = { "vgor", "compile", TEST_TEXT };
    uint32_t libraryLength;
    uint32_t compiledLength;

    CHECK(Pl_PathJoin(library, sizeof(library), VGOR_TREE_ROOT, "graphics/switch/dimmer.grph") == DC_OK &&
              Pl_ReadFile(library, s_library, sizeof(s_library), &libraryLength) == DC_OK,
          "a library file read");
    CHECK(Check_Cases("refused.txt", &s_cases) && s_cases.count > 0 &&
              Pl_WriteFile("vgor_text_refused.grph", s_cases.cases[0].octets, s_cases.cases[0].length, 0) == DC_OK,
          "a refused file written");
    CHECK(Pl_WriteFile(TEST_BAD, (const uint8_t *)"{\"grph\": 0, \"pionts\": {}}", 25, 0) == DC_OK,
          "a text of a key no text form has written");

    decompile[0] = "vgor";
    decompile[1] = "decompile";
    decompile[2] = library;
    decompile[3] = TEST_TEXT;
    compile[0] = "vgor";
    compile[1] = "compile";
    compile[2] = TEST_TEXT;
    compile[3] = TEST_FILE;

    CHECK(Vgor_Run(4, decompile) == VGOR_EXIT_DONE, "a library file decompiled");
    CHECK(Vgor_Run(4, compile) == VGOR_EXIT_DONE, "its text compiled");
    CHECK(Pl_ReadFile(TEST_FILE, s_compiled, sizeof(s_compiled), &compiledLength) == DC_OK &&
              compiledLength == libraryLength && Dc_memcmp(s_compiled, s_library, libraryLength) == 0,
          "the library's file again");
    CHECK(Vgor_Run(4, refused) == VGOR_EXIT_REFUSED, "a file the format refuses: decompile refused");
    CHECK(Vgor_Run(4, badText) == VGOR_EXIT_REFUSED, "a text of a key no text form has: compile refused");
    CHECK(Vgor_Run(4, missing) == VGOR_EXIT_WRONG, "a text that is not there: a wrong command");
    CHECK(Vgor_Run(3, short_) == VGOR_EXIT_WRONG, "a command short of its file: a wrong command");

    (void)Pl_FileRemove(TEST_TEXT);
    (void)Pl_FileRemove(TEST_FILE);
    (void)Pl_FileRemove(TEST_BAD);
    (void)Pl_FileRemove("vgor_text_refused.grph");
    return Check_Finish("vgor.text");
}
