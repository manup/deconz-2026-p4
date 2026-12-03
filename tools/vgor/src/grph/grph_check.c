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
#define GRPH_ARRAY_COUNT(array) ((uint32_t)(sizeof(array) / sizeof((array)[0])))
#define GRPH_BIT(kind) GRPH_KIND_BIT(GRPH_KIND_##kind)

static const GrphReference s_references[] = {
    { GRPH_PATH, "group", GRPH_BIT(GROUP), 1 },
    { GRPH_PATH, "style", GRPH_BIT(STYLE), 0 },
    { GRPH_PATH, "start", GRPH_BIT(POINT), 0 },
    { GRPH_GRUP, "parent", GRPH_BIT(GROUP), 1 },
    { GRPH_GRUP, "origin", GRPH_BIT(POINT), 1 },
    { GRPH_GRUP, "clip", GRPH_BIT(PATH), 1 },
    { GRPH_TEXT, "group", GRPH_BIT(GROUP), 1 },
    { GRPH_TEXT, "style", GRPH_BIT(TEXT_STYLE), 0 },
    { GRPH_TEXT, "anchor", GRPH_BIT(POINT), 0 },
    { GRPH_TEXT, "input", GRPH_BIT(INPUT), 1 },
    { GRPH_SYMB, "root", GRPH_BIT(GROUP), 0 },
    { GRPH_INST, "group", GRPH_BIT(GROUP), 1 },
    { GRPH_INST, "symbol", GRPH_BIT(SYMBOL), 1 },
    { GRPH_INST, "position", GRPH_BIT(POINT), 0 },
    { GRPH_TAGS, "object", GRPH_KINDS_PRESENT, 0 },
    { GRPH_HITS, "object", GRPH_DRAWN, 0 },
    { GRPH_HITS, "input", GRPH_BIT(INPUT), 0 },
    { GRPH_TIME, "symbol", GRPH_BIT(SYMBOL), 0 },
    { GRPH_STMC, "symbol", GRPH_BIT(SYMBOL), 0 },
    { GRPH_STMC, "initial", GRPH_BIT(STATE), 0 },
    { GRPH_STAT, "timeline", GRPH_BIT(TIMELINE), 1 },
    { GRPH_STAT, "input", GRPH_BIT(INPUT), 1 },
    { GRPH_STAT, "next", GRPH_BIT(STATE), 1 },
    { GRPH_STAT, "event", GRPH_BIT(EVENT), 1 },
    { GRPH_TRAN, "from", GRPH_BIT(STATE), 1 },
    { GRPH_TRAN, "to", GRPH_BIT(STATE), 0 },
    { GRPH_TRAN, "input", GRPH_BIT(INPUT), 0 },
    { GRPH_TRAN, "event", GRPH_BIT(EVENT), 1 },
    { GRPH_DRIV, "input", GRPH_BIT(INPUT), 0 }
};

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

const GrphReference *GrphCheck_References(uint32_t *count)
{
    *count = GRPH_ARRAY_COUNT(s_references);
    return s_references;
}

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

static void *grphAlloc(GrphChecking *checking, uint64_t count, uint32_t size)
{
    void *at;

    if ((count + 1) * size > 0xFFFFFFFFu)
        return 0;

    at = Arena_Alloc(checking->scratch, (uint32_t)((count + 1) * size), 8);

    if (at)
        Dc_memset(at, 0, (uint32_t)((count + 1) * size));

    return at;
}

static int grphKeyedBefore(const GrphKeyed *a, const GrphKeyed *b)
{
    if (a->key != b->key)
        return a->key < b->key;

    return a->order < b->order;
}

