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
#include "grph_text_inner.h"

static const char *const s_top[] = {
    "grph", "points", "styles", "textStyles", "groups", "paths", "texts", "instances", "tags", "symbols"
};

static void grphResolveDrawing(GrphCompiling *c)
{
    GrphDoc *doc = c->doc;
    GrphPath *path;
    GrphSegment *segment;
    GrphGroup *group;
    GrphLabel *label;
    GrphSymbol *symbol;
    GrphInstance *instance;
    GrphTag *tag;
    uint32_t i;

    for (i = 0; i < doc->chunks[GRPH_PATH].count; i++)
    {
        path = GrphTextNames_RecordAt(doc, GRPH_PATH, i);
        path->group = GrphTextNames_IdOf(c, path->group);
        path->style = GrphTextNames_IdOf(c, path->style);
        path->start = GrphTextNames_IdOf(c, path->start);
    }

    for (i = 0; i < doc->chunks[GRPH_SEGS].count; i++)
    {
        segment = GrphTextNames_RecordAt(doc, GRPH_SEGS, i);
        segment->p1 = GrphTextNames_IdOf(c, segment->p1);
        segment->p2 = GrphTextNames_IdOf(c, segment->p2);
        segment->p3 = GrphTextNames_IdOf(c, segment->p3);
    }

    for (i = 0; i < doc->chunks[GRPH_GRUP].count; i++)
    {
        group = GrphTextNames_RecordAt(doc, GRPH_GRUP, i);
        group->parent = GrphTextNames_IdOf(c, group->parent);
        group->origin = GrphTextNames_IdOf(c, group->origin);
        group->clip = GrphTextNames_IdOf(c, group->clip);
    }

    for (i = 0; i < doc->chunks[GRPH_TEXT].count; i++)
    {
        label = GrphTextNames_RecordAt(doc, GRPH_TEXT, i);
        label->group = GrphTextNames_IdOf(c, label->group);
        label->style = GrphTextNames_IdOf(c, label->style);
        label->anchor = GrphTextNames_IdOf(c, label->anchor);
        label->input = GrphTextNames_IdOf(c, label->input);
    }

    for (i = 0; i < doc->chunks[GRPH_SYMB].count; i++)
    {
        symbol = GrphTextNames_RecordAt(doc, GRPH_SYMB, i);
        symbol->root = GrphTextNames_IdOf(c, symbol->root);
    }

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        instance = GrphTextNames_RecordAt(doc, GRPH_INST, i);
        instance->group = GrphTextNames_IdOf(c, instance->group);
        instance->symbol = GrphTextNames_IdOf(c, instance->symbol);
        instance->position = GrphTextNames_IdOf(c, instance->position);
    }

    for (i = 0; i < doc->chunks[GRPH_TAGS].count; i++)
    {
        tag = GrphTextNames_RecordAt(doc, GRPH_TAGS, i);
        tag->object = GrphTextNames_IdOf(c, tag->object);
    }
}

