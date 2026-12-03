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
#include "png_decode.h"

#define DECODE_CODE_BITS_MAX 15
#define DECODE_LITERALS 288
#define DECODE_END_OF_BLOCK 256
#define DECODE_FIRST_LENGTH 257
#define DECODE_LENGTH_MAX 258
#define DECODE_DISTANCE_MAX 32768u
#define DECODE_BTYPE_STORED 0
#define DECODE_BTYPE_FIXED 1
#define DECODE_BTYPE_DYNAMIC 2
#define DECODE_CODE_LENGTH_CODES 19
#define DECODE_LITERALS_USED 286
#define DECODE_ADLER_MODULUS 65521u
#define DECODE_COLOUR_TYPE_RGB 2
#define DECODE_COLOUR_TYPE_RGBA 6

typedef enum DecodeFilter
{
    DECODE_FILTER_NONE,
    DECODE_FILTER_SUB,
    DECODE_FILTER_UP,
    DECODE_FILTER_AVERAGE,
    DECODE_FILTER_PAETH
} DecodeFilter;

typedef struct DecodeBits
{
    const uint8_t *octets;
    uint32_t length;
    uint32_t at;
    uint32_t bit;
    int isShort;
} DecodeBits;

/* A canonical Huffman code: how many codes of each length, and the symbols in code order. */
typedef struct DecodeHuffman
{
    uint16_t counts[DECODE_CODE_BITS_MAX + 1];
    uint16_t symbols[DECODE_LITERALS];
} DecodeHuffman;

typedef struct DecodeOut
{
    uint8_t *octets;
    uint32_t length;
    uint32_t cap;
    PngDecoded *decoded;        /* where the codes read are counted */
} DecodeOut;

static uint32_t decodeUint32(const uint8_t *octets)
{
    return ((uint32_t)octets[0] << 24) | ((uint32_t)octets[1] << 16) | ((uint32_t)octets[2] << 8) | octets[3];
}

static uint32_t decodeCrc(const uint8_t *octets, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFu;
    uint32_t i;
    uint32_t k;

    for (i = 0; i < length; i++)
    {
        crc ^= octets[i];

        for (k = 0; k < 8; k++)
        {
            if (crc & 1u)
                crc = (crc >> 1) ^ 0xEDB88320u;
            else
                crc >>= 1;
        }
    }

    return crc ^ 0xFFFFFFFFu;
}

static uint32_t decodeAdler(const uint8_t *octets, uint32_t length)
{
    uint32_t a = 1;
    uint32_t b = 0;
    uint32_t i;

    for (i = 0; i < length; i++)
    {
        a = (a + octets[i]) % DECODE_ADLER_MODULUS;
        b = (b + a) % DECODE_ADLER_MODULUS;
    }

    return (b << 16) | a;
}

static uint32_t decodeBits(DecodeBits *bits, uint32_t count)
{
    uint32_t value = 0;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (bits->at >= bits->length)
        {
            bits->isShort = 1;
            return 0;
        }

        value |= (uint32_t)((bits->octets[bits->at] >> bits->bit) & 1u) << i;
        bits->bit++;

        if (bits->bit == 8)
        {
            bits->bit = 0;
            bits->at++;
        }
    }

    return value;
}

static void decodeBuild(DecodeHuffman *huffman, const uint8_t *lengths, uint32_t count)
{
    uint16_t offsets[DECODE_CODE_BITS_MAX + 2];
    uint32_t length;
    uint32_t symbol;

    Dc_memset(huffman, 0, sizeof(*huffman));

    for (symbol = 0; symbol < count; symbol++)
        huffman->counts[lengths[symbol]]++;

    offsets[1] = 0;

    for (length = 1; length <= DECODE_CODE_BITS_MAX; length++)
        offsets[length + 1] = (uint16_t)(offsets[length] + huffman->counts[length]);

    for (symbol = 0; symbol < count; symbol++)
    {
        if (lengths[symbol] != 0)
        {
            huffman->symbols[offsets[lengths[symbol]]] = (uint16_t)symbol;
            offsets[lengths[symbol]]++;
        }
    }
}

