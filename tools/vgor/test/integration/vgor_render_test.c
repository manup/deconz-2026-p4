/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* vgor render as the program runs it: a wrong command, option or value, and a file that
   cannot be read, exit 2; a refused file exit 1; a symbol not in the file exit 2. A file in
   no root and a name that is no library name are said and left undrawn, and the picture is
   still written, of the size asked, on the theme's page, written over one already there. */

#include "check.h"
#include "dc_mem.h"
#include "pl.h"
#include "png_decode.h"
#include "vgor.h"

#define TEST_ARENA_SIZE (8u * 1024u * 1024u)
#define TEST_FILE_MAX (1024u * 1024u)
#define TEST_TREE VGOR_TREE_ROOT "/"
#define TEST_PICTURE "render-test.png"

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static uint8_t s_file[TEST_FILE_MAX];

static int testRun(const char *a, const char *b, const char *c, const char *d, const char *e, const char *f)
{
    const char *argv[8];
    int argc = 0;
    const char *given[6];
    uint32_t i;

    given[0] = a;
    given[1] = b;
    given[2] = c;
    given[3] = d;
    given[4] = e;
    given[5] = f;
    argv[argc] = "vgor";
    argc++;
    argv[argc] = "render";
    argc++;

    for (i = 0; i < 6 && given[i]; i++)
    {
        argv[argc] = given[i];
        argc++;
    }

    return Vgor_Run(argc, argv);
}

/* The picture written, read back: 1 and its first pixel when it is width by height. */
static int testPicture(uint32_t width, uint32_t height, uint8_t pixel[3])
{
    PngDecoded decoded;
    uint32_t length = 0;

    Arena_Reset(&s_arena);

    if (Pl_ReadFile(TEST_PICTURE, s_file, TEST_FILE_MAX, &length) != DC_OK ||
        PngDecode_Read(s_file, length, &s_arena, &decoded) != 0)
        return 0;

    Dc_memcpy(pixel, decoded.pixels, 3);
    return decoded.width == width && decoded.height == height;
}

static void testWrong(void)
{
    const char *light = TEST_TREE "graphics/light/light.grph";

    CHECK(testRun(0, 0, 0, 0, 0, 0) == VGOR_EXIT_WRONG, "no file, no picture");
    CHECK(testRun(light, 0, 0, 0, 0, 0) == VGOR_EXIT_WRONG, "no picture");
    CHECK(testRun(light, TEST_PICTURE, "third", 0, 0, 0) == VGOR_EXIT_WRONG, "a third name");
    CHECK(testRun(light, TEST_PICTURE, "--colour", "red", 0, 0) == VGOR_EXIT_WRONG, "an option of none");
    CHECK(testRun(light, TEST_PICTURE, "--size", 0, 0, 0) == VGOR_EXIT_WRONG, "an option without its value");
    CHECK(testRun(light, TEST_PICTURE, "--size", "0x10", 0, 0) == VGOR_EXIT_WRONG &&
              testRun(light, TEST_PICTURE, "--size", "2049x10", 0, 0) == VGOR_EXIT_WRONG &&
              testRun(light, TEST_PICTURE, "--size", "10", 0, 0) == VGOR_EXIT_WRONG,
          "a size of no pixels, past 2048 or of one number");
    CHECK(testRun(light, TEST_PICTURE, "--time", "-1", 0, 0) == VGOR_EXIT_WRONG, "a time before 0");
    CHECK(testRun(light, TEST_PICTURE, "--input", "state/on", 0, 0) == VGOR_EXIT_WRONG &&
              testRun(light, TEST_PICTURE, "--input", "c=xy:1", 0, 0) == VGOR_EXIT_WRONG,
          "an input of no value, a colour of one number");
    CHECK(testRun(light, TEST_PICTURE, "--symbol", "none-such", 0, 0) == VGOR_EXIT_WRONG, "a symbol not in the file");
    CHECK(testRun(TEST_TREE "graphics/light/none-such.grph", TEST_PICTURE, 0, 0, 0, 0) == VGOR_EXIT_WRONG,
          "a file that is not there");
    CHECK(testRun(light, "no-such-dir/x.png", 0, 0, 0, 0) == VGOR_EXIT_WRONG, "a picture that cannot be written");
}

static void testRefused(void)
{
    static const uint8_t junk[] = "RIFF\x04\0\0\0GRPH";

    CHECK(Pl_WriteFile("render-junk.grph", junk, sizeof(junk) - 1u, 0) == DC_OK, "a file the format refuses");
    CHECK(testRun("render-junk.grph", TEST_PICTURE, 0, 0, 0, 0) == VGOR_EXIT_REFUSED, "refused, exit 1");
    (void)Pl_FileRemove("render-junk.grph");
}

static void testDrawn(void)
{
    static const char text[] =
        "{\"grph\": 0, \"points\": {\"o\": [0, 0], \"p\": [10, 0]},"
        " \"styles\": {\"s\": {\"width\": 1, \"stroke\": 0}},"
        " \"paths\": {\"line\": {\"style\": \"s\", \"start\": \"o\", \"segments\": [[\"line\", \"p\"]]}},"
        " \"instances\": {\"far\": {\"file\": \"Not/a-name\", \"at\": \"o\"},"
        " \"gone\": {\"file\": \"light/none-such\", \"at\": \"p\"}}}";
    const char *argv[4];
    uint8_t pixel[3];

    CHECK(testRun(TEST_TREE "graphics/plan/ground.grph", TEST_PICTURE, "--size", "64x48", "--root", "nowhere") ==
              VGOR_EXIT_DONE,
          "a drawing whose files are in no root drawn without them");
    CHECK(testPicture(64, 48, pixel), "of the size asked");
    CHECK(pixel[0] == 0xf2 && pixel[1] == 0xf1 && pixel[2] == 0xed, "on the light page");

    CHECK(testRun(TEST_TREE "graphics/light/light.grph", TEST_PICTURE, "--input", "state/nothing=1", 0, 0) ==
              VGOR_EXIT_DONE,
          "an input that sets nothing said, the picture drawn");
    CHECK(testRun(TEST_TREE "graphics/light/light.grph", TEST_PICTURE, "--dark", "--size", "40x40", 0) ==
              VGOR_EXIT_DONE,
          "a picture written over the last");
    CHECK(testPicture(40, 40, pixel) && pixel[0] == 0x16 && pixel[1] == 0x17 && pixel[2] == 0x19,
          "on the dark page");

    CHECK(Pl_WriteFile("render-names.json", (const uint8_t *)text, sizeof(text) - 1u, 0) == DC_OK, "a text");
    argv[0] = "vgor";
    argv[1] = "compile";
    argv[2] = "render-names.json";
    argv[3] = "render-names.grph";
    CHECK(Vgor_Run(4, argv) == VGOR_EXIT_DONE, "compiled");
    CHECK(testRun("render-names.grph", TEST_PICTURE, "--size", "32x32", 0, 0) == VGOR_EXIT_DONE &&
              testPicture(32, 32, pixel),
          "an instance of no library name and one of a file not there said, the rest drawn");
    (void)Pl_FileRemove("render-names.json");
    (void)Pl_FileRemove("render-names.grph");
    (void)Pl_FileRemove(TEST_PICTURE);
}

int main(void)
{
    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    testWrong();
    testRefused();
    testDrawn();
    return Check_Finish("vgor.render");
}