static void grphMergeRuns(const GrphKeyed *from, GrphKeyed *to, uint32_t start, uint32_t middle, uint32_t end)
{
    uint32_t a = start;
    uint32_t b = middle;
    uint32_t k;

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

static void grphSort(GrphKeyed *items, GrphKeyed *spare, uint32_t count)
{
    GrphKeyed *from = items;
    GrphKeyed *to = spare;
    GrphKeyed *swap;
    uint32_t width;
    uint32_t start;
    uint32_t middle;
    uint32_t end;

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

            grphMergeRuns(from, to, start, middle, end);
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
    index->items = grphAlloc(checking, capacity, sizeof(GrphKeyed));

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
    GrphKeyed *spare = grphAlloc(checking, index->count, sizeof(GrphKeyed));

    if (!spare)
        return DC_ERR_NO_SPACE;

    grphSort(index->items, spare, index->count);
    return DC_OK;
}

/* The position of the first item whose key is not below key. */
static uint32_t grphIndexFrom(const GrphIndex *index, uint32_t key)
{
    uint32_t low = 0;
    uint32_t high = index->count;
    uint32_t middle;

    while (low < high)
    {
        middle = low + (high - low) / 2;

        if (index->items[middle].key < key)
            low = middle + 1;
        else
            high = middle;
    }

    return low;
}

/* The value of the last item met with key, or GRPH_NOT_FOUND. */
static uint32_t grphIndexFind(const GrphIndex *index, uint32_t key)
{
    uint32_t at = grphIndexFrom(index, key);
    uint32_t found = GRPH_NOT_FOUND;

    while (at < index->count && index->items[at].key == key)
    {
        found = index->items[at].value;
        at++;
    }

    return found;
}

static uint32_t grphValue(const GrphDoc *doc, GrphChunk chunk, uint32_t record, uint32_t field)
{
    GrphMember members[GRPH_FIELDS_MAX];

    if (field >= Grph_ChunkSpec(chunk)->fieldCount)
        return 0;

    GrphSpec_Bind(chunk, GrphSpec_Record(doc, chunk, record), members);
    return GrphSpec_GetU32(&members[field]);
}

static int grphRunInside(const GrphDoc *doc, GrphChunk chunk, uint32_t record, uint32_t run,
                         uint32_t *first, uint32_t *count)
{
    const GrphRun *spec = &Grph_ChunkSpec(chunk)->runs[run];

    *first = grphValue(doc, chunk, record, spec->firstField);
    *count = grphValue(doc, chunk, record, spec->countField);
    return (uint64_t)*first + *count <= doc->chunks[spec->chunk].count;
}

static void grphCheckRun(GrphChecking *checking, GrphChunk chunk, uint32_t record, uint32_t run)
{
    uint32_t first;
    uint32_t count;

    if (!grphRunInside(checking->doc, chunk, record, run, &first, &count))
        grphTell(checking, GRPH_PROBLEM_RUN_PAST_CHUNK, chunk, record, Grph_ChunkSpec(chunk)->runs[run].firstField,
                 first);
}

static void grphCheckRuns(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    const GrphChunkSpec *spec;
    uint32_t chunk;
    uint32_t first;
    uint32_t count;
    uint32_t i;
    uint32_t r;
    uint32_t t;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        spec = Grph_ChunkSpec((GrphChunk)chunk);

        for (i = 0; i < doc->chunks[chunk].count && chunk != GRPH_TRAK; i++)
        {
            for (r = 0; r < spec->runCount; r++)
                grphCheckRun(checking, (GrphChunk)chunk, i, r);
        }
    }

    for (i = 0; i < doc->chunks[GRPH_TIME].count; i++)
    {
        if (!grphRunInside(doc, GRPH_TIME, i, 0, &first, &count))
            continue;

        for (t = first; t < first + count; t++)
            grphCheckRun(checking, GRPH_TRAK, t, 0);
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

static uint64_t grphRunTotal(const GrphDoc *doc, GrphChunk parent)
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

    return total;
}

static uint64_t grphObjectCapacity(const GrphDoc *doc)
{
    static const GrphChunk chunks[] = {
        GRPH_PNTS, GRPH_STYL, GRPH_TSTY, GRPH_PATH, GRPH_GRUP, GRPH_TEXT, GRPH_SYMB, GRPH_INST, GRPH_EMIT, GRPH_TIME,
        GRPH_STMC
    };
    uint64_t capacity = grphRunTotal(doc, GRPH_SYMB) + grphRunTotal(doc, GRPH_STMC);
    uint32_t i;

    for (i = 0; i < GRPH_ARRAY_COUNT(chunks); i++)
        capacity += doc->chunks[chunks[i]].count;

    return capacity;
}

static DcStatus grphCollectObjects(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    uint32_t id;
    uint32_t i;
    DcStatus status;

    checking->objects = grphAlloc(checking, grphObjectCapacity(doc), sizeof(GrphObject));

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

/* Each object of id 0, and each object whose id one met before it has, in their order. */
static DcStatus grphCheckIds(GrphChecking *checking)
{
    const GrphKeyed *items = checking->byId.items;
    const GrphObject *object;
    uint8_t *isTwice;
    uint32_t id;
    uint32_t i;

    isTwice = grphAlloc(checking, checking->objectCount, 1);

    if (!isTwice)
        return DC_ERR_NO_SPACE;

    for (i = 1; i < checking->byId.count; i++)
    {
        if (items[i].key == items[i - 1].key)
            isTwice[items[i].value] = 1;
    }

    for (i = 0; i < checking->objectCount; i++)
    {
        object = &checking->objects[i];
        id = grphValue(checking->doc, object->chunk, object->record, 0);

        if (id == 0)
            grphTell(checking, GRPH_PROBLEM_ID_ZERO, object->chunk, object->record, 0, 0);
        else if (isTwice[i])
            grphTell(checking, GRPH_PROBLEM_ID_TWICE, object->chunk, object->record, 0, id);
    }

    return DC_OK;
}

static void grphRef(GrphChecking *checking, GrphChunk chunk, uint32_t record, uint32_t field, uint32_t kinds,
                    int isOptional)
{
    uint32_t id = grphValue(checking->doc, chunk, record, field);
    uint32_t found;

    if (kinds == GRPH_KINDS_PRESENT)
        kinds = checking->kindsPresent;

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

/* The references of a record that the table names for its chunk. */
static void grphCheckReferences(GrphChecking *checking, GrphChunk chunk, uint32_t record)
{
    const GrphReference *reference;
    uint32_t i;

    for (i = 0; i < GRPH_ARRAY_COUNT(s_references); i++)
    {
        reference = &s_references[i];

        if (reference->chunk == chunk)
            grphRef(checking, chunk, record, GrphSpec_FieldIndex(chunk, reference->field), reference->kinds,
                    reference->isOptional);
    }
}

static void grphCheckSegments(GrphChecking *checking, uint32_t path)
{
    const GrphSegment *segment;
    uint32_t point = GRPH_BIT(POINT);
    uint32_t p1 = GrphSpec_FieldIndex(GRPH_SEGS, "p1");
    uint32_t first;
    uint32_t count;
    uint32_t s;

    if (!grphRunInside(checking->doc, GRPH_PATH, path, 0, &first, &count))
        return;

    for (s = first; s < first + count; s++)
    {
        segment = GrphSpec_Record(checking->doc, GRPH_SEGS, s);

        if (segment->kind < GRPH_SEGMENT_LINE || segment->kind > GRPH_SEGMENT_MOVE)
            grphTell(checking, GRPH_PROBLEM_SEGMENT_KIND, GRPH_SEGS, s, GrphSpec_FieldIndex(GRPH_SEGS, "kind"),
                     segment->kind);

        grphRef(checking, GRPH_SEGS, s, p1, point, 0);

        if (segment->kind == GRPH_SEGMENT_ARC || segment->kind == GRPH_SEGMENT_CUBIC)
            grphRef(checking, GRPH_SEGS, s, p1 + 1, point, 0);

        if (segment->kind == GRPH_SEGMENT_CUBIC)
            grphRef(checking, GRPH_SEGS, s, p1 + 2, point, 0);
    }
}

/* A track's or a drive's property, and its object of a kind the property may be of. */
static void grphCheckProperty(GrphChecking *checking, GrphChunk chunk, uint32_t record)
{
    uint32_t field = GrphSpec_FieldIndex(chunk, "property");
    uint16_t code = (uint16_t)grphValue(checking->doc, chunk, record, field);
    const GrphProperty *property = Grph_PropertyByCode(code);

    if (!property)
    {
        grphTell(checking, GRPH_PROBLEM_PROPERTY_UNKNOWN, chunk, record, field, code);
        return;
    }

    grphRef(checking, chunk, record, GrphSpec_FieldIndex(chunk, "object"), property->kinds, 0);
}

static void grphCheckRecords(GrphChecking *checking, GrphChunk chunk)
{
    uint32_t i;

    for (i = 0; i < checking->doc->chunks[chunk].count; i++)
        grphCheckReferences(checking, chunk, i);
}

/* The records of a parent's runs, of each whose run is inside its chunk. */
static void grphCheckRunRecords(GrphChecking *checking, GrphChunk parent, uint32_t record, uint32_t run)
{
    GrphChunk chunk = Grph_ChunkSpec(parent)->runs[run].chunk;
    uint32_t first;
    uint32_t count;
    uint32_t k;

    if (!grphRunInside(checking->doc, parent, record, run, &first, &count))
        return;

    for (k = first; k < first + count; k++)
    {
        if (chunk == GRPH_TRAK)
            grphCheckProperty(checking, chunk, k);
        else
            grphCheckReferences(checking, chunk, k);
    }
}

static void grphCheckDrawing(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    const GrphInstance *instance;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_PATH].count; i++)
    {
        grphCheckReferences(checking, GRPH_PATH, i);
        grphCheckSegments(checking, i);
    }

    grphCheckRecords(checking, GRPH_GRUP);
    grphCheckRecords(checking, GRPH_TEXT);
    grphCheckRecords(checking, GRPH_SYMB);

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        instance = GrphSpec_Record(doc, GRPH_INST, i);
        grphCheckReferences(checking, GRPH_INST, i);

        if (instance->symbol == 0 && doc->texts[instance->file].length == 0)
            grphTell(checking, GRPH_PROBLEM_INSTANCE_EMPTY, GRPH_INST, i, GRPH_FIELD_NONE, 0);
    }

    grphCheckRecords(checking, GRPH_TAGS);
    grphCheckRecords(checking, GRPH_HITS);
}

