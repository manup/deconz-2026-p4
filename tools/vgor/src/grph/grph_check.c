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

#define GRPH_NOT_FOUND 0xFFFFFFFFu
#define GRPH_PLACED (GRPH_KIND_BIT(GRPH_KIND_GROUP) | GRPH_KIND_BIT(GRPH_KIND_INSTANCE))
#define GRPH_DRAWN (GRPH_KIND_BIT(GRPH_KIND_PATH) | GRPH_KIND_BIT(GRPH_KIND_GROUP) | \
                    GRPH_KIND_BIT(GRPH_KIND_LABEL) | GRPH_KIND_BIT(GRPH_KIND_INSTANCE))

/* A key and what it leads to, in the order met: sorted by key, then by that order. */
typedef struct GrphKeyed
{
    uint32_t key;
    uint32_t order;
    uint32_t value;
} GrphKeyed;

typedef struct GrphIndex
{
    GrphKeyed *items;
    uint32_t count;
} GrphIndex;

typedef struct GrphObject
{
    GrphObjectKind kind;
    GrphChunk chunk;
    uint32_t record;
} GrphObject;

typedef struct GrphChecking
{
    const GrphDoc *doc;
    Arena *scratch;
    GrphProblemSink sink;
    void *context;
    uint32_t problems;
    GrphObject *objects;
    uint32_t objectCount;
    GrphIndex byId;             /* every object by its id: the last of an id is the one found */
    uint32_t kindsPresent;
} GrphChecking;

static void grphTell(GrphChecking *checking, GrphProblemKind kind, GrphChunk chunk, uint32_t record,
                     uint32_t field, uint32_t value)
{
    GrphProblem problem;

    problem.kind = kind;
    problem.chunk = chunk;
    problem.record = record;
    problem.field = field;
    problem.value = value;
    checking->sink(checking->context, &problem);
    checking->problems++;
}

static int grphKeyedBefore(const GrphKeyed *a, const GrphKeyed *b)
{
    if (a->key != b->key)
        return a->key < b->key;

    return a->order < b->order;
}

static void grphSort(GrphKeyed *items, GrphKeyed *spare, uint32_t count)
{
    GrphKeyed *from = items;
    GrphKeyed *to = spare;
    GrphKeyed *swap;
    uint32_t width;
    uint32_t start;
    uint32_t middle;
    uint32_t end;
    uint32_t a;
    uint32_t b;
    uint32_t k;

    for (width = 1; width < count; width *= 2)
    {
        for (start = 0; start < count; start += 2 * width)
        {
            middle = start + width;
            end = start + 2 * width;

            if (middle > count)
                middle = count;

            if (end > count)
                end = count;

            a = start;
            b = middle;

            for (k = start; k < end; k++)
            {
                if (a < middle && (b >= end || !grphKeyedBefore(&from[b], &from[a])))
                {
                    to[k] = from[a];
                    a++;
                }
                else
                {
                    to[k] = from[b];
                    b++;
                }
            }
        }

        swap = from;
        from = to;
        to = swap;
    }

    if (from != items)
        Dc_memcpy(items, from, count * (uint32_t)sizeof(GrphKeyed));
}

static DcStatus grphIndexInit(GrphChecking *checking, GrphIndex *index, uint32_t capacity)
{
    index->count = 0;
    index->items = Arena_Alloc(checking->scratch, (capacity + 1) * (uint32_t)sizeof(GrphKeyed), 8);

    if (!index->items)
        return DC_ERR_NO_SPACE;

    return DC_OK;
}

static void grphIndexAdd(GrphIndex *index, uint32_t key, uint32_t value)
{
    index->items[index->count].key = key;
    index->items[index->count].order = index->count;
    index->items[index->count].value = value;
    index->count++;
}

static DcStatus grphIndexSort(GrphChecking *checking, GrphIndex *index)
{
    GrphKeyed *spare = Arena_Alloc(checking->scratch, (index->count + 1) * (uint32_t)sizeof(GrphKeyed), 8);

    if (!spare)
        return DC_ERR_NO_SPACE;

    grphSort(index->items, spare, index->count);
    return DC_OK;
}