/* The next symbol, read a bit at a time, most significant first; -1 for none. */
static int decodeSymbol(DecodeBits *bits, const DecodeHuffman *huffman)
{
    int code = 0;
    int first = 0;
    int index = 0;
    int count;
    uint32_t length;

    for (length = 1; length <= DECODE_CODE_BITS_MAX; length++)
    {
        code |= (int)decodeBits(bits, 1);
        count = huffman->counts[length];

        if (code - count < first)
            return huffman->symbols[index + (code - first)];

        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }

    return -1;
}

static const char *decodeCodes(DecodeBits *bits, DecodeOut *out, const DecodeHuffman *literals,
                               const DecodeHuffman *distances)
{
    uint32_t lengthBase[PNG_DECODE_LENGTH_CODES];
    uint32_t lengthExtra[PNG_DECODE_LENGTH_CODES];
    uint32_t distanceBase[PNG_DECODE_DISTANCE_CODES];
    uint32_t distanceExtra[PNG_DECODE_DISTANCE_CODES];
    uint32_t i;
    uint32_t length;
    uint32_t distance;
    int symbol;

    lengthBase[0] = 3;

    for (i = 0; i < PNG_DECODE_LENGTH_CODES; i++)
    {
        lengthExtra[i] = 0;

        if (i >= 8 && i < PNG_DECODE_LENGTH_CODES - 1)
            lengthExtra[i] = (i - 4) / 4;

        if (i > 0)
            lengthBase[i] = lengthBase[i - 1] + (1u << lengthExtra[i - 1]);
    }

    lengthBase[PNG_DECODE_LENGTH_CODES - 1] = DECODE_LENGTH_MAX;
    distanceBase[0] = 1;

    for (i = 0; i < PNG_DECODE_DISTANCE_CODES; i++)
    {
        distanceExtra[i] = 0;

        if (i >= 4)
            distanceExtra[i] = (i - 2) / 2;

        if (i > 0)
            distanceBase[i] = distanceBase[i - 1] + (1u << distanceExtra[i - 1]);
    }

    for (;;)
    {
        symbol = decodeSymbol(bits, literals);

        if (symbol < 0 || bits->isShort)
            return "a literal or length code that is none";

        if (symbol == DECODE_END_OF_BLOCK)
            return 0;

        if (symbol < DECODE_END_OF_BLOCK)
        {
            if (out->length == out->cap)
                return "more octets than the scanlines";

            out->octets[out->length] = (uint8_t)symbol;
            out->length++;
            continue;
        }

        symbol -= DECODE_FIRST_LENGTH;

        if (symbol >= PNG_DECODE_LENGTH_CODES)
            return "a length code past 285";

        length = lengthBase[symbol] + decodeBits(bits, lengthExtra[symbol]);

        if (length == DECODE_LENGTH_MAX && symbol != PNG_DECODE_LENGTH_CODES - 1)
            return "a length of 258 not coded as 285";

        out->decoded->lengthCodes[symbol]++;
        symbol = decodeSymbol(bits, distances);

        if (symbol < 0 || symbol >= PNG_DECODE_DISTANCE_CODES || bits->isShort)
            return "a distance code that is none";

        distance = distanceBase[symbol] + decodeBits(bits, distanceExtra[symbol]);
        out->decoded->distanceCodes[symbol]++;

        if (distance > out->length || distance > DECODE_DISTANCE_MAX)
            return "a distance back past the start";

        if (length > out->cap - out->length)
            return "more octets than the scanlines";

        for (i = 0; i < length; i++)
            out->octets[out->length + i] = out->octets[out->length + i - distance];

        out->length += length;
    }
}

