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
#include "u_bstream.h"
#include "grph_inner.h"

#define GRPH_NO_PARENT GRPH_CHUNK_COUNT

/* The records a chunk is written with: indexes of the document's, a run's repeated for
   each parent that names it. */
typedef struct GrphLayout
{
    uint32_t *items;
    uint32_t count;
    uint32_t *runFirst[GRPH_RUNS_MAX];  /* of a parent's items, where each run now begins */
    uint32_t *runCount[GRPH_RUNS_MAX];
} GrphLayout;

typedef struct GrphWriting
{
    const GrphDoc *doc;
    Arena *scratch;
    GrphLayout layouts[GRPH_CHUNK_COUNT];
    uint32_t *textIndex;        /* a document text's index in the file, 0 not yet given */
    uint32_t *textOrder;        /* the file's texts, as the document's indexes */
    uint32_t textCount;
    uint32_t *hash;             /* a file text's index by its octets, 0 an empty slot */
    uint32_t hashMask;
} GrphWriting;

static void *grphAllocZero(Arena *arena, uint64_t size)
{
    void *at;

    if (size == 0)
        size = 1;

    if (size > 0xFFFFFFFFu)
        return 0;

    at = Arena_Alloc(arena, (uint32_t)size, 8);

    if (at)
        Dc_memset(at, 0, (uint32_t)size);

    return at;
}

/* The chunk and run whose records point into chunk, if any. */
static GrphChunk grphParentOf(GrphChunk chunk, uint32_t *run)
{
    const GrphChunkSpec *spec;
    uint32_t parent;
    uint32_t r;

    for (parent = 0; parent < GRPH_CHUNK_COUNT; parent++)
    {
        spec = Grph_ChunkSpec((GrphChunk)parent);

        for (r = 0; r < spec->runCount; r++)
        {
            if (spec->runs[r].chunk == chunk)
            {
                *run = r;
                return (GrphChunk)parent;
            }
        }
    }

    return GRPH_NO_PARENT;
}

/* A parent item's run, its first and count in the document; 0 when it leaves its chunk. */
static int grphRunOf(const GrphWriting *writing, GrphChunk parent, uint32_t item, uint32_t run,
                     uint32_t *first, uint32_t *count)
{
    const GrphChunkSpec *spec = Grph_ChunkSpec(parent);
    GrphMember members[GRPH_FIELDS_MAX];
    GrphChunk child = spec->runs[run].chunk;

    GrphSpec_Bind(parent, GrphSpec_Record(writing->doc, parent, item), members);
    *first = GrphSpec_GetU32(&members[spec->runs[run].firstField]);
    *count = GrphSpec_GetU32(&members[spec->runs[run].countField]);
    return (uint64_t)*first + *count <= writing->doc->chunks[child].count;
}

static DcStatus grphLayOutRun(GrphWriting *writing, GrphChunk chunk, GrphChunk parent, uint32_t run)
{
    GrphLayout *layout = &writing->layouts[chunk];
    GrphLayout *above = &writing->layouts[parent];
    uint64_t total = 0;
    uint32_t first;
    uint32_t count;
    uint32_t j;
    uint32_t k;

    for (j = 0; j < above->count; j++)
    {
        if (grphRunOf(writing, parent, above->items[j], run, &first, &count))
            total += count;
    }

    layout->items = grphAllocZero(writing->scratch, total * sizeof(uint32_t));
    above->runFirst[run] = grphAllocZero(writing->scratch, (uint64_t)above->count * sizeof(uint32_t));
    above->runCount[run] = grphAllocZero(writing->scratch, (uint64_t)above->count * sizeof(uint32_t));

    if (!layout->items || !above->runFirst[run] || !above->runCount[run])
        return DC_ERR_NO_SPACE;

    for (j = 0; j < above->count; j++)
    {
        above->runFirst[run][j] = layout->count;

        if (!grphRunOf(writing, parent, above->items[j], run, &first, &count))
            continue;

        above->runCount[run][j] = count;

        for (k = 0; k < count; k++)
        {
            layout->items[layout->count] = first + k;
            layout->count++;
        }
    }

    return DC_OK;
}

static DcStatus grphLayOut(GrphWriting *writing)
{
    GrphLayout *layout;
    GrphChunk parent;
    uint32_t chunk;
    uint32_t run;
    uint32_t i;
    DcStatus status;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        layout = &writing->layouts[chunk];
        parent = grphParentOf((GrphChunk)chunk, &run);

        if (parent != GRPH_NO_PARENT)
        {
            status = grphLayOutRun(writing, (GrphChunk)chunk, parent, run);

            if (status != DC_OK)
                return status;

            continue;
        }

        layout->count = writing->doc->chunks[chunk].count;
        layout->items = grphAllocZero(writing->scratch, (uint64_t)layout->count * sizeof(uint32_t));

        if (!layout->items)
            return DC_ERR_NO_SPACE;

        for (i = 0; i < layout->count; i++)
            layout->items[i] = i;
    }

    return DC_OK;
}

