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
#include "grph_inner.h"

#define GRPH_RIFF_HEAD 12
#define GRPH_CHUNK_HEAD 8

typedef struct GrphChunkAt
{
    uint8_t tag[4];
    uint32_t body;
    uint32_t size;
} GrphChunkAt;

typedef struct GrphReading
{
    const uint8_t *octets;
    uint32_t length;
    GrphChunkAt chunks[GRPH_CHUNKS_MAX];
    uint32_t chunkCount;
    GrphFaultAt *fault;
} GrphReading;

static uint16_t grphU16(const uint8_t *at)
{
    return (uint16_t)(at[0] | (at[1] << 8));
}

static uint32_t grphU32(const uint8_t *at)
{
    return (uint32_t)at[0] | ((uint32_t)at[1] << 8) | ((uint32_t)at[2] << 16) | ((uint32_t)at[3] << 24);
}

static int grphIsTag(const uint8_t *at, const char *tag)
{
    return Dc_memcmp(at, tag, 4) == 0;
}

static DcStatus grphRefuse(GrphReading *reading, GrphFault fault, uint32_t at)
{
    reading->fault->fault = fault;
    reading->fault->at = at;
    return DC_ERR_INVALID;
}

/* The chunk whose tag is at, or GRPH_CHUNK_COUNT for a chunk not known. */
static GrphChunk grphChunkOfTag(const uint8_t *at)
{
    uint32_t chunk;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        if (grphIsTag(at, Grph_ChunkSpec((GrphChunk)chunk)->tag))
            return (GrphChunk)chunk;
    }

    return GRPH_CHUNK_COUNT;
}

static DcStatus grphCheckStrs(GrphReading *reading, uint32_t body, uint32_t size)
{
    uint32_t end = body + size;
    uint32_t count;
    uint32_t text;
    uint32_t at;
    uint32_t i;

    if (size < 4)
        return grphRefuse(reading, GRPH_FAULT_STRS_TOO_SHORT, body);

    count = grphU32(reading->octets + body);
    at = body + 4;
    text = at;

    for (i = 0; i < count; i++)
    {
        if (at + 2 > end)
            return grphRefuse(reading, GRPH_FAULT_STRS_PAST_SIZE, text);

        text = at;
        at += 2 + (uint32_t)grphU16(reading->octets + at);
    }

    if (at != end)
        return grphRefuse(reading, GRPH_FAULT_STRS_NOT_SIZE, body);

    return DC_OK;
}

static DcStatus grphCheckChunk(GrphReading *reading, const uint8_t *tag, uint32_t body, uint32_t size)
{
    const GrphChunkSpec *spec;
    GrphChunk chunk;
    uint64_t count;
    uint64_t record;

    if (grphIsTag(tag, "HEAD"))
    {
        if (size < 4)
            return grphRefuse(reading, GRPH_FAULT_HEAD_TOO_SHORT, body);

        if (grphU16(reading->octets + body) != GRPH_VERSION)
            return grphRefuse(reading, GRPH_FAULT_VERSION_UNKNOWN, body);

        return DC_OK;
    }

    if (grphIsTag(tag, "STRS"))
        return grphCheckStrs(reading, body, size);

    chunk = grphChunkOfTag(tag);

    if (chunk == GRPH_CHUNK_COUNT)
        return DC_OK;

    spec = Grph_ChunkSpec(chunk);

    if (size < 8)
        return grphRefuse(reading, GRPH_FAULT_CHUNK_TOO_SHORT, body);

    count = grphU32(reading->octets + body);
    record = grphU32(reading->octets + body + 4);

    if (record < spec->recordSize)
        return grphRefuse(reading, GRPH_FAULT_RECORD_TOO_SHORT, body);

    if (count * record + 8 != size)
        return grphRefuse(reading, GRPH_FAULT_CHUNK_NOT_COUNT, body);

    return DC_OK;
}

