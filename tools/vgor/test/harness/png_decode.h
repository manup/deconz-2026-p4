/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PNG_DECODE_H
#define PNG_DECODE_H

/* A PNG reader of the suites' own, written from the specifications rather than from the
   writer: it takes 8-bit RGB and RGBA files, the writer's and a browser's, holds every
   chunk's CRC, the zlib header and Adler-32, inflates stored, fixed-Huffman and dynamic
   Huffman blocks, and unfilters the scanlines. Its memory comes from the caller's arena. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"

#define PNG_DECODE_FILTER_TYPES 5
#define PNG_DECODE_LENGTH_CODES 29
#define PNG_DECODE_DISTANCE_CODES 30

typedef struct PngDecoded
{
    uint32_t width;
    uint32_t height;
    int hasAlpha;
    uint32_t idatCount;
    uint32_t idatLength;        /* the zlib stream's octets, over every IDAT */
    uint32_t idatLongest;
    uint32_t idatLast;          /* the last IDAT's length */
    uint8_t *pixels;            /* width * height pixels of 3 or 4 octets, top row first */
    uint32_t filters[PNG_DECODE_FILTER_TYPES];              /* rows, by filter type */
    uint32_t lengthCodes[PNG_DECODE_LENGTH_CODES];          /* matches, by length code less 257 */
    uint32_t distanceCodes[PNG_DECODE_DISTANCE_CODES];
} PngDecoded;

/* A file gathered from a writer's sink. */
typedef struct PngDecodeFile
{
    uint8_t *octets;
    uint32_t cap;
    uint32_t length;
} PngDecodeFile;

/* A sink whose context is a PngDecodeFile: DC_ERR_NO_SPACE past its cap. */
DcStatus PngDecode_Gather(void *context, const uint8_t *octets, uint32_t length);

/* 0 when file decodes into decoded, else what is wrong with it. */
const char *PngDecode_Read(const uint8_t *file, uint32_t length, Arena *arena, PngDecoded *decoded);

#endif /* PNG_DECODE_H */