static uint32_t grphHashOf(DcStr text)
{
    uint32_t hash = 2166136261u;
    uint32_t i;

    for (i = 0; i < text.length; i++)
    {
        hash ^= (uint8_t)text.text[i];
        hash *= 16777619u;
    }

    return hash;
}

/* The file's index of a document text, given in the order first met, one per text. */
static uint32_t grphTextIndex(GrphWriting *writing, uint32_t index)
{
    DcStr text = writing->doc->texts[index];
    uint32_t slot;
    uint32_t found;

    if (text.length == 0)
        return 0;

    if (writing->textIndex[index] != 0)
        return writing->textIndex[index];

    slot = grphHashOf(text) & writing->hashMask;

    while (writing->hash[slot] != 0)
    {
        found = writing->hash[slot];

        if (DcStr_Equal(writing->doc->texts[writing->textOrder[found - 1]], text))
        {
            writing->textIndex[index] = found;
            return found;
        }

        slot = (slot + 1) & writing->hashMask;
    }

    writing->textOrder[writing->textCount] = index;
    writing->textCount++;
    writing->hash[slot] = writing->textCount;
    writing->textIndex[index] = writing->textCount;
    return writing->textCount;
}

static DcStatus grphGiveTexts(GrphWriting *writing)
{
    const GrphChunkSpec *spec;
    const GrphLayout *layout;
    GrphMember members[GRPH_FIELDS_MAX];
    void *record;
    uint32_t slots = 1;
    uint32_t chunk;
    uint32_t i;
    uint32_t f;

    while (slots < writing->doc->textCount * 2)
        slots <<= 1;

    writing->hashMask = slots - 1;
    writing->hash = grphAllocZero(writing->scratch, (uint64_t)slots * sizeof(uint32_t));
    writing->textIndex = grphAllocZero(writing->scratch, (uint64_t)writing->doc->textCount * sizeof(uint32_t));
    writing->textOrder = grphAllocZero(writing->scratch, (uint64_t)writing->doc->textCount * sizeof(uint32_t));

    if (!writing->hash || !writing->textIndex || !writing->textOrder)
        return DC_ERR_NO_SPACE;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        spec = Grph_ChunkSpec((GrphChunk)chunk);
        layout = &writing->layouts[chunk];

        for (i = 0; i < layout->count; i++)
        {
            record = GrphSpec_Record(writing->doc, (GrphChunk)chunk, layout->items[i]);
            GrphSpec_Bind((GrphChunk)chunk, record, members);

            for (f = 0; f < spec->fieldCount; f++)
            {
                if (spec->fields[f].type == GRPH_TYPE_TEXT && spec->fields[f].name)
                    (void)grphTextIndex(writing, GrphSpec_GetU32(&members[f]));
            }
        }
    }

    return DC_OK;
}

static uint64_t grphPadded(uint64_t size)
{
    return size + (size & 1u);
}

static uint64_t grphStrsSize(const GrphWriting *writing)
{
    uint64_t size = 4;
    uint32_t i;

    for (i = 0; i < writing->textCount; i++)
        size += 2 + (uint64_t)writing->doc->texts[writing->textOrder[i]].length;

    return size;
}

static uint64_t grphChunkSize(const GrphWriting *writing, GrphChunk chunk)
{
    return 8 + (uint64_t)writing->layouts[chunk].count * Grph_ChunkSpec(chunk)->recordSize;
}

static uint64_t grphFileSize(const GrphWriting *writing)
{
    uint64_t size = 12 + 8 + 4 + 8 + grphPadded(grphStrsSize(writing));
    uint32_t chunk;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        if (writing->layouts[chunk].count > 0)
            size += 8 + grphPadded(grphChunkSize(writing, (GrphChunk)chunk));
    }

    return size;
}

static void grphPutTag(U_BStream *bs, const char *tag)
{
    U_bstream_put_bytes(bs, tag, 4);
}

static void grphPutPadding(U_BStream *bs, uint64_t size)
{
    if (size & 1u)
        U_bstream_put_u8(bs, 0);
}