static int grphSeen(const GrphReading *reading, const uint8_t *tag)
{
    uint32_t i;

    for (i = 0; i < reading->chunkCount; i++)
    {
        if (Dc_memcmp(reading->chunks[i].tag, tag, 4) == 0)
            return 1;
    }

    return 0;
}

/* The structure p4 checks too, every chunk found. */
static DcStatus grphCheckStructure(GrphReading *reading)
{
    const uint8_t *octets = reading->octets;
    uint32_t length = reading->length;
    uint64_t at = GRPH_RIFF_HEAD;
    uint32_t body;
    uint32_t size;
    DcStatus status;

    if (length < GRPH_RIFF_HEAD || !grphIsTag(octets, "RIFF") || !grphIsTag(octets + 8, "GRPH"))
        return grphRefuse(reading, GRPH_FAULT_NOT_RIFF, 0);

    if ((uint64_t)grphU32(octets + 4) + 8 != length)
        return grphRefuse(reading, GRPH_FAULT_RIFF_SIZE, 4);

    while (at < length)
    {
        if (at + GRPH_CHUNK_HEAD > length)
            return grphRefuse(reading, GRPH_FAULT_CHUNK_HEAD_PAST_END, (uint32_t)at);

        size = grphU32(octets + at + 4);
        body = (uint32_t)at + GRPH_CHUNK_HEAD;

        if (size > length - body)
            return grphRefuse(reading, GRPH_FAULT_CHUNK_PAST_END, (uint32_t)at);

        if (reading->chunkCount == 0 && !grphIsTag(octets + at, "HEAD"))
            return grphRefuse(reading, GRPH_FAULT_HEAD_NOT_FIRST, (uint32_t)at);

        if (grphSeen(reading, octets + at))
            return grphRefuse(reading, GRPH_FAULT_CHUNK_TWICE, (uint32_t)at);

        if (reading->chunkCount == GRPH_CHUNKS_MAX)
            return grphRefuse(reading, GRPH_FAULT_CHUNKS_TOO_MANY, (uint32_t)at);

        status = grphCheckChunk(reading, octets + at, body, size);

        if (status != DC_OK)
            return status;

        Dc_memcpy(reading->chunks[reading->chunkCount].tag, octets + at, 4);
        reading->chunks[reading->chunkCount].body = body;
        reading->chunks[reading->chunkCount].size = size;
        reading->chunkCount++;
        at = (uint64_t)body + size + (size & 1u);
    }

    if (at != length)
        return grphRefuse(reading, GRPH_FAULT_PADDING_PAST_END, length);

    if (reading->chunkCount == 0)
        return grphRefuse(reading, GRPH_FAULT_NO_HEAD, GRPH_RIFF_HEAD);

    return DC_OK;
}

static const GrphChunkAt *grphFind(const GrphReading *reading, const char *tag)
{
    uint32_t i;

    for (i = 0; i < reading->chunkCount; i++)
    {
        if (grphIsTag(reading->chunks[i].tag, tag))
            return &reading->chunks[i];
    }

    return 0;
}

static int grphIsUtf8(DcStr text)
{
    uint32_t at = 0;
    int isWhole = 1;

    while (at < text.length && isWhole)
        at += DcStr_Utf8Sequence(text, at, &isWhole);

    return isWhole;
}

static DcStatus grphReadTexts(GrphReading *reading, Arena *arena, GrphDoc *doc)
{
    const GrphChunkAt *strs = grphFind(reading, "STRS");
    uint32_t count = 0;
    uint32_t at;
    uint32_t length;
    uint32_t i;

    if (strs)
        count = grphU32(reading->octets + strs->body);

    if (((uint64_t)count + 1) * sizeof(DcStr) > 0xFFFFFFFFu)
        return DC_ERR_NO_SPACE;

    doc->texts = Arena_Alloc(arena, (count + 1) * (uint32_t)sizeof(DcStr), 8);

    if (!doc->texts)
        return DC_ERR_NO_SPACE;

    doc->texts[0] = DcStr_Make("", 0);
    doc->textCount = count + 1;

    if (!strs)
        return DC_OK;

    at = strs->body + 4;

    for (i = 1; i <= count; i++)
    {
        length = grphU16(reading->octets + at);
        doc->texts[i] = DcStr_Make((const char *)reading->octets + at + 2, length);

        if (!grphIsUtf8(doc->texts[i]))
            return grphRefuse(reading, GRPH_FAULT_TEXT_NOT_UTF8, at);

        at += 2 + length;
    }

    return DC_OK;
}