static void grphCheckBehaviour(GrphChecking *checking)
{
    const GrphDoc *doc = checking->doc;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_TIME].count; i++)
    {
        grphCheckReferences(checking, GRPH_TIME, i);
        grphCheckRunRecords(checking, GRPH_TIME, i, 0);
    }

    for (i = 0; i < doc->chunks[GRPH_STMC].count; i++)
    {
        grphCheckReferences(checking, GRPH_STMC, i);
        grphCheckRunRecords(checking, GRPH_STMC, i, 0);
        grphCheckRunRecords(checking, GRPH_STMC, i, 1);
    }

    for (i = 0; i < doc->chunks[GRPH_DRIV].count; i++)
    {
        grphCheckReferences(checking, GRPH_DRIV, i);
        grphCheckProperty(checking, GRPH_DRIV, i);
    }
}

/* Groups, each by the record of its parent; symbols placing symbols, each as an edge from
   the placing symbol's id to the placed one's. */
typedef struct GrphCycles
{
    uint32_t groupCount;
    uint32_t *parent;           /* a group record's parent's record, GRPH_NOT_FOUND for none */
    uint32_t *symbolOf;         /* the symbol record a group record is drawn in, GRPH_NOT_FOUND for none */
    uint8_t *isOnCycle;
    uint8_t *state;
    uint32_t *path;
    GrphIndex groups;           /* group records by their id */
    GrphIndex roots;            /* symbol records by their root group's id */
    GrphIndex places;           /* placed symbols' ids by their placing symbol's id */
} GrphCycles;

