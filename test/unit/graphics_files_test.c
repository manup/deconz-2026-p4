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
   a directory the suite is given, made fresh: names and styles of the library's form, the
   styles' files beside the library's and the order a name asked in a style is served in,
   what may be taken, a part file put in place or refused, an upload removed and a shipped
   one shown again, the part files a run left removed. */

#include <string.h>
#include "harness.h"
#include "graphics_files.h"
#include "u_sstream_ex.h"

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

/* Whether the name asked in style is served from the file at the end of path. */
static int testServedFrom(const char *style, const char *name, const char *path)
{
    const GraphicsFile *file;
    char where[PL_PATH_MAX];
    const uint8_t *hash = 0;
    uint32_t size = 0;
    uint32_t length = (uint32_t)strlen(path);
    uint32_t whereLength;

    file = GraphicsFiles_Serve(&s_files, DcStr_Make(style, (uint32_t)strlen(style)), DcStr_Make(name, (uint32_t)strlen(name)));

    if (!file || GraphicsFiles_Where(&s_files, file, where, sizeof(where), &size, &hash) != DC_OK)
        return 0;

    whereLength = (uint32_t)strlen(where);
    return whereLength >= length && strcmp(where + whereLength - length, path) == 0;
}

static void testNames(void)
{
    CHECK(GraphicsFiles_IsName(DC_STR("light/light")) && GraphicsFiles_IsName(DC_STR("a/b")), "names of the form");
    CHECK(!GraphicsFiles_IsName(DC_STR("light")) && !GraphicsFiles_IsName(DC_STR("/x")) &&
              !GraphicsFiles_IsName(DC_STR("x/")) && !GraphicsFiles_IsName(DC_STR("a/b/c")) &&
              !GraphicsFiles_IsName(DC_STR("../etc")) && !GraphicsFiles_IsName(DC_STR("Light/x")) &&
              !GraphicsFiles_IsName(DC_STR("a/b.grph")) && !GraphicsFiles_IsName(DC_STR("")),
          "one part, an empty part, two slashes, dots, capitals, nothing: refused");
    CHECK(GraphicsFiles_IsName(DcStr_Make("a/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", 64)) &&
              !GraphicsFiles_IsName(DcStr_Make("a/bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb", 65)),
          "64 octets at most");
    CHECK(!GraphicsFiles_IsName(DC_STR("styles/cute")) && GraphicsFiles_IsName(DC_STR("style/cute")) &&
              GraphicsFiles_IsName(DC_STR("mark/styles")),
          "styles is no kind, the styles' folder");

    CHECK(GraphicsFiles_IsStyle(DC_STR("cute")) && GraphicsFiles_IsStyle(DC_STR("technical-2")) &&
              GraphicsFiles_IsStyle(DC_STR("x")),
          "styles of the form");
    CHECK(!GraphicsFiles_IsStyle(DC_STR("")) && !GraphicsFiles_IsStyle(DC_STR("Cute")) &&
              !GraphicsFiles_IsStyle(DC_STR("a/b")) && !GraphicsFiles_IsStyle(DC_STR("..")) &&
              !GraphicsFiles_IsStyle(DC_STR("a_b")) && !GraphicsFiles_IsStyle(DcStr_Make(0, 0)),
          "an empty style, capitals, a slash, dots, other octets: refused");
    CHECK(GraphicsFiles_IsStyle(DcStr_Make("cccccccccccccccccccccccccccccccc", 32)) &&
              !GraphicsFiles_IsStyle(DcStr_Make("ccccccccccccccccccccccccccccccccc", 33)),
          "a style 32 octets at most");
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
    CHECK(testWrite(s_shipped, "styles/cute/opening/door.grph", s_window, s_windowLength) &&
              testWrite(s_shipped, "styles/cute/opening/door.json", junk, sizeof(junk)) &&
              testWrite(s_shipped, "styles/c_ute/opening/door.grph", s_door, s_doorLength) &&
              testWrite(s_shipped, "styles/stray.grph", s_door, s_doorLength),
          "a style of one good file and its text form, a style of a bad name, a file in the styles' folder");

    GraphicsFiles_Init(&s_files, s_shipped, s_uploads);
    GraphicsFiles_Scan(&s_files);
    CHECK(s_files.count == 3 && strcmp(s_files.files[0].name, "opening/door") == 0 && s_files.files[0].style[0] == '\0' &&
              strcmp(s_files.files[1].name, "opening/window") == 0 && s_files.files[1].style[0] == '\0' &&
              strcmp(s_files.files[2].name, "opening/door") == 0 && strcmp(s_files.files[2].style, "cute") == 0,
          "the library's two good files indexed in their names' order, then the style's");
    CHECK(s_files.stats.refused == 3 && s_files.stats.parts == 1,
          "the bad one, the bad name and the file in the styles' folder refused; the bad style not read; the part removed");

    door = GraphicsFiles_Find(&s_files, DC_STR(""), DC_STR("opening/door"));
    CHECK(door && door->isShipped && !door->isUploaded && door->shippedSize == s_doorLength, "a shipped file found");
    CHECK(GraphicsFiles_Where(&s_files, door, path, sizeof(path), &size, &hash) == DC_OK && size == s_doorLength &&
              strstr(path, "shipped/opening/door.grph") != 0,
          "read from its shipped root");
    door = GraphicsFiles_Find(&s_files, DC_STR("cute"), DC_STR("opening/door"));
    CHECK(door && door->isShipped && door->shippedSize == s_windowLength &&
              GraphicsFiles_Where(&s_files, door, path, sizeof(path), &size, &hash) == DC_OK &&
              strstr(path, "shipped/styles/cute/opening/door.grph") != 0,
          "a style's shipped file found, read from its style's folder");
    CHECK(GraphicsFiles_Find(&s_files, DC_STR(""), DC_STR("opening/nothing")) == 0 &&
              GraphicsFiles_Find(&s_files, DC_STR("cute"), DC_STR("opening/window")) == 0 &&
              GraphicsFiles_Find(&s_files, DC_STR("c_ute"), DC_STR("opening/door")) == 0,
          "a name not there, nor in the style, nor of a style not read: none");
}