/* The value of the last item met with key, or GRPH_NOT_FOUND. */
static uint32_t grphIndexFind(const GrphIndex *index, uint32_t key)
{
    uint32_t low = 0;
    uint32_t high = index->count;
    uint32_t middle;

    while (low < high)
    {
        middle = low + (high - low) / 2;

        if (index->items[middle].key <= key)
            low = middle + 1;
        else
            high = middle;
    }

    if (low == 0 || index->items[low - 1].key != key)
        return GRPH_NOT_FOUND;

    return index->items[low - 1].value;
}

static uint32_t grphIndexDistinct(const GrphIndex *index)
{
    uint32_t distinct = 0;
    uint32_t i;

    for (i = 0; i < index->count; i++)
    {
        if (i == 0 || index->items[i].key != index->items[i - 1].key)
            distinct++;
    }

    return distinct;
}

static GrphMember grphMember(const GrphDoc *doc, GrphChunk chunk, uint32_t record, uint32_t field)
{
    GrphMember members[GRPH_FIELDS_MAX];

    GrphSpec_Bind(chunk, GrphSpec_Record(doc, chunk, record), members);
    return members[field];
}

static uint32_t grphValue(const GrphDoc *doc, GrphChunk chunk, uint32_t record, uint32_t field)
{
    GrphMember member = grphMember(doc, chunk, record, field);

    return GrphSpec_GetU32(&member);
}

static int grphRunInside(const GrphDoc *doc, GrphChunk chunk, uint32_t record, uint32_t run,
                         uint32_t *first, uint32_t *count)
{
    const GrphRun *spec = &Grph_ChunkSpec(chunk)->runs[run];

    *first = grphValue(doc, chunk, record, spec->firstField);
    *count = grphValue(doc, chunk, record, spec->countField);
    return (uint64_t)*first + *count <= doc->chunks[spec->chunk].count;
}

static uint32_t grphFieldOf(GrphChunk chunk, const char *name)
{
    const GrphChunkSpec *spec = Grph_ChunkSpec(chunk);
    uint32_t i;

    for (i = 0; i < spec->fieldCount; i++)
    {
        if (spec->fields[i].name && Dc_streq(spec->fields[i].name, name))
            return i;
    }

    return GRPH_FIELD_NONE;
}

static void grphCheckRuns(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    const GrphChunkSpec *spec;
    const GrphTimeline *timeline;
    uint32_t chunk;
    uint32_t first;
    uint32_t count;
    uint32_t i;
    uint32_t r;
    uint32_t t;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        spec = Grph_ChunkSpec((GrphChunk)chunk);

        if (chunk == GRPH_TRAK)
            continue;

        for (i = 0; i < doc->chunks[chunk].count; i++)
        {
            for (r = 0; r < spec->runCount; r++)
            {
                if (!grphRunInside(doc, (GrphChunk)chunk, i, r, &first, &count))
                    grphTell(checking, GRPH_PROBLEM_RUN_PAST_CHUNK, (GrphChunk)chunk, i, spec->runs[r].firstField, first);
            }
        }
    }

    for (i = 0; i < doc->chunks[GRPH_TIME].count; i++)
    {
        timeline = GrphSpec_Record(doc, GRPH_TIME, i);

        if (!grphRunInside(doc, GRPH_TIME, i, 0, &first, &count))
            continue;

        for (t = timeline->first; t < timeline->first + timeline->count; t++)
        {
            if (!grphRunInside(doc, GRPH_TRAK, t, 0, &first, &count))
                grphTell(checking, GRPH_PROBLEM_RUN_PAST_CHUNK, GRPH_TRAK, t, Grph_ChunkSpec(GRPH_TRAK)->runs[0].firstField,
                         first);
        }
    }
}

static void grphAddObject(GrphChecking *checking, GrphObjectKind kind, GrphChunk chunk, uint32_t record)
{
    GrphObject *object = &checking->objects[checking->objectCount];

    object->kind = kind;
    object->chunk = chunk;
    object->record = record;
    checking->objectCount++;
}

static void grphAddChunk(GrphChecking *checking, GrphObjectKind kind, GrphChunk chunk)
{
    uint32_t i;

    for (i = 0; i < checking->doc->chunks[chunk].count; i++)
        grphAddObject(checking, kind, chunk, i);
}

