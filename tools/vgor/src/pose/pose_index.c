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
#include "pose_inner.h"

#define POSE_ORDER_BIAS 32768u  /* an order, -32768 to 32767, as a key from 0 */

static int poseKeyBefore(const PoseKey *a, const PoseKey *b)
{
    uint32_t i;

    for (i = 0; i < 3; i++)
    {
        if (a->key[i] != b->key[i])
            return a->key[i] < b->key[i];
    }

    return 0;
}

static uint32_t poseLesser(uint32_t a, uint32_t b)
{
    if (a < b)
        return a;

    return b;
}

/* Merged bottom up, so keys alike keep the order they came in. */
static void poseSort(PoseKey *keys, PoseKey *scratch, uint32_t count)
{
    PoseKey *in = keys;
    PoseKey *out = scratch;
    PoseKey *swap;
    uint32_t width;
    uint32_t from;
    uint32_t middle;
    uint32_t end;
    uint32_t i;
    uint32_t j;
    uint32_t k;

    for (width = 1; width < count; width *= 2)
    {
        for (from = 0; from < count; from += 2 * width)
        {
            middle = poseLesser(from + width, count);
            end = poseLesser(from + 2 * width, count);
            i = from;
            j = middle;

            for (k = from; k < end; k++)
            {
                if (i < middle && (j >= end || !poseKeyBefore(&in[j], &in[i])))
                {
                    out[k] = in[i];
                    i++;
                }
                else
                {
                    out[k] = in[j];
                    j++;
                }
            }
        }

        swap = in;
        in = out;
        out = swap;
    }

    if (in != keys)
        Dc_memcpy(keys, in, count * (uint32_t)sizeof(PoseKey));
}

uint32_t PoseIndex_Run(const GrphDoc *doc, GrphChunk chunk, uint32_t first, uint32_t count, const void **records)
{
    uint32_t held = doc->chunks[chunk].count;

    *records = 0;

    if (count == 0 || first > held || count > held - first)
        return 0;

    *records = (const uint8_t *)doc->chunks[chunk].records + (uint64_t)first * Grph_ChunkSpec(chunk)->structSize;
    return count;
}

/* Room for count keys, zeroed. */
static DcStatus poseKeys(PoseIds *ids, uint32_t count, Arena *arena)
{
    ids->count = count;
    ids->keys = 0;

    if (count == 0)
        return DC_OK;

    ids->keys = Arena_Alloc(arena, count * (uint32_t)sizeof(PoseKey), sizeof(uint32_t));

    if (!ids->keys)
        return DC_ERR_NO_SPACE;

    Dc_memset(ids->keys, 0, count * (uint32_t)sizeof(PoseKey));
    return DC_OK;
}

/* The keys in their order, sorted in scratch room given back after. */
static DcStatus poseSortKeys(PoseIds *ids, Arena *arena)
{
    ArenaMark mark = Arena_Mark(arena);
    PoseKey *scratch;

    if (ids->count < 2)
        return DC_OK;

    scratch = Arena_Alloc(arena, ids->count * (uint32_t)sizeof(PoseKey), sizeof(uint32_t));

    if (!scratch)
        return DC_ERR_NO_SPACE;

    poseSort(ids->keys, scratch, ids->count);
    Arena_Rewind(arena, mark);
    return DC_OK;
}

/* Every record of chunk, whose first member is its id, by id. */
static DcStatus poseIdsOf(const GrphDoc *doc, GrphChunk chunk, Arena *arena, PoseIds *ids)
{
    const uint8_t *records = doc->chunks[chunk].records;
    uint32_t size = Grph_ChunkSpec(chunk)->structSize;
    uint32_t count = doc->chunks[chunk].count;
    uint32_t i;

    if (poseKeys(ids, count, arena) != DC_OK)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < count; i++)
    {
        Dc_memcpy(&ids->keys[i].key[0], records + (uint64_t)i * size, sizeof(uint32_t));
        ids->keys[i].record = i;
    }

    return poseSortKeys(ids, arena);
}