static void testServe(void)
{
    CHECK(testServedFrom("cute", "opening/door", "shipped/styles/cute/opening/door.grph"), "a name in a style: the style's file");
    CHECK(testServedFrom("cute", "opening/window", "shipped/opening/window.grph"), "one the style lacks: the library's");
    CHECK(testServedFrom("", "opening/door", "shipped/opening/door.grph") &&
              testServedFrom("bold", "opening/door", "shipped/opening/door.grph") &&
              testServedFrom("Cute", "opening/door", "shipped/opening/door.grph") &&
              testServedFrom("../cute", "opening/door", "shipped/opening/door.grph"),
          "no style, a style not known, one not a style's name: the library's");
    CHECK(GraphicsFiles_Serve(&s_files, DC_STR("cute"), DC_STR("opening/nothing")) == 0, "a name in neither: none");
}

static void testTake(void)
{
    U_SStream ss;
    uint32_t i;

    CHECK(GraphicsFiles_Take(&s_files, DC_STR(""), DC_STR("plan/ground"), 1000) == GRAPHICS_FILES_OK, "a new upload may come");
    CHECK(GraphicsFiles_Take(&s_files, DC_STR(""), DC_STR("plan"), 1000) == GRAPHICS_FILES_NAME &&
              GraphicsFiles_Take(&s_files, DC_STR("cute"), DC_STR("styles/x"), 1000) == GRAPHICS_FILES_NAME,
          "a bad name may not, nor a kind of styles");
    CHECK(GraphicsFiles_Take(&s_files, DC_STR("cute"), DC_STR("plan/ground"), 1000) == GRAPHICS_FILES_OK &&
              GraphicsFiles_Take(&s_files, DC_STR("Cute"), DC_STR("plan/ground"), 1000) == GRAPHICS_FILES_STYLE &&
              GraphicsFiles_Take(&s_files, DC_STR("a/b"), DC_STR("plan/ground"), 1000) == GRAPHICS_FILES_STYLE,
          "one of a style may come, of a bad style's name not");
    CHECK(GraphicsFiles_Take(&s_files, DC_STR(""), DC_STR("plan/ground"), 0) == GRAPHICS_FILES_TOO_LARGE &&
              GraphicsFiles_Take(&s_files, DC_STR(""), DC_STR("plan/ground"), GRAPHICS_FILE_BYTES_MAX + 1) == GRAPHICS_FILES_TOO_LARGE,
          "nor one empty or past a MiB");
    s_files.uploadBytes = GRAPHICS_UPLOADS_BYTES_MAX - 10;
    CHECK(GraphicsFiles_Take(&s_files, DC_STR(""), DC_STR("plan/ground"), 11) == GRAPHICS_FILES_FULL &&
              GraphicsFiles_Take(&s_files, DC_STR("cute"), DC_STR("plan/ground"), 11) == GRAPHICS_FILES_FULL,
          "nor one past the uploads' 32 MiB, a style's among them");
    s_files.uploadBytes = 0;

    /* the index filled after its three files with a style's, in their order */
    for (i = s_files.count; i < GRAPHICS_FILES_MAX; i++)
    {
        memset(&s_files.files[i], 0, sizeof(s_files.files[i]));
        memcpy(s_files.files[i].style, "zz", 3);
        U_sstream_init(&ss, s_files.files[i].name, sizeof(s_files.files[i].name));
        U_sstream_put_str(&ss, "a/");
        U_sstream_put_hex_u64(&ss, i, 4, 0);
        s_files.files[i].isShipped = 1;
    }

    s_files.count = GRAPHICS_FILES_MAX;
    CHECK(GraphicsFiles_Take(&s_files, DC_STR(""), DC_STR("plan/ground"), 1000) == GRAPHICS_FILES_FULL &&
              GraphicsFiles_Take(&s_files, DC_STR("cute"), DC_STR("plan/ground"), 1000) == GRAPHICS_FILES_FULL,
          "nor a new one when the index is full");
    CHECK(GraphicsFiles_Take(&s_files, DC_STR(""), DC_STR("opening/door"), 1000) == GRAPHICS_FILES_OK,
          "one over a file indexed may, when it is full");
    CHECK(GraphicsFiles_Find(&s_files, DC_STR("zz"), DC_STR("a/03ff")) != 0, "the last of them found");
    s_files.count = 3;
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
              GraphicsFiles_Put(&s_files, DC_STR(""), DC_STR("opening/door"), part, s_windowLength, &isNew, &check) ==
                  GRAPHICS_FILES_OK &&
              !isNew,
          "an upload over a shipped file put: no upload was there, but the name was");
    door = GraphicsFiles_Find(&s_files, DC_STR(""), DC_STR("opening/door"));
    CHECK(door->isUploaded && door->uploadSize == s_windowLength && s_files.uploadBytes == s_windowLength &&
              GraphicsFiles_Where(&s_files, door, path, sizeof(path), &size, &hash) == DC_OK && strstr(path, "uploads/opening/door.grph") &&
              size == s_windowLength,
          "read from the uploads now, before its shipped file; counted in the uploads' total");

    CHECK(Pl_WriteFile(part, s_door, s_doorLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR(""), DC_STR("plan/ground"), part, s_doorLength, &isNew, &check) ==
                  GRAPHICS_FILES_OK &&
              isNew && s_files.count == 4 && s_files.uploadBytes == s_windowLength + s_doorLength,
          "a new one put, new");

    CHECK(Pl_WriteFile(part, s_door, s_doorLength - 2, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR(""), DC_STR("plan/upstairs"), part, s_doorLength - 2, &isNew, &check) ==
                  GRAPHICS_FILES_BAD &&
              check == GRAPHICS_CHECK_SIZE && Pl_FileRemove(part) == DC_ERR_NOT_FOUND,
          "one cut short refused, its part file removed");
    CHECK(Pl_WriteFile(part, s_door, s_doorLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR(""), DC_STR("plan/upstairs"), part, s_doorLength + 4, &isNew, &check) ==
                  GRAPHICS_FILES_BAD,
          "one not of the length taken refused");
    CHECK(GraphicsFiles_Find(&s_files, DC_STR(""), DC_STR("plan/upstairs")) == 0 && s_files.stats.badPuts == 2,
          "and nothing indexed of either");
}

