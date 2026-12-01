/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/graphics/graphics_check: the library's files good, fed whole and an octet at a
   time, their SHA-1 the same either way; and each fault the web app's checkStructure
   refuses refused here too, of a file made in the suite. */

#include <string.h>
#include "harness.h"
#include "graphics_check.h"
#include "pl.h"

#define TEST_FILE_MAX (64u * 1024)

static uint8_t s_file[TEST_FILE_MAX];
static uint32_t s_length;

static GraphicsCheckVerdict testVerdict(const uint8_t *data, uint32_t length, uint32_t piece, uint8_t *digest)
{
    GraphicsCheck check;
    uint32_t at = 0;
    uint32_t n;

    GraphicsCheck_Init(&check);
    while (at < length)
    {
        n = length - at;
        if (n > piece)
            n = piece;
        (void)GraphicsCheck_Feed(&check, data + at, n);
        at += n;
    }
    return GraphicsCheck_Finish(&check, digest);
}

/* each .grph of the library's two levels: good whole and an octet at a time */
static void testLibrary(const char *root)
{
    char kind[256];
    char name[256];
    char dir[PL_PATH_MAX];
    char path[PL_PATH_MAX];
    uint8_t whole[DC_SHA1_SIZE];
    uint8_t octets[DC_SHA1_SIZE];
    PlDir kinds;
    PlDir files;
    int isDirectory = 0;
    uint32_t count = 0;
    int isGood = 1;

    CHECK(Pl_DirOpen(&kinds, root) == DC_OK, "the library is there");
    while (Pl_DirNext(&kinds, kind, sizeof(kind), &isDirectory) == DC_OK)
    {
        if (!isDirectory || Pl_PathJoin(dir, sizeof(dir), root, kind) != DC_OK || Pl_DirOpen(&files, dir) != DC_OK)
            continue;

        while (Pl_DirNext(&files, name, sizeof(name), &isDirectory) == DC_OK)
        {
            uint32_t n = (uint32_t)strlen(name);

            if (n < 5 || strcmp(name + n - 5, ".grph") != 0 || Pl_PathJoin(path, sizeof(path), dir, name) != DC_OK ||
                Pl_ReadFile(path, s_file, sizeof(s_file), &s_length) != DC_OK)
                continue;

            count++;
            if (testVerdict(s_file, s_length, s_length, whole) != GRAPHICS_CHECK_GOOD ||
                testVerdict(s_file, s_length, 1, octets) != GRAPHICS_CHECK_GOOD || memcmp(whole, octets, sizeof(whole)) != 0)
            {
                isGood = 0;
                CHECK(0, path);
            }
        }
        Pl_DirClose(&files);
    }
    Pl_DirClose(&kinds);

    CHECK(count >= 13 && isGood, "every file of the library good, whole and an octet at a time, its SHA-1 the same");
}

static void put32(uint8_t *at, uint32_t v)
{
    at[0] = (uint8_t)v;
    at[1] = (uint8_t)(v >> 8);
    at[2] = (uint8_t)(v >> 16);
    at[3] = (uint8_t)(v >> 24);
}

static uint32_t chunk(uint8_t *at, const char *tag, const uint8_t *body, uint32_t length)
{
    memcpy(at, tag, 4);
    put32(at + 4, length);
    memcpy(at + 8, body, length);
    if (length & 1u)
        at[8 + length] = 0;
    return 8 + length + (length & 1u);
}

/* RIFF, HEAD, STRS of two texts, PNTS of one point, a chunk no one knows of 3 octets */
static uint32_t testMake(uint8_t *out)
{
    static const uint8_t head[4] = {0, 0, 0, 0};
    static const uint8_t strs[] = {2, 0, 0, 0, 3, 0, 'd', 'o', 'g', 0, 0};
    uint8_t pnts[8 + 16];
    uint32_t at = 12;

    memset(pnts, 0, sizeof(pnts));
    put32(pnts, 1);
    put32(pnts + 4, 16);
    at += chunk(out + at, "HEAD", head, sizeof(head));
    at += chunk(out + at, "STRS", strs, sizeof(strs));
    at += chunk(out + at, "PNTS", pnts, sizeof(pnts));
    at += chunk(out + at, "XTRA", (const uint8_t *)"abc", 3);
    memcpy(out, "RIFF", 4);
    put32(out + 4, at - 8);
    memcpy(out + 8, "GRPH", 4);
    return at;
}

static GraphicsCheckVerdict testAt(const uint8_t *data, uint32_t length)
{
    uint8_t digest[DC_SHA1_SIZE];
    return testVerdict(data, length, 7, digest);
}

static void testFaults(void)
{
    uint8_t file[256];
    uint8_t bad[256];
    uint32_t n = testMake(file);
    uint32_t pnts = 12 + 12 + 20;          /* past the RIFF's 12, HEAD's 12 and STRS's 8 + 11 + its pad */

    CHECK(testAt(file, n) == GRAPHICS_CHECK_GOOD, "a made file of HEAD, STRS, PNTS and a chunk no one knows, odd, padded");

    memcpy(bad, file, n);
    bad[8] = 'X';
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_NOT_GRPH, "a form not GRPH");
    CHECK(testAt(file, 11) == GRAPHICS_CHECK_NOT_GRPH, "shorter than a RIFF's head");
    CHECK(testAt(file, n - 2) == GRAPHICS_CHECK_SIZE, "cut short");

    memcpy(bad, file, n);
    bad[n] = 0;
    bad[n + 1] = 0;
    CHECK(testAt(bad, n + 2) == GRAPHICS_CHECK_SIZE, "octets past the RIFF's size");

    memcpy(bad, file, n);
    put32(bad + 4, n - 8 + 2);
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_SIZE, "the RIFF's size longer than the file");

    memcpy(bad, file, n);
    bad[20] = 1;
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_HEAD, "a version not known");

    memcpy(bad, file, n);
    memcpy(bad + 12, "XXXX", 4);
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_HEAD, "HEAD not first");

    memcpy(bad, file, n);
    memcpy(bad + pnts, "STRS", 4);
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_TWICE, "a chunk twice");

    memcpy(bad, file, n);
    put32(bad + pnts + 8, 2);
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_RECORDS, "a count not its size");
    memcpy(bad, file, n);
    put32(bad + pnts + 12, 12);
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_RECORDS, "a record shorter than this version's");

    memcpy(bad, file, n);
    put32(bad + 32, 3);
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_TEXTS, "STRS saying more texts than it holds");
    memcpy(bad, file, n);
    put32(bad + 32, 1);
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_TEXTS, "STRS saying fewer: octets left in it");
    memcpy(bad, file, n);
    bad[36] = 9;
    CHECK(testAt(bad, n) == GRAPHICS_CHECK_TEXTS, "a text longer than its STRS");
}

int main(int argc, char **argv)
{
    CHECK(argc == 2, "the library's directory named");
    if (argc == 2)
        testLibrary(argv[1]);
    testFaults();
    return Harness_Finish("graphics_check");
}
