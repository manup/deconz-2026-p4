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
#include "u_sstream_ex.h"
#include "grph_text_inner.h"

#define GRPH_DEPTH_MAX 16
#define GRPH_NOT_FOUND 0xFFFFFFFFu

/* JSON written as JSON.stringify(value, null, 2) writes it: each member and element on a
   line of its own, indented by two spaces a level, an empty object or array as {} or []. */
typedef struct GrphWriter
{
    U_SStream ss;
    uint32_t depth;
    uint32_t counts[GRPH_DEPTH_MAX];
    int isAfterKey;
} GrphWriter;

/* An object named by id: its kind's prefix and the id, a symbol by its own name. */
typedef struct GrphNamed
{
    uint32_t id;
    const char *prefix;
    DcStr name;                 /* a symbol's; empty for the others */
} GrphNamed;

typedef struct GrphDecompiling
{
    const GrphDoc *doc;
    GrphWriter w;
    GrphNamed *named;           /* open addressing by id, the last named of an id kept */
    uint32_t namedMask;
    uint32_t *inputs;           /* input records by id, open addressing, + 1; 0 an empty slot */
    uint32_t *inputSymbols;     /* the id of the symbol each input record is of */
    uint32_t *states;           /* state ids, open addressing, of every machine's states */
    uint32_t *events;           /* event records by id, + 1 */
    uint32_t tableMask;
} GrphDecompiling;

static void *grphRecordAt(const GrphDoc *doc, GrphChunk chunk, uint32_t record)
{
    return (uint8_t *)doc->chunks[chunk].records + (uint64_t)record * Grph_ChunkSpec(chunk)->structSize;
}

static int grphRunInside(const GrphDoc *doc, GrphChunk chunk, uint32_t first, uint32_t count)
{
    return (uint64_t)first + count <= doc->chunks[chunk].count;
}

static void grphIndent(GrphWriter *w)
{
    uint32_t i;

    U_sstream_put_char(&w->ss, '\n');

    for (i = 0; i < w->depth; i++)
        U_sstream_put_str(&w->ss, "  ");
}

/* Where a member or an element begins: after a comma when it is not the first. */
static void grphItem(GrphWriter *w)
{
    if (w->isAfterKey)
    {
        w->isAfterKey = 0;
        return;
    }

    if (w->depth == 0)
        return;

    if (w->counts[w->depth - 1] > 0)
        U_sstream_put_char(&w->ss, ',');

    w->counts[w->depth - 1]++;
    grphIndent(w);
}

static void grphOpen(GrphWriter *w, char bracket)
{
    grphItem(w);
    U_sstream_put_char(&w->ss, bracket);

    if (w->depth < GRPH_DEPTH_MAX)
        w->counts[w->depth] = 0;

    w->depth++;
}

static void grphClose(GrphWriter *w, char bracket)
{
    uint32_t count = w->counts[w->depth - 1];

    w->depth--;

    if (count > 0)
        grphIndent(w);

    U_sstream_put_char(&w->ss, bracket);
}

static void grphKeyText(GrphWriter *w, DcStr name)
{
    grphItem(w);
    JsJson_PutString(&w->ss, name);
    U_sstream_put_str(&w->ss, ": ");
    w->isAfterKey = 1;
}

static void grphKey(GrphWriter *w, const char *name)
{
    grphKeyText(w, DcStr_Bounded(name, 64));
}

static void grphNumber(GrphWriter *w, double value)
{
    grphItem(w);
    JsJson_PutNumber(&w->ss, value);
}

static void grphString(GrphWriter *w, DcStr text)
{
    grphItem(w);
    JsJson_PutString(&w->ss, text);
}

static void grphWord(GrphWriter *w, const char *word)
{
    grphItem(w);
    U_sstream_put_str(&w->ss, word);
}

/* A member of a number; of nothing when isGiven is 0, as an undefined member is left out. */
static void grphMemberNumber(GrphWriter *w, const char *key, double value, int isGiven)
{
    if (!isGiven)
        return;

    grphKey(w, key);
    grphNumber(w, value);
}

static void grphMemberWord(GrphWriter *w, const char *key, const char *word)
{
    if (!word)
        return;

    grphKey(w, key);
    grphString(w, DcStr_Bounded(word, 64));
}

