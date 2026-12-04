/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The library in graphics/ and each drawing style's in graphics/styles/: every file reads,
   has no problem, and is written back to its own octets, as grph.js wrote it. */

#include "check.h"
#include "dc_mem.h"
#include "grph.h"
#include "pl.h"

#define TEST_ARENA_SIZE (8u * 1024u * 1024u)
#define TEST_NAME_MAX 128

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static uint8_t s_file[GRPH_FILE_MAX];
static uint8_t s_out[GRPH_FILE_MAX];
static uint32_t s_files;

static void testIgnore(void *context, const GrphProblem *problem)
{
    (void)context;
    (void)problem;
}

static int testIsGraphic(const char *name)
{
    DcStr text = DcStr_Bounded(name, TEST_NAME_MAX);

    return DcStr_EndsWith(text, DC_STR(".grph"));
}

static void testFile(const char *path)
{
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t length;
    uint32_t written;
    uint32_t problems = 1;

    Arena_Reset(&s_arena);
    CHECK(Pl_ReadFile(path, s_file, GRPH_FILE_MAX, &length) == DC_OK, path);
    CHECK(Grph_Read(s_file, length, &s_arena, &doc, &fault) == DC_OK, path);
    CHECK(Grph_Check(&doc, &s_arena, testIgnore, 0, &problems) == DC_OK && problems == 0, path);
    CHECK(Grph_Write(&doc, &s_arena, s_out, GRPH_FILE_MAX, &written) == DC_OK && written == length &&
              Dc_memcmp(s_out, s_file, length) == 0,
          path);
    s_files++;
}

static void testKind(const char *dir)
{
    char name[TEST_NAME_MAX];
    char path[PL_PATH_MAX];
    PlDir listing;
    int isDirectory;

    if (Pl_DirOpen(&listing, dir) != DC_OK)
        return;

    while (Pl_DirNext(&listing, name, sizeof(name), &isDirectory) != DC_ERR_NOT_FOUND)
    {
        if (isDirectory || !testIsGraphic(name) || Pl_PathJoin(path, sizeof(path), dir, name) != DC_OK)
            continue;

        testFile(path);
    }

    Pl_DirClose(&listing);
}

/* Each kind of a library's root, the library's own or a drawing style's, but the styles'
   folder, which is no kind. */
static void testLibrary(const char *root)
{
    char name[TEST_NAME_MAX];
    char kind[PL_PATH_MAX];
    PlDir listing;
    int isDirectory;

    CHECK(Pl_DirOpen(&listing, root) == DC_OK, root);

    while (Pl_DirNext(&listing, name, sizeof(name), &isDirectory) != DC_ERR_NOT_FOUND)
    {
        if (isDirectory && !Dc_streq(name, "styles") && Pl_PathJoin(kind, sizeof(kind), root, name) == DC_OK)
            testKind(kind);
    }

    Pl_DirClose(&listing);
}

int main(void)
{
    char root[PL_PATH_MAX];
    char name[TEST_NAME_MAX];
    char kind[PL_PATH_MAX];
    char styles[PL_PATH_MAX];
    PlDir listing;
    int isDirectory;

    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    CHECK(Pl_PathJoin(root, sizeof(root), VGOR_TREE_ROOT, "graphics") == DC_OK, "the library");

    testLibrary(root);
    CHECK(Pl_PathJoin(styles, sizeof(styles), root, "styles") == DC_OK, "the styles' folder");

    if (Pl_DirOpen(&listing, styles) == DC_OK)
    {
        while (Pl_DirNext(&listing, name, sizeof(name), &isDirectory) != DC_ERR_NOT_FOUND)
        {
            if (isDirectory && Pl_PathJoin(kind, sizeof(kind), styles, name) == DC_OK)
                testLibrary(kind);
        }

        Pl_DirClose(&listing);
    }
    CHECK(s_files >= 30, "the library's files found");
    return Check_Finish("vgor.grph_library");
}