static const char *decodeFixed(DecodeBits *bits, DecodeOut *out)
{
    DecodeHuffman literals;
    DecodeHuffman distances;
    uint8_t lengths[DECODE_LITERALS];
    uint32_t i;

    for (i = 0; i < DECODE_LITERALS; i++)
    {
        lengths[i] = 8;

        if (i >= 144 && i < DECODE_END_OF_BLOCK)
            lengths[i] = 9;
        else if (i >= DECODE_END_OF_BLOCK && i < 280)
            lengths[i] = 7;
    }

    decodeBuild(&literals, lengths, DECODE_LITERALS);

    for (i = 0; i < PNG_DECODE_DISTANCE_CODES; i++)
        lengths[i] = 5;

    decodeBuild(&distances, lengths, PNG_DECODE_DISTANCE_CODES);
    return decodeCodes(bits, out, &literals, &distances);
}

static const char *decodeStored(DecodeBits *bits, DecodeOut *out)
{
    uint32_t length;
    uint32_t complement;

    if (bits->bit != 0)
    {
        bits->bit = 0;
        bits->at++;
    }

    if (bits->at > bits->length || bits->length - bits->at < 4)
        return "a stored block cut short";

    length = bits->octets[bits->at] | ((uint32_t)bits->octets[bits->at + 1u] << 8);
    complement = bits->octets[bits->at + 2u] | ((uint32_t)bits->octets[bits->at + 3u] << 8);
    bits->at += 4;

    if ((length ^ 0xFFFFu) != complement)
        return "a stored block whose length is not its complement's";

    if (length > bits->length - bits->at)
        return "a stored block cut short";

    if (length > out->cap - out->length)
        return "more octets than the scanlines";

    Dc_memcpy(out->octets + out->length, bits->octets + bits->at, length);
    bits->at += length;
    out->length += length;
    return 0;
}

/* A block of its own codes: their lengths coded by a code of the code lengths. */
static const char *decodeDynamic(DecodeBits *bits, DecodeOut *out)
{
    static const uint8_t order[DECODE_CODE_LENGTH_CODES] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14,
                                                            1, 15 };
    uint8_t codeLengths[DECODE_CODE_LENGTH_CODES];
    uint8_t lengths[DECODE_LITERALS + PNG_DECODE_DISTANCE_CODES];
    DecodeHuffman codes;
    DecodeHuffman literals;
    DecodeHuffman distances;
    uint32_t literalCount = decodeBits(bits, 5) + DECODE_FIRST_LENGTH;
    uint32_t distanceCount = decodeBits(bits, 5) + 1u;
    uint32_t codeCount = decodeBits(bits, 4) + 4u;
    uint32_t repeat;
    uint32_t n = 0;
    uint32_t i;
    uint8_t value;
    int symbol;

    if (literalCount > DECODE_LITERALS_USED || distanceCount > PNG_DECODE_DISTANCE_CODES)
        return "more codes than deflate has";

    Dc_memset(codeLengths, 0, sizeof(codeLengths));

    for (i = 0; i < codeCount; i++)
        codeLengths[order[i]] = (uint8_t)decodeBits(bits, 3);

    decodeBuild(&codes, codeLengths, DECODE_CODE_LENGTH_CODES);

    while (n < literalCount + distanceCount)
    {
        symbol = decodeSymbol(bits, &codes);

        if (symbol < 0 || bits->isShort)
            return "a code length's code that is none";

        if (symbol < 16)
        {
            lengths[n] = (uint8_t)symbol;
            n++;
            continue;
        }

        value = 0;

        if (symbol == 16)
        {
            if (n == 0)
                return "a length repeated before any";

            value = lengths[n - 1u];
            repeat = 3u + decodeBits(bits, 2);
        }
        else if (symbol == 17)
        {
            repeat = 3u + decodeBits(bits, 3);
        }
        else
        {
            repeat = 11u + decodeBits(bits, 7);
        }

        if (repeat > literalCount + distanceCount - n)
            return "lengths repeated past the codes";

        for (i = 0; i < repeat; i++)
        {
            lengths[n] = value;
            n++;
        }
    }

    if (lengths[DECODE_END_OF_BLOCK] == 0)
        return "no code for the block's end";

    decodeBuild(&literals, lengths, literalCount);
    decodeBuild(&distances, lengths + literalCount, distanceCount);
    return decodeCodes(bits, out, &literals, &distances);
}