static void testPutStyle(void)
{
    char part[PL_PATH_MAX];
    GraphicsCheckVerdict check;
    int isNew = 0;

    CHECK(testServedFrom("cute", "opening/door", "shipped/styles/cute/opening/door.grph") &&
              testServedFrom("mine", "opening/door", "uploads/opening/door.grph") &&
              testServedFrom("", "opening/door", "uploads/opening/door.grph"),
          "a style's shipped file before the user's library file, which a style not known gets");

    CHECK(GraphicsFiles_PartPath(&s_files, 0x2b, part, sizeof(part)) == DC_OK && Pl_WriteFile(part, s_door, s_doorLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR("cute"), DC_STR("opening/door"), part, s_doorLength, &isNew, &check) ==
                  GRAPHICS_FILES_OK &&
              !isNew,
          "an upload over a style's shipped file put: not new");
    CHECK(testServedFrom("cute", "opening/door", "uploads/styles/cute/opening/door.grph") &&
              testServedFrom("", "opening/door", "uploads/opening/door.grph"),
          "the user's style file first, the library's unchanged");

    CHECK(Pl_WriteFile(part, s_window, s_windowLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR("mine"), DC_STR("plan/ground"), part, s_windowLength, &isNew, &check) ==
                  GRAPHICS_FILES_OK &&
              isNew && s_files.count == 5,
          "a file of a new style put, new though the library has its name");
    CHECK(testServedFrom("mine", "plan/ground", "uploads/styles/mine/plan/ground.grph") &&
              testServedFrom("", "plan/ground", "uploads/plan/ground.grph") &&
              s_files.uploadBytes == 2 * s_windowLength + 2 * s_doorLength,
          "served in its style alone, counted in the uploads' total");

    CHECK(Pl_WriteFile(part, s_window, s_windowLength, 0) == DC_OK &&
              GraphicsFiles_Put(&s_files, DC_STR("Mine"), DC_STR("plan/ground"), part, s_windowLength, &isNew, &check) ==
                  GRAPHICS_FILES_STYLE &&
              Pl_FileRemove(part) == DC_ERR_NOT_FOUND,
          "one of a bad style's name refused, its part file removed");

    GraphicsFiles_Scan(&s_files);
    CHECK(s_files.count == 5 && s_files.uploadBytes == 2 * s_windowLength + 2 * s_doorLength &&
              testServedFrom("cute", "opening/door", "uploads/styles/cute/opening/door.grph") &&
              GraphicsFiles_Find(&s_files, DC_STR("cute"), DC_STR("opening/door"))->isShipped &&
              testServedFrom("mine", "plan/ground", "uploads/styles/mine/plan/ground.grph"),
          "a scan finds the styles' uploads again, one over its shipped file, counted in the total");
}