static void grphResolveBehaviour(GrphCompiling *c)
{
    GrphDoc *doc = c->doc;
    const GrphProperty *property;
    GrphHit *hit;
    GrphDrive *drive;
    GrphTimeline *timeline;
    GrphTrack *track;
    GrphKey *key;
    GrphMachine *machine;
    GrphState *state;
    GrphTransition *transition;
    uint32_t i;
    uint32_t k;

    for (i = 0; i < doc->chunks[GRPH_HITS].count; i++)
    {
        hit = GrphTextNames_RecordAt(doc, GRPH_HITS, i);
        hit->object = GrphTextNames_IdOf(c, hit->object);
        hit->input = GrphTextNames_IdOf(c, hit->input);
    }

    for (i = 0; i < doc->chunks[GRPH_DRIV].count; i++)
    {
        drive = GrphTextNames_RecordAt(doc, GRPH_DRIV, i);
        drive->input = GrphTextNames_IdOf(c, drive->input);
        drive->object = GrphTextNames_IdOf(c, drive->object);
    }

    for (i = 0; i < doc->chunks[GRPH_TIME].count; i++)
    {
        timeline = GrphTextNames_RecordAt(doc, GRPH_TIME, i);
        timeline->symbol = GrphTextNames_IdOf(c, timeline->symbol);
    }

    for (i = 0; i < doc->chunks[GRPH_TRAK].count; i++)
    {
        track = GrphTextNames_RecordAt(doc, GRPH_TRAK, i);
        track->object = GrphTextNames_IdOf(c, track->object);
        property = Grph_PropertyByCode(track->property);

        for (k = track->first; property && property->unit == GRPH_UNIT_ID && k < track->first + track->count; k++)
        {
            key = GrphTextNames_RecordAt(doc, GRPH_KEYS, k);
            key->value = (int32_t)GrphTextNames_IdOf(c, (uint32_t)key->value);
        }
    }

    for (i = 0; i < doc->chunks[GRPH_STMC].count; i++)
    {
        machine = GrphTextNames_RecordAt(doc, GRPH_STMC, i);
        machine->symbol = GrphTextNames_IdOf(c, machine->symbol);
        machine->initial = GrphTextNames_IdOf(c, machine->initial);
    }

    for (i = 0; i < doc->chunks[GRPH_STAT].count; i++)
    {
        state = GrphTextNames_RecordAt(doc, GRPH_STAT, i);
        state->timeline = GrphTextNames_IdOf(c, state->timeline);
        state->input = GrphTextNames_IdOf(c, state->input);
        state->next = GrphTextNames_IdOf(c, state->next);
        state->event = GrphTextNames_IdOf(c, state->event);
    }

    for (i = 0; i < doc->chunks[GRPH_TRAN].count; i++)
    {
        transition = GrphTextNames_RecordAt(doc, GRPH_TRAN, i);
        transition->from = GrphTextNames_IdOf(c, transition->from);
        transition->to = GrphTextNames_IdOf(c, transition->to);
        transition->input = GrphTextNames_IdOf(c, transition->input);
        transition->event = GrphTextNames_IdOf(c, transition->event);
    }
}

/* A member that holds objects or records: none or false for empty, else of its type. */
static DcStatus grphShape(GrphCompiling *c, uint32_t object, const char *name, JsJsonType type)
{
    uint32_t value = GrphTextValue_Member(c, object, name);

    if (!JsJson_IsTruthy(c->json, value) || GrphTextValue_Type(c, value) == type)
        return DC_OK;

    return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);
}

static DcStatus grphShapeEach(GrphCompiling *c, uint32_t section, const char *name, JsJsonType type)
{
    uint32_t key;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
        status = grphShape(c, JsJson_Value(c->json, key), name, type);

    return status;
}

/* Every member that holds objects or records of the type it must be, before any is counted. */
static DcStatus grphShapes(GrphCompiling *c)
{
    static const char *const objects[] = {
        "points", "styles", "textStyles", "groups", "paths", "texts", "instances", "symbols"
    };
    uint32_t symbols = GrphTextValue_Member(c, c->root, "symbols");
    uint32_t key;
    uint32_t value;
    uint32_t i;
    DcStatus status = grphShape(c, c->root, "tags", JSJSON_ARRAY);

    for (i = 0; i < GRPH_ARRAY_COUNT(objects) && status == DC_OK; i++)
        status = grphShape(c, c->root, objects[i], JSJSON_OBJECT);

    if (status == DC_OK)
        status = grphShapeEach(c, GrphTextValue_Member(c, c->root, "paths"), "segments", JSJSON_ARRAY);

    for (key = JsJson_First(c->json, symbols); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, symbols, key))
    {
        value = JsJson_Value(c->json, key);
        status = grphShape(c, value, "inputs", JSJSON_OBJECT);

        if (status == DC_OK)
            status = grphShape(c, value, "hits", JSJSON_ARRAY);

        if (status == DC_OK)
            status = grphShape(c, value, "drives", JSJSON_ARRAY);

        if (status == DC_OK)
            status = grphShape(c, value, "timelines", JSJSON_OBJECT);

        if (status == DC_OK)
            status = grphShape(c, value, "machines", JSJSON_OBJECT);

        if (status == DC_OK)
            status = grphShapeEach(c, GrphTextValue_Member(c, value, "timelines"), "tracks", JSJSON_ARRAY);

        if (status == DC_OK)
            status = grphShapeEach(c, GrphTextValue_Member(c, value, "machines"), "states", JSJSON_OBJECT);

        if (status == DC_OK)
            status = grphShapeEach(c, GrphTextValue_Member(c, value, "machines"), "transitions", JSJSON_ARRAY);
    }

    return status;
}