/* An enumeration's name of a value, 0 for none. */
static const char *grphEnumName(GrphChunk chunk, const char *field, uint32_t value)
{
    const GrphEnum *enums;
    uint32_t count;
    uint32_t i;

    enums = Grph_Enums(&count);

    for (i = 0; i < count; i++)
    {
        if (enums[i].chunk == chunk && Dc_streq(enums[i].field, field) && value < enums[i].count)
            return enums[i].names[value];
    }

    return 0;
}

/* A member of an enumeration's value: its name, null for a value of none, left out for a
   value past the enumeration. */
static void grphMemberEnum(GrphWriter *w, const char *key, GrphChunk chunk, const char *field, uint32_t value)
{
    const GrphEnum *enums;
    uint32_t count;
    uint32_t i;

    enums = Grph_Enums(&count);

    for (i = 0; i < count; i++)
    {
        if (enums[i].chunk != chunk || !Dc_streq(enums[i].field, field) || value >= enums[i].count)
            continue;

        grphKey(w, key);

        if (enums[i].names[value])
            grphString(w, DcStr_Bounded(enums[i].names[value], 64));
        else
            grphWord(w, "null");
    }
}

static uint32_t grphSlot(uint32_t id, uint32_t mask)
{
    uint32_t hash = id * 2654435761u;

    return (hash ^ (hash >> 16)) & mask;
}

static void grphName(GrphDecompiling *d, uint32_t id, const char *prefix, DcStr name)
{
    uint32_t at = grphSlot(id, d->namedMask);

    while (d->named[at].prefix && d->named[at].id != id)
        at = (at + 1) & d->namedMask;

    d->named[at].id = id;
    d->named[at].prefix = prefix;
    d->named[at].name = name;
}

static const GrphNamed *grphNamedOf(const GrphDecompiling *d, uint32_t id)
{
    uint32_t at = grphSlot(id, d->namedMask);

    while (d->named[at].prefix)
    {
        if (d->named[at].id == id)
            return &d->named[at];

        at = (at + 1) & d->namedMask;
    }

    return 0;
}