enum
{
    GRPH_WALK_NEW = 0,
    GRPH_WALK_ON_PATH,
    GRPH_WALK_DONE
};

static DcStatus grphLinkGroups(GrphChecking *checking, GrphCycles *cycles)
{
    const GrphDoc *doc = checking->doc;
    const GrphGroup *group;
    const GrphSymbol *symbol;
    uint32_t i;
    DcStatus status;

    cycles->groupCount = doc->chunks[GRPH_GRUP].count;
    cycles->parent = grphAlloc(checking, cycles->groupCount, sizeof(uint32_t));
    cycles->symbolOf = grphAlloc(checking, cycles->groupCount, sizeof(uint32_t));
    cycles->isOnCycle = grphAlloc(checking, cycles->groupCount, 1);
    cycles->state = grphAlloc(checking, cycles->groupCount, 1);
    cycles->path = grphAlloc(checking, cycles->groupCount, sizeof(uint32_t));
    status = grphIndexInit(checking, &cycles->groups, cycles->groupCount);

    if (status == DC_OK)
        status = grphIndexInit(checking, &cycles->roots, doc->chunks[GRPH_SYMB].count);

    if (status != DC_OK || !cycles->parent || !cycles->symbolOf || !cycles->isOnCycle || !cycles->state ||
        !cycles->path)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < cycles->groupCount; i++)
    {
        group = GrphSpec_Record(doc, GRPH_GRUP, i);
        grphIndexAdd(&cycles->groups, group->id, i);
    }

    for (i = 0; i < doc->chunks[GRPH_SYMB].count; i++)
    {
        symbol = GrphSpec_Record(doc, GRPH_SYMB, i);
        grphIndexAdd(&cycles->roots, symbol->root, i);
    }

    status = grphIndexSort(checking, &cycles->groups);

    if (status == DC_OK)
        status = grphIndexSort(checking, &cycles->roots);

    for (i = 0; i < cycles->groupCount && status == DC_OK; i++)
    {
        group = GrphSpec_Record(doc, GRPH_GRUP, i);
        cycles->parent[i] = grphIndexFind(&cycles->groups, group->parent);
    }

    return status;
}

