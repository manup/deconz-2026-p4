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

#define PNG_MATCH_MIN 3
#define PNG_MATCH_MAX 258
#define PNG_DISTANCE_MAX (PNG_WINDOW_SIZE - 1)
#define PNG_CHAIN_MAX 64            /* candidates tried for a match, so that a run stays fast */
#define PNG_HASH_BITS 15
#define PNG_ADLER_MODULUS 65521u
#define PNG_ADLER_RUN 5552u         /* octets summed before adlerB could overflow */
#define PNG_ZLIB_CMF 0x78u          /* deflate with a 32 KiB window */
#define PNG_BTYPE_FIXED 1u
#define PNG_END_OF_BLOCK 256u
#define PNG_LENGTH_CODES 29
#define PNG_DISTANCE_CODES 30

/* RFC 1951 3.2.5: the first length and distance of each code, and its extra bits. */
static const uint16_t s_lengthBase[PNG_LENGTH_CODES] =
{
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
    35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};

static const uint8_t s_lengthExtra[PNG_LENGTH_CODES] =
{
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
    3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
};

static const uint16_t s_distanceBase[PNG_DISTANCE_CODES] =
{
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
    257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};

static const uint8_t s_distanceExtra[PNG_DISTANCE_CODES] =
{
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
    7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
};

static DcStatus pngDeflateBits(PngWriter *writer, uint32_t value, uint32_t count)
{
    PngDeflate *deflate = &writer->deflate;
    DcStatus status;

    deflate->bits |= value << deflate->bitCount;
    deflate->bitCount += count;

    while (deflate->bitCount >= 8)
    {
        status = PngChunk_IdatOctet(writer, (uint8_t)deflate->bits);

        if (status != DC_OK)
            return status;

        deflate->bits >>= 8;
        deflate->bitCount -= 8;
    }

    return DC_OK;
}

/* A Huffman code goes most significant bit first, the reverse of every other field. */
static DcStatus pngDeflateCode(PngWriter *writer, uint32_t code, uint32_t length)
{
    uint32_t reversed = 0;
    uint32_t i;

    for (i = 0; i < length; i++)
        reversed |= ((code >> i) & 1u) << (length - 1 - i);

    return pngDeflateBits(writer, reversed, length);
}

/* RFC 1951 3.2.6: a literal or length symbol in the fixed code. */
static DcStatus pngDeflateSymbol(PngWriter *writer, uint32_t symbol)
{
    if (symbol < 144)
        return pngDeflateCode(writer, 0x30u + symbol, 8);

    if (symbol < 256)
        return pngDeflateCode(writer, 0x190u + symbol - 144, 9);

    if (symbol < 280)
        return pngDeflateCode(writer, symbol - 256, 7);

    return pngDeflateCode(writer, 0xC0u + symbol - 280, 8);
}

static DcStatus pngDeflateMatch(PngWriter *writer, uint32_t length, uint32_t distance)
{
    uint32_t code = 0;
    DcStatus status;

    while (code + 1 < PNG_LENGTH_CODES && length >= s_lengthBase[code + 1])
        code++;

    status = pngDeflateSymbol(writer, 257 + code);

    if (status == DC_OK)
        status = pngDeflateBits(writer, length - s_lengthBase[code], s_lengthExtra[code]);

    if (status != DC_OK)
        return status;

    code = 0;

    while (code + 1 < PNG_DISTANCE_CODES && distance >= s_distanceBase[code + 1])
        code++;

    status = pngDeflateCode(writer, code, 5);

    if (status == DC_OK)
        status = pngDeflateBits(writer, distance - s_distanceBase[code], s_distanceExtra[code]);

    return status;
}

static void pngDeflateAdler(PngDeflate *deflate, const uint8_t *data, uint32_t length)
{
    uint32_t run;
    uint32_t i;

    while (length > 0)
    {
        run = length;

        if (run > PNG_ADLER_RUN)
            run = PNG_ADLER_RUN;

        for (i = 0; i < run; i++)
        {
            deflate->adlerA += data[i];
            deflate->adlerB += deflate->adlerA;
        }

        deflate->adlerA %= PNG_ADLER_MODULUS;
        deflate->adlerB %= PNG_ADLER_MODULUS;
        data += run;
        length -= run;
    }
}

static uint32_t pngDeflateHash(const uint8_t *octets)
{
    uint32_t key = ((uint32_t)octets[0] << 16) | ((uint32_t)octets[1] << 8) | octets[2];

    return (key * 2654435761u) >> (32 - PNG_HASH_BITS);
}

/* Position 0 is never a candidate: 0 marks an empty head or the end of a chain. */
static void pngDeflateInsert(PngDeflate *deflate, uint32_t position, uint32_t hash)
{
    deflate->chain[position & (PNG_WINDOW_SIZE - 1)] = deflate->head[hash];
    deflate->head[hash] = (uint16_t)position;
}

/* The longest earlier run that the octets at the position repeat, at most limit long. */
static uint32_t pngDeflateLongest(const PngDeflate *deflate, uint32_t hash, uint32_t limit, uint32_t *distance)
{
    const uint8_t *here = deflate->window + deflate->position;
    uint32_t candidate = deflate->head[hash];
    uint32_t tries = PNG_CHAIN_MAX;
    uint32_t best = 0;
    uint32_t next;
    uint32_t n;

    while (candidate != 0 && tries > 0 && deflate->position - candidate <= PNG_DISTANCE_MAX)
    {
        const uint8_t *there = deflate->window + candidate;

        if (there[best] == here[best])
        {
            n = 0;

            while (n < limit && there[n] == here[n])
                n++;

            if (n > best)
            {
                best = n;
                *distance = deflate->position - candidate;
            }

            if (best == limit)
                break;
        }

        next = deflate->chain[candidate & (PNG_WINDOW_SIZE - 1)];

        if (next >= candidate)
            break;

        candidate = next;
        tries--;
    }

    return best;
}