/* The members of each symbol's section of name, summed. */
static uint32_t grphSymbolsSum(const GrphCompiling *c, const char *name)
{
    uint32_t symbols = GrphTextValue_Member(c, c->root, "symbols");
    uint32_t sum = 0;
    uint32_t key;

    for (key = JsJson_First(c->json, symbols); key != JSJSON_NONE; key = JsJson_Next(c->json, symbols, key))
        sum += JsJson_Count(c->json, GrphTextValue_Member(c, JsJson_Value(c->json, key), name));

    return sum;
}

static uint32_t grphIsArray(const GrphCompiling *c, uint32_t value)
{
    if (GrphTextValue_Type(c, value) == JSJSON_ARRAY)
        return 1;

    return 0;
}

/* The points given as coordinates, each one a record of its own. */
static uint32_t grphCountAnonymous(const GrphCompiling *c)
{
    static const char *const placed[] = { "groups", "texts", "instances" };
    static const char *const placedKeys[] = { "origin", "at", "at" };
    uint32_t paths = GrphTextValue_Member(c, c->root, "paths");
    uint32_t count = 0;
    uint32_t section;
    uint32_t key;
    uint32_t value;
    uint32_t segment;
    uint32_t segments;
    uint32_t i;

    for (key = JsJson_First(c->json, paths); key != JSJSON_NONE; key = JsJson_Next(c->json, paths, key))
    {
        value = JsJson_Value(c->json, key);
        count += grphIsArray(c, GrphTextValue_Member(c, value, "start"));
        segments = GrphTextValue_Member(c, value, "segments");

        for (segment = JsJson_First(c->json, segments); segment != JSJSON_NONE;
             segment = JsJson_Next(c->json, segments, segment))
        {
            for (i = 1; i <= 3; i++)
                count += grphIsArray(c, JsJson_At(c->json, segment, i));
        }
    }

    for (i = 0; i < GRPH_ARRAY_COUNT(placed); i++)
    {
        section = GrphTextValue_Member(c, c->root, placed[i]);

        for (key = JsJson_First(c->json, section); key != JSJSON_NONE;
             key = JsJson_Next(c->json, section, key))
            count += grphIsArray(c, GrphTextValue_Member(c, JsJson_Value(c->json, key), placedKeys[i]));
    }

    return count;
}