/* Each group whose parents come round to it: walked once, from each group not yet met. */
static void grphCheckGroupCycles(GrphChecking *checking, GrphCycles *cycles)
{
    uint8_t *state = cycles->state;
    uint32_t pathLength;
    uint32_t start;
    uint32_t g;
    uint32_t k;

    for (start = 0; start < cycles->groupCount; start++)
    {
        pathLength = 0;
        g = start;

        while (g != GRPH_NOT_FOUND && state[g] == GRPH_WALK_NEW)
        {
            state[g] = GRPH_WALK_ON_PATH;
            cycles->path[pathLength] = g;
            pathLength++;
            g = cycles->parent[g];
        }

        if (g != GRPH_NOT_FOUND && state[g] == GRPH_WALK_ON_PATH)
        {
            for (k = pathLength; k > 0 && cycles->path[k - 1] != g; k--)
                cycles->isOnCycle[cycles->path[k - 1]] = 1;

            cycles->isOnCycle[g] = 1;
        }

        for (k = 0; k < pathLength; k++)
            state[cycles->path[k]] = GRPH_WALK_DONE;
    }

    for (g = 0; g < cycles->groupCount; g++)
    {
        if (cycles->isOnCycle[g])
            grphTell(checking, GRPH_PROBLEM_GROUP_CYCLE, GRPH_GRUP, g, GrphSpec_FieldIndex(GRPH_GRUP, "parent"),
                     ((const GrphGroup *)GrphSpec_Record(checking->doc, GRPH_GRUP, g))->id);
    }
}

/* Each group's symbol: its own or its nearest parent's that is a symbol's root. */
static void grphFindSymbols(const GrphChecking *checking, GrphCycles *cycles)
{
    const GrphGroup *group;
    uint8_t *state = cycles->state;
    uint32_t pathLength;
    uint32_t symbol;
    uint32_t start;
    uint32_t g;
    uint32_t k;

    Dc_memset(state, GRPH_WALK_NEW, cycles->groupCount);

    for (start = 0; start < cycles->groupCount; start++)
    {
        pathLength = 0;
        symbol = GRPH_NOT_FOUND;
        g = start;

        while (g != GRPH_NOT_FOUND && state[g] != GRPH_WALK_ON_PATH)
        {
            if (state[g] == GRPH_WALK_DONE)
            {
                symbol = cycles->symbolOf[g];
                break;
            }

            group = GrphSpec_Record(checking->doc, GRPH_GRUP, g);
            state[g] = GRPH_WALK_ON_PATH;
            cycles->path[pathLength] = g;
            pathLength++;
            symbol = grphIndexFind(&cycles->roots, group->id);

            if (symbol != GRPH_NOT_FOUND)
                break;

            g = cycles->parent[g];
        }

        for (k = 0; k < pathLength; k++)
        {
            cycles->symbolOf[cycles->path[k]] = symbol;
            state[cycles->path[k]] = GRPH_WALK_DONE;
        }
    }
}

