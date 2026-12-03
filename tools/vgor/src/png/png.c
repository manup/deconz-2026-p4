/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "png_inner.h"

#define PNG_SIGNATURE_LENGTH 8
#define PNG_IHDR_LENGTH 13
#define PNG_BIT_DEPTH 8
#define PNG_COLOUR_TYPE_RGB 2
#define PNG_COLOUR_TYPE_RGBA 6
#define PNG_CRC_TABLE_SIZE (PNG_CRC_TABLE_ENTRIES * (uint32_t)sizeof(uint32_t))

/* PNG's filter types, by the number each has in a scanline. */
typedef enum PngFilter
{
    PNG_FILTER_NONE,
    PNG_FILTER_SUB,
    PNG_FILTER_UP,
    PNG_FILTER_AVERAGE,
    PNG_FILTER_PAETH,
    PNG_FILTER_COUNT
} PngFilter;

static const uint8_t s_signature[PNG_SIGNATURE_LENGTH] = { 137, 'P', 'N', 'G', '\r', '\n', 26, '\n' };

static uint64_t pngRounded(uint64_t size)
{
    return (size + ARENA_ALIGN_MAX - 1) & ~(uint64_t)(ARENA_ALIGN_MAX - 1);
}

static uint32_t pngPixelLength(int hasAlpha)
{
    if (hasAlpha)
        return 4;

    return 3;
}

uint32_t Png_ArenaSize(uint32_t width, int hasAlpha)
{
    uint64_t rowLength = (uint64_t)width * pngPixelLength(hasAlpha);
    uint64_t size;

    if (width == 0 || width > PNG_SIDE_MAX)
        return 0;

    size = PNG_CRC_TABLE_SIZE + pngRounded(rowLength) + pngRounded(rowLength + 1) +
           pngRounded(PNG_IDAT_SIZE + PNG_CHUNK_OVERHEAD) + 2 * PNG_WINDOW_SIZE +
           PNG_HASH_SIZE * sizeof(uint16_t) + PNG_WINDOW_SIZE * sizeof(uint16_t);

    if (size > 0xFFFFFFFFu)
        return 0;

    return (uint32_t)size;
}

static void pngCarve(PngWriter *writer, uint8_t *memory)
{
    writer->crcTable = (uint32_t *)(void *)memory;
    memory += PNG_CRC_TABLE_SIZE;
    writer->previousRow = memory;
    memory += pngRounded(writer->rowLength);
    writer->filteredRow = memory;
    memory += pngRounded(writer->rowLength + 1);
    writer->idat = memory;
    memory += pngRounded(PNG_IDAT_SIZE + PNG_CHUNK_OVERHEAD);
    writer->deflate.window = memory;
    memory += 2 * PNG_WINDOW_SIZE;
    writer->deflate.head = (uint16_t *)(void *)memory;
    memory += PNG_HASH_SIZE * sizeof(uint16_t);
    writer->deflate.chain = (uint16_t *)(void *)memory;
}

static DcStatus pngHeader(PngWriter *writer, int hasAlpha)
{
    uint8_t out[PNG_SIGNATURE_LENGTH + PNG_IHDR_LENGTH + PNG_CHUNK_OVERHEAD];
    uint8_t ihdr[PNG_IHDR_LENGTH];

    PngChunk_PutUint32(ihdr, writer->width);
    PngChunk_PutUint32(ihdr + 4, writer->height);
    ihdr[8] = PNG_BIT_DEPTH;
    ihdr[9] = PNG_COLOUR_TYPE_RGB;

    if (hasAlpha)
        ihdr[9] = PNG_COLOUR_TYPE_RGBA;

    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    Dc_memcpy(out, s_signature, PNG_SIGNATURE_LENGTH);
    PngChunk_Put(writer->crcTable, out + PNG_SIGNATURE_LENGTH, "IHDR", ihdr, PNG_IHDR_LENGTH);
    return writer->sink(writer->context, out, sizeof(out));
}

DcStatus Png_Begin(PngWriter *writer, uint32_t width, uint32_t height, int hasAlpha, Arena *arena,
                   PngSink sink, void *context)
{
    uint32_t size = Png_ArenaSize(width, hasAlpha);
    uint8_t *memory;
    DcStatus status;

    Dc_memset(writer, 0, sizeof(*writer));

    if (size == 0 || height == 0 || height > PNG_SIDE_MAX || !sink)
        return DC_ERR_INVALID;

    memory = Arena_Alloc(arena, size, ARENA_ALIGN_MAX);

    if (!memory)
        return DC_ERR_NO_SPACE;

    writer->sink = sink;
    writer->context = context;
    writer->width = width;
    writer->height = height;
    writer->pixelLength = pngPixelLength(hasAlpha);
    writer->rowLength = width * writer->pixelLength;
    pngCarve(writer, memory);
    PngChunk_CrcTable(writer->crcTable);
    Dc_memset(writer->previousRow, 0, writer->rowLength);

    status = pngHeader(writer, hasAlpha);

    if (status == DC_OK)
        status = PngDeflate_Begin(writer);

    writer->isOpen = status == DC_OK;
    return status;
}