/* Each chunk's records, counted from the text before any is made. */
static void grphCount(GrphCompiling *c)
{
    const JsJson *json = c->json;
    uint32_t *capacity = c->capacity;
    uint32_t paths = GrphTextValue_Member(c, c->root, "paths");
    uint32_t symbols = GrphTextValue_Member(c, c->root, "symbols");
    uint32_t key;
    uint32_t value;
    uint32_t inner;
    uint32_t item;
    uint32_t track;

    capacity[GRPH_PNTS] = JsJson_Count(json, GrphTextValue_Member(c, c->root, "points")) + grphCountAnonymous(c);
    capacity[GRPH_STYL] = JsJson_Count(json, GrphTextValue_Member(c, c->root, "styles"));
    capacity[GRPH_TSTY] = JsJson_Count(json, GrphTextValue_Member(c, c->root, "textStyles"));
    capacity[GRPH_PATH] = JsJson_Count(json, paths);
    capacity[GRPH_GRUP] = JsJson_Count(json, GrphTextValue_Member(c, c->root, "groups"));
    capacity[GRPH_TEXT] = JsJson_Count(json, GrphTextValue_Member(c, c->root, "texts"));
    capacity[GRPH_SYMB] = JsJson_Count(json, symbols);
    capacity[GRPH_INST] = JsJson_Count(json, GrphTextValue_Member(c, c->root, "instances"));
    capacity[GRPH_TAGS] = JsJson_Count(json, GrphTextValue_Member(c, c->root, "tags"));
    capacity[GRPH_INPT] = grphSymbolsSum(c, "inputs");
    capacity[GRPH_HITS] = grphSymbolsSum(c, "hits");
    capacity[GRPH_DRIV] = grphSymbolsSum(c, "drives");
    capacity[GRPH_TIME] = grphSymbolsSum(c, "timelines");
    capacity[GRPH_STMC] = grphSymbolsSum(c, "machines");

    for (key = JsJson_First(json, paths); key != JSJSON_NONE; key = JsJson_Next(json, paths, key))
        capacity[GRPH_SEGS] += JsJson_Count(json, GrphTextValue_Member(c, JsJson_Value(json, key), "segments"));

    for (key = JsJson_First(json, symbols); key != JSJSON_NONE; key = JsJson_Next(json, symbols, key))
    {
        value = GrphTextValue_Member(c, JsJson_Value(json, key), "timelines");

        for (inner = JsJson_First(json, value); inner != JSJSON_NONE; inner = JsJson_Next(json, value, inner))
        {
            item = GrphTextValue_Member(c, JsJson_Value(json, inner), "tracks");
            capacity[GRPH_TRAK] += JsJson_Count(json, item);

            for (track = JsJson_First(json, item); track != JSJSON_NONE; track = JsJson_Next(json, item, track))
                capacity[GRPH_KEYS] += JsJson_Count(json, JsJson_At(json, track, 2));
        }

        value = GrphTextValue_Member(c, JsJson_Value(json, key), "machines");

        for (inner = JsJson_First(json, value); inner != JSJSON_NONE; inner = JsJson_Next(json, value, inner))
        {
            capacity[GRPH_STAT] += JsJson_Count(json, GrphTextValue_Member(c, JsJson_Value(json, inner), "states"));
            capacity[GRPH_TRAN] += JsJson_Count(json, GrphTextValue_Member(c, JsJson_Value(json, inner), "transitions"));
        }
    }

    capacity[GRPH_EMIT] = capacity[GRPH_STAT] + capacity[GRPH_TRAN];
}

static uint32_t grphPowerOfTwo(uint64_t atLeast)
{
    uint32_t size = 16;

    while (size < atLeast && size < 0x80000000u)
        size <<= 1;

    return size;
}

