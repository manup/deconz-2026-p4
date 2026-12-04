/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The library in graphics/, each drawing style's in graphics/styles/, and the format page's
   own examples: every text form compiles to the file beside it octet for octet, and every
   file decompiled and compiled again is the same file. */

#include "check.h"
#include "dc_mem.h"
#include "grph_text.h"
#include "pl.h"

#define TEST_ARENA_SIZE (8u * 1024u * 1024u)
#define TEST_NAME_MAX 128
#define TEST_TEXT_MAX (1024u * 1024u)

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static uint8_t s_file[GRPH_FILE_MAX];
static uint8_t s_out[GRPH_FILE_MAX];
static char s_text[TEST_TEXT_MAX];
static char s_decompiled[TEST_TEXT_MAX];
static uint32_t s_forms;

static int testSame(const uint8_t *a, uint32_t aLength, const uint8_t *b, uint32_t bLength)
{
    return aLength == bLength && Dc_memcmp(a, b, aLength) == 0;
}

static void testForm(const char *dir, const char *name)
{
    char path[PL_PATH_MAX];
    char graphic[PL_PATH_MAX];
    GrphTextFaultAt textFault;
    GrphFaultAt fault;
    GrphDoc doc;
    uint32_t textLength = 0;
    uint32_t fileLength = 0;
    uint32_t written;
    uint32_t decompiled;

    if (Pl_PathJoin(path, sizeof(path), dir, name) != DC_OK || Pl_PathJoin(graphic, sizeof(graphic), dir, name) != DC_OK)
        return;

    Dc_memcpy(graphic + Dc_strnlen(graphic, sizeof(graphic)) - 4, "grph", 4);
    Arena_Reset(&s_arena);
    CHECK(Pl_ReadFile(path, (uint8_t *)s_text, TEST_TEXT_MAX, &textLength) == DC_OK &&
              Pl_ReadFile(graphic, s_file, GRPH_FILE_MAX, &fileLength) == DC_OK,
          path);
    CHECK(GrphText_Compile(DcStr_Make(s_text, textLength), &s_arena, &doc, &textFault) == DC_OK &&
              Grph_Write(&doc, &s_arena, s_out, GRPH_FILE_MAX, &written) == DC_OK &&
              testSame(s_out, written, s_file, fileLength),
          path);

    Arena_Reset(&s_arena);
    CHECK(Grph_Read(s_file, fileLength, &s_arena, &doc, &fault) == DC_OK &&
              GrphText_Decompile(&doc, &s_arena, s_decompiled, TEST_TEXT_MAX, &decompiled) == DC_OK &&
              GrphText_Compile(DcStr_Make(s_decompiled, decompiled), &s_arena, &doc, &textFault) == DC_OK &&
              Grph_Write(&doc, &s_arena, s_out, GRPH_FILE_MAX, &written) == DC_OK &&
              testSame(s_out, written, s_file, fileLength),
          graphic);
    s_forms++;
}

static void testKind(const char *dir)
{
    char name[TEST_NAME_MAX];
    PlDir listing;
    int isDirectory;

    if (Pl_DirOpen(&listing, dir) != DC_OK)
        return;

    while (Pl_DirNext(&listing, name, sizeof(name), &isDirectory) != DC_ERR_NOT_FOUND)
    {
        if (!isDirectory && DcStr_EndsWith(DcStr_Bounded(name, TEST_NAME_MAX), DC_STR(".json")))
            testForm(dir, name);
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
    CHECK(s_forms >= 30, "the library's text forms found");
    CHECK(Pl_PathJoin(root, sizeof(root), VGOR_TREE_ROOT, "docs/formats/graphics/example") == DC_OK, "the examples");
    testKind(root);
    CHECK(s_forms >= 33, "the format page's examples found");
    return Check_Finish("vgor.grph_text_library");
}
