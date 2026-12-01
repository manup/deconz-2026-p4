/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/graphics/graphics_files: the library's index of a shipped root and the uploads, in
   a directory the suite is given, made fresh: names of the library's form, what may be
   taken, a part file put in place or refused, an upload removed and a shipped one shown
   again, the part files a run left removed. */

#include <string.h>
#include "harness.h"
#include "graphics_files.h"

#define TEST_FILE_MAX (64u * 1024)

static GraphicsFiles s_files;
static uint8_t s_door[TEST_FILE_MAX];
static uint32_t s_doorLength;
static uint8_t s_window[TEST_FILE_MAX];
static uint32_t s_windowLength;
static char s_shipped[PL_PATH_MAX];
static char s_uploads[PL_PATH_MAX];

static int testWrite(const char *root, const char *relative, const uint8_t *data, uint32_t length)
{
    char path[PL_PATH_MAX];
    char dir[PL_PATH_MAX];
    uint32_t end;

    if (Pl_PathJoin(path, sizeof(path), root, relative) != DC_OK)
        return 0;
    end = (uint32_t)strlen(path);
    while (end > 0 && path[end - 1] != '/')
        end--;
    memcpy(dir, path, end);
    dir[end] = '\0';
    return Pl_MakeDirs(dir) == DC_OK && Pl_WriteFile(path, data, length, 0) == DC_OK;
}

static void testNames(void)
{
    CHECK(GraphicsFiles_IsName(DC_STR("light/bulb-e27")) && GraphicsFiles_IsName(DC_STR("a/b")), "names of the form");
    CHECK(!GraphicsFiles_IsName(DC_STR("light")) && !GraphicsFiles_IsName(DC_STR("/x")) &&
              !GraphicsFiles_IsName(DC_STR("x/")) && !GraphicsFiles_IsName(DC_STR("a/b/c")) &&
              !GraphicsFiles_IsName(DC_STR("../etc")) && !GraphicsFiles_IsName(DC_STR("Light/x")) &&
              !GraphicsFiles_IsName(DC_STR("a/b.grph")) && !GraphicsFiles_IsName(DC_STR("")),
          "one part, an empty part, two slashes, dots, capitals, nothing: refused");
    CHECK(GraphicsFiles_IsName(DcStr_Make("a/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", 64)) &&
              !GraphicsFiles_IsName(DcStr_Make("a/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", 65)),
          "64 octets at most");
}

static void testScan(void)
{
    static const uint8_t junk[] = "not a graphic";
    const GraphicsFile *door;
    char path[PL_PATH_MAX];
    const uint8_t *hash = 0;
    uint32_t size = 0;

    CHECK(testWrite(s_shipped, "opening/door.grph", s_door, s_doorLength) &&
              testWrite(s_shipped, "opening/window.grph", s_window, s_windowLength) &&
              testWrite(s_shipped, "opening/broken.grph", junk, sizeof(junk)) &&
              testWrite(s_shipped, "Bad/name.grph", s_door, s_doorLength) &&
              testWrite(s_shipped, "opening/notes.txt", junk, sizeof(junk)) &&
              testWrite(s_uploads, ".part/in-00000007.part", junk, sizeof(junk)),
          "a shipped root of two good files, a bad one, a bad name and a text; a part file left");

    GraphicsFiles_Init(&s_files, s_shipped, s_uploads);
    GraphicsFiles_Scan(&s_files);
    CHECK(s_files.count == 2 && strcmp(s_files.files[0].name, "opening/door") == 0 &&
              strcmp(s_files.files[1].name, "opening/window") == 0,
          "the two good files indexed, in their names' order");
    CHECK(s_files.stats.refused == 2 && s_files.stats.parts == 1, "the bad one and the bad name refused; the part removed");

    door = GraphicsFiles_Find(&s_files, DC_STR("opening/door"));
    CHECK(door && door->isShipped && !door->isUploaded && door->shippedSize == s_doorLength, "a shipped file found");
    CHECK(GraphicsFiles_Where(&s_files, door, path, sizeof(path), &size, &hash) == DC_OK && size == s_doorLength &&
              strstr(path, "shipped/opening/door.grph") != 0,
          "read from its shipped root");
    CHECK(GraphicsFiles_Find(&s_files, DC_STR("opening/nothing")) == 0, "a name not there: none");
}

static void testTake(void)
{
    CHECK(GraphicsFiles_Take(&s_files, DC_STR("plan/ground"), 1000) == GRAPHICS_FILES_OK, "a new upload may come");
    CHECK(GraphicsFiles_Take(&s_files, DC_STR("plan"), 1000) == GRAPHICS_FILES_NAME, "a bad name may not");
    CHECK(GraphicsFiles_Take(&s_files, DC_STR("plan/ground"), 0) == GRAPHICS_FILES_TOO_LARGE &&
              GraphicsFiles_Take(&s_files, DC_STR("plan/ground"), GRAPHICS_FILE_BYTES_MAX + 1) == GRAPHICS_FILES_TOO_LARGE,
          "nor one empty or past a MiB");
    s_files.uploadBytes = GRAPHICS_UPLOADS_BYTES_MAX - 10;
    CHECK(GraphicsFiles_Take(&s_files, DC_STR("plan/ground"), 11) == GRAPHICS_FILES_FULL, "nor one past the uploads' 32 MiB");
    s_files.uploadBytes = 0;
}