/* Encodes until no more than keep octets wait: those may begin a match with what follows. */
static DcStatus pngDeflateEncode(PngWriter *writer, uint32_t keep)
{
    PngDeflate *deflate = &writer->deflate;
    uint32_t available;
    uint32_t length;
    uint32_t distance = 0;
    uint32_t end;
    DcStatus status;

    while (deflate->fill - deflate->position > keep)
    {
        available = deflate->fill - deflate->position;
        length = 0;

        if (available >= PNG_MATCH_MIN)
        {
            uint32_t hash = pngDeflateHash(deflate->window + deflate->position);
            uint32_t limit = available;

            if (limit > PNG_MATCH_MAX)
                limit = PNG_MATCH_MAX;

            length = pngDeflateLongest(deflate, hash, limit, &distance);
            pngDeflateInsert(deflate, deflate->position, hash);
        }

        if (length >= PNG_MATCH_MIN)
        {
            status = pngDeflateMatch(writer, length, distance);
            end = deflate->position + length;
            deflate->position++;

            while (deflate->position < end)
            {
                if (deflate->fill - deflate->position >= PNG_MATCH_MIN)
                    pngDeflateInsert(deflate, deflate->position, pngDeflateHash(deflate->window + deflate->position));

                deflate->position++;
            }
        }
        else
        {
            status = pngDeflateSymbol(writer, deflate->window[deflate->position]);
            deflate->position++;
        }

        if (status != DC_OK)
            return status;
    }

    return DC_OK;
}

static uint16_t pngDeflateSlid(uint16_t position)
{
    if (position < PNG_WINDOW_SIZE)
        return 0;

    return (uint16_t)(position - PNG_WINDOW_SIZE);
}

/* The later window moved onto the earlier; a position that falls out of it is forgotten. */
static void pngDeflateSlide(PngDeflate *deflate)
{
    uint32_t i;

    Dc_memcpy(deflate->window, deflate->window + PNG_WINDOW_SIZE, PNG_WINDOW_SIZE);
    deflate->position -= PNG_WINDOW_SIZE;
    deflate->fill -= PNG_WINDOW_SIZE;

    for (i = 0; i < PNG_HASH_SIZE; i++)
        deflate->head[i] = pngDeflateSlid(deflate->head[i]);

    for (i = 0; i < PNG_WINDOW_SIZE; i++)
        deflate->chain[i] = pngDeflateSlid(deflate->chain[i]);
}

DcStatus PngDeflate_Begin(PngWriter *writer)
{
    PngDeflate *deflate = &writer->deflate;
    uint32_t flags = 31 - (PNG_ZLIB_CMF * 256) % 31;
    DcStatus status;

    Dc_memset(deflate->head, 0, PNG_HASH_SIZE * sizeof(deflate->head[0]));
    Dc_memset(deflate->chain, 0, PNG_WINDOW_SIZE * sizeof(deflate->chain[0]));
    deflate->position = 0;
    deflate->fill = 0;
    deflate->bits = 0;
    deflate->bitCount = 0;
    deflate->adlerA = 1;
    deflate->adlerB = 0;

    status = PngChunk_IdatOctet(writer, (uint8_t)PNG_ZLIB_CMF);

    if (status == DC_OK)
        status = PngChunk_IdatOctet(writer, (uint8_t)flags);

    if (status == DC_OK)
        status = pngDeflateBits(writer, 1, 1);

    if (status == DC_OK)
        status = pngDeflateBits(writer, PNG_BTYPE_FIXED, 2);

    return status;
}

DcStatus PngDeflate_Write(PngWriter *writer, const uint8_t *data, uint32_t length)
{
    PngDeflate *deflate = &writer->deflate;
    uint32_t piece;
    DcStatus status;

    pngDeflateAdler(deflate, data, length);

    while (length > 0)
    {
        if (deflate->fill == 2 * PNG_WINDOW_SIZE)
            pngDeflateSlide(deflate);

        piece = 2 * PNG_WINDOW_SIZE - deflate->fill;

        if (piece > length)
            piece = length;

        Dc_memcpy(deflate->window + deflate->fill, data, piece);
        deflate->fill += piece;
        data += piece;
        length -= piece;
        status = pngDeflateEncode(writer, PNG_MATCH_MAX);

        if (status != DC_OK)
            return status;
    }

    return DC_OK;
}

DcStatus PngDeflate_End(PngWriter *writer)
{
    PngDeflate *deflate = &writer->deflate;
    uint8_t adler[4];
    uint32_t i;
    DcStatus status;

    status = pngDeflateEncode(writer, 0);

    if (status == DC_OK)
        status = pngDeflateSymbol(writer, PNG_END_OF_BLOCK);

    if (status == DC_OK && deflate->bitCount > 0)
        status = pngDeflateBits(writer, 0, 8 - deflate->bitCount);

    PngChunk_PutUint32(adler, (deflate->adlerB << 16) | deflate->adlerA);

    for (i = 0; i < 4 && status == DC_OK; i++)
        status = PngChunk_IdatOctet(writer, adler[i]);

    return status;
}