static uint8_t pngPaeth(int a, int b, int c)
{
    int estimate = a + b - c;
    int toA = estimate - a;
    int toB = estimate - b;
    int toC = estimate - c;

    if (toA < 0)
        toA = -toA;

    if (toB < 0)
        toB = -toB;

    if (toC < 0)
        toC = -toC;

    if (toA <= toB && toA <= toC)
        return (uint8_t)a;

    if (toB <= toC)
        return (uint8_t)b;

    return (uint8_t)c;
}

/* x filtered, a the octet a pixel to its left, b the one above it, c the one above a. */
static uint8_t pngFiltered(PngFilter filter, uint8_t x, uint8_t a, uint8_t b, uint8_t c)
{
    switch (filter)
    {
    case PNG_FILTER_SUB:
        return (uint8_t)(x - a);
    case PNG_FILTER_UP:
        return (uint8_t)(x - b);
    case PNG_FILTER_AVERAGE:
        return (uint8_t)(x - ((a + b) >> 1));
    case PNG_FILTER_PAETH:
        return (uint8_t)(x - pngPaeth(a, b, c));
    default:
        return x;
    }
}

/* A filtered octet's magnitude, taken as signed. */
static uint32_t pngWeight(uint8_t octet)
{
    if (octet < 128)
        return octet;

    return 256u - octet;
}

static PngFilter pngChooseFilter(const PngWriter *writer, const uint8_t *row)
{
    const uint8_t *above = writer->previousRow;
    uint32_t back = writer->pixelLength;
    uint64_t sums[PNG_FILTER_COUNT] = { 0 };
    PngFilter best = PNG_FILTER_NONE;
    uint8_t a = 0;
    uint8_t c = 0;
    uint32_t filter;
    uint32_t i;

    for (i = 0; i < writer->rowLength; i++)
    {
        if (i >= back)
        {
            a = row[i - back];
            c = above[i - back];
        }

        for (filter = 0; filter < PNG_FILTER_COUNT; filter++)
            sums[filter] += pngWeight(pngFiltered((PngFilter)filter, row[i], a, above[i], c));
    }

    for (filter = 1; filter < PNG_FILTER_COUNT; filter++)
    {
        if (sums[filter] < sums[best])
            best = (PngFilter)filter;
    }

    return best;
}

static void pngFilterRow(PngWriter *writer, const uint8_t *row, PngFilter filter)
{
    const uint8_t *above = writer->previousRow;
    uint8_t *out = writer->filteredRow;
    uint32_t back = writer->pixelLength;
    uint8_t a = 0;
    uint8_t c = 0;
    uint32_t i;

    out[0] = (uint8_t)filter;

    for (i = 0; i < writer->rowLength; i++)
    {
        if (i >= back)
        {
            a = row[i - back];
            c = above[i - back];
        }

        out[1 + i] = pngFiltered(filter, row[i], a, above[i], c);
    }
}

DcStatus Png_Row(PngWriter *writer, const uint8_t *row)
{
    DcStatus status;

    if (!writer->isOpen || writer->rowsGiven == writer->height)
        return DC_ERR_STATE;

    pngFilterRow(writer, row, pngChooseFilter(writer, row));
    status = PngDeflate_Write(writer, writer->filteredRow, writer->rowLength + 1);

    if (status != DC_OK)
    {
        writer->isOpen = 0;
        return status;
    }

    Dc_memcpy(writer->previousRow, row, writer->rowLength);
    writer->rowsGiven++;
    return DC_OK;
}

DcStatus Png_End(PngWriter *writer)
{
    uint8_t iend[PNG_CHUNK_OVERHEAD];
    DcStatus status;

    if (!writer->isOpen)
        return DC_ERR_STATE;

    writer->isOpen = 0;

    if (writer->rowsGiven != writer->height)
        return DC_ERR_INVALID;

    status = PngDeflate_End(writer);

    if (status == DC_OK)
        status = PngChunk_IdatFlush(writer);

    if (status != DC_OK)
        return status;

    PngChunk_Put(writer->crcTable, iend, "IEND", 0, 0);
    return writer->sink(writer->context, iend, sizeof(iend));
}
