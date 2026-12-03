/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* vgor render against the browser's pictures: each case Chrome painted, the library's
   files at inputs and times and the feature sheet in both themes, rendered by the program
   as asked on its command line, close to Chrome's picture. Close, not the same: the two
   anti-alias apart, and macOS draws its glyphs a little heavier. A pixel is as far from
   Chrome's as its farthest channel; the mean of that, and the share of pixels more than a
   quarter apart, are held under their limits. */

#include "check.h"
#include "dc_mem.h"
#include "pl.h"
#include "png_decode.h"
#include "u_sstream_ex.h"
#include "vgor.h"

#define TEST_ARENA_SIZE (32u * 1024u * 1024u)
#define TEST_FILE_MAX (4u * 1024u * 1024u)
#define TEST_INDEX_MAX (64u * 1024u)
#define TEST_ARGS_MAX 48
#define TEST_TEXT_MAX 4096
#define TEST_MEAN_MAX 3.0           /* of 255, a pixel's distance on average */
#define TEST_FAR 64                 /* a distance a pixel is far at, a quarter of the range */
#define TEST_FAR_SHARE_MAX 0.015    /* of the pixels, the most that may be far */
#define TEST_CASES_MIN 50u
#define TEST_PICTURES "tools/vgor/test/data/pictures/"

ARENA_STORAGE(s_storage, TEST_ARENA_SIZE);
static Arena s_arena;
static char s_index[TEST_INDEX_MAX];
static uint8_t s_chrome[TEST_FILE_MAX];
static uint8_t s_vgor[TEST_FILE_MAX];
static char s_message[512];
static uint32_t s_cases;

/* A field of a tab separated line, the line advanced past it. */
static DcStr testField(DcStr *line)
{
    uint32_t i = 0;
    DcStr field;

    while (i < line->length && line->text[i] != '\t')
        i++;

    field = DcStr_Make(line->text, i);

    if (i < line->length)
        i++;

    *line = DcStr_Make(line->text + i, line->length - i);
    return field;
}

/* A text of the case kept for the command line, terminated, in room from *used. */
static const char *testKeep(char *room, uint32_t *used, const char *before, DcStr text)
{
    U_SStream ss;
    char *at = room + *used;

    U_sstream_init(&ss, at, TEST_TEXT_MAX - *used);
    U_sstream_put_str(&ss, before);
    U_sstream_put_strn(&ss, text.text, text.length);
    *used += ss.pos + 1u;
    return at;
}

static void testArg(const char **argv, int *argc, const char *arg)
{
    if (*argc < TEST_ARGS_MAX)
    {
        argv[*argc] = arg;
        *argc += 1;
    }
}

/* How far vgor's picture is from Chrome's: the mean distance and the share of far pixels. */
static int testDistance(const PngDecoded *chrome, const PngDecoded *vgor, double *mean, double *farShare)
{
    uint32_t chromeStep = 3u + (uint32_t)chrome->hasAlpha;
    uint32_t vgorStep = 3u + (uint32_t)vgor->hasAlpha;
    uint32_t pixels = chrome->width * chrome->height;
    uint32_t far = 0;
    uint32_t total = 0;
    uint32_t p;
    uint32_t c;
    int d;
    int most;

    if (chrome->width != vgor->width || chrome->height != vgor->height)
        return 0;

    for (p = 0; p < pixels; p++)
    {
        most = 0;

        for (c = 0; c < 3; c++)
        {
            d = (int)chrome->pixels[p * chromeStep + c] - (int)vgor->pixels[p * vgorStep + c];

            if (d < 0)
                d = -d;

            if (d > most)
                most = d;
        }

        total += (uint32_t)most;

        if (most > TEST_FAR)
            far++;
    }

    *mean = (double)total / pixels;
    *farShare = (double)far / pixels;
    return 1;
}