static const char *decodeZlib(const uint8_t *stream, uint32_t length, DecodeOut *out)
{
    DecodeBits bits;
    uint32_t isFinal = 0;
    uint32_t type;
    const char *fault = 0;

    if (length < 6)
        return "a zlib stream cut short";

    if ((stream[0] & 0x0Fu) != 8 || (stream[0] >> 4) > 7)
        return "a zlib stream of another method or window";

    if ((((uint32_t)stream[0] << 8) | stream[1]) % 31 != 0)
        return "a zlib header whose check fails";

    if (stream[1] & 0x20u)
        return "a zlib stream with a dictionary";

    Dc_memset(&bits, 0, sizeof(bits));
    bits.octets = stream;
    bits.length = length;
    bits.at = 2;

    while (!isFinal && !fault)
    {
        isFinal = decodeBits(&bits, 1);
        type = decodeBits(&bits, 2);

        if (bits.isShort)
            return "a deflate stream cut short";

        if (type == DECODE_BTYPE_FIXED)
            fault = decodeFixed(&bits, out);
        else if (type == DECODE_BTYPE_DYNAMIC)
            fault = decodeDynamic(&bits, out);
        else if (type == DECODE_BTYPE_STORED)
            fault = decodeStored(&bits, out);
        else
            fault = "a block of the reserved type";
    }

    if (fault)
        return fault;

    if (bits.bit != 0)
        bits.at++;

    if (bits.length - bits.at != 4)
        return "not four octets of Adler-32 after the last block";

    if (decodeUint32(stream + bits.at) != decodeAdler(out->octets, out->length))
        return "an Adler-32 that is not the data's";

    return 0;
}

static uint8_t decodePaeth(int a, int b, int c)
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

static const char *decodeUnfilter(const uint8_t *scanlines, PngDecoded *decoded)
{
    uint32_t pixelLength = 3;
    uint32_t rowLength;
    uint32_t y;
    uint32_t i;
    uint8_t *row;
    const uint8_t *above;
    const uint8_t *line;
    int a;
    int b;
    int c;

    if (decoded->hasAlpha)
        pixelLength = 4;

    rowLength = decoded->width * pixelLength;

    for (y = 0; y < decoded->height; y++)
    {
        line = scanlines + y * (rowLength + 1);
        row = decoded->pixels + y * rowLength;
        above = decoded->pixels;

        if (y > 0)
            above = row - rowLength;

        if (line[0] > DECODE_FILTER_PAETH)
            return "a filter type past Paeth";

        decoded->filters[line[0]]++;

        for (i = 0; i < rowLength; i++)
        {
            a = 0;
            b = 0;
            c = 0;

            if (i >= pixelLength)
                a = row[i - pixelLength];

            if (y > 0)
                b = above[i];

            if (y > 0 && i >= pixelLength)
                c = above[i - pixelLength];

            switch (line[0])
            {
            case DECODE_FILTER_SUB:
                row[i] = (uint8_t)(line[1 + i] + a);
                break;
            case DECODE_FILTER_UP:
                row[i] = (uint8_t)(line[1 + i] + b);
                break;
            case DECODE_FILTER_AVERAGE:
                row[i] = (uint8_t)(line[1 + i] + (a + b) / 2);
                break;
            case DECODE_FILTER_PAETH:
                row[i] = (uint8_t)(line[1 + i] + decodePaeth(a, b, c));
                break;
            default:
                row[i] = line[1 + i];
                break;
            }
        }
    }

    return 0;
}

