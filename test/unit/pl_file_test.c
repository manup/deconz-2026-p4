/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/platform's files in pieces: one made new, written, synced, its size told and read
   back; one there already refused; renamed over another, removed,
   and what is not there told so. Its files in the directory the suite is given, made
   fresh. */

#include <string.h>
#include "harness.h"
#include "pl.h"

static char s_a[PL_PATH_MAX];
static char s_b[PL_PATH_MAX];

static void testWriteRead(void)
{
    static const uint8_t text[] = "RIFF piece by piece";
    uint8_t out[64];
    uint32_t count = 0;
    uint32_t total = 0;
    uint64_t size = 0;
    PlFile file;

    (void)Pl_FileRemove(s_a);
    CHECK(Pl_FileCreate(&file, s_a) == DC_OK, "a new file made");
    CHECK(Pl_FileWrite(&file, text, 5) == DC_OK && Pl_FileWrite(&file, text + 5, sizeof(text) - 6) == DC_OK &&
              Pl_FileSync(&file) == DC_OK,
          "written in two pieces, synced");
    Pl_FileClose(&file);
    CHECK(file.handle == -1, "closed, its handle -1");
    Pl_FileClose(&file);

    CHECK(Pl_FileCreate(&file, s_a) == DC_ERR_IO, "one there already is not made again");

    CHECK(Pl_FileOpen(&file, s_a) == DC_OK, "opened to read");
    CHECK(Pl_FileSize(&file, &size) == DC_OK && size == sizeof(text) - 1, "its size told");
    while (Pl_FileRead(&file, out + total, 4, &count) == DC_OK && count > 0)
        total += count;
    Pl_FileClose(&file);
    CHECK(total == sizeof(text) - 1 && memcmp(out, text, total) == 0, "read back four octets at a time, whole");
}

static void testRenameRemove(void)
{
    uint8_t out[64];
    uint32_t length = 0;
    PlFile none;

    CHECK(Pl_WriteFile(s_b, (const uint8_t *)"old", 3, 0) == DC_OK, "another file there");
    CHECK(Pl_FileRename(s_a, s_b) == DC_OK, "renamed over it");
    CHECK(Pl_ReadFile(s_b, out, sizeof(out), &length) == DC_OK && length == 19 && memcmp(out, "RIFF", 4) == 0,
          "which now holds the file moved");
    CHECK(Pl_FileRename(s_a, s_b) == DC_ERR_NOT_FOUND, "a file not there is not moved");
    CHECK(Pl_FileRemove(s_b) == DC_OK && Pl_FileRemove(s_b) == DC_ERR_NOT_FOUND, "removed, and then not there");
    CHECK(Pl_FileOpen(&none, s_b) == DC_ERR_NOT_FOUND && none.handle == -1, "a file not there is not opened");
}

static void testPrivate(void)
{
    int isPrivate = 1;

    CHECK(Pl_WriteFile(s_a, (const uint8_t *)"12345", 5, 1) == DC_OK &&
              Pl_FileIsPrivate(s_a, &isPrivate) == DC_OK && isPrivate,
          "a file written private is the owner's alone");
    CHECK(Pl_WriteFile(s_b, (const uint8_t *)"12345", 5, 0) == DC_OK &&
              Pl_FileIsPrivate(s_b, &isPrivate) == DC_OK && !isPrivate,
          "one written for all to read is not");
    CHECK(Pl_FileRemove(s_a) == DC_OK && Pl_FileIsPrivate(s_a, &isPrivate) == DC_ERR_NOT_FOUND && !isPrivate,
          "nor is one not there");
    (void)Pl_FileRemove(s_b);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 && Pl_MakeDirs(argv[1]) == DC_OK, "a directory of its own");
    if (argc == 2 && Pl_PathJoin(s_a, sizeof(s_a), argv[1], "a.part") == DC_OK &&
        Pl_PathJoin(s_b, sizeof(s_b), argv[1], "b.grph") == DC_OK)
    {
        testWriteRead();
        testRenameRemove();
        testPrivate();
    }
    return Harness_Finish("pl_file");
}
