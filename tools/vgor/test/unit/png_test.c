/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The PNG writer: images of every shape decoded by the suites' own reader to the pixels
   given, a flat one compressed far below its size, the same memory for 10 rows as for
   5000, and every refusal: a side out of range, an arena too small, a row too many or
   missing, and a sink's failure, after which the writer stays closed. */

#include "check.h"
#include "dc_mem.h"
#include "png.h"
#include "png_decode.h"

#define TEST_FILE_SIZE (2u * 1024u * 1024u)
#define TEST_WRITER_SIZE (1024u * 1024u)
#define TEST_DECODER_SIZE (8u * 1024u * 1024u)
#define TEST_ROW_MAX (20000u * 4u)

typedef enum TestPicture
{
    TEST_GRADIENT,
    TEST_NOISE,
    TEST_FLAT,
    TEST_ALPHA,
    TEST_TILES                  /* noise repeated, so that matches reach far back */
} TestPicture;

typedef struct TestImage
{
    const char *what;
    uint32_t width;
    uint32_t height;
    int hasAlpha;
    TestPicture picture;
} TestImage;

/* A sink that counts its calls and fails the one numbered failAt, 0 for none. */
typedef struct TestSink
{
    uint32_t calls;
    uint32_t failAt;
    uint32_t length;
} TestSink;

ARENA_STORAGE(s_writerStorage, TEST_WRITER_SIZE);
ARENA_STORAGE(s_decoderStorage, TEST_DECODER_SIZE);
static uint8_t s_fileOctets[TEST_FILE_SIZE];
static uint8_t s_row[TEST_ROW_MAX];
static Arena s_writerArena;
static Arena s_decoderArena;
static PngDecodeFile s_file;

static uint32_t testMix(uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7FEB352Du;
    value ^= value >> 15;
    value *= 0x846CA68Bu;
    value ^= value >> 16;
    return value;
}

static uint8_t testOctet(TestPicture picture, uint32_t x, uint32_t y, uint32_t channel)
{
    switch (picture)
    {
    case TEST_GRADIENT:
        return (uint8_t)(x * (channel + 1) + y * (3 - channel));
    case TEST_NOISE:
        return (uint8_t)testMix(x * 0x10001u + y * 0x9E3779B9u + channel * 0x85EBCA6Bu);
    case TEST_FLAT:
        return (uint8_t)(0x40u + channel * 0x30u);
    case TEST_ALPHA:
        if (channel == 3)
            return (uint8_t)(x * 5 + y * 3);

        return (uint8_t)(0x20u + channel * 0x50u + y);
    default:
        return (uint8_t)testMix((x % 97u) * 0x10001u + (y % 5u) * 0x9E3779B9u + channel * 0x85EBCA6Bu);
    }
}

static void testFillRow(const TestImage *image, uint32_t y)
{
    uint32_t channels = 3;
    uint32_t x;
    uint32_t channel;

    if (image->hasAlpha)
        channels = 4;

    for (x = 0; x < image->width; x++)
    {
        for (channel = 0; channel < channels; channel++)
            s_row[x * channels + channel] = testOctet(image->picture, x, y, channel);
    }
}

static int testWrite(const TestImage *image, Arena *arena)
{
    PngWriter writer;
    uint32_t y;

    Arena_Reset(arena);
    s_file.length = 0;

    if (Png_Begin(&writer, image->width, image->height, image->hasAlpha, arena, PngDecode_Gather, &s_file) != DC_OK)
        return 0;

    for (y = 0; y < image->height; y++)
    {
        testFillRow(image, y);

        if (Png_Row(&writer, s_row) != DC_OK)
            return 0;
    }

    return Png_End(&writer) == DC_OK && arena->used == Png_ArenaSize(image->width, image->hasAlpha);
}

/* The image written with memory from arena, read back and held to the pixels given, in
   IDAT chunks all full but the last. */
static int testRoundTripIn(const TestImage *image, Arena *arena, PngDecoded *decoded)
{
    uint32_t rowLength = image->width * 3;
    const char *fault;
    uint32_t y;

    if (image->hasAlpha)
        rowLength = image->width * 4;

    if (!testWrite(image, arena))
    {
        CHECK(0, image->what);
        return 0;
    }

    Arena_Reset(&s_decoderArena);
    fault = PngDecode_Read(s_file.octets, s_file.length, &s_decoderArena, decoded);

    if (fault)
    {
        CHECK(0, image->what);
        CHECK(0, fault);
        return 0;
    }

    CHECK(decoded->width == image->width && decoded->height == image->height, image->what);
    CHECK(decoded->hasAlpha == image->hasAlpha, image->what);
    CHECK(decoded->idatLongest <= PNG_IDAT_SIZE, image->what);
    CHECK(decoded->idatLength == (decoded->idatCount - 1) * PNG_IDAT_SIZE + decoded->idatLast, image->what);

    for (y = 0; y < image->height; y++)
    {
        testFillRow(image, y);

        if (Dc_memcmp(decoded->pixels + y * rowLength, s_row, rowLength) != 0)
        {
            CHECK(0, image->what);
            return 0;
        }
    }

    return 1;
}

