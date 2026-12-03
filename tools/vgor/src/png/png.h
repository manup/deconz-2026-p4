/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PNG_H
#define PNG_H

/* An image written as an 8-bit truecolour PNG, RGB or RGBA, row by row to the caller's
   sink: neither the image nor the file is held, so the memory taken from the caller's arena
   depends on the width alone. Its IDAT is one zlib stream of fixed-Huffman deflate with
   LZ77 matching; each row is filtered as the heuristic of least absolute sum chooses. The
   writer and the arena are the caller's, who marks the arena before Png_Begin and rewinds
   it once the writer is done with. Pure: no file is written here. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"

#define PNG_SIDE_MAX 0x7FFFFFFFu    /* PNG's own limit on a width and a height */
#define PNG_IDAT_SIZE (32u * 1024u) /* the data of each IDAT chunk but the last */

/* A sink takes the file's octets in order; a status other than DC_OK ends the writing and
   is returned as it came. */
typedef DcStatus (*PngSink)(void *context, const uint8_t *octets, uint32_t length);

/* The zlib stream: the deflate window with its hash chains, and its bits on their way to
   the IDAT chunk. */
typedef struct PngDeflate
{
    uint8_t *window;            /* two windows, the later slid down onto the earlier */
    uint16_t *head;             /* by the hash of three octets, the latest position with it */
    uint16_t *chain;            /* by a position, the one before it with the same hash */
    uint32_t position;          /* the next octet of window to encode */
    uint32_t fill;
    uint32_t bits;
    uint32_t bitCount;
    uint32_t adlerA;
    uint32_t adlerB;
} PngDeflate;

typedef struct PngWriter
{
    PngSink sink;
    void *context;
    uint32_t width;
    uint32_t height;
    uint32_t rowLength;
    uint32_t pixelLength;
    uint32_t rowsGiven;
    int isOpen;
    uint32_t *crcTable;
    uint8_t *previousRow;
    uint8_t *filteredRow;       /* the filter type, then the row filtered */
    uint8_t *idat;              /* a whole IDAT chunk: length, type, data and CRC */
    uint32_t idatLength;
    PngDeflate deflate;
} PngWriter;

/* What Png_Begin takes from the arena for a width; 0 for a width it refuses. */
uint32_t Png_ArenaSize(uint32_t width, int hasAlpha);

/* Writes the signature and IHDR. DC_ERR_INVALID for a width or height of 0 or above
   PNG_SIDE_MAX, a width whose memory does not fit a uint32_t, or no sink; DC_ERR_NO_SPACE
   when the arena cannot give Png_ArenaSize. */
DcStatus Png_Begin(PngWriter *writer, uint32_t width, uint32_t height, int hasAlpha, Arena *arena,
                   PngSink sink, void *context);
/* row is width * 3 octets, or 4 with alpha, top row first. DC_ERR_STATE when every row has
   been given, the writer ended or a sink failed. */
DcStatus Png_Row(PngWriter *writer, const uint8_t *row);
/* Ends the stream and writes the last IDAT and IEND. DC_ERR_INVALID when a row is missing,
   DC_ERR_STATE when the writer ended or a sink failed; the writer is closed either way. */
DcStatus Png_End(PngWriter *writer);

#endif /* PNG_H */