/* The objects of runs, of each parent whose run is inside its chunk. */
static void grphAddRuns(GrphChecking *checking, GrphObjectKind kind, GrphChunk parent)
{
    GrphChunk chunk = Grph_ChunkSpec(parent)->runs[0].chunk;
    uint32_t first;
    uint32_t count;
    uint32_t i;
    uint32_t k;

    for (i = 0; i < checking->doc->chunks[parent].count; i++)
    {
        if (!grphRunInside(checking->doc, parent, i, 0, &first, &count))
            continue;

        for (k = first; k < first + count; k++)
            grphAddObject(checking, kind, chunk, k);
    }
}

static uint32_t grphRunTotal(const GrphDoc *doc, GrphChunk parent)
{
    uint64_t total = 0;
    uint32_t first;
    uint32_t count;
    uint32_t i;

    for (i = 0; i < doc->chunks[parent].count; i++)
    {
        if (grphRunInside(doc, parent, i, 0, &first, &count))
            total += count;
    }

    if (total > 0x0FFFFFFFu)
        return 0x0FFFFFFFu;

    return (uint32_t)total;
}

static DcStatus grphCollectObjects(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    uint64_t capacity;
    uint32_t id;
    uint32_t i;
    DcStatus status;

    capacity = (uint64_t)doc->chunks[GRPH_PNTS].count + doc->chunks[GRPH_STYL].count + doc->chunks[GRPH_TSTY].count +
               doc->chunks[GRPH_PATH].count + doc->chunks[GRPH_GRUP].count + doc->chunks[GRPH_TEXT].count +
               doc->chunks[GRPH_SYMB].count + grphRunTotal(doc, GRPH_SYMB) + doc->chunks[GRPH_INST].count +
               doc->chunks[GRPH_EMIT].count + doc->chunks[GRPH_TIME].count + doc->chunks[GRPH_STMC].count +
               grphRunTotal(doc, GRPH_STMC);

    if (capacity > 0x0FFFFFFFu)
        return DC_ERR_NO_SPACE;

    checking->objects = Arena_Alloc(checking->scratch, ((uint32_t)capacity + 1) * (uint32_t)sizeof(GrphObject), 8);

    if (!checking->objects)
        return DC_ERR_NO_SPACE;

    grphAddChunk(checking, GRPH_KIND_POINT, GRPH_PNTS);
    grphAddChunk(checking, GRPH_KIND_STYLE, GRPH_STYL);
    grphAddChunk(checking, GRPH_KIND_TEXT_STYLE, GRPH_TSTY);
    grphAddChunk(checking, GRPH_KIND_PATH, GRPH_PATH);
    grphAddChunk(checking, GRPH_KIND_GROUP, GRPH_GRUP);
    grphAddChunk(checking, GRPH_KIND_LABEL, GRPH_TEXT);
    grphAddChunk(checking, GRPH_KIND_SYMBOL, GRPH_SYMB);
    grphAddRuns(checking, GRPH_KIND_INPUT, GRPH_SYMB);
    grphAddChunk(checking, GRPH_KIND_INSTANCE, GRPH_INST);
    grphAddChunk(checking, GRPH_KIND_EVENT, GRPH_EMIT);
    grphAddChunk(checking, GRPH_KIND_TIMELINE, GRPH_TIME);
    grphAddChunk(checking, GRPH_KIND_MACHINE, GRPH_STMC);
    grphAddRuns(checking, GRPH_KIND_STATE, GRPH_STMC);

    status = grphIndexInit(checking, &checking->byId, checking->objectCount);

    if (status != DC_OK)
        return status;

    for (i = 0; i < checking->objectCount; i++)
    {
        id = grphValue(doc, checking->objects[i].chunk, checking->objects[i].record, 0);

        if (id != 0)
        {
            grphIndexAdd(&checking->byId, id, i);
            checking->kindsPresent |= GRPH_KIND_BIT(checking->objects[i].kind);
        }
    }

    return grphIndexSort(checking, &checking->byId);
}