static void testRemove(void)
{
    const GraphicsFile *door;

    CHECK(GraphicsFiles_Remove(&s_files, DC_STR(""), DC_STR("opening/window")) == GRAPHICS_FILES_SHIPPED, "a file only shipped stays");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR(""), DC_STR("opening/door")) == GRAPHICS_FILES_OK, "an upload removed");
    door = GraphicsFiles_Find(&s_files, DC_STR(""), DC_STR("opening/door"));
    CHECK(door && door->isShipped && !door->isUploaded &&
              s_files.uploadBytes == s_doorLength + s_doorLength + s_windowLength,
          "its shipped file shown again, the total less it");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR(""), DC_STR("plan/ground")) == GRAPHICS_FILES_OK &&
              GraphicsFiles_Find(&s_files, DC_STR(""), DC_STR("plan/ground")) == 0,
          "an upload of no shipped file gone from the index");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR(""), DC_STR("plan/ground")) == GRAPHICS_FILES_NOT_FOUND, "and then not found");
}

static void testRemoveStyle(void)
{
    const GraphicsFile *door;

    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("mine"), DC_STR("opening/door")) == GRAPHICS_FILES_NOT_FOUND,
          "a style's file not there: not found, though the library has the name");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("cute"), DC_STR("opening/door")) == GRAPHICS_FILES_OK, "a style's upload removed");
    door = GraphicsFiles_Find(&s_files, DC_STR("cute"), DC_STR("opening/door"));
    CHECK(door && door->isShipped && !door->isUploaded && s_files.uploadBytes == s_windowLength &&
              testServedFrom("cute", "opening/door", "shipped/styles/cute/opening/door.grph"),
          "the style's shipped file shown again");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("cute"), DC_STR("opening/door")) == GRAPHICS_FILES_SHIPPED,
          "a style's file only shipped stays");
    CHECK(GraphicsFiles_Remove(&s_files, DC_STR("mine"), DC_STR("plan/ground")) == GRAPHICS_FILES_OK &&
              GraphicsFiles_Find(&s_files, DC_STR("mine"), DC_STR("plan/ground")) == 0 && s_files.uploadBytes == 0,
          "a style's upload of no shipped file gone from the index");

    GraphicsFiles_Scan(&s_files);
    CHECK(s_files.count == 3 && s_files.uploadBytes == 0, "a scan finds what the calls left");
}

/* The tree's own graphics, the library and its styles, as the program ships them. */
static void testShippedFit(const char *root)
{
    static GraphicsFiles shipped;
    uint32_t styled = 0;
    uint32_t i;

    GraphicsFiles_Init(&shipped, root, "");
    GraphicsFiles_Scan(&shipped);

    for (i = 0; i < shipped.count; i++)
    {
        if (shipped.files[i].style[0] != '\0')
            styled += 1;
    }

    CHECK(shipped.stats.refused == 0 && styled > 0 && shipped.count > styled, "the shipped library and its styles indexed whole");
    CHECK(shipped.count * 4 <= GRAPHICS_FILES_MAX, "with three times their room left for uploads and more");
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
    (void)GraphicsFiles_Remove(&s_files, DC_STR(""), DC_STR("opening/door"));
    (void)GraphicsFiles_Remove(&s_files, DC_STR(""), DC_STR("plan/ground"));
    (void)GraphicsFiles_Remove(&s_files, DC_STR("cute"), DC_STR("opening/door"));
    (void)GraphicsFiles_Remove(&s_files, DC_STR("mine"), DC_STR("plan/ground"));

    testNames();
    testScan();
    testServe();
    testTake();
    testPut();
    testPutStyle();
    testRemove();
    testRemoveStyle();
    testShippedFit(argv[1]);
    testHash();
    return Harness_Finish("graphics_files");
}