static DcStatus grphAllocate(GrphCompiling *c)
{
    static const GrphChunk named[] = {
        GRPH_PNTS, GRPH_STYL, GRPH_TSTY, GRPH_PATH, GRPH_GRUP, GRPH_TEXT, GRPH_SYMB, GRPH_INPT, GRPH_INST, GRPH_EMIT,
        GRPH_TIME, GRPH_STMC, GRPH_STAT
    };
    GrphDoc *doc = c->doc;
    uint64_t items = 0;
    uint64_t texts;
    uint32_t chunk;
    uint32_t takenSize;
    uint32_t nameSize;
    uint32_t eventSize;
    uint32_t i;

    for (i = 0; i < GRPH_ARRAY_COUNT(named); i++)
        items += c->capacity[named[i]];

    texts = 1 + (uint64_t)c->capacity[GRPH_TEXT] + c->capacity[GRPH_SYMB] + c->capacity[GRPH_INPT] +
            2u * (uint64_t)c->capacity[GRPH_INST] + 2u * (uint64_t)c->capacity[GRPH_TAGS] + c->capacity[GRPH_EMIT];

    if (items > 0x00FFFFFFu || texts > 0x00FFFFFFu)
        return GrphTextValue_NoRoom(c);

    takenSize = grphPowerOfTwo(2 * items + 2);
    nameSize = grphPowerOfTwo(2 * (items + c->capacity[GRPH_TIME]) + 2);
    eventSize = grphPowerOfTwo(2 * (uint64_t)c->capacity[GRPH_EMIT] + 2);
    c->eventMask = eventSize - 1;
    c->textCapacity = (uint32_t)texts;
    c->items = Arena_Alloc(c->arena, ((uint32_t)items + 1) * (uint32_t)sizeof(GrphItem), 8);
    c->pending = Arena_Alloc(c->arena, ((uint32_t)items + 1) * (uint32_t)sizeof(uint32_t), 8);
    c->taken = Arena_Alloc(c->arena, takenSize * (uint32_t)sizeof(uint32_t), 8);
    c->names = Arena_Alloc(c->arena, nameSize * (uint32_t)sizeof(GrphName), 8);
    c->events = Arena_Alloc(c->arena, eventSize * (uint32_t)sizeof(GrphEventKey), 8);
    c->symbolHandles = Arena_Alloc(c->arena, (c->capacity[GRPH_SYMB] + 1) * (uint32_t)sizeof(uint32_t), 8);
    c->symbolValues = Arena_Alloc(c->arena, (c->capacity[GRPH_SYMB] + 1) * (uint32_t)sizeof(uint32_t), 8);
    c->rootSymbols = Arena_Alloc(c->arena, ((uint32_t)items + 1) * (uint32_t)sizeof(uint32_t), 8);
    doc->texts = Arena_Alloc(c->arena, c->textCapacity * (uint32_t)sizeof(DcStr), 8);

    if (!c->items || !c->pending || !c->taken || !c->names || !c->events || !c->symbolHandles || !c->symbolValues ||
        !c->rootSymbols || !doc->texts)
        return GrphTextValue_NoRoom(c);

    Dc_memset(c->taken, 0, takenSize * (uint32_t)sizeof(uint32_t));
    Dc_memset(c->names, 0, nameSize * (uint32_t)sizeof(GrphName));
    Dc_memset(c->events, 0, eventSize * (uint32_t)sizeof(GrphEventKey));
    c->takenMask = takenSize - 1;
    c->nameMask = nameSize - 1;
    doc->texts[0] = DcStr_Make("", 0);
    doc->textCount = 1;

    for (chunk = 0; chunk < GRPH_CHUNK_COUNT; chunk++)
    {
        if ((uint64_t)(c->capacity[chunk] + 1) * Grph_ChunkSpec((GrphChunk)chunk)->structSize > 0xFFFFFFFFu)
            return GrphTextValue_NoRoom(c);

        doc->chunks[chunk].records =
            Arena_Alloc(c->arena, (c->capacity[chunk] + 1) * Grph_ChunkSpec((GrphChunk)chunk)->structSize, 8);

        if (!doc->chunks[chunk].records)
            return GrphTextValue_NoRoom(c);

        Dc_memset(doc->chunks[chunk].records, 0, (c->capacity[chunk] + 1) * Grph_ChunkSpec((GrphChunk)chunk)->structSize);
    }

    return DC_OK;
}

static DcStatus grphTop(GrphCompiling *c)
{
    uint32_t version = GrphTextValue_Member(c, c->root, "grph");
    double number;

    if (GrphTextValue_Type(c, c->root) != JSJSON_OBJECT)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, c->root);

    if (!JsJson_Number(c->json, version, &number) || number != GRPH_VERSION)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_VERSION, c->root);

    return GrphTextValue_Known(c, c->root, s_top, GRPH_ARRAY_COUNT(s_top));
}

DcStatus GrphText_Compile(DcStr text, Arena *arena, GrphDoc *doc, GrphTextFaultAt *fault)
{
    GrphCompiling c;
    JsJson json;
    DcStatus status;

    Dc_memset(&c, 0, sizeof(c));
    Dc_memset(doc, 0, sizeof(*doc));
    fault->fault = GRPH_TEXT_FAULT_NONE;
    fault->at = 0;
    c.json = &json;
    c.arena = arena;
    c.doc = doc;
    c.fault = fault;
    status = JsJson_Parse(&json, text, arena);

    if (status == DC_ERR_NO_SPACE)
        return GrphTextValue_NoRoom(&c);

    if (status != DC_OK)
    {
        fault->fault = GRPH_TEXT_FAULT_JSON;
        return DC_ERR_INVALID;
    }

    c.root = JsJson_Root(&json);
    status = grphTop(&c);

    if (status == DC_OK)
        status = grphShapes(&c);

    grphCount(&c);

    if (status == DC_OK)
        status = grphAllocate(&c);

    if (status == DC_OK)
        status = GrphTextDrawing_Declare(&c);

    if (status == DC_OK)
        status = GrphTextDrawing_Make(&c);

    if (status == DC_OK)
        status = GrphTextBehaviour_Make(&c);

    if (status != DC_OK)
        return status;

    GrphTextNames_GiveIds(&c);
    grphResolveDrawing(&c);
    grphResolveBehaviour(&c);
    doc->version = GRPH_VERSION;
    return DC_OK;
}