static void grphPutField(U_BStream *bs, GrphType type, uint32_t value)
{
    switch (type)
    {
    case GRPH_TYPE_U8:
        U_bstream_put_u8(bs, (unsigned char)value);
        break;

    case GRPH_TYPE_U16:
    case GRPH_TYPE_I16:
        U_bstream_put_u16_le(bs, (unsigned short)value);
        break;

    case GRPH_TYPE_U32:
    case GRPH_TYPE_I32:
    case GRPH_TYPE_TEXT:
        U_bstream_put_u32_le(bs, value);
        break;
    }
}

static void grphPutStrs(U_BStream *bs, const GrphWriting *writing)
{
    uint64_t size = grphStrsSize(writing);
    DcStr text;
    uint32_t i;

    grphPutTag(bs, "STRS");
    U_bstream_put_u32_le(bs, (unsigned long)size);
    U_bstream_put_u32_le(bs, writing->textCount);

    for (i = 0; i < writing->textCount; i++)
    {
        text = writing->doc->texts[writing->textOrder[i]];
        U_bstream_put_u16_le(bs, (unsigned short)text.length);
        U_bstream_put_bytes(bs, text.text, text.length);
    }

    grphPutPadding(bs, size);
}

static void grphPutRecord(U_BStream *bs, GrphWriting *writing, GrphChunk chunk, uint32_t item)
{
    const GrphChunkSpec *spec = Grph_ChunkSpec(chunk);
    const GrphLayout *layout = &writing->layouts[chunk];
    GrphMember members[GRPH_FIELDS_MAX];
    uint8_t record[GRPH_STRUCT_MAX];
    uint32_t value;
    uint32_t r;
    uint32_t f;

    Dc_memcpy(record, GrphSpec_Record(writing->doc, chunk, layout->items[item]), spec->structSize);
    GrphSpec_Bind(chunk, record, members);

    for (r = 0; r < spec->runCount; r++)
    {
        GrphSpec_SetU32(&members[spec->runs[r].firstField], layout->runFirst[r][item]);
        GrphSpec_SetU32(&members[spec->runs[r].countField], layout->runCount[r][item]);
    }

    for (f = 0; f < spec->fieldCount; f++)
    {
        value = 0;

        if (spec->fields[f].name)
            value = GrphSpec_GetU32(&members[f]);

        if (spec->fields[f].type == GRPH_TYPE_TEXT)
            value = grphTextIndex(writing, value);

        grphPutField(bs, spec->fields[f].type, value);
    }
}

static void grphPutChunk(U_BStream *bs, GrphWriting *writing, GrphChunk chunk)
{
    const GrphChunkSpec *spec = Grph_ChunkSpec(chunk);
    uint32_t count = writing->layouts[chunk].count;
    uint64_t size = grphChunkSize(writing, chunk);
    uint32_t i;

    grphPutTag(bs, spec->tag);
    U_bstream_put_u32_le(bs, (unsigned long)size);
    U_bstream_put_u32_le(bs, count);
    U_bstream_put_u32_le(bs, spec->recordSize);

    for (i = 0; i < count; i++)
        grphPutRecord(bs, writing, chunk, i);

    grphPutPadding(bs, size);
}

DcStatus Grph_Write(const GrphDoc *doc, Arena *scratch, uint8_t *out, uint32_t cap, uint32_t *length)
{
    GrphWriting writing;
    U_BStream bs;
    uint64_t size;
    uint32_t chunk;
    DcStatus status;

    Dc_memset(&writing, 0, sizeof(writing));
    writing.doc = doc;
    writing.scratch = scratch;
    *length = 0;

    status = grphLayOut(&writing);

    if (status == DC_OK)
        status = grphGiveTexts(&writing);

    if (status != DC_OK)
        return status;

    size = grphFileSize(&writing);

    if (size > cap)
    {
        *length = 0xFFFFFFFFu;

        if (size < 0xFFFFFFFFu)
            *length = (uint32_t)size;

        return DC_ERR_NO_SPACE;
    }

    U_bstream_init(&bs, out, cap);
    grphPutTag(&bs, "RIFF");
    U_bstream_put_u32_le(&bs, (unsigned long)(size - 8));
    grphPutTag(&bs, "GRPH");
    grphPutTag(&bs, "HEAD");
    U_bstream_put_u32_le(&bs, 4);
    U_bstream_put_u16_le(&bs, doc->version);
    U_bstream_put_u16_le(&bs, 0);
    grphPutStrs(&bs, &writing);

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        if (writing.layouts[chunk].count > 0)
            grphPutChunk(&bs, &writing, (GrphChunk)chunk);
    }

    *length = (uint32_t)size;
    return DC_OK;
}