static void grphCheckIds(GrphChecking *checking)
{
    const GrphKeyed *items = checking->byId.items;
    const GrphObject *object;
    uint32_t i;

    for (i = 0; i < checking->objectCount; i++)
    {
        object = &checking->objects[i];

        if (grphValue(checking->doc, object->chunk, object->record, 0) == 0)
            grphTell(checking, GRPH_PROBLEM_ID_ZERO, object->chunk, object->record, 0, 0);
    }

    for (i = 1; i < checking->byId.count; i++)
    {
        if (items[i].key != items[i - 1].key)
            continue;

        object = &checking->objects[items[i].value];
        grphTell(checking, GRPH_PROBLEM_ID_TWICE, object->chunk, object->record, 0, items[i].key);
    }
}

/* A reference of a record's field: to an object of one of kinds, or 0 where optional. */
static void grphRef(GrphChecking *checking, GrphChunk chunk, uint32_t record, const char *name, uint32_t kinds,
                    int isOptional)
{
    uint32_t field = grphFieldOf(chunk, name);
    uint32_t id = grphValue(checking->doc, chunk, record, field);
    uint32_t found;

    if (id == 0)
    {
        if (!isOptional)
            grphTell(checking, GRPH_PROBLEM_REFERENCE_NONE, chunk, record, field, 0);

        return;
    }

    found = grphIndexFind(&checking->byId, id);

    if (found == GRPH_NOT_FOUND || (kinds & GRPH_KIND_BIT(checking->objects[found].kind)) == 0)
        grphTell(checking, GRPH_PROBLEM_REFERENCE_WRONG_KIND, chunk, record, field, id);
}

static void grphCheckSegments(GrphChecking *checking, uint32_t path)
{
    const GrphSegment *segment;
    uint32_t first;
    uint32_t count;
    uint32_t s;

    if (!grphRunInside(checking->doc, GRPH_PATH, path, 0, &first, &count))
        return;

    for (s = first; s < first + count; s++)
    {
        segment = GrphSpec_Record(checking->doc, GRPH_SEGS, s);

        if (segment->kind < GRPH_SEGMENT_LINE || segment->kind > GRPH_SEGMENT_MOVE)
            grphTell(checking, GRPH_PROBLEM_SEGMENT_KIND, GRPH_SEGS, s, grphFieldOf(GRPH_SEGS, "kind"), segment->kind);

        grphRef(checking, GRPH_SEGS, s, "p1", GRPH_KIND_BIT(GRPH_KIND_POINT), 0);

        if (segment->kind == GRPH_SEGMENT_ARC || segment->kind == GRPH_SEGMENT_CUBIC)
            grphRef(checking, GRPH_SEGS, s, "p2", GRPH_KIND_BIT(GRPH_KIND_POINT), 0);

        if (segment->kind == GRPH_SEGMENT_CUBIC)
            grphRef(checking, GRPH_SEGS, s, "p3", GRPH_KIND_BIT(GRPH_KIND_POINT), 0);
    }
}