static DcStatus grphIndexPlaces(GrphChecking *checking, GrphCycles *cycles)
{
    const GrphDoc *doc = checking->doc;
    const GrphInstance *instance;
    const GrphSymbol *inside;
    uint32_t group;
    uint32_t symbol;
    uint32_t i;
    DcStatus status;

    status = grphIndexInit(checking, &cycles->places, doc->chunks[GRPH_INST].count);

    if (status != DC_OK)
        return status;

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        instance = GrphSpec_Record(doc, GRPH_INST, i);
        group = grphIndexFind(&cycles->groups, instance->group);
        symbol = GRPH_NOT_FOUND;

        if (group != GRPH_NOT_FOUND)
            symbol = cycles->symbolOf[group];

        if (symbol == GRPH_NOT_FOUND || instance->symbol == 0)
            continue;

        inside = GrphSpec_Record(doc, GRPH_SYMB, symbol);
        grphIndexAdd(&cycles->places, inside->id, instance->symbol);
    }

    return grphIndexSort(checking, &cycles->places);
}

/* The places as a graph over the symbol ids they name, and which ids lie on a cycle of
   it: Tarjan's strongly connected components, walked without recursion. */
typedef struct GrphGraph
{
    const GrphIndex *places;
    uint32_t *ids;              /* every id the places name, ascending, once */
    uint32_t nodeCount;
    uint32_t *order;            /* when each node was first met, from 1; 0 not yet */
    uint32_t *low;
    uint32_t *stack;
    uint32_t stackCount;
    uint8_t *isStacked;
    uint8_t *isOnCycle;
    uint32_t *calls;            /* the walk: a node and the next of its places */
    uint32_t *callNext;
    uint32_t counter;
} GrphGraph;

static uint32_t grphNodeOf(const GrphGraph *graph, uint32_t id)
{
    uint32_t low = 0;
    uint32_t high = graph->nodeCount;
    uint32_t middle;

    while (low < high)
    {
        middle = low + (high - low) / 2;

        if (graph->ids[middle] < id)
            low = middle + 1;
        else
            high = middle;
    }

    if (low < graph->nodeCount && graph->ids[low] == id)
        return low;

    return GRPH_NOT_FOUND;
}

static DcStatus grphGraphInit(GrphChecking *checking, GrphGraph *graph, const GrphIndex *places)
{
    GrphIndex ids;
    uint32_t i;
    uint32_t n;
    DcStatus status;

    Dc_memset(graph, 0, sizeof(*graph));
    graph->places = places;
    status = grphIndexInit(checking, &ids, 2 * places->count);

    if (status != DC_OK)
        return status;

    for (i = 0; i < places->count; i++)
    {
        grphIndexAdd(&ids, places->items[i].key, 0);
        grphIndexAdd(&ids, places->items[i].value, 0);
    }

    status = grphIndexSort(checking, &ids);
    n = ids.count;
    graph->ids = grphAlloc(checking, n, sizeof(uint32_t));
    graph->order = grphAlloc(checking, n, sizeof(uint32_t));
    graph->low = grphAlloc(checking, n, sizeof(uint32_t));
    graph->stack = grphAlloc(checking, n, sizeof(uint32_t));
    graph->isStacked = grphAlloc(checking, n, 1);
    graph->isOnCycle = grphAlloc(checking, n, 1);
    graph->calls = grphAlloc(checking, n, sizeof(uint32_t));
    graph->callNext = grphAlloc(checking, n, sizeof(uint32_t));

    if (status != DC_OK || !graph->ids || !graph->order || !graph->low || !graph->stack || !graph->isStacked ||
        !graph->isOnCycle || !graph->calls || !graph->callNext)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < ids.count; i++)
    {
        if (i == 0 || ids.items[i].key != ids.items[i - 1].key)
        {
            graph->ids[graph->nodeCount] = ids.items[i].key;
            graph->nodeCount++;
        }
    }

    return DC_OK;
}