static void testCase(DcStr line)
{
    char text[TEST_TEXT_MAX];
    const char *argv[TEST_ARGS_MAX];
    char path[PL_PATH_MAX];
    DcStr name = testField(&line);
    DcStr file = testField(&line);
    DcStr size = testField(&line);
    DcStr time = testField(&line);
    DcStr theme = testField(&line);
    DcStr inputs = testField(&line);
    PngDecoded chrome;
    PngDecoded vgor;
    const char *fault;
    uint32_t used = 0;
    uint32_t chromeLength = 0;
    uint32_t vgorLength = 0;
    uint32_t from = 0;
    uint32_t i;
    double mean = 0.0;
    double farShare = 0.0;
    int argc = 0;
    int near;
    U_SStream ss;

    testArg(argv, &argc, "vgor");
    testArg(argv, &argc, "render");
    testArg(argv, &argc, testKeep(text, &used, VGOR_TREE_ROOT "/", file));
    testArg(argv, &argc, testKeep(text, &used, "pictures-", name));
    testArg(argv, &argc, "--size");
    testArg(argv, &argc, testKeep(text, &used, "", size));
    testArg(argv, &argc, "--time");
    testArg(argv, &argc, testKeep(text, &used, "", time));
    testArg(argv, &argc, "--root");
    testArg(argv, &argc, VGOR_TREE_ROOT "/graphics");

    if (DcStr_EqualText(theme, "dark"))
        testArg(argv, &argc, "--dark");

    for (i = 0; i <= inputs.length && !DcStr_EqualText(inputs, "-") ; i++)
    {
        if (i < inputs.length && inputs.text[i] != ' ')
            continue;

        testArg(argv, &argc, "--input");
        testArg(argv, &argc, testKeep(text, &used, "", DcStr_Make(inputs.text + from, i - from)));
        from = i + 1u;
    }

    CHECK(used <= TEST_TEXT_MAX, "the command line kept");
    CHECK(Vgor_Run(argc, argv) == VGOR_EXIT_DONE, argv[2]);
    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_str(&ss, TEST_PICTURES);
    U_sstream_put_strn(&ss, name.text, name.length);
    U_sstream_put_str(&ss, ".png");
    CHECK(Check_ReadFile(path, s_chrome, TEST_FILE_MAX, &chromeLength) &&
              Pl_ReadFile(argv[3], s_vgor, TEST_FILE_MAX, &vgorLength) == DC_OK,
          path);

    Arena_Reset(&s_arena);
    fault = PngDecode_Read(s_chrome, chromeLength, &s_arena, &chrome);
    CHECK(!fault, path);

    if (!fault)
    {
        fault = PngDecode_Read(s_vgor, vgorLength, &s_arena, &vgor);
        CHECK(!fault, argv[3]);
    }

    near = !fault && testDistance(&chrome, &vgor, &mean, &farShare) && mean <= TEST_MEAN_MAX &&
           farShare <= TEST_FAR_SHARE_MAX;
    U_sstream_init(&ss, s_message, sizeof(s_message));
    U_sstream_put_strn(&ss, name.text, name.length);
    U_sstream_put_str(&ss, ": vgor's picture far from Chrome's, mean ");
    U_sstream_put_double(&ss, mean, 3);
    U_sstream_put_str(&ss, ", far ");
    U_sstream_put_double(&ss, farShare * 100.0, 3);
    U_sstream_put_str(&ss, " %");
    CHECK(near, s_message);
    (void)Pl_FileRemove(argv[3]);
    s_cases++;
}

int main(void)
{
    uint32_t length = 0;
    uint32_t from = 0;
    uint32_t i;
    DcStr line;

    CHECK(Arena_Init(&s_arena, s_storage, TEST_ARENA_SIZE) == DC_OK, "the arena");
    CHECK(Check_ReadFile(TEST_PICTURES "pictures.txt", (uint8_t *)s_index, TEST_INDEX_MAX, &length),
          "the pictures' index read");

    for (i = 0; i < length; i++)
    {
        if (s_index[i] != '\n')
            continue;

        line = DcStr_Make(s_index + from, i - from);
        from = i + 1u;

        if (line.length > 0 && line.text[0] != '#')
            testCase(line);
    }

    CHECK(s_cases >= TEST_CASES_MIN, "every picture compared");
    return Check_Finish("vgor.pictures");
}
