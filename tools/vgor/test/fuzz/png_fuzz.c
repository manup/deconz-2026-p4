/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The PNG writer fed images of random sizes, RGB and RGBA, from a fixed seed: spans of
   noise, of one octet repeated, and of octets copied from near and far back; some rounds
   wide enough to slide the window. It holds: each image is written whole, takes from the
   arena just what Png_ArenaSize says, and reads back through the suites' own reader to the
   octets given; and over the rounds every length and distance code is written. */

#include "check.h"
#include "dc_mem.h"
#include "png.h"
#include "png_decode.h"

#define TEST_ROUNDS 600
#define TEST_WIDE_EVERY 25
#define TEST_IMAGE_MAX (4000u * 4u * 40u)
#define TEST_FILE_SIZE (2u * 1024u * 1024u)
#define TEST_WRITER_SIZE (512u * 1024u)
#define TEST_DECODER_SIZE (4u * 1024u * 1024u)
#define TEST_COPY_BACK_MAX 40000u

ARENA_STORAGE(s_writerStorage, TEST_WRITER_SIZE);
ARENA_STORAGE(s_decoderStorage, TEST_DECODER_SIZE);
static uint8_t s_image[TEST_IMAGE_MAX];
static uint8_t s_fileOctets[TEST_FILE_SIZE];
static Arena s_writerArena;
static Arena s_decoderArena;
static uint32_t s_seed = 20261203;
static uint32_t s_lengthCodes[PNG_DECODE_LENGTH_CODES];
static uint32_t s_distanceCodes[PNG_DECODE_DISTANCE_CODES];

static uint32_t testRandom(uint32_t below)
{
    s_seed = s_seed * 1103515245u + 12345u;
    return ((s_seed >> 8) & 0x00FFFFFFu) % below;
}

static void testImage(uint32_t length)
{
    uint32_t at = 0;
    uint32_t span;
    uint32_t kind;
    uint32_t back;
    uint8_t value;
    uint32_t i;

    while (at < length)
    {
        span = 1 + testRandom(300);
        kind = testRandom(3);
        back = 1 + testRandom(TEST_COPY_BACK_MAX);
        value = (uint8_t)testRandom(256);

        if (span > length - at)
            span = length - at;

        if (kind == 2 && back > at)
            kind = 0;

        for (i = 0; i < span; i++)
        {
            if (kind == 0)
                s_image[at + i] = (uint8_t)testRandom(256);
            else if (kind == 1)
                s_image[at + i] = value;
            else
                s_image[at + i] = s_image[at + i - back];
        }

        at += span;
    }
}

/* 0 when the round was written and read back as given, else what went wrong. */
static const char *testRound(uint32_t width, uint32_t height, int hasAlpha)
{
    PngDecodeFile file = { s_fileOctets, TEST_FILE_SIZE, 0 };
    uint32_t rowLength = width * 3;
    PngDecoded decoded;
    PngWriter writer;
    const char *fault;
    uint32_t y;
    uint32_t code;

    if (hasAlpha)
        rowLength = width * 4;

    testImage(rowLength * height);
    Arena_Reset(&s_writerArena);

    if (Png_Begin(&writer, width, height, hasAlpha, &s_writerArena, PngDecode_Gather, &file) != DC_OK)
        return "a writer not begun";

    for (y = 0; y < height; y++)
    {
        if (Png_Row(&writer, s_image + y * rowLength) != DC_OK)
            return "a row refused";
    }

    if (Png_End(&writer) != DC_OK)
        return "a writer not ended";

    if (s_writerArena.used != Png_ArenaSize(width, hasAlpha))
        return "memory other than Png_ArenaSize";

    Arena_Reset(&s_decoderArena);
    fault = PngDecode_Read(file.octets, file.length, &s_decoderArena, &decoded);

    if (fault)
        return fault;

    if (decoded.width != width || decoded.height != height || decoded.hasAlpha != hasAlpha)
        return "another size or colour type";

    if (Dc_memcmp(decoded.pixels, s_image, rowLength * height) != 0)
        return "other pixels";

    for (code = 0; code < PNG_DECODE_LENGTH_CODES; code++)
        s_lengthCodes[code] += decoded.lengthCodes[code];

    for (code = 0; code < PNG_DECODE_DISTANCE_CODES; code++)
        s_distanceCodes[code] += decoded.distanceCodes[code];

    return 0;
}

static int testEveryCode(const uint32_t *counts, uint32_t count)
{
    uint32_t code;

    for (code = 0; code < count; code++)
    {
        if (counts[code] == 0)
            return 0;
    }

    return 1;
}

int main(void)
{
    const char *fault = 0;
    uint32_t round;
    uint32_t widthMax;

    Arena_Init(&s_writerArena, s_writerStorage, TEST_WRITER_SIZE);
    Arena_Init(&s_decoderArena, s_decoderStorage, TEST_DECODER_SIZE);

    for (round = 0; round < TEST_ROUNDS && !fault; round++)
    {
        widthMax = 200;

        if (round % TEST_WIDE_EVERY == 0)
            widthMax = 4000;

        fault = testRound(1 + testRandom(widthMax), 1 + testRandom(40), (int)testRandom(2));
    }

    if (fault)
        CHECK(0, fault);

    CHECK(!fault, "every round written and read back as given");
    CHECK(testEveryCode(s_lengthCodes, PNG_DECODE_LENGTH_CODES), "every length code written");
    CHECK(testEveryCode(s_distanceCodes, PNG_DECODE_DISTANCE_CODES), "every distance code written");
    return Check_Finish("vgor.png_fuzz");
}