static uint32_t grphField(const uint8_t *at, GrphType type)
{
    switch (type)
    {
    case GRPH_TYPE_U8:
        return at[0];

    case GRPH_TYPE_U16:
    case GRPH_TYPE_I16:
        return grphU16(at);

    case GRPH_TYPE_U32:
    case GRPH_TYPE_I32:
    case GRPH_TYPE_TEXT:
        return grphU32(at);
    }

    return 0;
}

static DcStatus grphReadRecords(GrphReading *reading, Arena *arena, GrphDoc *doc, GrphChunk chunk)
{
    const GrphChunkSpec *spec = Grph_ChunkSpec(chunk);
    const GrphChunkAt *found = grphFind(reading, spec->tag);
    GrphMember members[GRPH_FIELDS_MAX];
    uint32_t record;
    uint32_t count;
    uint32_t base;
    uint32_t value;
    uint32_t at;
    uint32_t i;
    uint32_t f;

    doc->chunks[chunk].records = 0;
    doc->chunks[chunk].count = 0;

    if (!found)
        return DC_OK;

    count = grphU32(reading->octets + found->body);
    record = grphU32(reading->octets + found->body + 4);

    if (count == 0)
        return DC_OK;

    if ((uint64_t)count * spec->structSize > 0xFFFFFFFFu)
        return DC_ERR_NO_SPACE;

    doc->chunks[chunk].records = Arena_Alloc(arena, count * spec->structSize, 8);

    if (!doc->chunks[chunk].records)
        return DC_ERR_NO_SPACE;

    Dc_memset(doc->chunks[chunk].records, 0, count * spec->structSize);
    doc->chunks[chunk].count = count;

    for (i = 0; i < count; i++)
    {
        base = found->body + 8 + i * record;
        at = base;
        GrphSpec_Bind(chunk, GrphSpec_Record(doc, chunk, i), members);

        for (f = 0; f < spec->fieldCount; f++)
        {
            value = grphField(reading->octets + at, spec->fields[f].type);

            if (spec->fields[f].type == GRPH_TYPE_TEXT && value >= doc->textCount)
                return grphRefuse(reading, GRPH_FAULT_TEXT_PAST_STRS, at);

            if (spec->fields[f].name)
                GrphSpec_SetU32(&members[f], value);

            at += Grph_TypeSize(spec->fields[f].type);
        }
    }

    return DC_OK;
}

DcStatus Grph_Read(const uint8_t *octets, uint32_t length, Arena *arena, GrphDoc *doc, GrphFaultAt *fault)
{
    GrphReading reading;
    DcStatus status;
    uint32_t chunk;

    Dc_memset(&reading, 0, sizeof(reading));
    Dc_memset(doc, 0, sizeof(*doc));
    reading.octets = octets;
    reading.length = length;
    reading.fault = fault;
    fault->fault = GRPH_FAULT_NONE;
    fault->at = 0;

    status = grphCheckStructure(&reading);

    if (status != DC_OK)
        return status;

    status = grphReadTexts(&reading, arena, doc);

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT && status == DC_OK; chunk++)
        status = grphReadRecords(&reading, arena, doc, (GrphChunk)chunk);

    if (status != DC_OK)
        return status;

    doc->version = grphU16(octets + grphFind(&reading, "HEAD")->body);
    return DC_OK;
}