static void testPut(void)
{
    char part[PL_PATH_MAX];
    char path[PL_PATH_MAX];
    const GraphicsFile *door;
    const uint8_t *hash = 0;
    GraphicsCheckVerdict check;
    uint32_t size = 0;
    int isNew = 0;

    CHECK(GraphicsFiles_PartPath(&s_files, 0x2a, part, sizeof(part)) == DC_OK && strstr(part, ".part/in-0000002a.part") != 0,
          "a connection's part file, its directory made");
    CHECK(Pl_WriteFile(part, s_window, s_windowLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR("opening/door"), part, s_windowLength, &isNew, &check) == GRAPHICS_FILES_OK &&
              !isNew,
          "an upload over a shipped file put: no upload was there, but the name was");
    door = GraphicsFiles_Find(&s_files, DC_STR("opening/door"));
    CHECK(door->isUploaded && door->uploadSize == s_windowLength && s_files.uploadBytes == s_windowLength &&
              GraphicsFiles_Where(&s_files, door, path, sizeof(path), &size, &hash) == DC_OK && strstr(path, "uploads/opening/door.grph") &&
              size == s_windowLength,
          "read from the uploads now, before its shipped file; counted in the uploads' total");

    CHECK(Pl_WriteFile(part, s_door, s_doorLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR("plan/ground"), part, s_doorLength, &isNew, &check) == GRAPHICS_FILES_OK && isNew &&
              s_files.count == 3 && s_files.uploadBytes == s_windowLength + s_doorLength,
          "a new one put, new");

    CHECK(Pl_WriteFile(part, s_door, s_doorLength - 2, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR("plan/upstairs"), part, s_doorLength - 2, &isNew, &check) == GRAPHICS_FILES_BAD &&
              check == GRAPHICS_CHECK_SIZE && Pl_FileRemove(part) == DC_ERR_NOT_FOUND,
          "one cut short refused, its part file removed");
    CHECK(Pl_WriteFile(part, s_door, s_doorLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR("plan/upstairs"), part, s_doorLength + 4, &isNew, &check) == GRAPHICS_FILES_BAD,
          "one not of the length taken refused");
    CHECK(GraphicsFiles_Find(&s_files, DC_STR("plan/upstairs")) == 0 && s_files.stats.badPuts == 2, "and nothing indexed of either");
}

static void testRemove(void)
{
    const GraphicsFile *door;

    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("opening/window")) == GRAPHICS_FILES_SHIPPED, "a file only shipped stays");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("opening/door")) == GRAPHICS_FILES_OK, "an upload removed");
    door = GraphicsFiles_Find(&s_files, DC_STR("opening/door"));
    CHECK(door && door->isShipped && !door->isUploaded && s_files.uploadBytes == s_doorLength,
          "its shipped file shown again, the total less it");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("plan/ground")) == GRAPHICS_FILES_OK &&
              GraphicsFiles_Find(&s_files, DC_STR("plan/ground")) == 0 && s_files.uploadBytes == 0,
          "an upload of no shipped file gone from the index");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("plan/ground")) == GRAPHICS_FILES_NOT_FOUND, "and then not found");

    GraphicsFiles_Scan(&s_files);
    CHECK(s_files.count == 2 && s_files.uploadBytes == 0, "a scan finds what the calls left");
}

static void testHash(void)
{
    static const uint8_t hash[DC_SHA1_SIZE] = {0x00, 0x01, 0xab, 0xff};
    char text[GRAPHICS_HASH_TEXT + 1];

    GraphicsFiles_HashText(hash, text);
    CHECK(strlen(text) == 40 && strncmp(text, "0001abff0000", 12) == 0, "a SHA-1 as 40 lower-case hex digits");
}

int main(int argc, char **argv)
{
    char path[PL_PATH_MAX];

    CHECK(argc == 3, "the library and a directory of its own named");
    if (argc != 3)
        return Harness_Finish("graphics_files");

    CHECK(Pl_PathJoin(path, sizeof(path), argv[1], "opening/door.grph") == DC_OK &&
              Pl_ReadFile(path, s_door, sizeof(s_door), &s_doorLength) == DC_OK &&
              Pl_PathJoin(path, sizeof(path), argv[1], "opening/window.grph") == DC_OK &&
              Pl_ReadFile(path, s_window, sizeof(s_window), &s_windowLength) == DC_OK,
          "two files of the library read");
    CHECK(Pl_PathJoin(s_shipped, sizeof(s_shipped), argv[2], "shipped") == DC_OK &&
              Pl_PathJoin(s_uploads, sizeof(s_uploads), argv[2], "uploads") == DC_OK,
          "its roots named");

    /* fresh: a run before left its files */
    GraphicsFiles_Init(&s_files, s_shipped, s_uploads);
    GraphicsFiles_Scan(&s_files);
    (void)GraphicsFiles_Remove(&s_files, DC_STR("opening/door"));
    (void)GraphicsFiles_Remove(&s_files, DC_STR("plan/ground"));

    testNames();
    testScan();
    testTake();
    testPut();
    testRemove();
    testHash();
    return Harness_Finish("graphics_files");
}