static void grphGraphEnter(GrphGraph *graph, uint32_t node, uint32_t *depth)
{
    graph->counter++;
    graph->order[node] = graph->counter;
    graph->low[node] = graph->counter;
    graph->stack[graph->stackCount] = node;
    graph->stackCount++;
    graph->isStacked[node] = 1;
    graph->calls[*depth] = node;
    graph->callNext[*depth] = grphIndexFrom(graph->places, graph->ids[node]);
    (*depth)++;
}

/* A node whose component is done: its members popped, marked when the component is a
   cycle, more than one node or one that places itself. */
static void grphGraphLeave(GrphGraph *graph, uint32_t node, int placesItself)
{
    uint32_t member;
    uint32_t size = 0;
    uint32_t top = graph->stackCount;

    if (graph->low[node] != graph->order[node])
        return;

    do
    {
        top--;
        size++;
    }
    while (graph->stack[top] != node);

    while (graph->stackCount > top)
    {
        graph->stackCount--;
        member = graph->stack[graph->stackCount];
        graph->isStacked[member] = 0;
        graph->isOnCycle[member] = size > 1 || placesItself;
    }
}

static int grphPlacesItself(const GrphGraph *graph, uint32_t node)
{
    uint32_t id = graph->ids[node];
    uint32_t k;

    for (k = grphIndexFrom(graph->places, id); k < graph->places->count && graph->places->items[k].key == id; k++)
    {
        if (graph->places->items[k].value == id)
            return 1;
    }

    return 0;
}

static void grphGraphWalk(GrphGraph *graph, uint32_t start)
{
    const GrphIndex *places = graph->places;
    uint32_t depth = 0;
    uint32_t node;
    uint32_t next;
    uint32_t k;

    grphGraphEnter(graph, start, &depth);

    while (depth > 0)
    {
        node = graph->calls[depth - 1];
        k = graph->callNext[depth - 1];

        if (k < places->count && places->items[k].key == graph->ids[node])
        {
            graph->callNext[depth - 1] = k + 1;
            next = grphNodeOf(graph, places->items[k].value);

            if (graph->order[next] == 0)
                grphGraphEnter(graph, next, &depth);
            else if (graph->isStacked[next] && graph->order[next] < graph->low[node])
                graph->low[node] = graph->order[next];

            continue;
        }

        depth--;
        grphGraphLeave(graph, node, grphPlacesItself(graph, node));

        if (depth > 0 && graph->low[node] < graph->low[graph->calls[depth - 1]])
            graph->low[graph->calls[depth - 1]] = graph->low[node];
    }
}

static DcStatus grphCheckSymbolCycles(GrphChecking *checking, const GrphCycles *cycles)
{
    const GrphSymbol *symbol;
    GrphGraph graph;
    uint32_t node;
    uint32_t i;
    DcStatus status;

    status = grphGraphInit(checking, &graph, &cycles->places);

    if (status != DC_OK)
        return status;

    for (node = 0; node < graph.nodeCount; node++)
    {
        if (graph.order[node] == 0)
            grphGraphWalk(&graph, node);
    }

    for (i = 0; i < checking->doc->chunks[GRPH_SYMB].count; i++)
    {
        symbol = GrphSpec_Record(checking->doc, GRPH_SYMB, i);
        node = grphNodeOf(&graph, symbol->id);

        if (node != GRPH_NOT_FOUND && graph.isOnCycle[node])
            grphTell(checking, GRPH_PROBLEM_SYMBOL_PLACES_ITSELF, GRPH_SYMB, i, GRPH_FIELD_NONE, symbol->id);
    }

    return DC_OK;
}

static DcStatus grphCheckCycles(GrphChecking *checking)
{
    GrphCycles cycles;
    DcStatus status;

    Dc_memset(&cycles, 0, sizeof(cycles));
    status = grphLinkGroups(checking, &cycles);

    if (status != DC_OK)
        return status;

    grphCheckGroupCycles(checking, &cycles);
    grphFindSymbols(checking, &cycles);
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
        status = grphCheckIds(&checking);

    if (status == DC_OK)
    {
        grphCheckDrawing(&checking);
        grphCheckBehaviour(&checking);
        status = grphCheckCycles(&checking);
    }

    *count = checking.problems;
    Arena_Rewind(scratch, mark);
    return status;
}
