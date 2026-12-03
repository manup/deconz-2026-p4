/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef PNG_INNER_H
#define PNG_INNER_H

/* What the PNG writer's files give each other: the chunks with their CRC, and the zlib
   stream that fills the IDAT chunks. */

#include "png.h"

#define PNG_WINDOW_SIZE 32768u      /* deflate's window, of the octets a match may repeat */
#define PNG_HASH_BITS 15
#define PNG_HASH_SIZE (1u << PNG_HASH_BITS)
#define PNG_CHUNK_OVERHEAD 12u      /* length, type and CRC */
#define PNG_CRC_TABLE_ENTRIES 256u

void PngChunk_CrcTable(uint32_t *table);
/* A chunk of type and data into out, which takes length + PNG_CHUNK_OVERHEAD octets. */
void PngChunk_Put(const uint32_t *table, uint8_t *out, const char *type, const uint8_t *data, uint32_t length);
void PngChunk_PutUint32(uint8_t *out, uint32_t value);
/* An octet of the zlib stream into the IDAT chunk, which goes to the sink once full. */
DcStatus PngChunk_IdatOctet(PngWriter *writer, uint8_t octet);
/* The IDAT chunk to the sink, when it holds any data. */
DcStatus PngChunk_IdatFlush(PngWriter *writer);

/* The zlib header and the start of the one fixed-Huffman block. */
DcStatus PngDeflate_Begin(PngWriter *writer);
/* data compressed, but for the last octets, which wait for what may follow them. */
DcStatus PngDeflate_Write(PngWriter *writer, const uint8_t *data, uint32_t length);
/* Every octet compressed, the block ended and the Adler-32 written. */
DcStatus PngDeflate_End(PngWriter *writer);

#endif /* PNG_INNER_H */
