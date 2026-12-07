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
   and what is not there told so. A path resolved to its real one; a regular file opened
   with its size, change time and number, and the real path it has; a directory refused
   as one. Its files in the
   directory the suite is given, made fresh. */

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

static void testRealRegular(const char *dir)
{
    char real[PL_PATH_MAX];
    char again[PL_PATH_MAX];
    char roundabout[PL_PATH_MAX];
    PlFileInfo info;
    PlFileInfo replaced;
    PlFile file;

    CHECK(Pl_RealPath(dir, real, sizeof(real)) == DC_OK && real[0] == '/', "a directory's real path, absolute");
    CHECK(Pl_PathJoin(roundabout, sizeof(roundabout), dir, "sub") == DC_OK && Pl_MakeDirs(roundabout) == DC_OK &&
              Pl_PathJoin(roundabout, sizeof(roundabout), dir, "./sub/..") == DC_OK,
          "a path to it the long way round");
    CHECK(Pl_RealPath(roundabout, again, sizeof(again)) == DC_OK && strcmp(again, real) == 0,
          "the same real path, its . and .. resolved");
    CHECK(Pl_RealPath(s_b, again, sizeof(again)) == DC_ERR_NOT_FOUND && again[0] == '\0', "nothing there: not found");
    CHECK(Pl_RealPath(dir, again, 4) == DC_ERR_NO_SPACE && again[0] == '\0', "one too long for its room refused");

    CHECK(Pl_WriteFile(s_b, (const uint8_t *)"twelve octet", 12, 0) == DC_OK, "a file to open");
    CHECK(Pl_FileOpenRegular(&file, s_b, &info) == DC_OK && file.handle >= 0 && info.kind == PL_FILE_REGULAR &&
              info.size == 12 && info.changedNs > 0,
          "a regular file opened, its size and change time told");
    CHECK(Pl_FilePath(&file, again, sizeof(again)) == DC_OK && strncmp(again, real, strlen(real)) == 0 &&
              strcmp(again + strlen(real), "/b.grph") == 0,
          "the path it has, its real one");
    CHECK(Pl_FilePath(&file, again, 4) == DC_ERR_NO_SPACE && again[0] == '\0', "one too long for its room refused");
    Pl_FileClose(&file);
    CHECK(Pl_WriteFile(s_b, (const uint8_t *)"twelve octet", 12, 0) == DC_OK &&
              Pl_FileOpenRegular(&file, s_b, &replaced) == DC_OK && replaced.id != info.id,
          "a file put in its place has another number");
    Pl_FileClose(&file);
    CHECK(Pl_FileOpenRegular(&file, dir, &info) == DC_ERR_INVALID && file.handle == -1 &&
              info.kind == PL_FILE_DIRECTORY,
          "a directory is not opened, told as one");
    CHECK(Pl_FileRemove(s_b) == DC_OK && Pl_FileOpenRegular(&file, s_b, &info) == DC_ERR_NOT_FOUND && file.handle == -1,
          "nothing there is not opened");
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 && Pl_MakeDirs(argv[1]) == DC_OK, "a directory of its own");
    if (argc == 2 && Pl_PathJoin(s_a, sizeof(s_a), argv[1], "a.part") == DC_OK &&
        Pl_PathJoin(s_b, sizeof(s_b), argv[1], "b.grph") == DC_OK)
    {
        testWriteRead();
        testRenameRemove();
        testRealRegular(argv[1]);
    }
    return Harness_Finish("pl_file");
}