static void grphCheckDrawing(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    const GrphInstance *instance;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_PATH].count; i++)
    {
        grphRef(checking, GRPH_PATH, i, "group", GRPH_KIND_BIT(GRPH_KIND_GROUP), 1);
        grphRef(checking, GRPH_PATH, i, "style", GRPH_KIND_BIT(GRPH_KIND_STYLE), 0);
        grphRef(checking, GRPH_PATH, i, "start", GRPH_KIND_BIT(GRPH_KIND_POINT), 0);
        grphCheckSegments(checking, i);
    }

    for (i = 0; i < doc->chunks[GRPH_GRUP].count; i++)
    {
        grphRef(checking, GRPH_GRUP, i, "parent", GRPH_KIND_BIT(GRPH_KIND_GROUP), 1);
        grphRef(checking, GRPH_GRUP, i, "origin", GRPH_KIND_BIT(GRPH_KIND_POINT), 1);
        grphRef(checking, GRPH_GRUP, i, "clip", GRPH_KIND_BIT(GRPH_KIND_PATH), 1);
    }

    for (i = 0; i < doc->chunks[GRPH_TEXT].count; i++)
    {
        grphRef(checking, GRPH_TEXT, i, "group", GRPH_KIND_BIT(GRPH_KIND_GROUP), 1);
        grphRef(checking, GRPH_TEXT, i, "style", GRPH_KIND_BIT(GRPH_KIND_TEXT_STYLE), 0);
        grphRef(checking, GRPH_TEXT, i, "anchor", GRPH_KIND_BIT(GRPH_KIND_POINT), 0);
        grphRef(checking, GRPH_TEXT, i, "input", GRPH_KIND_BIT(GRPH_KIND_INPUT), 1);
    }

    for (i = 0; i < doc->chunks[GRPH_SYMB].count; i++)
        grphRef(checking, GRPH_SYMB, i, "root", GRPH_KIND_BIT(GRPH_KIND_GROUP), 0);

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        instance = GrphSpec_Record(doc, GRPH_INST, i);
        grphRef(checking, GRPH_INST, i, "group", GRPH_KIND_BIT(GRPH_KIND_GROUP), 1);
        grphRef(checking, GRPH_INST, i, "symbol", GRPH_KIND_BIT(GRPH_KIND_SYMBOL), 1);
        grphRef(checking, GRPH_INST, i, "position", GRPH_KIND_BIT(GRPH_KIND_POINT), 0);

        if (instance->symbol == 0 && doc->texts[instance->file].length == 0)
            grphTell(checking, GRPH_PROBLEM_INSTANCE_EMPTY, GRPH_INST, i, GRPH_FIELD_NONE, 0);
    }

    for (i = 0; i < doc->chunks[GRPH_TAGS].count; i++)
        grphRef(checking, GRPH_TAGS, i, "object", checking->kindsPresent, 0);

    for (i = 0; i < doc->chunks[GRPH_HITS].count; i++)
    {
        grphRef(checking, GRPH_HITS, i, "object", GRPH_DRAWN, 0);
        grphRef(checking, GRPH_HITS, i, "input", GRPH_KIND_BIT(GRPH_KIND_INPUT), 0);
    }
}

/* A track's or a drive's property, and its object of a kind the property may be of. */
static void grphCheckProperty(GrphChecking *checking, GrphChunk chunk, uint32_t record)
{
    uint16_t code = (uint16_t)grphValue(checking->doc, chunk, record, grphFieldOf(chunk, "property"));
    const GrphProperty *property = Grph_PropertyByCode(code);

    if (!property)
    {
        grphTell(checking, GRPH_PROBLEM_PROPERTY_UNKNOWN, chunk, record, grphFieldOf(chunk, "property"), code);
        return;
    }

    grphRef(checking, chunk, record, "object", property->kinds, 0);
}

static void grphCheckBehaviour(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    uint32_t first;
    uint32_t count;
    uint32_t i;
    uint32_t k;

    for (i = 0; i < doc->chunks[GRPH_TIME].count; i++)
    {
        grphRef(checking, GRPH_TIME, i, "symbol", GRPH_KIND_BIT(GRPH_KIND_SYMBOL), 0);

        if (!grphRunInside(doc, GRPH_TIME, i, 0, &first, &count))
            continue;

        for (k = first; k < first + count; k++)
            grphCheckProperty(checking, GRPH_TRAK, k);
    }

    for (i = 0; i < doc->chunks[GRPH_STMC].count; i++)
    {
        grphRef(checking, GRPH_STMC, i, "symbol", GRPH_KIND_BIT(GRPH_KIND_SYMBOL), 0);
        grphRef(checking, GRPH_STMC, i, "initial", GRPH_KIND_BIT(GRPH_KIND_STATE), 0);

        if (grphRunInside(doc, GRPH_STMC, i, 0, &first, &count))
        {
            for (k = first; k < first + count; k++)
            {
                grphRef(checking, GRPH_STAT, k, "timeline", GRPH_KIND_BIT(GRPH_KIND_TIMELINE), 1);
                grphRef(checking, GRPH_STAT, k, "input", GRPH_KIND_BIT(GRPH_KIND_INPUT), 1);
                grphRef(checking, GRPH_STAT, k, "next", GRPH_KIND_BIT(GRPH_KIND_STATE), 1);
                grphRef(checking, GRPH_STAT, k, "event", GRPH_KIND_BIT(GRPH_KIND_EVENT), 1);
            }
        }

        if (grphRunInside(doc, GRPH_STMC, i, 1, &first, &count))
        {
            for (k = first; k < first + count; k++)
            {
                grphRef(checking, GRPH_TRAN, k, "from", GRPH_KIND_BIT(GRPH_KIND_STATE), 1);
                grphRef(checking, GRPH_TRAN, k, "to", GRPH_KIND_BIT(GRPH_KIND_STATE), 0);
                grphRef(checking, GRPH_TRAN, k, "input", GRPH_KIND_BIT(GRPH_KIND_INPUT), 0);
                grphRef(checking, GRPH_TRAN, k, "event", GRPH_KIND_BIT(GRPH_KIND_EVENT), 1);
            }
        }
    }

    for (i = 0; i < doc->chunks[GRPH_DRIV].count; i++)
    {
        grphRef(checking, GRPH_DRIV, i, "input", GRPH_KIND_BIT(GRPH_KIND_INPUT), 0);
        grphCheckProperty(checking, GRPH_DRIV, i);
    }
}