static int testRoundTrip(const TestImage *image, PngDecoded *decoded)
{
    return testRoundTripIn(image, &s_writerArena, decoded);
}

static void testImages(void)
{
    static const TestImage images[] =
    {
        { "a 1x1 RGB", 1, 1, 0, TEST_NOISE },
        { "a 1x1 RGBA", 1, 1, 1, TEST_NOISE },
        { "an odd width of 3", 3, 5, 0, TEST_GRADIENT },
        { "an odd width of 7, RGBA", 7, 3, 1, TEST_NOISE },
        { "an odd width of 13", 13, 11, 0, TEST_NOISE },
        { "one row of 17", 17, 1, 1, TEST_GRADIENT },
        { "a 300x200 gradient", 300, 200, 0, TEST_GRADIENT },
        { "noise", 64, 48, 0, TEST_NOISE },
        { "noise with alpha", 61, 47, 1, TEST_NOISE },
        { "one flat colour", 300, 200, 0, TEST_FLAT },
        { "alpha that varies", 50, 40, 1, TEST_ALPHA },
        { "a column of one pixel", 1, 3000, 0, TEST_GRADIENT },
        { "a tall narrow one", 3, 2000, 1, TEST_NOISE },
        { "tiles that repeat far back", 1000, 40, 0, TEST_TILES }
    };
    uint32_t filters[PNG_DECODE_FILTER_TYPES] = { 0 };
    PngDecoded decoded;
    uint32_t i;
    uint32_t filter;
    int isRead = 1;

    for (i = 0; i < sizeof(images) / sizeof(images[0]); i++)
    {
        if (!testRoundTrip(&images[i], &decoded))
            isRead = 0;

        for (filter = 0; filter < PNG_DECODE_FILTER_TYPES; filter++)
            filters[filter] += decoded.filters[filter];
    }

    CHECK(isRead, "every image read back as given");
    CHECK(filters[0] > 0 && filters[1] > 0 && filters[2] > 0, "rows filtered by None, Sub and Up");
    CHECK(filters[3] > 0 && filters[4] > 0, "and by Average and Paeth");
}

static void testWide(void)
{
    static const TestImage wide = { "rows longer than the window", 20000, 6, 1, TEST_NOISE };
    PngDecoded decoded;

    CHECK(testRoundTrip(&wide, &decoded), "a row longer than two windows read back");
    CHECK(decoded.idatCount > 1, "in more than one IDAT");
    CHECK(s_file.length > 2 * PNG_IDAT_SIZE, "rows that cross IDAT chunks");
}

static void testCompression(void)
{
    static const TestImage flat = { "flat", 300, 200, 0, TEST_FLAT };
    static const TestImage noise = { "noise", 300, 200, 0, TEST_NOISE };
    uint32_t raw = 200 * (300 * 3 + 1);
    PngDecoded decoded;

    CHECK(testRoundTrip(&flat, &decoded), "a flat image read back");
    CHECK(decoded.idatLength < raw / 50, "a flat image compressed below a fiftieth");
    CHECK(testRoundTrip(&noise, &decoded), "noise read back");
    CHECK(decoded.idatLength <= raw / 8 * 9 + 16, "noise grown by no more than a ninth bit");
}

static DcStatus testCountingSink(void *context, const uint8_t *octets, uint32_t length)
{
    TestSink *sink = context;

    (void)octets;
    sink->calls++;
    sink->length += length;

    if (sink->calls == sink->failAt)
        return DC_ERR_IO;

    return DC_OK;
}

static void testMemory(void)
{
    static const TestImage shortImage = { "10 rows in an arena of just the size", 64, 10, 0, TEST_NOISE };
    static const TestImage tallImage = { "5000 rows in the same", 64, 5000, 0, TEST_NOISE };
    PngDecoded decoded;
    Arena arena;

    CHECK(Arena_Init(&arena, s_writerStorage, Png_ArenaSize(64, 0)) == DC_OK, "an arena of just the size");
    CHECK(testRoundTripIn(&shortImage, &arena, &decoded), "10 rows written in it");
    CHECK(testRoundTripIn(&tallImage, &arena, &decoded), "and 5000, the window slid many times");
    CHECK(Png_ArenaSize(2048, 1) < 300u * 1024u, "a picture 2048 wide in less than 300 KiB");
}