static void grphPutName(GrphWriter *w, const GrphNamed *named)
{
    char text[24];
    U_SStream ss;

    if (named->name.length > 0 || named->prefix[0] == '\0')
    {
        grphString(w, named->name);
        return;
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, named->prefix);
    U_sstream_put_ulonglong(&ss, named->id);
    grphString(w, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* A name of a kind's prefix and an id, as a value. */
static void grphPrefixed(GrphWriter *w, const char *prefix, uint32_t id)
{
    GrphNamed named;

    named.id = id;
    named.prefix = prefix;
    named.name = DcStr_Make("", 0);
    grphPutName(w, &named);
}

static void grphPutNameKey(GrphWriter *w, const char *prefix, uint32_t id)
{
    char text[24];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, prefix);
    U_sstream_put_ulonglong(&ss, id);
    grphKeyText(w, DcStr_Make(text, U_sstream_pos(&ss)));
}

/* A reference: the object's name, "?id" for an id no object has, null for none. */
static void grphRef(GrphDecompiling *d, uint32_t id)
{
    const GrphNamed *named = grphNamedOf(d, id);
    GrphNamed unknown;

    if (id == 0)
    {
        grphWord(&d->w, "null");
        return;
    }

    if (named)
    {
        grphPutName(&d->w, named);
        return;
    }

    unknown.id = id;
    unknown.prefix = "?";
    unknown.name = DcStr_Make("", 0);
    grphPutName(&d->w, &unknown);
}

/* A member of a reference left out for none, as `ref(id) ?? undefined` leaves it. */
static void grphMemberRefOrNone(GrphDecompiling *d, const char *key, uint32_t id)
{
    if (id == 0)
        return;

    grphKey(&d->w, key);
    grphRef(d, id);
}

static void grphMemberRef(GrphDecompiling *d, const char *key, uint32_t id)
{
    grphKey(&d->w, key);
    grphRef(d, id);
}

static uint32_t grphFind(const uint32_t *table, uint32_t mask, const GrphDoc *doc, GrphChunk chunk, uint32_t id)
{
    uint32_t at = grphSlot(id, mask);

    while (table[at] != 0)
    {
        if (*(const uint32_t *)grphRecordAt(doc, chunk, table[at] - 1) == id)
            return table[at] - 1;

        at = (at + 1) & mask;
    }

    return GRPH_NOT_FOUND;
}

/* A record put under its id, a later one of the same id over it. */
static void grphPut(uint32_t *table, uint32_t mask, const GrphDoc *doc, GrphChunk chunk, uint32_t record)
{
    uint32_t id = *(const uint32_t *)grphRecordAt(doc, chunk, record);
    uint32_t at = grphSlot(id, mask);

    while (table[at] != 0 && *(const uint32_t *)grphRecordAt(doc, chunk, table[at] - 1) != id)
        at = (at + 1) & mask;

    table[at] = record + 1;
}

static DcStr grphInputName(const GrphDecompiling *d, uint32_t id, int *isFound)
{
    uint32_t record = grphFind(d->inputs, d->tableMask, d->doc, GRPH_INPT, id);
    const GrphInput *input;

    *isFound = record != GRPH_NOT_FOUND;

    if (!*isFound)
        return DcStr_Make("", 0);

    input = grphRecordAt(d->doc, GRPH_INPT, record);
    return d->doc->texts[input->name];
}

/* 1 when the input of id is the symbol's, of the symbol whose id is symbol. */
static int grphIsSymbolsInput(const GrphDecompiling *d, uint32_t id, uint32_t symbol)
{
    uint32_t record = grphFind(d->inputs, d->tableMask, d->doc, GRPH_INPT, id);

    return record != GRPH_NOT_FOUND && d->inputSymbols[record] == symbol;
}

static void grphMemberInput(GrphDecompiling *d, const char *key, uint32_t id)
{
    int isFound;
    DcStr name = grphInputName(d, id, &isFound);

    if (id == 0 || !isFound)
        return;

    grphKey(&d->w, key);
    grphString(&d->w, name);
}

static void grphInputElement(GrphDecompiling *d, uint32_t id)
{
    int isFound;
    DcStr name = grphInputName(d, id, &isFound);

    if (isFound)
        grphString(&d->w, name);
    else
        grphWord(&d->w, "null");
}

static DcStatus grphPrepare(GrphDecompiling *d, Arena *scratch)
{
    static const struct
    {
        GrphChunk chunk;
        const char *prefix;
    } kinds[] = {
        { GRPH_PNTS, "p" }, { GRPH_STYL, "st" }, { GRPH_TSTY, "ts" }, { GRPH_PATH, "pa" }, { GRPH_GRUP, "g" },
        { GRPH_TEXT, "t" }, { GRPH_INST, "i" }, { GRPH_SYMB, "" }, { GRPH_TIME, "tl" }, { GRPH_STMC, "m" }
    };
    const GrphDoc *doc = d->doc;
    const GrphSymbol *symbol;
    const GrphMachine *machine;
    uint64_t total = 0;
    uint32_t size = 16;
    uint32_t i;
    uint32_t k;
    uint32_t r;
    DcStr name;

    for (i = 0; i < GRPH_CHUNK_COUNT; i++)
        total += doc->chunks[i].count;

    while (size < 2 * total + 2 && size < 0x40000000u)
        size <<= 1;

    d->namedMask = size - 1;
    d->tableMask = size - 1;
    d->named = Arena_Alloc(scratch, size * (uint32_t)sizeof(GrphNamed), 8);
    d->inputs = Arena_Alloc(scratch, size * (uint32_t)sizeof(uint32_t), 8);
    d->states = Arena_Alloc(scratch, size * (uint32_t)sizeof(uint32_t), 8);
    d->events = Arena_Alloc(scratch, size * (uint32_t)sizeof(uint32_t), 8);
    d->inputSymbols = Arena_Alloc(scratch, (doc->chunks[GRPH_INPT].count + 1) * (uint32_t)sizeof(uint32_t), 8);

    if (!d->named || !d->inputs || !d->states || !d->events || !d->inputSymbols)
        return DC_ERR_NO_SPACE;

    Dc_memset(d->named, 0, size * (uint32_t)sizeof(GrphNamed));
    Dc_memset(d->inputs, 0, size * (uint32_t)sizeof(uint32_t));
    Dc_memset(d->states, 0, size * (uint32_t)sizeof(uint32_t));
    Dc_memset(d->events, 0, size * (uint32_t)sizeof(uint32_t));

    for (k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
    {
        for (r = 0; r < doc->chunks[kinds[k].chunk].count; r++)
        {
            name = DcStr_Make("", 0);

            if (kinds[k].chunk == GRPH_SYMB)
                name = doc->texts[((const GrphSymbol *)grphRecordAt(doc, GRPH_SYMB, r))->name];

            grphName(d, *(const uint32_t *)grphRecordAt(doc, kinds[k].chunk, r), kinds[k].prefix, name);
        }
    }

    for (r = 0; r < doc->chunks[GRPH_SYMB].count; r++)
    {
        symbol = grphRecordAt(doc, GRPH_SYMB, r);

        for (i = symbol->first; grphRunInside(doc, GRPH_INPT, symbol->first, symbol->count) &&
                                i < symbol->first + symbol->count; i++)
        {
            grphPut(d->inputs, d->tableMask, doc, GRPH_INPT, i);
            d->inputSymbols[i] = symbol->id;
        }
    }

    for (r = 0; r < doc->chunks[GRPH_STMC].count; r++)
    {
        machine = grphRecordAt(doc, GRPH_STMC, r);

        for (i = machine->first; grphRunInside(doc, GRPH_STAT, machine->first, machine->count) &&
                                 i < machine->first + machine->count; i++)
            grphPut(d->states, d->tableMask, doc, GRPH_STAT, i);
    }

    for (r = 0; r < doc->chunks[GRPH_EMIT].count; r++)
        grphPut(d->events, d->tableMask, doc, GRPH_EMIT, r);

    return DC_OK;
}

static void grphPoints(GrphDecompiling *d)
{
    const GrphPoint *point;
    uint32_t i;

    grphKey(&d->w, "points");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_PNTS].count; i++)
    {
        point = grphRecordAt(d->doc, GRPH_PNTS, i);
        grphPutNameKey(&d->w, "p", point->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", point->id, 1);
        grphKey(&d->w, "at");
        grphOpen(&d->w, '[');
        grphNumber(&d->w, point->x / 10.0);
        grphNumber(&d->w, point->y / 10.0);

        if (point->z != 0)
            grphNumber(&d->w, point->z / 10.0);

        grphClose(&d->w, ']');
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static void grphStyles(GrphDecompiling *d)
{
    const GrphStyle *style;
    const GrphTextStyle *textStyle;
    uint32_t i;

    grphKey(&d->w, "styles");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_STYL].count; i++)
    {
        style = grphRecordAt(d->doc, GRPH_STYL, i);
        grphPutNameKey(&d->w, "st", style->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", style->id, 1);
        grphMemberNumber(&d->w, "width", style->width / 10.0, 1);
        grphMemberNumber(&d->w, "stroke", style->stroke, 1);
        grphMemberNumber(&d->w, "fill", style->fill, 1);
        grphMemberEnum(&d->w, "fillKind", GRPH_STYL, "fillKind", style->fillKind);
        grphMemberEnum(&d->w, "line", GRPH_STYL, "line", style->line);
        grphMemberEnum(&d->w, "cap", GRPH_STYL, "cap", style->cap);
        grphMemberEnum(&d->w, "join", GRPH_STYL, "join", style->join);
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
    grphKey(&d->w, "textStyles");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_TSTY].count; i++)
    {
        textStyle = grphRecordAt(d->doc, GRPH_TSTY, i);
        grphPutNameKey(&d->w, "ts", textStyle->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", textStyle->id, 1);
        grphMemberNumber(&d->w, "size", textStyle->size / 10.0, 1);
        grphMemberNumber(&d->w, "colour", textStyle->colour, 1);
        grphMemberNumber(&d->w, "weight", textStyle->weight * 100.0, 1);
        grphMemberEnum(&d->w, "align", GRPH_TSTY, "align", textStyle->align);
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

/* A scale left out at 1, one number when both axes have it, else a pair. */
static void grphScale(GrphWriter *w, int32_t scaleX, int32_t scaleY)
{
    if (scaleX == scaleY && scaleX == 1000)
        return;

    grphKey(w, "scale");

    if (scaleX == scaleY)
    {
        grphNumber(w, scaleX / 1000.0);
        return;
    }

    grphOpen(w, '[');
    grphNumber(w, scaleX / 1000.0);
    grphNumber(w, scaleY / 1000.0);
    grphClose(w, ']');
}

static void grphGroups(GrphDecompiling *d)
{
    const GrphGroup *group;
    uint32_t i;

    grphKey(&d->w, "groups");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_GRUP].count; i++)
    {
        group = grphRecordAt(d->doc, GRPH_GRUP, i);
        grphPutNameKey(&d->w, "g", group->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", group->id, 1);
        grphMemberRefOrNone(d, "parent", group->parent);
        grphMemberRefOrNone(d, "origin", group->origin);
        grphMemberRefOrNone(d, "clip", group->clip);
        grphMemberNumber(&d->w, "rotation", group->rotation / 1000.0, group->rotation != 0);
        grphScale(&d->w, group->scaleX, group->scaleY);
        grphMemberNumber(&d->w, "opacity", group->opacity / 1000.0, group->opacity != 1000);
        grphMemberNumber(&d->w, "order", group->order, group->order != 0);

        if (group->flags & GRPH_GROUP_SYMBOL)
        {
            grphKey(&d->w, "symbol");
            grphWord(&d->w, "true");
        }

        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static void grphSegment(GrphDecompiling *d, const GrphSegment *segment)
{
    grphOpen(&d->w, '[');

    if (segment->kind == GRPH_SEGMENT_LINE || segment->kind == GRPH_SEGMENT_MOVE)
    {
        grphString(&d->w, DcStr_Bounded(grphEnumName(GRPH_SEGS, "kind", segment->kind), 8));
        grphRef(d, segment->p1);
    }
    else if (segment->kind == GRPH_SEGMENT_CUBIC)
    {
        grphString(&d->w, DC_STR("cubic"));
        grphRef(d, segment->p1);
        grphRef(d, segment->p2);
        grphRef(d, segment->p3);
    }
    else if (segment->flags & GRPH_ARC_CIRCLE)
    {
        grphString(&d->w, DC_STR("circle"));
        grphRef(d, segment->p2);

        if (!(segment->flags & GRPH_ARC_CLOCKWISE))
            grphString(&d->w, DC_STR("ccw"));
    }
    else
    {
        grphString(&d->w, DC_STR("arc"));
        grphRef(d, segment->p1);
        grphRef(d, segment->p2);

        if (segment->flags & GRPH_ARC_CLOCKWISE)
            grphString(&d->w, DC_STR("cw"));
        else
            grphString(&d->w, DC_STR("ccw"));
    }

    grphClose(&d->w, ']');
}

static void grphPaths(GrphDecompiling *d)
{
    const GrphPath *path;
    uint32_t i;
    uint32_t s;

    grphKey(&d->w, "paths");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_PATH].count; i++)
    {
        path = grphRecordAt(d->doc, GRPH_PATH, i);
        grphPutNameKey(&d->w, "pa", path->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", path->id, 1);
        grphMemberRefOrNone(d, "group", path->group);
        grphMemberRef(d, "style", path->style);

        if (path->flags & GRPH_PATH_CLOSED)
        {
            grphKey(&d->w, "closed");
            grphWord(&d->w, "true");
        }

        grphMemberNumber(&d->w, "order", path->order, path->order != 0);
        grphMemberRef(d, "start", path->start);
        grphKey(&d->w, "segments");
        grphOpen(&d->w, '[');

        for (s = path->first; grphRunInside(d->doc, GRPH_SEGS, path->first, path->count) && s < path->first + path->count;
             s++)
            grphSegment(d, grphRecordAt(d->doc, GRPH_SEGS, s));

        grphClose(&d->w, ']');
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static void grphLabels(GrphDecompiling *d)
{
    const GrphLabel *label;
    uint32_t i;

    grphKey(&d->w, "texts");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_TEXT].count; i++)
    {
        label = grphRecordAt(d->doc, GRPH_TEXT, i);
        grphPutNameKey(&d->w, "t", label->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", label->id, 1);
        grphMemberRefOrNone(d, "group", label->group);
        grphMemberRef(d, "style", label->style);
        grphMemberRef(d, "at", label->anchor);
        grphMemberNumber(&d->w, "maxWidth", label->maxWidth / 10.0, label->maxWidth != 0);
        grphKey(&d->w, "text");
        grphString(&d->w, d->doc->texts[label->text]);
        grphMemberNumber(&d->w, "order", label->order, label->order != 0);
        grphMemberInput(d, "input", label->input);
        grphMemberNumber(&d->w, "divisor", label->divisor, label->input != 0);
        grphMemberNumber(&d->w, "decimals", label->decimals, label->decimals != 0);
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static void grphInstances(GrphDecompiling *d)
{
    const GrphInstance *instance;
    const GrphNamed *symbol;
    const char *mirrors[4] = { 0, "x", "y", "xy" };
    DcStr file;
    uint32_t i;

    grphKey(&d->w, "instances");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_INST].count; i++)
    {
        instance = grphRecordAt(d->doc, GRPH_INST, i);
        file = d->doc->texts[instance->file];
        grphPutNameKey(&d->w, "i", instance->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", instance->id, 1);
        grphMemberRefOrNone(d, "group", instance->group);

        if (file.length > 0)
        {
            grphKey(&d->w, "file");
            grphString(&d->w, file);

            if (d->doc->texts[instance->symbolName].length > 0)
            {
                grphKey(&d->w, "symbol");
                grphString(&d->w, d->doc->texts[instance->symbolName]);
            }
        }
        else
        {
            symbol = grphNamedOf(d, instance->symbol);

            if (instance->symbol != 0 && symbol && symbol->prefix[0] == '\0')
            {
                grphKey(&d->w, "symbol");
                grphString(&d->w, symbol->name);
            }
        }

        grphMemberRef(d, "at", instance->position);
        grphMemberNumber(&d->w, "rotation", instance->rotation / 1000.0, instance->rotation != 0);
        grphScale(&d->w, instance->scaleX, instance->scaleY);
        grphMemberWord(&d->w, "mirror", mirrors[instance->flags & (GRPH_INSTANCE_MIRROR_X | GRPH_INSTANCE_MIRROR_Y)]);
        grphMemberNumber(&d->w, "order", instance->order, instance->order != 0);
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static void grphTags(GrphDecompiling *d)
{
    const GrphTag *tag;
    uint32_t i;

    grphKey(&d->w, "tags");
    grphOpen(&d->w, '[');

    for (i = 0; i < d->doc->chunks[GRPH_TAGS].count; i++)
    {
        tag = grphRecordAt(d->doc, GRPH_TAGS, i);
        grphOpen(&d->w, '[');
        grphRef(d, tag->object);
        grphString(&d->w, d->doc->texts[tag->key]);
        grphString(&d->w, d->doc->texts[tag->value]);
        grphClose(&d->w, ']');
    }

    grphClose(&d->w, ']');
}

static void grphInputs(GrphDecompiling *d, const GrphSymbol *symbol)
{
    const GrphInput *input;
    uint32_t i;

    grphKey(&d->w, "inputs");
    grphOpen(&d->w, '{');

    for (i = symbol->first; grphRunInside(d->doc, GRPH_INPT, symbol->first, symbol->count) &&
                            i < symbol->first + symbol->count; i++)
    {
        input = grphRecordAt(d->doc, GRPH_INPT, i);
        grphKeyText(&d->w, d->doc->texts[input->name]);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", input->id, 1);
        grphMemberEnum(&d->w, "kind", GRPH_INPT, "kind", input->kind);
        grphMemberNumber(&d->w, "min", input->min, 1);
        grphMemberNumber(&d->w, "max", input->max, 1);
        grphMemberNumber(&d->w, "initial", input->initial, 1);
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static void grphWordOrNull(GrphWriter *w, const char *word)
{
    if (word)
        grphString(w, DcStr_Bounded(word, 64));
    else
        grphWord(w, "null");
}

static void grphHitsAndDrives(GrphDecompiling *d, const GrphSymbol *symbol)
{
    const GrphHit *hit;
    const GrphDrive *drive;
    const GrphProperty *property;
    uint32_t i;

    grphKey(&d->w, "hits");
    grphOpen(&d->w, '[');

    for (i = 0; i < d->doc->chunks[GRPH_HITS].count; i++)
    {
        hit = grphRecordAt(d->doc, GRPH_HITS, i);

        if (!grphIsSymbolsInput(d, hit->input, symbol->id))
            continue;

        grphOpen(&d->w, '[');
        grphRef(d, hit->object);
        grphWordOrNull(&d->w, grphEnumName(GRPH_HITS, "gesture", hit->gesture));
        grphInputElement(d, hit->input);
        grphClose(&d->w, ']');
    }

    grphClose(&d->w, ']');
    grphKey(&d->w, "drives");
    grphOpen(&d->w, '[');

    for (i = 0; i < d->doc->chunks[GRPH_DRIV].count; i++)
    {
        drive = grphRecordAt(d->doc, GRPH_DRIV, i);
        property = Grph_PropertyByCode(drive->property);

        if (!grphIsSymbolsInput(d, drive->input, symbol->id))
            continue;

        grphOpen(&d->w, '[');
        grphInputElement(d, drive->input);
        grphRef(d, drive->object);

        if (property)
            grphString(&d->w, DcStr_Bounded(property->name, 32));
        else
            grphWord(&d->w, "null");

        grphClose(&d->w, ']');
    }

    grphClose(&d->w, ']');
}

/* A key's value from its property's unit in the file to the text's. */
static void grphKeyValue(GrphDecompiling *d, const GrphProperty *property, int32_t value)
{
    if (!property)
    {
        grphNumber(&d->w, value);
        return;
    }

    switch (property->unit)
    {
    case GRPH_UNIT_ID:
        grphRef(d, (uint32_t)value);
        break;

    case GRPH_UNIT_MM:
        grphNumber(&d->w, value / 10.0);
        break;

    case GRPH_UNIT_DEG:
    case GRPH_UNIT_FRAC:
        grphNumber(&d->w, value / 1000.0);
        break;

    default:
        grphNumber(&d->w, value);
        break;
    }
}

static void grphTrack(GrphDecompiling *d, const GrphTrack *track)
{
    const GrphProperty *property = Grph_PropertyByCode(track->property);
    const GrphKey *key;
    const char *easing;
    uint32_t k;

    grphOpen(&d->w, '[');
    grphRef(d, track->object);

    if (property)
        grphString(&d->w, DcStr_Bounded(property->name, 32));
    else
        grphWord(&d->w, "null");

    grphOpen(&d->w, '[');

    for (k = track->first; grphRunInside(d->doc, GRPH_KEYS, track->first, track->count) && k < track->first + track->count;
         k++)
    {
        key = grphRecordAt(d->doc, GRPH_KEYS, k);
        easing = grphEnumName(GRPH_KEYS, "easing", key->easing);
        grphOpen(&d->w, '[');
        grphNumber(&d->w, key->time);
        grphKeyValue(d, property, key->value);
        grphWordOrNull(&d->w, easing);

        if (key->easing == GRPH_EASING_CUBIC)
        {
            grphOpen(&d->w, '[');
            grphNumber(&d->w, key->e1 / 1000.0);
            grphNumber(&d->w, key->e2 / 1000.0);
            grphNumber(&d->w, key->e3 / 1000.0);
            grphNumber(&d->w, key->e4 / 1000.0);
            grphClose(&d->w, ']');
        }

        grphClose(&d->w, ']');
    }

    grphClose(&d->w, ']');
    grphClose(&d->w, ']');
}

static void grphTimelines(GrphDecompiling *d, const GrphSymbol *symbol)
{
    const GrphTimeline *timeline;
    uint32_t i;
    uint32_t t;

    grphKey(&d->w, "timelines");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_TIME].count; i++)
    {
        timeline = grphRecordAt(d->doc, GRPH_TIME, i);

        if (timeline->symbol != symbol->id)
            continue;

        grphPutNameKey(&d->w, "tl", timeline->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", timeline->id, 1);
        grphMemberNumber(&d->w, "length", timeline->length, 1);
        grphKey(&d->w, "tracks");
        grphOpen(&d->w, '[');

        for (t = timeline->first; grphRunInside(d->doc, GRPH_TRAK, timeline->first, timeline->count) &&
                                  t < timeline->first + timeline->count; t++)
            grphTrack(d, grphRecordAt(d->doc, GRPH_TRAK, t));

        grphClose(&d->w, ']');
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static int grphIsState(const GrphDecompiling *d, uint32_t id)
{
    return grphFind(d->states, d->tableMask, d->doc, GRPH_STAT, id) != GRPH_NOT_FOUND;
}

/* A member naming a state, left out for an id no machine's state has. */
static void grphMemberState(GrphDecompiling *d, const char *key, uint32_t id)
{
    if (!grphIsState(d, id))
        return;

    grphKey(&d->w, key);
    grphPrefixed(&d->w, "s", id);
}

static void grphMemberEvent(GrphDecompiling *d, uint32_t id)
{
    uint32_t record = grphFind(d->events, d->tableMask, d->doc, GRPH_EMIT, id);
    const GrphEvent *event;

    if (id == 0 || record == GRPH_NOT_FOUND)
        return;

    event = grphRecordAt(d->doc, GRPH_EMIT, record);
    grphKey(&d->w, "event");
    grphOpen(&d->w, '[');
    grphString(&d->w, d->doc->texts[event->name]);
    grphNumber(&d->w, event->value);
    grphNumber(&d->w, id);
    grphClose(&d->w, ']');
}

static void grphState(GrphDecompiling *d, const GrphState *state)
{
    const GrphNamed *timeline = grphNamedOf(d, state->timeline);

    grphPutNameKey(&d->w, "s", state->id);
    grphOpen(&d->w, '{');
    grphMemberNumber(&d->w, "id", state->id, 1);

    if (state->timeline != 0 && timeline)
    {
        grphKey(&d->w, "timeline");
        grphPutName(&d->w, timeline);
    }

    grphMemberEnum(&d->w, "mode", GRPH_STAT, "mode", state->mode);
    grphMemberInput(d, "input", state->input);
    grphMemberNumber(&d->w, "speed", state->speed / 1000.0, state->speed != 0);

    if (state->next != 0)
        grphMemberState(d, "next", state->next);

    grphMemberEvent(d, state->event);
    grphClose(&d->w, '}');
}

static void grphTransition(GrphDecompiling *d, const GrphTransition *transition)
{
    grphOpen(&d->w, '{');

    if (transition->from == 0)
        grphMemberWord(&d->w, "from", "*");
    else
        grphMemberState(d, "from", transition->from);

    grphMemberState(d, "to", transition->to);
    grphMemberInput(d, "input", transition->input);
    grphMemberEnum(&d->w, "test", GRPH_TRAN, "test", transition->test);
    grphMemberNumber(&d->w, "a", transition->a, 1);
    grphMemberNumber(&d->w, "b", transition->b, 1);
    grphMemberNumber(&d->w, "crossfade", transition->crossfade, transition->crossfade != 0);
    grphMemberEvent(d, transition->event);
    grphClose(&d->w, '}');
}

static void grphMachines(GrphDecompiling *d, const GrphSymbol *symbol)
{
    const GrphMachine *machine;
    uint32_t i;
    uint32_t k;

    grphKey(&d->w, "machines");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_STMC].count; i++)
    {
        machine = grphRecordAt(d->doc, GRPH_STMC, i);

        if (machine->symbol != symbol->id)
            continue;

        grphPutNameKey(&d->w, "m", machine->id);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", machine->id, 1);
        grphMemberState(d, "initial", machine->initial);
        grphKey(&d->w, "states");
        grphOpen(&d->w, '{');

        for (k = machine->first; grphRunInside(d->doc, GRPH_STAT, machine->first, machine->count) &&
                                 k < machine->first + machine->count; k++)
            grphState(d, grphRecordAt(d->doc, GRPH_STAT, k));

        grphClose(&d->w, '}');
        grphKey(&d->w, "transitions");
        grphOpen(&d->w, '[');

        for (k = machine->firstTransition;
             grphRunInside(d->doc, GRPH_TRAN, machine->firstTransition, machine->transitionCount) &&
             k < machine->firstTransition + machine->transitionCount; k++)
            grphTransition(d, grphRecordAt(d->doc, GRPH_TRAN, k));

        grphClose(&d->w, ']');
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

static void grphSymbols(GrphDecompiling *d)
{
    const GrphSymbol *symbol;
    uint32_t i;

    grphKey(&d->w, "symbols");
    grphOpen(&d->w, '{');

    for (i = 0; i < d->doc->chunks[GRPH_SYMB].count; i++)
    {
        symbol = grphRecordAt(d->doc, GRPH_SYMB, i);
        grphKeyText(&d->w, d->doc->texts[symbol->name]);
        grphOpen(&d->w, '{');
        grphMemberNumber(&d->w, "id", symbol->id, 1);
        grphMemberRef(d, "root", symbol->root);
        grphInputs(d, symbol);
        grphHitsAndDrives(d, symbol);
        grphTimelines(d, symbol);
        grphMachines(d, symbol);
        grphClose(&d->w, '}');
    }

    grphClose(&d->w, '}');
}

DcStatus GrphText_Decompile(const GrphDoc *doc, Arena *scratch, char *out, uint32_t cap, uint32_t *length)
{
    GrphDecompiling d;
    ArenaMark mark = Arena_Mark(scratch);
    DcStatus status;

    Dc_memset(&d, 0, sizeof(d));
    d.doc = doc;
    status = grphPrepare(&d, scratch);

    if (status != DC_OK)
    {
        Arena_Rewind(scratch, mark);
        return status;
    }

    U_sstream_init(&d.w.ss, out, cap);
    grphOpen(&d.w, '{');
    grphMemberNumber(&d.w, "grph", doc->version, 1);
    grphPoints(&d);
    grphStyles(&d);
    grphGroups(&d);
    grphPaths(&d);
    grphLabels(&d);
    grphInstances(&d);
    grphTags(&d);
    grphSymbols(&d);
    grphClose(&d.w, '}');
    U_sstream_put_char(&d.w.ss, '\n');
    Arena_Rewind(scratch, mark);

    if (d.w.ss.status != U_SSTREAM_OK || U_sstream_pos(&d.w.ss) >= cap)
        return DC_ERR_NO_SPACE;

    *length = U_sstream_pos(&d.w.ss);
    return DC_OK;
}