typedef struct GrphCycles
{
    GrphIndex groups;           /* group records by id */
    GrphIndex roots;            /* symbol records by their root group */
    GrphIndex places;           /* the symbols a symbol places, by the placing symbol's id */
    uint32_t groupsDistinct;
} GrphCycles;

static const GrphGroup *grphGroup(const GrphChecking *checking, const GrphCycles *cycles, uint32_t id)
{
    uint32_t found = grphIndexFind(&cycles->groups, id);

    if (found == GRPH_NOT_FOUND)
        return 0;

    return GrphSpec_Record(checking->doc, GRPH_GRUP, found);
}

static void grphCheckGroupCycles(GrphChecking *checking, const GrphCycles *cycles)
{
    const GrphGroup *group;
    const GrphGroup *g;
    uint32_t n;
    uint32_t i;

    for (i = 0; i < checking->doc->chunks[GRPH_GRUP].count; i++)
    {
        group = GrphSpec_Record(checking->doc, GRPH_GRUP, i);
        g = grphGroup(checking, cycles, group->parent);

        for (n = 0; g && n <= cycles->groupsDistinct; n++)
        {
            if (g == group)
            {
                grphTell(checking, GRPH_PROBLEM_GROUP_CYCLE, GRPH_GRUP, i, grphFieldOf(GRPH_GRUP, "parent"), group->id);
                break;
            }

            g = grphGroup(checking, cycles, g->parent);
        }
    }
}

/* The symbol record a group is drawn in, by its parents up to a symbol's root. */
static uint32_t grphSymbolOfGroup(const GrphChecking *checking, const GrphCycles *cycles, uint32_t id)
{
    const GrphGroup *g = grphGroup(checking, cycles, id);
    uint32_t symbol;
    uint32_t n;

    for (n = 0; g && n <= cycles->groupsDistinct; n++)
    {
        symbol = grphIndexFind(&cycles->roots, g->id);

        if (symbol != GRPH_NOT_FOUND)
            return symbol;

        g = grphGroup(checking, cycles, g->parent);
    }

    return GRPH_NOT_FOUND;
}

static DcStatus grphIndexPlaces(GrphChecking *checking, GrphCycles *cycles)
{
    const GrphDoc *doc = checking->doc;
    const GrphInstance *instance;
    const GrphSymbol *inside;
    uint32_t symbol;
    uint32_t i;
    DcStatus status;

    status = grphIndexInit(checking, &cycles->places, doc->chunks[GRPH_INST].count);

    if (status != DC_OK)
        return status;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        instance = GrphSpec_Record(doc, GRPH_INST, i);
        symbol = grphSymbolOfGroup(checking, cycles, instance->group);

        if (symbol == GRPH_NOT_FOUND || instance->symbol == 0)
            continue;

        inside = GrphSpec_Record(doc, GRPH_SYMB, symbol);
        grphIndexAdd(&cycles->places, inside->id, instance->symbol);
    }

    return grphIndexSort(checking, &cycles->places);
}

/* The first of the places a placing symbol's id has, past those of lower ids. */
static uint32_t grphPlacesFrom(const GrphIndex *places, uint32_t id)
{
    uint32_t low = 0;
    uint32_t high = places->count;
    uint32_t middle;

    while (low < high)
    {
        middle = low + (high - low) / 2;

        if (places->items[middle].key < id)
            low = middle + 1;
        else
            high = middle;
    }

    return low;
}