static void testRefusals(void)
{
    TestSink sink = { 0, 0, 0 };
    PngWriter writer;
    Arena small;

    Arena_Reset(&s_writerArena);
    CHECK(Png_Begin(&writer, 0, 1, 0, &s_writerArena, testCountingSink, &sink) == DC_ERR_INVALID, "no width");
    CHECK(Png_Begin(&writer, 1, 0, 0, &s_writerArena, testCountingSink, &sink) == DC_ERR_INVALID, "no height");
    CHECK(Png_Begin(&writer, PNG_SIDE_MAX + 1, 1, 0, &s_writerArena, testCountingSink, &sink) == DC_ERR_INVALID,
          "a width past PNG's");
    CHECK(Png_Begin(&writer, 1, PNG_SIDE_MAX + 1, 0, &s_writerArena, testCountingSink, &sink) == DC_ERR_INVALID,
          "a height past PNG's");
    CHECK(Png_Begin(&writer, PNG_SIDE_MAX, 1, 1, &s_writerArena, testCountingSink, &sink) == DC_ERR_INVALID,
          "a row whose memory overflows");
    CHECK(Png_ArenaSize(0x40000000u, 0) == 0, "nor that of a row of 3 GiB");
    CHECK(Png_Begin(&writer, 1, 1, 0, &s_writerArena, 0, &sink) == DC_ERR_INVALID, "no sink");
    CHECK(sink.calls == 0 && s_writerArena.used == 0, "none of them wrote or took memory");

    CHECK(Arena_Init(&small, s_writerStorage, Png_ArenaSize(64, 1) - 1) == DC_OK, "an arena an octet short");
    CHECK(Png_Begin(&writer, 64, 1, 1, &small, testCountingSink, &sink) == DC_ERR_NO_SPACE, "is refused");
    CHECK(sink.calls == 0, "before anything is written");
}

static void testRows(void)
{
    TestSink sink = { 0, 0, 0 };
    PngWriter writer;

    Arena_Reset(&s_writerArena);
    Dc_memset(s_row, 0x55, 8 * 3);
    CHECK(Png_Begin(&writer, 8, 2, 0, &s_writerArena, testCountingSink, &sink) == DC_OK, "a writer of two rows");
    CHECK(Png_Row(&writer, s_row) == DC_OK && Png_Row(&writer, s_row) == DC_OK, "takes two");
    CHECK(Png_Row(&writer, s_row) == DC_ERR_STATE, "but not a third");
    CHECK(Png_End(&writer) == DC_OK, "and ends");
    CHECK(Png_End(&writer) == DC_ERR_STATE, "once");
    CHECK(Png_Row(&writer, s_row) == DC_ERR_STATE, "and takes no row after");

    Arena_Reset(&s_writerArena);
    CHECK(Png_Begin(&writer, 8, 2, 0, &s_writerArena, testCountingSink, &sink) == DC_OK, "another");
    CHECK(Png_Row(&writer, s_row) == DC_OK, "given one row");
    CHECK(Png_End(&writer) == DC_ERR_INVALID, "is not ended with a row missing");
    CHECK(Png_Row(&writer, s_row) == DC_ERR_STATE, "and is closed");
}

/* A writer whose sink fails at its call failAt: that failure returned, and nothing more
   sent to the sink. */
static void testSinkFails(uint32_t width, uint32_t failAt, const char *what)
{
    TestSink sink = { 0, 0, 0 };
    TestImage image;
    PngWriter writer;
    DcStatus status;
    uint32_t calls;
    uint32_t y;

    image.what = what;
    image.width = width;
    image.height = 3;
    image.hasAlpha = 1;
    image.picture = TEST_NOISE;
    sink.failAt = failAt;
    Arena_Reset(&s_writerArena);
    status = Png_Begin(&writer, image.width, image.height, image.hasAlpha, &s_writerArena, testCountingSink, &sink);

    for (y = 0; y < image.height && status == DC_OK; y++)
    {
        testFillRow(&image, y);
        status = Png_Row(&writer, s_row);
    }

    if (status == DC_OK)
        status = Png_End(&writer);

    calls = sink.calls;
    CHECK(status == DC_ERR_IO, what);
    CHECK(calls == failAt, what);
    CHECK(Png_Row(&writer, s_row) == DC_ERR_STATE && Png_End(&writer) == DC_ERR_STATE, what);
    CHECK(sink.calls == calls, what);
}

static void testSinks(void)
{
    testSinkFails(4, 1, "a sink failed on the header");
    testSinkFails(20000, 2, "a sink failed on an IDAT of a row");
    testSinkFails(4, 2, "a sink failed on the last IDAT");
    testSinkFails(4, 3, "a sink failed on IEND");
}

int main(void)
{
    Arena_Init(&s_writerArena, s_writerStorage, TEST_WRITER_SIZE);
    Arena_Init(&s_decoderArena, s_decoderStorage, TEST_DECODER_SIZE);
    s_file.octets = s_fileOctets;
    s_file.cap = TEST_FILE_SIZE;

    testImages();
    testWide();
    testCompression();
    testMemory();
    testRefusals();
    testRows();
    testSinks();
    return Check_Finish("vgor.png");
}
