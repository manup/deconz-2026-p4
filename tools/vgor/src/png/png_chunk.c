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

#define PNG_CRC_POLYNOMIAL 0xEDB88320u

static uint32_t pngChunkCrc(const uint32_t *table, uint32_t crc, const uint8_t *octets, uint32_t length)
{
    uint32_t i;

    for (i = 0; i < length; i++)
        crc = table[(crc ^ octets[i]) & 0xFFu] ^ (crc >> 8);

    return crc;
}

void PngChunk_CrcTable(uint32_t *table)
{
    uint32_t n;
    uint32_t k;
    uint32_t crc;

    for (n = 0; n < 256; n++)
    {
        crc = n;

        for (k = 0; k < 8; k++)
        {
            if (crc & 1u)
                crc = PNG_CRC_POLYNOMIAL ^ (crc >> 1);
            else
                crc >>= 1;
        }

        table[n] = crc;
    }
}

void PngChunk_PutUint32(uint8_t *out, uint32_t value)
{
    out[0] = (uint8_t)(value >> 24);
    out[1] = (uint8_t)(value >> 16);
    out[2] = (uint8_t)(value >> 8);
    out[3] = (uint8_t)value;
}

/* The length, the type and the CRC around the data that out already holds after them. */
static void pngChunkSeal(const uint32_t *table, uint8_t *out, const char *type, uint32_t length)
{
    uint32_t crc;

    PngChunk_PutUint32(out, length);
    Dc_memcpy(out + 4, type, 4);
    crc = pngChunkCrc(table, 0xFFFFFFFFu, out + 4, 4 + length);
    PngChunk_PutUint32(out + 8 + length, crc ^ 0xFFFFFFFFu);
}

uint32_t PngChunk_Put(const uint32_t *table, uint8_t *out, const char *type, const uint8_t *data, uint32_t length)
{
    if (length > 0)
        Dc_memcpy(out + 8, data, length);

    pngChunkSeal(table, out, type, length);
    return length + PNG_CHUNK_OVERHEAD;
}

DcStatus PngChunk_IdatFlush(PngWriter *writer)
{
    uint32_t length = writer->idatLength;

    if (length == 0)
        return DC_OK;

    pngChunkSeal(writer->crcTable, writer->idat, "IDAT", length);
    writer->idatLength = 0;
    return writer->sink(writer->context, writer->idat, length + PNG_CHUNK_OVERHEAD);
}

DcStatus PngChunk_IdatOctet(PngWriter *writer, uint8_t octet)
{
    writer->idat[8 + writer->idatLength] = octet;
    writer->idatLength++;

    if (writer->idatLength == PNG_IDAT_SIZE)
        return PngChunk_IdatFlush(writer);

    return DC_OK;
}