static void poseMember(PoseKey *key, uint32_t group, int16_t order, uint32_t id, uint32_t record,
                       PoseMemberKind kind)
{
    key->key[0] = group;
    key->key[1] = (uint32_t)((int32_t)order + (int32_t)POSE_ORDER_BIAS);
    key->key[2] = id;
    key->record = record;
    key->kind = kind;
}

static DcStatus poseMembersOf(const GrphDoc *doc, Arena *arena, PoseIds *ids)
{
    const GrphPath *paths = doc->chunks[GRPH_PATH].records;
    const GrphLabel *labels = doc->chunks[GRPH_TEXT].records;
    const GrphGroup *groups = doc->chunks[GRPH_GRUP].records;
    const GrphInstance *instances = doc->chunks[GRPH_INST].records;
    uint32_t count = doc->chunks[GRPH_PATH].count + doc->chunks[GRPH_TEXT].count + doc->chunks[GRPH_GRUP].count +
                     doc->chunks[GRPH_INST].count;
    uint32_t n = 0;
    uint32_t i;

    if (poseKeys(ids, count, arena) != DC_OK)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < doc->chunks[GRPH_PATH].count; i++)
    {
        poseMember(&ids->keys[n], paths[i].group, paths[i].order, paths[i].id, i, POSE_MEMBER_PATH);
        n++;
    }

    for (i = 0; i < doc->chunks[GRPH_TEXT].count; i++)
    {
        poseMember(&ids->keys[n], labels[i].group, labels[i].order, labels[i].id, i, POSE_MEMBER_LABEL);
        n++;
    }

    for (i = 0; i < doc->chunks[GRPH_GRUP].count; i++)
    {
        poseMember(&ids->keys[n], groups[i].parent, groups[i].order, groups[i].id, i, POSE_MEMBER_GROUP);
        n++;
    }

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        poseMember(&ids->keys[n], instances[i].group, instances[i].order, instances[i].id, i, POSE_MEMBER_INSTANCE);
        n++;
    }

    return poseSortKeys(ids, arena);
}

DcStatus PoseIndex_Build(const GrphDoc *doc, Arena *arena, PoseIndex *index)
{
    DcStatus status;

    index->doc = doc;
    status = poseIdsOf(doc, GRPH_PNTS, arena, &index->points);

    if (status == DC_OK)
        status = poseIdsOf(doc, GRPH_STYL, arena, &index->styles);

    if (status == DC_OK)
        status = poseIdsOf(doc, GRPH_TSTY, arena, &index->textStyles);

    if (status == DC_OK)
        status = poseIdsOf(doc, GRPH_PATH, arena, &index->paths);

    if (status == DC_OK)
        status = poseIdsOf(doc, GRPH_GRUP, arena, &index->groups);

    if (status == DC_OK)
        status = poseIdsOf(doc, GRPH_SYMB, arena, &index->symbols);

    if (status == DC_OK)
        status = poseMembersOf(doc, arena, &index->members);

    return status;
}

/* The first key past every key of value. */
static uint32_t poseAfter(const PoseIds *ids, uint32_t value)
{
    uint32_t low = 0;
    uint32_t high = ids->count;
    uint32_t middle;

    while (low < high)
    {
        middle = low + (high - low) / 2;

        if (ids->keys[middle].key[0] <= value)
            low = middle + 1;
        else
            high = middle;
    }

    return low;
}

uint32_t PoseIndex_Find(const PoseIds *ids, uint32_t id)
{
    uint32_t after = poseAfter(ids, id);

    if (after == 0 || ids->keys[after - 1].key[0] != id)
        return POSE_NONE;

    return ids->keys[after - 1].record;
}

uint32_t PoseIndex_Members(const PoseIndex *index, uint32_t group, const PoseKey **members)
{
    uint32_t after = poseAfter(&index->members, group);
    uint32_t first = 0;

    if (group > 0)
        first = poseAfter(&index->members, group - 1);

    *members = 0;

    if (after == first)
        return 0;

    *members = &index->members.keys[first];
    return after - first;
}