static int grphSeenHas(const uint32_t *seen, uint32_t seenCount, uint32_t id)
{
    uint32_t i;

    for (i = 0; i < seenCount; i++)
    {
        if (seen[i] == id)
            return 1;
    }

    return 0;
}

static uint32_t grphPushPlaces(const GrphIndex *places, uint32_t id, uint32_t *todo, uint32_t todoCount)
{
    uint32_t k;

    for (k = grphPlacesFrom(places, id); k < places->count && places->items[k].key == id; k++)
    {
        todo[todoCount] = places->items[k].value;
        todoCount++;
    }

    return todoCount;
}

static DcStatus grphCheckSymbolCycles(GrphChecking *checking, const GrphCycles *cycles)
{
    const GrphSymbol *symbol;
    uint32_t *todo;
    uint32_t *seen;
    uint32_t todoCount;
    uint32_t seenCount;
    uint32_t next;
    uint32_t i;

    todo = Arena_Alloc(checking->scratch, (2 * cycles->places.count + 1) * (uint32_t)sizeof(uint32_t), 8);
    seen = Arena_Alloc(checking->scratch, (cycles->places.count + 1) * (uint32_t)sizeof(uint32_t), 8);

    if (!todo || !seen)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < checking->doc->chunks[GRPH_SYMB].count; i++)
    {
        symbol = GrphSpec_Record(checking->doc, GRPH_SYMB, i);
        seenCount = 0;
        todoCount = grphPushPlaces(&cycles->places, symbol->id, todo, 0);

        while (todoCount > 0)
        {
            todoCount--;
            next = todo[todoCount];

            if (next == symbol->id)
            {
                grphTell(checking, GRPH_PROBLEM_SYMBOL_PLACES_ITSELF, GRPH_SYMB, i, GRPH_FIELD_NONE, symbol->id);
                break;
            }

            if (grphSeenHas(seen, seenCount, next))
                continue;

            seen[seenCount] = next;
            seenCount++;
            todoCount = grphPushPlaces(&cycles->places, next, todo, todoCount);
        }
    }

    return DC_OK;
}

static DcStatus grphCheckCycles(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    const GrphGroup *group;
    const GrphSymbol *symbol;
    GrphCycles cycles;
    uint32_t i;
    DcStatus status;

    status = grphIndexInit(checking, &cycles.groups, doc->chunks[GRPH_GRUP].count);

    if (status == DC_OK)
        status = grphIndexInit(checking, &cycles.roots, doc->chunks[GRPH_SYMB].count);

    if (status != DC_OK)
        return status;

    for (i = 0; i < doc->chunks[GRPH_GRUP].count; i++)
    {
        group = GrphSpec_Record(doc, GRPH_GRUP, i);
        grphIndexAdd(&cycles.groups, group->id, i);
    }

    for (i = 0; i < doc->chunks[GRPH_SYMB].count; i++)
    {
        symbol = GrphSpec_Record(doc, GRPH_SYMB, i);
        grphIndexAdd(&cycles.roots, symbol->root, i);
    }

    status = grphIndexSort(checking, &cycles.groups);

    if (status == DC_OK)
        status = grphIndexSort(checking, &cycles.roots);

    if (status != DC_OK)
        return status;

    cycles.groupsDistinct = grphIndexDistinct(&cycles.groups);
    grphCheckGroupCycles(checking, &cycles);
    status = grphIndexPlaces(checking, &cycles);

    if (status != DC_OK)
        return status;

    return grphCheckSymbolCycles(checking, &cycles);
}

DcStatus Grph_Check(const GrphDoc *doc, Arena *scratch, GrphProblemSink sink, void *context, uint32_t *count)
{
    GrphChecking checking;
    ArenaMark mark = Arena_Mark(scratch);
    DcStatus status;

    Dc_memset(&checking, 0, sizeof(checking));
    checking.doc = doc;
    checking.scratch = scratch;
    checking.sink = sink;
    checking.context = context;

    grphCheckRuns(&checking);
    status = grphCollectObjects(&checking);

    if (status == DC_OK)
    {
        grphCheckIds(&checking);
        grphCheckDrawing(&checking);
        grphCheckBehaviour(&checking);
        status = grphCheckCycles(&checking);
    }

    *count = checking.problems;
    Arena_Rewind(scratch, mark);
    return status;
}