static const char *decodeHeader(const uint8_t *data, uint32_t length, PngDecoded *decoded)
{
    if (length != 13)
        return "an IHDR not 13 octets long";

    decoded->width = decodeUint32(data);
    decoded->height = decodeUint32(data + 4);

    if (decoded->width == 0 || decoded->height == 0)
        return "a side of 0";

    if (data[8] != 8 || (data[9] != DECODE_COLOUR_TYPE_RGB && data[9] != DECODE_COLOUR_TYPE_RGBA))
        return "not 8-bit RGB or RGBA";

    if (data[10] != 0 || data[11] != 0 || data[12] != 0)
        return "another compression, filter method or interlace";

    decoded->hasAlpha = data[9] == DECODE_COLOUR_TYPE_RGBA;
    return 0;
}

DcStatus PngDecode_Gather(void *context, const uint8_t *octets, uint32_t length)
{
    PngDecodeFile *file = context;

    if (length > file->cap - file->length)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(file->octets + file->length, octets, length);
    file->length += length;
    return DC_OK;
}

const char *PngDecode_Read(const uint8_t *file, uint32_t length, Arena *arena, PngDecoded *decoded)
{
    static const uint8_t signature[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
    uint8_t *stream;
    uint32_t at = 8;
    uint32_t chunkLength;
    const uint8_t *type;
    uint64_t scanlineLength;
    DecodeOut out;
    const char *fault;
    int isEnd = 0;

    Dc_memset(decoded, 0, sizeof(*decoded));

    if (length < 8 || Dc_memcmp(file, signature, 8) != 0)
        return "no PNG signature";

    stream = Arena_Alloc(arena, length, 1);

    if (!stream)
        return "a file too large for the arena";

    while (!isEnd)
    {
        if (length - at < 12)
            return "a chunk cut short";

        chunkLength = decodeUint32(file + at);
        type = file + at + 4;

        if (chunkLength > length - at - 12)
            return "a chunk longer than the file";

        if (decodeUint32(file + at + 8 + chunkLength) != decodeCrc(type, 4 + chunkLength))
            return "a chunk whose CRC is not its own";

        if (at == 8 && Dc_memcmp(type, "IHDR", 4) != 0)
            return "a first chunk that is no IHDR";

        if (at == 8)
        {
            fault = decodeHeader(type + 4, chunkLength, decoded);

            if (fault)
                return fault;
        }
        else if (Dc_memcmp(type, "IDAT", 4) == 0)
        {
            Dc_memcpy(stream + decoded->idatLength, type + 4, chunkLength);
            decoded->idatLength += chunkLength;
            decoded->idatCount++;
            decoded->idatLast = chunkLength;

            if (chunkLength > decoded->idatLongest)
                decoded->idatLongest = chunkLength;
        }
        else if (Dc_memcmp(type, "IEND", 4) == 0)
        {
            if (chunkLength != 0)
                return "an IEND with data";

            isEnd = 1;
        }
        else
        {
            return "a chunk the writer does not write";
        }

        at += 12 + chunkLength;
    }

    if (at != length)
        return "octets after IEND";

    if (decoded->idatCount == 0)
        return "no IDAT";

    scanlineLength = (uint64_t)decoded->height * ((uint64_t)decoded->width * (3u + (uint32_t)decoded->hasAlpha) + 1);

    if (scanlineLength > 0x7FFFFFFFu)
        return "an image too large for the suites";

    out.cap = (uint32_t)scanlineLength;
    out.length = 0;
    out.decoded = decoded;
    out.octets = Arena_Alloc(arena, out.cap, 1);
    decoded->pixels = Arena_Alloc(arena, out.cap - decoded->height, 1);

    if (!out.octets || !decoded->pixels)
        return "an image too large for the arena";

    fault = decodeZlib(stream, decoded->idatLength, &out);

    if (fault)
        return fault;

    if (out.length != out.cap)
        return "fewer octets than the scanlines";

    return decodeUnfilter(out.octets, decoded);
}
