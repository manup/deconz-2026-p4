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
#include "pl.h"
#include "u_sstream_ex.h"
#include "grph_text_inner.h"

#define GRPH_ARRAY_COUNT(array) ((uint32_t)(sizeof(array) / sizeof((array)[0])))
#define GRPH_TEXT_OCTETS_MAX 0xFFFFu
#define GRPH_GROUP_DEPTH_MAX 64

/* The kinds of name, each its own: a point and a path may share one. An input, a state
   and a symbol's own timeline are named within their symbol or machine. */
typedef enum GrphNameKind
{
    GRPH_NAME_POINT = 0,
    GRPH_NAME_STYLE,
    GRPH_NAME_TEXT_STYLE,
    GRPH_NAME_PATH,
    GRPH_NAME_GROUP,
    GRPH_NAME_TEXT,
    GRPH_NAME_SYMBOL,
    GRPH_NAME_INSTANCE,
    GRPH_NAME_TIMELINE,
    GRPH_NAME_MACHINE,
    GRPH_NAME_INPUT,
    GRPH_NAME_STATE,
    GRPH_NAME_SYMBOL_TIMELINE
} GrphNameKind;

#define GRPH_NAME_BIT(kind) (1u << (kind))
#define GRPH_ANY_OBJECT (GRPH_NAME_BIT(GRPH_NAME_POINT) | GRPH_NAME_BIT(GRPH_NAME_STYLE) | \
                         GRPH_NAME_BIT(GRPH_NAME_TEXT_STYLE) | GRPH_NAME_BIT(GRPH_NAME_PATH) | \
                         GRPH_NAME_BIT(GRPH_NAME_GROUP) | GRPH_NAME_BIT(GRPH_NAME_TEXT) | \
                         GRPH_NAME_BIT(GRPH_NAME_INSTANCE))
#define GRPH_HIT_OBJECT (GRPH_NAME_BIT(GRPH_NAME_PATH) | GRPH_NAME_BIT(GRPH_NAME_GROUP) | \
                         GRPH_NAME_BIT(GRPH_NAME_TEXT) | GRPH_NAME_BIT(GRPH_NAME_INSTANCE))

/* An object given an id, by its record; a reference holds its handle, its index plus one,
   until every id is given. */
typedef struct GrphItem
{
    GrphChunk chunk;
    uint32_t record;
    uint32_t id;
} GrphItem;

typedef struct GrphName
{
    GrphNameKind kind;
    uint32_t scope;             /* the symbol's or machine's handle, 0 for a name of the file */
    DcStr name;
    uint32_t handle;            /* 0: an empty slot */
} GrphName;

typedef struct GrphEventKey
{
    DcStr name;
    double value;
    int hasId;
    double id;
    uint32_t handle;
} GrphEventKey;

typedef struct GrphCompiling
{
    const GrphJson *json;
    Arena *arena;
    GrphDoc *doc;
    GrphTextFaultAt *fault;
    uint32_t root;
    uint32_t namedPoints;
    uint32_t capacity[GRPH_CHUNK_COUNT];
    GrphItem *items;
    uint32_t itemCount;
    uint32_t *pending;
    uint32_t pendingCount;
    uint32_t *taken;            /* the ids given, open addressing, 0 an empty slot */
    uint32_t takenMask;
    GrphName *names;
    uint32_t nameMask;
    GrphEventKey *events;
    uint32_t eventCount;
    uint32_t *symbolHandles;    /* each symbol record's handle */
    uint32_t *symbolValues;     /* and its object in the text */
    uint32_t *symbolRoots;      /* and its root group's handle, as its text names it */
    uint32_t textCapacity;
} GrphCompiling;

static const char *const s_top[] = {
    "grph", "points", "styles", "textStyles", "groups", "paths", "texts", "instances", "tags", "symbols"
};
static const char *const s_pointKeys[] = { "id", "at" };
static const char *const s_styleKeys[] = { "id", "width", "stroke", "fill", "fillKind", "line", "cap", "join" };
static const char *const s_textStyleKeys[] = { "id", "size", "colour", "weight", "align" };
static const char *const s_groupKeys[] = {
    "id", "parent", "origin", "clip", "rotation", "scale", "opacity", "order", "symbol"
};
static const char *const s_pathKeys[] = { "id", "group", "style", "closed", "order", "start", "segments" };
static const char *const s_textKeys[] = {
    "id", "group", "style", "at", "maxWidth", "text", "order", "input", "divisor", "decimals"
};
static const char *const s_instanceKeys[] = {
    "id", "group", "symbol", "file", "at", "rotation", "scale", "mirror", "order"
};
static const char *const s_symbolKeys[] = { "id", "root", "inputs", "hits", "drives", "timelines", "machines" };
static const char *const s_inputKeys[] = { "id", "kind", "min", "max", "initial" };
static const char *const s_timelineKeys[] = { "id", "length", "tracks" };
static const char *const s_machineKeys[] = { "id", "initial", "states", "transitions" };
static const char *const s_stateKeys[] = { "id", "timeline", "mode", "input", "speed", "next", "event" };
static const char *const s_transitionKeys[] = { "from", "to", "input", "test", "a", "b", "crossfade", "event" };

typedef struct GrphTextWords
{
    const char *text;
} GrphTextWords;

static const GrphTextWords s_faults[GRPH_TEXT_FAULT_COUNT] = {
    { "compiled" },
    { "not JSON" },
    { "\"grph\" is not 0" },
    { "a key of no meaning here" },
    { "a key given twice" },
    { "a value of the wrong type" },
    { "a number its field cannot hold" },
    { "an id no whole number from 1 to 2^32 - 1" },
    { "an id given twice" },
    { "a name given to two objects of its kind" },
    { "names no object of a kind it may name" },
    { "names objects of two kinds it may name; rename one" },
    { "no value of its enumeration" },
    { "a segment not line, move, arc, circle or cubic" },
    { "no property of that name" },
    { "no input of that name in its symbol" },
    { "no state of that name in its machine" },
    { "no timeline of that name in its symbol" },
    { "a machine without its initial state" },
    { "too large for vgor's memory" }
};

const char *GrphText_FaultText(GrphTextFault fault)
{
    return s_faults[fault].text;
}

static DcStatus grphRefuse(GrphCompiling *c, GrphTextFault fault, uint32_t value)
{
    c->fault->fault = fault;
    c->fault->at = GrphTextJson_Offset(c->json, value);
    return DC_ERR_INVALID;
}

static DcStatus grphNoRoom(GrphCompiling *c)
{
    c->fault->fault = GRPH_TEXT_FAULT_TOO_LARGE;
    c->fault->at = 0;
    return DC_ERR_INVALID;
}

static uint32_t grphMember(const GrphCompiling *c, uint32_t object, const char *name)
{
    return GrphTextJson_Member(c->json, object, name);
}

static GrphJsonType grphType(const GrphCompiling *c, uint32_t value)
{
    return GrphTextJson_Type(c->json, value);
}

static int grphIsNullish(const GrphCompiling *c, uint32_t value)
{
    return grphType(c, value) == GRPH_JSON_ABSENT || grphType(c, value) == GRPH_JSON_NULL;
}

/* Math.round's: the nearest whole number, a half up. */
static double grphRound(double value)
{
    double whole = Pl_Floor(value);

    if (value - whole >= 0.5)
        whole += 1.0;

    return whole;
}

/* Every key of object one of keys, each once. */
static DcStatus grphKnown(GrphCompiling *c, uint32_t object, const char *const *keys, uint32_t keyCount)
{
    uint32_t seen = 0;
    uint32_t key = 0;
    uint32_t i = 0;
    DcStr name;

    for (key = GrphTextJson_First(c->json, object); key != GRPH_JSON_NONE; key = GrphTextJson_Next(c->json, object, key))
    {
        name = DcStr_Make(c->json->text + c->json->tokens[key].pos, (uint32_t)c->json->tokens[key].len);

        for (i = 0; i < keyCount && !DcStr_EqualText(name, keys[i]); i++)
            continue;

        if (i == keyCount)
            return grphRefuse(c, GRPH_TEXT_FAULT_KEY_UNKNOWN, key);

        if (seen & (1u << i))
            return grphRefuse(c, GRPH_TEXT_FAULT_KEY_TWICE, key);

        seen |= 1u << i;
    }

    return DC_OK;
}

static DcStatus grphKnownObject(GrphCompiling *c, uint32_t object, const char *const *keys, uint32_t keyCount)
{
    if (grphType(c, object) != GRPH_JSON_OBJECT)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, object);

    return grphKnown(c, object, keys, keyCount);
}

/* A number, the fallback for a value JavaScript takes as false, as `value || fallback`. */
static DcStatus grphNumberOr(GrphCompiling *c, uint32_t value, double fallback, double *out)
{
    *out = fallback;

    if (!GrphTextJson_IsTruthy(c->json, value))
        return DC_OK;

    if (!GrphTextJson_Number(c->json, value, out))
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    return DC_OK;
}

/* A number, the fallback for none or null, as `value ?? fallback`. */
static DcStatus grphNumberNullish(GrphCompiling *c, uint32_t value, double fallback, double *out)
{
    *out = fallback;

    if (grphIsNullish(c, value))
        return DC_OK;

    if (!GrphTextJson_Number(c->json, value, out))
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    return DC_OK;
}

/* A number its field's type holds whole, its bits; refused for one it does not. */
static DcStatus grphFit(GrphCompiling *c, uint32_t value, double number, GrphType type, uint32_t *out)
{
    double low = 0.0;
    double high = 4294967295.0;

    switch (type)
    {
    case GRPH_TYPE_U8:
        high = 255.0;
        break;

    case GRPH_TYPE_U16:
        high = 65535.0;
        break;

    case GRPH_TYPE_I16:
        low = -32768.0;
        high = 32767.0;
        break;

    case GRPH_TYPE_I32:
        low = -2147483648.0;
        high = 2147483647.0;
        break;

    case GRPH_TYPE_U32:
    case GRPH_TYPE_TEXT:
        break;
    }

    if (!(number >= low && number <= high) || Pl_Floor(number) != number)
        return grphRefuse(c, GRPH_TEXT_FAULT_RANGE, value);

    if (number < 0.0)
        *out = (uint32_t)(int32_t)number;
    else
        *out = (uint32_t)number;

    return DC_OK;
}

/* A field as the format's writer takes it: none or false 0, else a whole number it holds. */
static DcStatus grphWhole(GrphCompiling *c, uint32_t value, GrphType type, uint32_t *out)
{
    double number;
    DcStatus status = grphNumberOr(c, value, 0.0, &number);

    if (status != DC_OK)
        return status;

    return grphFit(c, value, number, type, out);
}

/* A number in a unit of the text, as tenths, thousandths: round(number × scale). */
static DcStatus grphScaled(GrphCompiling *c, uint32_t value, double number, double scale, GrphType type, uint32_t *out)
{
    return grphFit(c, value, grphRound(number * scale), type, out);
}

static DcStatus grphNumberScaled(GrphCompiling *c, uint32_t value, double fallback, double scale, GrphType type,
                                 uint32_t *out)
{
    double number;
    DcStatus status = grphNumberOr(c, value, fallback, &number);

    if (status != DC_OK)
        return status;

    return grphScaled(c, value, number, scale, type, out);
}

/* A number that must be there: refused, as NaN would be, when it is not one. */
static DcStatus grphRequiredScaled(GrphCompiling *c, uint32_t value, double scale, GrphType type, uint32_t *out)
{
    double number;

    if (!GrphTextJson_Number(c->json, value, &number))
        return grphRefuse(c, GRPH_TEXT_FAULT_RANGE, value);

    return grphScaled(c, value, number, scale, type, out);
}

static DcStatus grphString(GrphCompiling *c, uint32_t value, DcStr *out)
{
    DcStatus status = GrphTextJson_String(c->json, value, c->arena, out);

    if (status == DC_ERR_NO_SPACE)
        return grphNoRoom(c);

    if (status != DC_OK)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    return DC_OK;
}

/* A text into the document, its index: 0 for the empty text. */
static DcStatus grphText(GrphCompiling *c, uint32_t value, DcStr text, uint32_t *index)
{
    GrphDoc *doc = c->doc;

    *index = 0;

    if (text.length == 0)
        return DC_OK;

    if (text.length > GRPH_TEXT_OCTETS_MAX)
        return grphRefuse(c, GRPH_TEXT_FAULT_RANGE, value);

    if (doc->textCount == c->textCapacity)
        return grphNoRoom(c);

    doc->texts[doc->textCount] = text;
    *index = doc->textCount;
    doc->textCount++;
    return DC_OK;
}

/* A string field, `value || ''`. */
static DcStatus grphStringOr(GrphCompiling *c, uint32_t value, uint32_t *index)
{
    DcStr text;
    DcStatus status;

    *index = 0;

    if (!GrphTextJson_IsTruthy(c->json, value))
        return DC_OK;

    status = grphString(c, value, &text);

    if (status != DC_OK)
        return status;

    return grphText(c, value, text, index);
}

/* The index of name among names, as text.mjs's enumerations; fallback for none. */
static DcStatus grphEnum(GrphCompiling *c, uint32_t value, const char *fallback, GrphChunk chunk, const char *field,
                         uint8_t *out)
{
    const GrphEnum *enums;
    DcStr name;
    uint32_t count = 0;
    uint32_t e = 0;
    uint32_t i = 0;
    DcStatus status;

    name = DcStr_Make("", 0);

    if (fallback)
        name = DcStr_Bounded(fallback, GRPH_TEXT_OCTETS_MAX);

    if (grphType(c, value) != GRPH_JSON_ABSENT || !fallback)
    {
        if (grphType(c, value) != GRPH_JSON_STRING)
            return grphRefuse(c, GRPH_TEXT_FAULT_ENUM, value);

        status = grphString(c, value, &name);

        if (status != DC_OK)
            return status;
    }

    enums = Grph_Enums(&count);

    for (e = 0; e < count; e++)
    {
        if (enums[e].chunk != chunk || !Dc_streq(enums[e].field, field))
            continue;

        for (i = 0; i < enums[e].count; i++)
        {
            if (enums[e].names[i] && DcStr_EqualText(name, enums[e].names[i]))
            {
                *out = (uint8_t)i;
                return DC_OK;
            }
        }
    }

    return grphRefuse(c, GRPH_TEXT_FAULT_ENUM, value);
}

static uint32_t grphHashName(GrphNameKind kind, uint32_t scope, DcStr name)
{
    uint32_t hash = 2166136261u ^ (uint32_t)kind ^ (scope * 2654435761u);
    uint32_t i = 0;

    for (i = 0; i < name.length; i++)
    {
        hash ^= (uint8_t)name.text[i];
        hash *= 16777619u;
    }

    return hash;
}

static GrphName *grphNameSlot(const GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name)
{
    GrphName *slot;
    uint32_t at = grphHashName(kind, scope, name) & c->nameMask;

    for (;;)
    {
        slot = &c->names[at];

        if (slot->handle == 0 || (slot->kind == kind && slot->scope == scope && DcStr_Equal(slot->name, name)))
            return slot;

        at = (at + 1) & c->nameMask;
    }
}

static uint32_t grphFindName(const GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name)
{
    return grphNameSlot(c, kind, scope, name)->handle;
}

static int grphIsTaken(const GrphCompiling *c, uint32_t id)
{
    uint32_t at = (id * 2654435761u) & c->takenMask;

    while (c->taken[at] != 0)
    {
        if (c->taken[at] == id)
            return 1;

        at = (at + 1) & c->takenMask;
    }

    return 0;
}

static void grphTake(GrphCompiling *c, uint32_t id)
{
    uint32_t at = (id * 2654435761u) & c->takenMask;

    while (c->taken[at] != 0 && c->taken[at] != id)
        at = (at + 1) & c->takenMask;

    c->taken[at] = id;
}

/* A new record of chunk, zeroed, its index. */
static DcStatus grphNewRecord(GrphCompiling *c, GrphChunk chunk, uint32_t *record, void **at)
{
    GrphRecords *records = &c->doc->chunks[chunk];

    if (records->count == c->capacity[chunk])
        return grphNoRoom(c);

    *record = records->count;
    *at = (uint8_t *)records->records + (uint64_t)records->count * Grph_ChunkSpec(chunk)->structSize;
    records->count++;
    return DC_OK;
}

/* An object's id: the one given, once and whole, else one given once all are known. */
static DcStatus grphClaim(GrphCompiling *c, GrphChunk chunk, uint32_t record, uint32_t explicitId, uint32_t *handle)
{
    GrphItem *item = &c->items[c->itemCount];
    double number;

    item->chunk = chunk;
    item->record = record;
    item->id = 0;
    c->itemCount++;
    *handle = c->itemCount;

    if (grphType(c, explicitId) == GRPH_JSON_ABSENT)
    {
        c->pending[c->pendingCount] = *handle;
        c->pendingCount++;
        return DC_OK;
    }

    if (!GrphTextJson_Number(c->json, explicitId, &number) || number < 1.0 || number > 4294967295.0 ||
        Pl_Floor(number) != number)
        return grphRefuse(c, GRPH_TEXT_FAULT_ID, explicitId);

    if (grphIsTaken(c, (uint32_t)number))
        return grphRefuse(c, GRPH_TEXT_FAULT_ID_TWICE, explicitId);

    item->id = (uint32_t)number;
    grphTake(c, item->id);
    return DC_OK;
}

static DcStatus grphAddName(GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name, uint32_t key,
                            uint32_t handle)
{
    GrphName *slot = grphNameSlot(c, kind, scope, name);

    if (slot->handle != 0)
        return grphRefuse(c, GRPH_TEXT_FAULT_NAME_TWICE, key);

    slot->kind = kind;
    slot->scope = scope;
    slot->name = name;
    slot->handle = handle;
    return DC_OK;
}

/* A named object of the file: its keys known, its name its kind's alone, its id claimed. */
static DcStatus grphDeclare(GrphCompiling *c, GrphNameKind kind, GrphChunk chunk, uint32_t key, DcStr name,
                            uint32_t source, const char *const *keys, uint32_t keyCount, uint32_t *record,
                            void **at, uint32_t *handle)
{
    DcStatus status = DC_OK;

    if (grphType(c, source) == GRPH_JSON_OBJECT && keys)
        status = grphKnown(c, source, keys, keyCount);

    if (status == DC_OK && grphFindName(c, kind, 0, name) != 0)
        status = grphRefuse(c, GRPH_TEXT_FAULT_NAME_TWICE, key);

    if (status == DC_OK)
        status = grphNewRecord(c, chunk, record, at);

    if (status == DC_OK)
        status = grphClaim(c, chunk, *record, grphMember(c, source, "id"), handle);

    if (status == DC_OK)
        status = grphAddName(c, kind, 0, name, key, *handle);

    return status;
}

/* A reference by name to an object of one of kinds: its handle, 0 for none or null. */
static DcStatus grphLookup(GrphCompiling *c, uint32_t value, uint32_t kinds, uint32_t *handle)
{
    DcStr name;
    uint32_t found = 0;
    uint32_t kind = 0;
    uint32_t h = 0;
    DcStatus status;

    *handle = 0;

    if (grphIsNullish(c, value))
        return DC_OK;

    if (grphType(c, value) != GRPH_JSON_STRING)
        return grphRefuse(c, GRPH_TEXT_FAULT_NAME_UNKNOWN, value);

    status = grphString(c, value, &name);

    if (status != DC_OK)
        return status;

    for (kind = 0; kind <= GRPH_NAME_MACHINE; kind++)
    {
        if ((kinds & GRPH_NAME_BIT(kind)) == 0)
            continue;

        h = grphFindName(c, (GrphNameKind)kind, 0, name);

        if (h == 0)
            continue;

        if (found != 0)
            return grphRefuse(c, GRPH_TEXT_FAULT_NAME_AMBIGUOUS, value);

        found = h;
    }

    if (found == 0)
        return grphRefuse(c, GRPH_TEXT_FAULT_NAME_UNKNOWN, value);

    *handle = found;
    return DC_OK;
}

static DcStatus grphNewPointAt(GrphCompiling *c, uint32_t at, GrphPoint *point)
{
    uint32_t x = 0;
    uint32_t y = 0;
    uint32_t z = 0;
    DcStatus status;

    if (grphType(c, at) != GRPH_JSON_ARRAY)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, at);

    status = grphRequiredScaled(c, GrphTextJson_At(c->json, at, 0), 10.0, GRPH_TYPE_I32, &x);

    if (status == DC_OK)
        status = grphRequiredScaled(c, GrphTextJson_At(c->json, at, 1), 10.0, GRPH_TYPE_I32, &y);

    if (status == DC_OK)
        status = grphNumberScaled(c, GrphTextJson_At(c->json, at, 2), 0.0, 10.0, GRPH_TYPE_I32, &z);

    point->x = (int32_t)x;
    point->y = (int32_t)y;
    point->z = (int32_t)z;
    return status;
}

/* A point named, or given as coordinates: a point of its own, given an id once all are. */
static DcStatus grphPoint(GrphCompiling *c, uint32_t value, uint32_t *handle)
{
    GrphPoint *point;
    uint32_t record = 0;
    DcStatus status;

    if (grphType(c, value) != GRPH_JSON_ARRAY)
        return grphLookup(c, value, GRPH_NAME_BIT(GRPH_NAME_POINT), handle);

    status = grphNewRecord(c, GRPH_PNTS, &record, (void **)&point);

    if (status == DC_OK)
        status = grphNewPointAt(c, value, point);

    if (status == DC_OK)
        status = grphClaim(c, GRPH_PNTS, record, GRPH_JSON_NONE, handle);

    return status;
}

static void *grphRecordAt(const GrphDoc *doc, GrphChunk chunk, uint32_t record)
{
    return (uint8_t *)doc->chunks[chunk].records + (uint64_t)record * Grph_ChunkSpec(chunk)->structSize;
}

/* A string's text as the file gives it, escapes and all. */
static DcStr grphKeyName(const GrphCompiling *c, uint32_t key)
{
    return DcStr_Make(c->json->text + c->json->tokens[key].pos, (uint32_t)c->json->tokens[key].len);
}

static DcStatus grphKeyText(GrphCompiling *c, uint32_t key, DcStr *name)
{
    return grphString(c, key, name);
}

static DcStatus grphPoints(GrphCompiling *c)
{
    uint32_t section = grphMember(c, c->root, "points");
    GrphPoint *point;
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t at = 0;
    uint32_t record = 0;
    uint32_t handle = 0;
    DcStr name;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, section, key))
    {
        value = GrphTextJson_Value(c->json, key);
        at = value;

        if (grphType(c, value) == GRPH_JSON_OBJECT)
            at = grphMember(c, value, "at");

        status = grphKeyText(c, key, &name);

        if (status == DC_OK)
            status = grphDeclare(c, GRPH_NAME_POINT, GRPH_PNTS, key, name, value, s_pointKeys,
                                 GRPH_ARRAY_COUNT(s_pointKeys), &record, (void **)&point, &handle);

        if (status == DC_OK)
            status = grphNewPointAt(c, at, point);
    }

    c->namedPoints = c->doc->chunks[GRPH_PNTS].count;
    return status;
}

static DcStatus grphStyle(GrphCompiling *c, uint32_t value, GrphStyle *style)
{
    uint32_t width = 0;
    uint32_t stroke = 0;
    uint32_t fill = 0;
    DcStatus status;

    status = grphNumberScaled(c, grphMember(c, value, "width"), 0.0, 10.0, GRPH_TYPE_I32, &width);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "stroke"), GRPH_TYPE_U16, &stroke);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "fill"), GRPH_TYPE_U16, &fill);

    if (status == DC_OK)
        status = grphEnum(c, grphMember(c, value, "fillKind"), "none", GRPH_STYL, "fillKind", &style->fillKind);

    if (status == DC_OK)
        status = grphEnum(c, grphMember(c, value, "line"), "solid", GRPH_STYL, "line", &style->line);

    if (status == DC_OK)
        status = grphEnum(c, grphMember(c, value, "cap"), "butt", GRPH_STYL, "cap", &style->cap);

    if (status == DC_OK)
        status = grphEnum(c, grphMember(c, value, "join"), "miter", GRPH_STYL, "join", &style->join);

    style->width = (int32_t)width;
    style->stroke = (uint16_t)stroke;
    style->fill = (uint16_t)fill;
    return status;
}

static DcStatus grphTextStyle(GrphCompiling *c, uint32_t value, GrphTextStyle *style)
{
    double weight;
    uint32_t size = 0;
    uint32_t colour = 0;
    uint32_t hundreds = 0;
    DcStatus status;

    status = grphNumberScaled(c, grphMember(c, value, "size"), 4.0, 10.0, GRPH_TYPE_I32, &size);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "colour"), GRPH_TYPE_U16, &colour);

    if (status == DC_OK)
        status = grphNumberOr(c, grphMember(c, value, "weight"), 400.0, &weight);

    if (status == DC_OK)
        status = grphFit(c, grphMember(c, value, "weight"), grphRound(weight / 100.0), GRPH_TYPE_U8, &hundreds);

    if (status == DC_OK)
        status = grphEnum(c, grphMember(c, value, "align"), "left", GRPH_TSTY, "align", &style->align);

    style->size = (int32_t)size;
    style->colour = (uint16_t)colour;
    style->weight = (uint8_t)hundreds;
    return status;
}

/* A section's members, each an object declared as kind, made by make when it is given. */
static DcStatus grphSection(GrphCompiling *c, const char *sectionName, GrphNameKind kind, GrphChunk chunk,
                            const char *const *keys, uint32_t keyCount,
                            DcStatus (*make)(GrphCompiling *c, uint32_t value, void *record))
{
    uint32_t section = grphMember(c, c->root, sectionName);
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t record = 0;
    uint32_t handle = 0;
    void *at;
    DcStr name;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, section, key))
    {
        value = GrphTextJson_Value(c->json, key);
        status = grphKeyText(c, key, &name);

        if (status == DC_OK && grphType(c, value) != GRPH_JSON_OBJECT)
            status = grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

        if (status == DC_OK)
            status = grphDeclare(c, kind, chunk, key, name, value, keys, keyCount, &record, &at, &handle);

        if (status == DC_OK && make)
            status = make(c, value, at);
    }

    return status;
}

static DcStatus grphMakeStyle(GrphCompiling *c, uint32_t value, void *record)
{
    return grphStyle(c, value, record);
}

static DcStatus grphMakeTextStyle(GrphCompiling *c, uint32_t value, void *record)
{
    return grphTextStyle(c, value, record);
}

static DcStatus grphInput(GrphCompiling *c, uint32_t value, GrphInput *input)
{
    uint32_t max = GrphTextJson_Member(c->json, value, "max");
    uint32_t min = 0;
    uint32_t initial = 0;
    uint32_t maximum = 1;
    DcStatus status;

    status = grphEnum(c, grphMember(c, value, "kind"), "number", GRPH_INPT, "kind", &input->kind);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "min"), GRPH_TYPE_I32, &min);

    if (status == DC_OK && grphType(c, max) != GRPH_JSON_ABSENT)
        status = grphWhole(c, max, GRPH_TYPE_I32, &maximum);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "initial"), GRPH_TYPE_I32, &initial);

    input->min = (int32_t)min;
    input->max = (int32_t)maximum;
    input->initial = (int32_t)initial;
    return status;
}

static DcStatus grphSymbolInputs(GrphCompiling *c, uint32_t value, GrphSymbol *symbol, uint32_t handle)
{
    uint32_t inputs = grphMember(c, value, "inputs");
    GrphInput *input;
    uint32_t key = 0;
    uint32_t inputValue = 0;
    uint32_t record = 0;
    uint32_t inputHandle = 0;
    DcStr name;
    DcStatus status = DC_OK;

    symbol->first = c->doc->chunks[GRPH_INPT].count;

    for (key = GrphTextJson_First(c->json, inputs); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, inputs, key))
    {
        inputValue = GrphTextJson_Value(c->json, key);
        status = grphKnownObject(c, inputValue, s_inputKeys, GRPH_ARRAY_COUNT(s_inputKeys));

        if (status == DC_OK)
            status = grphNewRecord(c, GRPH_INPT, &record, (void **)&input);

        if (status == DC_OK)
            status = grphString(c, key, &name);

        if (status == DC_OK)
            status = grphText(c, key, name, &input->name);

        if (status == DC_OK)
            status = grphInput(c, inputValue, input);

        if (status == DC_OK)
            status = grphClaim(c, GRPH_INPT, record, grphMember(c, inputValue, "id"), &inputHandle);

        if (status == DC_OK)
            status = grphAddName(c, GRPH_NAME_INPUT, handle, name, key, inputHandle);
    }

    symbol->count = c->doc->chunks[GRPH_INPT].count - symbol->first;
    return status;
}

/* Each symbol declared, its inputs given their ids right after it, named within it. */
static DcStatus grphDeclareSymbols(GrphCompiling *c)
{
    uint32_t section = grphMember(c, c->root, "symbols");
    GrphSymbol *symbol;
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t record = 0;
    uint32_t handle = 0;
    DcStr name;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, section, key))
    {
        value = GrphTextJson_Value(c->json, key);
        status = grphKeyText(c, key, &name);

        if (status == DC_OK && grphType(c, value) != GRPH_JSON_OBJECT)
            status = grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

        if (status == DC_OK)
            status = grphDeclare(c, GRPH_NAME_SYMBOL, GRPH_SYMB, key, name, value, s_symbolKeys,
                                 GRPH_ARRAY_COUNT(s_symbolKeys), &record, (void **)&symbol, &handle);

        if (status == DC_OK)
            status = grphText(c, key, name, &symbol->name);

        if (status == DC_OK)
        {
            c->symbolHandles[record] = handle;
            c->symbolValues[record] = value;
            status = grphSymbolInputs(c, value, symbol, handle);
        }
    }

    return status;
}

static DcStatus grphSegment(GrphCompiling *c, uint32_t value, uint32_t start, GrphSegment *segment)
{
    uint32_t kind = GrphTextJson_At(c->json, value, 0);
    uint32_t a = GrphTextJson_At(c->json, value, 1);
    uint32_t b = GrphTextJson_At(c->json, value, 2);
    uint32_t d = GrphTextJson_At(c->json, value, 3);
    DcStr name;
    DcStatus status;

    if (grphType(c, value) != GRPH_JSON_ARRAY)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    if (grphType(c, kind) != GRPH_JSON_STRING)
        return grphRefuse(c, GRPH_TEXT_FAULT_SEGMENT, value);

    status = grphString(c, kind, &name);

    if (status != DC_OK)
        return status;

    if (DcStr_EqualText(name, "line") || DcStr_EqualText(name, "move"))
    {
        segment->kind = GRPH_SEGMENT_LINE;

        if (DcStr_EqualText(name, "move"))
            segment->kind = GRPH_SEGMENT_MOVE;

        return grphPoint(c, a, &segment->p1);
    }

    if (DcStr_EqualText(name, "arc"))
    {
        segment->kind = GRPH_SEGMENT_ARC;
        segment->flags = GRPH_ARC_CLOCKWISE;

        if (grphType(c, d) == GRPH_JSON_STRING && DcStr_EqualText(grphKeyName(c, d), "ccw"))
            segment->flags = 0;

        status = grphPoint(c, a, &segment->p1);

        if (status == DC_OK)
            status = grphPoint(c, b, &segment->p2);

        return status;
    }

    if (DcStr_EqualText(name, "circle"))
    {
        segment->kind = GRPH_SEGMENT_ARC;
        segment->flags = GRPH_ARC_CIRCLE | GRPH_ARC_CLOCKWISE;

        if (grphType(c, b) == GRPH_JSON_STRING && DcStr_EqualText(grphKeyName(c, b), "ccw"))
            segment->flags = GRPH_ARC_CIRCLE;

        segment->p1 = start;
        return grphPoint(c, a, &segment->p2);
    }

    if (DcStr_EqualText(name, "cubic"))
    {
        segment->kind = GRPH_SEGMENT_CUBIC;
        status = grphPoint(c, a, &segment->p1);

        if (status == DC_OK)
            status = grphPoint(c, b, &segment->p2);

        if (status == DC_OK)
            status = grphPoint(c, d, &segment->p3);

        return status;
    }

    return grphRefuse(c, GRPH_TEXT_FAULT_SEGMENT, kind);
}

static DcStatus grphPaths(GrphCompiling *c)
{
    uint32_t section = grphMember(c, c->root, "paths");
    GrphSegment *segment;
    GrphPath *path;
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t segments = 0;
    uint32_t item = 0;
    uint32_t record = 0;
    uint32_t order = 0;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, section, key))
    {
        value = GrphTextJson_Value(c->json, key);
        path = grphRecordAt(c->doc, GRPH_PATH, record);
        status = grphLookup(c, grphMember(c, value, "group"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &path->group);

        if (status == DC_OK)
            status = grphLookup(c, grphMember(c, value, "style"), GRPH_NAME_BIT(GRPH_NAME_STYLE), &path->style);

        if (status == DC_OK)
            status = grphPoint(c, grphMember(c, value, "start"), &path->start);

        if (status == DC_OK && GrphTextJson_IsTruthy(c->json, grphMember(c, value, "closed")))
            path->flags = GRPH_PATH_CLOSED;

        if (status == DC_OK)
            status = grphWhole(c, grphMember(c, value, "order"), GRPH_TYPE_I16, &order);

        path->order = (int16_t)order;
        segments = grphMember(c, value, "segments");
        path->first = c->doc->chunks[GRPH_SEGS].count;

        for (item = GrphTextJson_First(c->json, segments); item != GRPH_JSON_NONE && status == DC_OK;
             item = GrphTextJson_Next(c->json, segments, item))
        {
            status = grphNewRecord(c, GRPH_SEGS, &order, (void **)&segment);

            if (status == DC_OK)
                status = grphSegment(c, item, path->start, segment);
        }

        path->count = c->doc->chunks[GRPH_SEGS].count - path->first;
        record++;
    }

    return status;
}

/* A scale, one number for both axes or a pair, as thousandths. */
static DcStatus grphScale(GrphCompiling *c, uint32_t value, int32_t *scaleX, int32_t *scaleY)
{
    uint32_t x = 0;
    uint32_t y = 0;
    double both;
    DcStatus status;

    if (grphType(c, value) == GRPH_JSON_ARRAY)
    {
        status = grphRequiredScaled(c, GrphTextJson_At(c->json, value, 0), 1000.0, GRPH_TYPE_I32, &x);

        if (status == DC_OK)
            status = grphRequiredScaled(c, GrphTextJson_At(c->json, value, 1), 1000.0, GRPH_TYPE_I32, &y);
    }
    else
    {
        status = grphNumberNullish(c, value, 1.0, &both);

        if (status == DC_OK)
            status = grphScaled(c, value, both, 1000.0, GRPH_TYPE_I32, &x);

        y = x;
    }

    *scaleX = (int32_t)x;
    *scaleY = (int32_t)y;
    return status;
}

static DcStatus grphGroup(GrphCompiling *c, uint32_t value, GrphGroup *group)
{
    uint32_t origin = grphMember(c, value, "origin");
    uint32_t rotation = 0;
    uint32_t opacity = 0;
    uint32_t order = 0;
    double fraction;
    DcStatus status;

    status = grphLookup(c, grphMember(c, value, "parent"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &group->parent);

    if (status == DC_OK && GrphTextJson_IsTruthy(c->json, origin))
        status = grphPoint(c, origin, &group->origin);

    if (status == DC_OK)
        status = grphLookup(c, grphMember(c, value, "clip"), GRPH_NAME_BIT(GRPH_NAME_PATH), &group->clip);

    if (status == DC_OK)
        status = grphNumberScaled(c, grphMember(c, value, "rotation"), 0.0, 1000.0, GRPH_TYPE_I32, &rotation);

    if (status == DC_OK)
        status = grphScale(c, grphMember(c, value, "scale"), &group->scaleX, &group->scaleY);

    if (status == DC_OK)
        status = grphNumberNullish(c, grphMember(c, value, "opacity"), 1.0, &fraction);

    if (status == DC_OK)
        status = grphScaled(c, grphMember(c, value, "opacity"), fraction, 1000.0, GRPH_TYPE_I32, &opacity);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "order"), GRPH_TYPE_I16, &order);

    if (status == DC_OK && GrphTextJson_IsTruthy(c->json, grphMember(c, value, "symbol")))
        group->flags = GRPH_GROUP_SYMBOL;

    group->rotation = (int32_t)rotation;
    group->opacity = (int32_t)opacity;
    group->order = (int16_t)order;
    return status;
}

static DcStatus grphGroups(GrphCompiling *c)
{
    uint32_t section = grphMember(c, c->root, "groups");
    uint32_t key = 0;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, section, key))
    {
        status = grphGroup(c, GrphTextJson_Value(c->json, key), grphRecordAt(c->doc, GRPH_GRUP, record));
        record++;
    }

    return status;
}

/* The symbol a group is drawn in: the first whose root, as its text names it, is the group
   or one of its parents, 64 deep at most. */
static uint32_t grphSymbolOf(const GrphCompiling *c, uint32_t group)
{
    const GrphGroup *record;
    uint32_t depth = 0;
    uint32_t s = 0;

    for (depth = 0; group != 0 && depth < GRPH_GROUP_DEPTH_MAX; depth++)
    {
        for (s = 0; s < c->doc->chunks[GRPH_SYMB].count; s++)
        {
            if (c->symbolRoots[s] == group)
                return c->symbolHandles[s];
        }

        record = grphRecordAt(c->doc, GRPH_GRUP, c->items[group - 1].record);
        group = record->parent;
    }

    return 0;
}

static void grphFindSymbolRoots(GrphCompiling *c)
{
    uint32_t root = 0;
    uint32_t s = 0;
    DcStr name;

    for (s = 0; s < c->doc->chunks[GRPH_SYMB].count; s++)
    {
        root = grphMember(c, c->symbolValues[s], "root");
        c->symbolRoots[s] = 0;

        if (GrphTextJson_String(c->json, root, c->arena, &name) == DC_OK)
            c->symbolRoots[s] = grphFindName(c, GRPH_NAME_GROUP, 0, name);
    }
}

/* An input of a symbol by its name: 0 for none or null; refused when it has none so named. */
static DcStatus grphInputOf(GrphCompiling *c, uint32_t symbol, uint32_t value, uint32_t *handle)
{
    DcStr name;
    DcStatus status;

    *handle = 0;

    if (grphIsNullish(c, value))
        return DC_OK;

    if (symbol == 0 || grphType(c, value) != GRPH_JSON_STRING)
        return grphRefuse(c, GRPH_TEXT_FAULT_INPUT, value);

    status = grphString(c, value, &name);

    if (status != DC_OK)
        return status;

    *handle = grphFindName(c, GRPH_NAME_INPUT, symbol, name);

    if (*handle == 0)
        return grphRefuse(c, GRPH_TEXT_FAULT_INPUT, value);

    return DC_OK;
}

static DcStatus grphLabel(GrphCompiling *c, uint32_t value, GrphLabel *label)
{
    uint32_t input = grphMember(c, value, "input");
    uint32_t maxWidth = 0;
    uint32_t order = 0;
    uint32_t decimals = 0;
    uint32_t divisor = 0;
    double number;
    DcStatus status;

    status = grphLookup(c, grphMember(c, value, "group"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &label->group);

    if (status == DC_OK)
        status = grphLookup(c, grphMember(c, value, "style"), GRPH_NAME_BIT(GRPH_NAME_TEXT_STYLE), &label->style);

    if (status == DC_OK)
        status = grphPoint(c, grphMember(c, value, "at"), &label->anchor);

    if (status == DC_OK)
        status = grphNumberScaled(c, grphMember(c, value, "maxWidth"), 0.0, 10.0, GRPH_TYPE_I32, &maxWidth);

    if (status == DC_OK)
        status = grphStringOr(c, grphMember(c, value, "text"), &label->text);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "order"), GRPH_TYPE_I16, &order);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "decimals"), GRPH_TYPE_U8, &decimals);

    if (status == DC_OK && GrphTextJson_IsTruthy(c->json, input))
        status = grphInputOf(c, grphSymbolOf(c, label->group), input, &label->input);

    if (status == DC_OK)
        status = grphNumberOr(c, grphMember(c, value, "divisor"), GrphTextJson_IsTruthy(c->json, input), &number);

    if (status == DC_OK)
        status = grphFit(c, grphMember(c, value, "divisor"), number, GRPH_TYPE_I32, &divisor);

    label->maxWidth = (int32_t)maxWidth;
    label->order = (int16_t)order;
    label->decimals = (uint8_t)decimals;
    label->divisor = (int32_t)divisor;
    return status;
}

static DcStatus grphLabels(GrphCompiling *c)
{
    uint32_t section = grphMember(c, c->root, "texts");
    uint32_t key = 0;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    grphFindSymbolRoots(c);

    record = 0;

    for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, section, key))
    {
        status = grphLabel(c, GrphTextJson_Value(c->json, key), grphRecordAt(c->doc, GRPH_TEXT, record));
        record++;
    }

    return status;
}

static DcStatus grphSymbolRootsLookedUp(GrphCompiling *c)
{
    GrphSymbol *symbol;
    uint32_t s = 0;
    DcStatus status = DC_OK;

    for (s = 0; s < c->doc->chunks[GRPH_SYMB].count && status == DC_OK; s++)
    {
        symbol = grphRecordAt(c->doc, GRPH_SYMB, s);
        status = grphLookup(c, grphMember(c, c->symbolValues[s], "root"), GRPH_NAME_BIT(GRPH_NAME_GROUP),
                            &symbol->root);
    }

    return status;
}

static DcStatus grphInstance(GrphCompiling *c, uint32_t value, GrphInstance *instance)
{
    uint32_t file = grphMember(c, value, "file");
    uint32_t mirror = grphMember(c, value, "mirror");
    uint32_t rotation = 0;
    uint32_t order = 0;
    DcStr flags;
    DcStatus status;

    status = grphLookup(c, grphMember(c, value, "group"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &instance->group);

    if (status == DC_OK && !GrphTextJson_IsTruthy(c->json, file))
        status = grphLookup(c, grphMember(c, value, "symbol"), GRPH_NAME_BIT(GRPH_NAME_SYMBOL), &instance->symbol);

    if (status == DC_OK)
        status = grphStringOr(c, file, &instance->file);

    if (status == DC_OK && GrphTextJson_IsTruthy(c->json, file))
        status = grphStringOr(c, grphMember(c, value, "symbol"), &instance->symbolName);

    if (status == DC_OK)
        status = grphPoint(c, grphMember(c, value, "at"), &instance->position);

    if (status == DC_OK)
        status = grphNumberScaled(c, grphMember(c, value, "rotation"), 0.0, 1000.0, GRPH_TYPE_I32, &rotation);

    if (status == DC_OK)
        status = grphScale(c, grphMember(c, value, "scale"), &instance->scaleX, &instance->scaleY);

    if (status == DC_OK && GrphTextJson_IsTruthy(c->json, mirror))
    {
        status = grphString(c, mirror, &flags);

        if (status == DC_OK && DcStr_Contains(flags, DC_STR("x")))
            instance->flags |= GRPH_INSTANCE_MIRROR_X;

        if (status == DC_OK && DcStr_Contains(flags, DC_STR("y")))
            instance->flags |= GRPH_INSTANCE_MIRROR_Y;
    }

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "order"), GRPH_TYPE_I16, &order);

    instance->rotation = (int32_t)rotation;
    instance->order = (int16_t)order;
    return status;
}

static DcStatus grphInstances(GrphCompiling *c)
{
    uint32_t section = grphMember(c, c->root, "instances");
    uint32_t key = 0;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, section, key))
    {
        status = grphInstance(c, GrphTextJson_Value(c->json, key), grphRecordAt(c->doc, GRPH_INST, record));
        record++;
    }

    return status;
}

/* A value as JavaScript's String() writes it: a string itself, a number, true, false,
   null, or "undefined" for none. */
static DcStatus grphStringOf(GrphCompiling *c, uint32_t value, uint32_t *index)
{
    char digits[32];
    char *copy;
    U_SStream ss;
    double number;
    DcStr text;
    DcStatus status;

    switch (grphType(c, value))
    {
    case GRPH_JSON_STRING:
        status = grphString(c, value, &text);

        if (status != DC_OK)
            return status;

        return grphText(c, value, text, index);

    case GRPH_JSON_NUMBER:
        (void)GrphTextJson_Number(c->json, value, &number);
        U_sstream_init(&ss, digits, sizeof(digits));
        GrphTextJson_PutNumber(&ss, number);
        copy = Arena_Alloc(c->arena, U_sstream_pos(&ss), 1);

        if (!copy)
            return grphNoRoom(c);

        Dc_memcpy(copy, digits, U_sstream_pos(&ss));
        return grphText(c, value, DcStr_Make(copy, U_sstream_pos(&ss)), index);

    case GRPH_JSON_TRUE:
        return grphText(c, value, DC_STR("true"), index);

    case GRPH_JSON_FALSE:
        return grphText(c, value, DC_STR("false"), index);

    case GRPH_JSON_NULL:
        return grphText(c, value, DC_STR("null"), index);

    case GRPH_JSON_ABSENT:
        return grphText(c, value, DC_STR("undefined"), index);

    default:
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);
    }
}

static DcStatus grphTags(GrphCompiling *c)
{
    uint32_t section = grphMember(c, c->root, "tags");
    GrphTag *tag;
    uint32_t item = 0;
    uint32_t record = 0;
    uint32_t key = 0;
    DcStr text;
    DcStatus status = DC_OK;

    for (item = GrphTextJson_First(c->json, section); item != GRPH_JSON_NONE && status == DC_OK;
         item = GrphTextJson_Next(c->json, section, item))
    {
        if (grphType(c, item) != GRPH_JSON_ARRAY)
            return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, item);

        key = GrphTextJson_At(c->json, item, 1);
        status = grphNewRecord(c, GRPH_TAGS, &record, (void **)&tag);

        if (status == DC_OK)
            status = grphLookup(c, GrphTextJson_At(c->json, item, 0), GRPH_ANY_OBJECT, &tag->object);

        if (status == DC_OK)
            status = grphString(c, key, &text);

        if (status == DC_OK)
            status = grphText(c, key, text, &tag->key);

        if (status == DC_OK)
            status = grphStringOf(c, GrphTextJson_At(c->json, item, 2), &tag->value);
    }

    return status;
}

static uint32_t grphHashEvent(DcStr name, double value)
{
    uint32_t hash = grphHashName(GRPH_NAME_POINT, (uint32_t)(int32_t)value, name);

    return hash;
}

/* An event a state or a transition sends: [name, value, id], one record for each that
   differs; 0 for none. */
static DcStatus grphEvent(GrphCompiling *c, uint32_t value, uint32_t *handle)
{
    uint32_t nameValue = GrphTextJson_At(c->json, value, 0);
    uint32_t numberValue = GrphTextJson_At(c->json, value, 1);
    uint32_t idValue = GrphTextJson_At(c->json, value, 2);
    GrphEventKey *key;
    GrphEvent *event;
    uint32_t record = 0;
    uint32_t bits = 0;
    uint32_t mask = c->capacity[GRPH_EMIT] * 2 + 1;
    uint32_t at = 0;
    double number = 0.0;
    double id = 0.0;
    int hasId;
    DcStr name;
    DcStatus status;

    *handle = 0;

    if (!GrphTextJson_IsTruthy(c->json, value))
        return DC_OK;

    if (grphType(c, value) != GRPH_JSON_ARRAY)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    status = grphString(c, nameValue, &name);

    if (status == DC_OK && grphType(c, numberValue) != GRPH_JSON_ABSENT &&
        !GrphTextJson_Number(c->json, numberValue, &number))
        status = grphRefuse(c, GRPH_TEXT_FAULT_TYPE, numberValue);

    hasId = grphType(c, idValue) != GRPH_JSON_ABSENT;

    if (status == DC_OK && hasId && !GrphTextJson_Number(c->json, idValue, &id))
        status = grphRefuse(c, GRPH_TEXT_FAULT_ID, idValue);

    if (status != DC_OK)
        return status;

    while (mask & (mask + 1))
        mask |= mask >> 1;

    at = grphHashEvent(name, number) & mask;

    for (key = &c->events[at]; key->handle != 0; key = &c->events[at])
    {
        if (DcStr_Equal(key->name, name) && key->value == number && key->hasId == hasId && key->id == id)
        {
            *handle = key->handle;
            return DC_OK;
        }

        at = (at + 1) & mask;
    }

    status = grphNewRecord(c, GRPH_EMIT, &record, (void **)&event);

    if (status == DC_OK)
        status = grphText(c, nameValue, name, &event->name);

    if (status == DC_OK)
        status = grphFit(c, numberValue, number, GRPH_TYPE_I32, &bits);

    if (status == DC_OK)
        status = grphClaim(c, GRPH_EMIT, record, idValue, handle);

    if (status != DC_OK)
        return status;

    event->value = (int32_t)bits;
    key->name = name;
    key->value = number;
    key->hasId = hasId;
    key->id = id;
    key->handle = *handle;
    return DC_OK;
}

static uint32_t grphNameKindsOf(uint32_t kinds)
{
    uint32_t names = 0;

    if (kinds & GRPH_KIND_BIT(GRPH_KIND_POINT))
        names |= GRPH_NAME_BIT(GRPH_NAME_POINT);

    if (kinds & GRPH_KIND_BIT(GRPH_KIND_STYLE))
        names |= GRPH_NAME_BIT(GRPH_NAME_STYLE);

    if (kinds & GRPH_KIND_BIT(GRPH_KIND_PATH))
        names |= GRPH_NAME_BIT(GRPH_NAME_PATH);

    if (kinds & GRPH_KIND_BIT(GRPH_KIND_GROUP))
        names |= GRPH_NAME_BIT(GRPH_NAME_GROUP);

    if (kinds & GRPH_KIND_BIT(GRPH_KIND_LABEL))
        names |= GRPH_NAME_BIT(GRPH_NAME_TEXT);

    if (kinds & GRPH_KIND_BIT(GRPH_KIND_INSTANCE))
        names |= GRPH_NAME_BIT(GRPH_NAME_INSTANCE);

    return names;
}

static DcStatus grphPropertyOf(GrphCompiling *c, uint32_t value, const GrphProperty **property)
{
    const GrphProperty *properties;
    uint32_t count = 0;
    uint32_t i = 0;
    DcStr name;

    *property = 0;

    if (grphType(c, value) != GRPH_JSON_STRING || GrphTextJson_String(c->json, value, c->arena, &name) != DC_OK)
        return grphRefuse(c, GRPH_TEXT_FAULT_PROPERTY, value);

    properties = Grph_Properties(&count);

    for (i = 0; i < count; i++)
    {
        if (DcStr_EqualText(name, properties[i].name))
        {
            *property = &properties[i];
            return DC_OK;
        }
    }

    return grphRefuse(c, GRPH_TEXT_FAULT_PROPERTY, value);
}

static DcStatus grphHits(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t hits = grphMember(c, value, "hits");
    GrphHit *hit;
    uint32_t item = 0;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (item = GrphTextJson_First(c->json, hits); item != GRPH_JSON_NONE && status == DC_OK;
         item = GrphTextJson_Next(c->json, hits, item))
    {
        if (grphType(c, item) != GRPH_JSON_ARRAY)
            return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, item);

        status = grphNewRecord(c, GRPH_HITS, &record, (void **)&hit);

        if (status == DC_OK)
            status = grphLookup(c, GrphTextJson_At(c->json, item, 0), GRPH_HIT_OBJECT, &hit->object);

        if (status == DC_OK)
            status = grphEnum(c, GrphTextJson_At(c->json, item, 1), 0, GRPH_HITS, "gesture", &hit->gesture);

        if (status == DC_OK)
            status = grphInputOf(c, symbol, GrphTextJson_At(c->json, item, 2), &hit->input);
    }

    return status;
}

static DcStatus grphDrives(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t drives = grphMember(c, value, "drives");
    const GrphProperty *property;
    GrphDrive *drive;
    uint32_t item = 0;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (item = GrphTextJson_First(c->json, drives); item != GRPH_JSON_NONE && status == DC_OK;
         item = GrphTextJson_Next(c->json, drives, item))
    {
        if (grphType(c, item) != GRPH_JSON_ARRAY)
            return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, item);

        status = grphPropertyOf(c, GrphTextJson_At(c->json, item, 2), &property);

        if (status == DC_OK)
            status = grphNewRecord(c, GRPH_DRIV, &record, (void **)&drive);

        if (status == DC_OK)
            status = grphInputOf(c, symbol, GrphTextJson_At(c->json, item, 0), &drive->input);

        if (status == DC_OK)
            status = grphLookup(c, GrphTextJson_At(c->json, item, 1), grphNameKindsOf(property->kinds), &drive->object);

        if (status == DC_OK)
            drive->property = property->code;
    }

    return status;
}

/* A key's value in its property's unit: a style's or a text style's name, a length, an
   angle, a fraction, a flag or a colour's number. */
static DcStatus grphKeyValue(GrphCompiling *c, uint32_t value, const GrphProperty *property, int32_t *out)
{
    uint32_t kind = GRPH_NAME_BIT(GRPH_NAME_STYLE);
    uint32_t bits = 0;
    double number;
    DcStatus status;

    switch (property->unit)
    {
    case GRPH_UNIT_ID:
        if (Dc_streq(property->name, "textStyle"))
            kind = GRPH_NAME_BIT(GRPH_NAME_TEXT_STYLE);

        status = grphLookup(c, value, kind, &bits);
        break;

    case GRPH_UNIT_MM:
        status = grphRequiredScaled(c, value, 10.0, GRPH_TYPE_I32, &bits);
        break;

    case GRPH_UNIT_DEG:
    case GRPH_UNIT_FRAC:
        status = grphRequiredScaled(c, value, 1000.0, GRPH_TYPE_I32, &bits);
        break;

    case GRPH_UNIT_FLAG:
        number = 0.0;

        if (grphType(c, value) == GRPH_JSON_TRUE)
            number = 1.0;
        else if (grphType(c, value) == GRPH_JSON_NUMBER)
            (void)GrphTextJson_Number(c->json, value, &number);
        else if (grphType(c, value) != GRPH_JSON_FALSE && grphType(c, value) != GRPH_JSON_NULL)
            return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

        status = grphFit(c, value, number, GRPH_TYPE_I32, &bits);
        break;

    default:
        status = grphWhole(c, value, GRPH_TYPE_I32, &bits);
        break;
    }

    *out = (int32_t)bits;
    return status;
}

static DcStatus grphKey(GrphCompiling *c, uint32_t value, const GrphProperty *property, GrphKey *key)
{
    static const double defaults[4] = { 0.0, 0.0, 1.0, 1.0 };
    uint32_t easing = GrphTextJson_At(c->json, value, 2);
    uint32_t params = GrphTextJson_At(c->json, value, 3);
    uint32_t parts[4];
    uint32_t time = 0;
    uint32_t i = 0;
    DcStatus status;

    if (grphType(c, value) != GRPH_JSON_ARRAY)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    status = grphWhole(c, GrphTextJson_At(c->json, value, 0), GRPH_TYPE_U32, &time);

    if (status == DC_OK)
        status = grphKeyValue(c, GrphTextJson_At(c->json, value, 1), property, &key->value);

    if (status == DC_OK)
        status = grphEnum(c, easing, "linear", GRPH_KEYS, "easing", &key->easing);

    for (i = 0; i < 4 && status == DC_OK; i++)
    {
        if (grphType(c, params) == GRPH_JSON_ABSENT)
            status = grphScaled(c, params, defaults[i], 1000.0, GRPH_TYPE_I16, &parts[i]);
        else
            status = grphRequiredScaled(c, GrphTextJson_At(c->json, params, i), 1000.0, GRPH_TYPE_I16, &parts[i]);
    }

    if (status != DC_OK)
        return status;

    key->time = time;
    key->e1 = (int16_t)parts[0];
    key->e2 = (int16_t)parts[1];
    key->e3 = (int16_t)parts[2];
    key->e4 = (int16_t)parts[3];
    return DC_OK;
}

static DcStatus grphTrack(GrphCompiling *c, uint32_t value, GrphTrack *track)
{
    const GrphProperty *property;
    GrphKey *key;
    uint32_t keys = GrphTextJson_At(c->json, value, 2);
    uint32_t item = 0;
    uint32_t record = 0;
    DcStatus status;

    if (grphType(c, value) != GRPH_JSON_ARRAY)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    status = grphPropertyOf(c, GrphTextJson_At(c->json, value, 1), &property);

    if (status == DC_OK)
        status = grphLookup(c, GrphTextJson_At(c->json, value, 0), grphNameKindsOf(property->kinds), &track->object);

    if (status != DC_OK)
        return status;

    if (grphType(c, keys) != GRPH_JSON_ARRAY)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, value);

    track->property = property->code;
    track->first = c->doc->chunks[GRPH_KEYS].count;

    for (item = GrphTextJson_First(c->json, keys); item != GRPH_JSON_NONE && status == DC_OK;
         item = GrphTextJson_Next(c->json, keys, item))
    {
        status = grphNewRecord(c, GRPH_KEYS, &record, (void **)&key);

        if (status == DC_OK)
            status = grphKey(c, item, property, key);
    }

    track->count = c->doc->chunks[GRPH_KEYS].count - track->first;
    return status;
}

/* A name within a symbol, "symbol/name", as the file's names of timelines and machines. */
static DcStatus grphScopedName(GrphCompiling *c, uint32_t symbol, DcStr name, DcStr *out)
{
    const GrphSymbol *record = grphRecordAt(c->doc, GRPH_SYMB, c->items[symbol - 1].record);
    DcStr symbolName = c->doc->texts[record->name];
    char *text = Arena_Alloc(c->arena, symbolName.length + 1 + name.length, 1);

    if (!text)
        return grphNoRoom(c);

    Dc_memcpy(text, symbolName.text, symbolName.length);
    text[symbolName.length] = '/';
    Dc_memcpy(text + symbolName.length + 1, name.text, name.length);
    *out = DcStr_Make(text, symbolName.length + 1 + name.length);
    return DC_OK;
}

static DcStatus grphTimelines(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t timelines = grphMember(c, value, "timelines");
    GrphTimeline *timeline;
    GrphTrack *track;
    uint32_t first = c->doc->chunks[GRPH_TIME].count;
    uint32_t key = 0;
    uint32_t tlValue = 0;
    uint32_t tracks = 0;
    uint32_t item = 0;
    uint32_t record = 0;
    uint32_t handle = 0;
    DcStr name;
    DcStr scoped;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, timelines); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, timelines, key))
    {
        tlValue = GrphTextJson_Value(c->json, key);
        status = grphKeyText(c, key, &name);

        if (status == DC_OK && grphType(c, tlValue) != GRPH_JSON_OBJECT)
            status = grphRefuse(c, GRPH_TEXT_FAULT_TYPE, tlValue);

        if (status == DC_OK)
            status = grphScopedName(c, symbol, name, &scoped);

        if (status == DC_OK)
            status = grphDeclare(c, GRPH_NAME_TIMELINE, GRPH_TIME, key, scoped, tlValue, s_timelineKeys,
                                 GRPH_ARRAY_COUNT(s_timelineKeys), &record, (void **)&timeline, &handle);

        if (status == DC_OK)
            status = grphAddName(c, GRPH_NAME_SYMBOL_TIMELINE, symbol, name, key, handle);
    }

    record = first;

    for (key = GrphTextJson_First(c->json, timelines); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, timelines, key))
    {
        tlValue = GrphTextJson_Value(c->json, key);
        timeline = grphRecordAt(c->doc, GRPH_TIME, record);
        timeline->symbol = symbol;
        status = grphWhole(c, grphMember(c, tlValue, "length"), GRPH_TYPE_U32, &timeline->length);
        tracks = grphMember(c, tlValue, "tracks");
        timeline->first = c->doc->chunks[GRPH_TRAK].count;

        for (item = GrphTextJson_First(c->json, tracks); item != GRPH_JSON_NONE && status == DC_OK;
             item = GrphTextJson_Next(c->json, tracks, item))
        {
            status = grphNewRecord(c, GRPH_TRAK, &handle, (void **)&track);

            if (status == DC_OK)
                status = grphTrack(c, item, track);
        }

        timeline->count = c->doc->chunks[GRPH_TRAK].count - timeline->first;
        record++;
    }

    return status;
}

/* A state of a machine by its name: 0 for none, null or "*". */
static DcStatus grphStateOf(GrphCompiling *c, uint32_t machine, uint32_t value, uint32_t *handle)
{
    DcStr name;
    DcStatus status;

    *handle = 0;

    if (grphIsNullish(c, value))
        return DC_OK;

    if (grphType(c, value) != GRPH_JSON_STRING)
        return grphRefuse(c, GRPH_TEXT_FAULT_STATE, value);

    status = grphString(c, value, &name);

    if (status != DC_OK || DcStr_EqualText(name, "*"))
        return status;

    *handle = grphFindName(c, GRPH_NAME_STATE, machine, name);

    if (*handle == 0)
        return grphRefuse(c, GRPH_TEXT_FAULT_STATE, value);

    return DC_OK;
}

static DcStatus grphState(GrphCompiling *c, uint32_t value, uint32_t symbol, uint32_t machine, GrphState *state)
{
    uint32_t timeline = grphMember(c, value, "timeline");
    uint32_t speed = grphMember(c, value, "speed");
    uint32_t fraction = 0;
    double number;
    DcStr name;
    DcStatus status = DC_OK;

    if (GrphTextJson_IsTruthy(c->json, timeline))
    {
        status = grphString(c, timeline, &name);

        if (status == DC_OK)
            state->timeline = grphFindName(c, GRPH_NAME_SYMBOL_TIMELINE, symbol, name);

        if (status == DC_OK && state->timeline == 0)
            status = grphRefuse(c, GRPH_TEXT_FAULT_TIMELINE, timeline);
    }

    if (status == DC_OK)
        status = grphEnum(c, grphMember(c, value, "mode"), "once", GRPH_STAT, "mode", &state->mode);

    if (status == DC_OK)
        status = grphInputOf(c, symbol, grphMember(c, value, "input"), &state->input);

    if (status == DC_OK && grphType(c, speed) != GRPH_JSON_ABSENT)
    {
        status = grphNumberNullish(c, speed, 0.0, &number);

        if (status == DC_OK)
            status = grphScaled(c, speed, number, 1000.0, GRPH_TYPE_I32, &fraction);
    }

    if (status == DC_OK)
        status = grphStateOf(c, machine, grphMember(c, value, "next"), &state->next);

    if (status == DC_OK)
        status = grphEvent(c, grphMember(c, value, "event"), &state->event);

    state->speed = (int32_t)fraction;
    return status;
}

static DcStatus grphTransition(GrphCompiling *c, uint32_t value, uint32_t symbol, uint32_t machine,
                               GrphTransition *transition)
{
    uint32_t a = 0;
    uint32_t b = 0;
    DcStatus status;

    status = grphKnownObject(c, value, s_transitionKeys, GRPH_ARRAY_COUNT(s_transitionKeys));

    if (status == DC_OK)
        status = grphStateOf(c, machine, grphMember(c, value, "from"), &transition->from);

    if (status == DC_OK)
        status = grphStateOf(c, machine, grphMember(c, value, "to"), &transition->to);

    if (status == DC_OK)
        status = grphInputOf(c, symbol, grphMember(c, value, "input"), &transition->input);

    if (status == DC_OK)
        status = grphEnum(c, grphMember(c, value, "test"), "any", GRPH_TRAN, "test", &transition->test);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "a"), GRPH_TYPE_I32, &a);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "b"), GRPH_TYPE_I32, &b);

    if (status == DC_OK)
        status = grphWhole(c, grphMember(c, value, "crossfade"), GRPH_TYPE_U32, &transition->crossfade);

    if (status == DC_OK)
        status = grphEvent(c, grphMember(c, value, "event"), &transition->event);

    transition->a = (int32_t)a;
    transition->b = (int32_t)b;
    return status;
}

/* A machine's states, each given its id in their order and named within it, then each
   made; its initial state; its transitions. */
static DcStatus grphMachineBody(GrphCompiling *c, uint32_t value, uint32_t symbol, uint32_t handle,
                                GrphMachine *machine)
{
    uint32_t states = grphMember(c, value, "states");
    uint32_t transitions = grphMember(c, value, "transitions");
    GrphTransition *transition;
    GrphState *state;
    uint32_t key = 0;
    uint32_t item = 0;
    uint32_t record = 0;
    uint32_t stateHandle = 0;
    DcStr name;
    DcStatus status = DC_OK;

    machine->first = c->doc->chunks[GRPH_STAT].count;

    for (key = GrphTextJson_First(c->json, states); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, states, key))
    {
        item = GrphTextJson_Value(c->json, key);
        status = grphKnownObject(c, item, s_stateKeys, GRPH_ARRAY_COUNT(s_stateKeys));

        if (status == DC_OK)
            status = grphString(c, key, &name);

        if (status == DC_OK)
            status = grphNewRecord(c, GRPH_STAT, &record, (void **)&state);

        if (status == DC_OK)
            status = grphClaim(c, GRPH_STAT, record, grphMember(c, item, "id"), &stateHandle);

        if (status == DC_OK)
            status = grphAddName(c, GRPH_NAME_STATE, handle, name, key, stateHandle);
    }

    machine->count = c->doc->chunks[GRPH_STAT].count - machine->first;

    record = machine->first;

    for (key = GrphTextJson_First(c->json, states); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, states, key))
    {
        status = grphState(c, GrphTextJson_Value(c->json, key), symbol, handle, grphRecordAt(c->doc, GRPH_STAT, record));
        record++;
    }

    if (status == DC_OK)
        status = grphStateOf(c, handle, grphMember(c, value, "initial"), &machine->initial);

    if (status == DC_OK && machine->initial == 0)
        status = grphRefuse(c, GRPH_TEXT_FAULT_NO_INITIAL, value);

    machine->firstTransition = c->doc->chunks[GRPH_TRAN].count;

    for (item = GrphTextJson_First(c->json, transitions); item != GRPH_JSON_NONE && status == DC_OK;
         item = GrphTextJson_Next(c->json, transitions, item))
    {
        status = grphNewRecord(c, GRPH_TRAN, &record, (void **)&transition);

        if (status == DC_OK)
            status = grphTransition(c, item, symbol, handle, transition);
    }

    machine->transitionCount = c->doc->chunks[GRPH_TRAN].count - machine->firstTransition;
    return status;
}

static DcStatus grphMachines(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t machines = grphMember(c, value, "machines");
    GrphMachine *machine;
    uint32_t key = 0;
    uint32_t mValue = 0;
    uint32_t record = 0;
    uint32_t handle = 0;
    DcStr name;
    DcStr scoped;
    DcStatus status = DC_OK;

    for (key = GrphTextJson_First(c->json, machines); key != GRPH_JSON_NONE && status == DC_OK;
         key = GrphTextJson_Next(c->json, machines, key))
    {
        mValue = GrphTextJson_Value(c->json, key);
        status = grphKeyText(c, key, &name);

        if (status == DC_OK && grphType(c, mValue) != GRPH_JSON_OBJECT)
            status = grphRefuse(c, GRPH_TEXT_FAULT_TYPE, mValue);

        if (status == DC_OK)
            status = grphScopedName(c, symbol, name, &scoped);

        if (status == DC_OK)
            status = grphDeclare(c, GRPH_NAME_MACHINE, GRPH_STMC, key, scoped, mValue, s_machineKeys,
                                 GRPH_ARRAY_COUNT(s_machineKeys), &record, (void **)&machine, &handle);

        if (status == DC_OK)
        {
            machine->symbol = symbol;
            status = grphMachineBody(c, mValue, symbol, handle, machine);
        }
    }

    return status;
}

static DcStatus grphBehaviours(GrphCompiling *c)
{
    uint32_t s = 0;
    DcStatus status = DC_OK;

    for (s = 0; s < c->doc->chunks[GRPH_SYMB].count && status == DC_OK; s++)
    {
        status = grphHits(c, c->symbolValues[s], c->symbolHandles[s]);

        if (status == DC_OK)
            status = grphDrives(c, c->symbolValues[s], c->symbolHandles[s]);

        if (status == DC_OK)
            status = grphTimelines(c, c->symbolValues[s], c->symbolHandles[s]);

        if (status == DC_OK)
            status = grphMachines(c, c->symbolValues[s], c->symbolHandles[s]);
    }

    return status;
}

static uint32_t grphIdOf(const GrphCompiling *c, uint32_t handle)
{
    if (handle == 0)
        return 0;

    return c->items[handle - 1].id;
}

/* Every object without an id given the lowest free one, in the order they were met. */
static void grphGiveIds(GrphCompiling *c)
{
    uint32_t next = 1;
    uint32_t i = 0;

    for (i = 0; i < c->pendingCount; i++)
    {
        while (grphIsTaken(c, next))
            next++;

        c->items[c->pending[i] - 1].id = next;
        grphTake(c, next);
    }

    for (i = 0; i < c->itemCount; i++)
        *(uint32_t *)grphRecordAt(c->doc, c->items[i].chunk, c->items[i].record) = c->items[i].id;
}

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
    uint32_t i = 0;

    for (i = 0; i < doc->chunks[GRPH_PATH].count; i++)
    {
        path = grphRecordAt(doc, GRPH_PATH, i);
        path->group = grphIdOf(c, path->group);
        path->style = grphIdOf(c, path->style);
        path->start = grphIdOf(c, path->start);
    }

    for (i = 0; i < doc->chunks[GRPH_SEGS].count; i++)
    {
        segment = grphRecordAt(doc, GRPH_SEGS, i);
        segment->p1 = grphIdOf(c, segment->p1);
        segment->p2 = grphIdOf(c, segment->p2);
        segment->p3 = grphIdOf(c, segment->p3);
    }

    for (i = 0; i < doc->chunks[GRPH_GRUP].count; i++)
    {
        group = grphRecordAt(doc, GRPH_GRUP, i);
        group->parent = grphIdOf(c, group->parent);
        group->origin = grphIdOf(c, group->origin);
        group->clip = grphIdOf(c, group->clip);
    }

    for (i = 0; i < doc->chunks[GRPH_TEXT].count; i++)
    {
        label = grphRecordAt(doc, GRPH_TEXT, i);
        label->group = grphIdOf(c, label->group);
        label->style = grphIdOf(c, label->style);
        label->anchor = grphIdOf(c, label->anchor);
        label->input = grphIdOf(c, label->input);
    }

    for (i = 0; i < doc->chunks[GRPH_SYMB].count; i++)
    {
        symbol = grphRecordAt(doc, GRPH_SYMB, i);
        symbol->root = grphIdOf(c, symbol->root);
    }

    for (i = 0; i < doc->chunks[GRPH_INST].count; i++)
    {
        instance = grphRecordAt(doc, GRPH_INST, i);
        instance->group = grphIdOf(c, instance->group);
        instance->symbol = grphIdOf(c, instance->symbol);
        instance->position = grphIdOf(c, instance->position);
    }

    for (i = 0; i < doc->chunks[GRPH_TAGS].count; i++)
    {
        tag = grphRecordAt(doc, GRPH_TAGS, i);
        tag->object = grphIdOf(c, tag->object);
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
    uint32_t i = 0;
    uint32_t k = 0;

    for (i = 0; i < doc->chunks[GRPH_HITS].count; i++)
    {
        hit = grphRecordAt(doc, GRPH_HITS, i);
        hit->object = grphIdOf(c, hit->object);
        hit->input = grphIdOf(c, hit->input);
    }

    for (i = 0; i < doc->chunks[GRPH_DRIV].count; i++)
    {
        drive = grphRecordAt(doc, GRPH_DRIV, i);
        drive->input = grphIdOf(c, drive->input);
        drive->object = grphIdOf(c, drive->object);
    }

    for (i = 0; i < doc->chunks[GRPH_TIME].count; i++)
    {
        timeline = grphRecordAt(doc, GRPH_TIME, i);
        timeline->symbol = grphIdOf(c, timeline->symbol);
    }

    for (i = 0; i < doc->chunks[GRPH_TRAK].count; i++)
    {
        track = grphRecordAt(doc, GRPH_TRAK, i);
        track->object = grphIdOf(c, track->object);
        property = Grph_PropertyByCode(track->property);

        for (k = track->first; property && property->unit == GRPH_UNIT_ID && k < track->first + track->count; k++)
        {
            key = grphRecordAt(doc, GRPH_KEYS, k);
            key->value = (int32_t)grphIdOf(c, (uint32_t)key->value);
        }
    }

    for (i = 0; i < doc->chunks[GRPH_STMC].count; i++)
    {
        machine = grphRecordAt(doc, GRPH_STMC, i);
        machine->symbol = grphIdOf(c, machine->symbol);
        machine->initial = grphIdOf(c, machine->initial);
    }

    for (i = 0; i < doc->chunks[GRPH_STAT].count; i++)
    {
        state = grphRecordAt(doc, GRPH_STAT, i);
        state->timeline = grphIdOf(c, state->timeline);
        state->input = grphIdOf(c, state->input);
        state->next = grphIdOf(c, state->next);
        state->event = grphIdOf(c, state->event);
    }

    for (i = 0; i < doc->chunks[GRPH_TRAN].count; i++)
    {
        transition = grphRecordAt(doc, GRPH_TRAN, i);
        transition->from = grphIdOf(c, transition->from);
        transition->to = grphIdOf(c, transition->to);
        transition->input = grphIdOf(c, transition->input);
        transition->event = grphIdOf(c, transition->event);
    }
}

/* The members of each symbol's section of name, summed. */
static uint32_t grphSymbolsSum(const GrphCompiling *c, const char *name)
{
    uint32_t symbols = grphMember(c, c->root, "symbols");
    uint32_t sum = 0;
    uint32_t key = 0;

    for (key = GrphTextJson_First(c->json, symbols); key != GRPH_JSON_NONE; key = GrphTextJson_Next(c->json, symbols, key))
        sum += GrphTextJson_Count(c->json, grphMember(c, GrphTextJson_Value(c->json, key), name));

    return sum;
}

static uint32_t grphIsArray(const GrphCompiling *c, uint32_t value)
{
    if (grphType(c, value) == GRPH_JSON_ARRAY)
        return 1;

    return 0;
}

/* The points given as coordinates, each one a record of its own. */
static uint32_t grphCountAnonymous(const GrphCompiling *c)
{
    static const char *const placed[] = { "groups", "texts", "instances" };
    static const char *const placedKeys[] = { "origin", "at", "at" };
    uint32_t paths = grphMember(c, c->root, "paths");
    uint32_t count = 0;
    uint32_t section = 0;
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t segment = 0;
    uint32_t segments = 0;
    uint32_t i = 0;

    for (key = GrphTextJson_First(c->json, paths); key != GRPH_JSON_NONE; key = GrphTextJson_Next(c->json, paths, key))
    {
        value = GrphTextJson_Value(c->json, key);
        count += grphIsArray(c, grphMember(c, value, "start"));
        segments = grphMember(c, value, "segments");

        for (segment = GrphTextJson_First(c->json, segments); segment != GRPH_JSON_NONE;
             segment = GrphTextJson_Next(c->json, segments, segment))
        {
            for (i = 1; i <= 3; i++)
                count += grphIsArray(c, GrphTextJson_At(c->json, segment, i));
        }
    }

    for (i = 0; i < GRPH_ARRAY_COUNT(placed); i++)
    {
        section = grphMember(c, c->root, placed[i]);

        for (key = GrphTextJson_First(c->json, section); key != GRPH_JSON_NONE;
             key = GrphTextJson_Next(c->json, section, key))
            count += grphIsArray(c, grphMember(c, GrphTextJson_Value(c->json, key), placedKeys[i]));
    }

    return count;
}

/* Each chunk's records, counted from the text before any is made. */
static void grphCount(GrphCompiling *c)
{
    const GrphJson *json = c->json;
    uint32_t *capacity = c->capacity;
    uint32_t paths = grphMember(c, c->root, "paths");
    uint32_t symbols = grphMember(c, c->root, "symbols");
    uint32_t key = 0;
    uint32_t value = 0;
    uint32_t inner = 0;
    uint32_t item = 0;
    uint32_t machine = 0;

    capacity[GRPH_PNTS] = GrphTextJson_Count(json, grphMember(c, c->root, "points")) + grphCountAnonymous(c);
    capacity[GRPH_STYL] = GrphTextJson_Count(json, grphMember(c, c->root, "styles"));
    capacity[GRPH_TSTY] = GrphTextJson_Count(json, grphMember(c, c->root, "textStyles"));
    capacity[GRPH_PATH] = GrphTextJson_Count(json, paths);
    capacity[GRPH_GRUP] = GrphTextJson_Count(json, grphMember(c, c->root, "groups"));
    capacity[GRPH_TEXT] = GrphTextJson_Count(json, grphMember(c, c->root, "texts"));
    capacity[GRPH_SYMB] = GrphTextJson_Count(json, symbols);
    capacity[GRPH_INST] = GrphTextJson_Count(json, grphMember(c, c->root, "instances"));
    capacity[GRPH_TAGS] = GrphTextJson_Count(json, grphMember(c, c->root, "tags"));
    capacity[GRPH_INPT] = grphSymbolsSum(c, "inputs");
    capacity[GRPH_HITS] = grphSymbolsSum(c, "hits");
    capacity[GRPH_DRIV] = grphSymbolsSum(c, "drives");
    capacity[GRPH_TIME] = grphSymbolsSum(c, "timelines");
    capacity[GRPH_STMC] = grphSymbolsSum(c, "machines");

    for (key = GrphTextJson_First(json, paths); key != GRPH_JSON_NONE; key = GrphTextJson_Next(json, paths, key))
        capacity[GRPH_SEGS] += GrphTextJson_Count(json, grphMember(c, GrphTextJson_Value(json, key), "segments"));

    for (key = GrphTextJson_First(json, symbols); key != GRPH_JSON_NONE; key = GrphTextJson_Next(json, symbols, key))
    {
        value = grphMember(c, GrphTextJson_Value(json, key), "timelines");

        for (inner = GrphTextJson_First(json, value); inner != GRPH_JSON_NONE; inner = GrphTextJson_Next(json, value, inner))
        {
            item = grphMember(c, GrphTextJson_Value(json, inner), "tracks");
            capacity[GRPH_TRAK] += GrphTextJson_Count(json, item);

            for (machine = GrphTextJson_First(json, item); machine != GRPH_JSON_NONE;
                 machine = GrphTextJson_Next(json, item, machine))
                capacity[GRPH_KEYS] += GrphTextJson_Count(json, GrphTextJson_At(json, machine, 2));
        }

        value = grphMember(c, GrphTextJson_Value(json, key), "machines");

        for (inner = GrphTextJson_First(json, value); inner != GRPH_JSON_NONE; inner = GrphTextJson_Next(json, value, inner))
        {
            capacity[GRPH_STAT] += GrphTextJson_Count(json, grphMember(c, GrphTextJson_Value(json, inner), "states"));
            capacity[GRPH_TRAN] += GrphTextJson_Count(json, grphMember(c, GrphTextJson_Value(json, inner), "transitions"));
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
    uint32_t chunk = 0;
    uint32_t takenSize = 0;
    uint32_t nameSize = 0;
    uint32_t eventSize = 0;
    uint32_t i = 0;

    for (i = 0; i < GRPH_ARRAY_COUNT(named); i++)
        items += c->capacity[named[i]];

    texts = 1 + (uint64_t)c->capacity[GRPH_TEXT] + c->capacity[GRPH_SYMB] + c->capacity[GRPH_INPT] +
            2u * (uint64_t)c->capacity[GRPH_INST] + 2u * (uint64_t)c->capacity[GRPH_TAGS] + c->capacity[GRPH_EMIT];

    if (items > 0x00FFFFFFu || texts > 0x00FFFFFFu)
        return grphNoRoom(c);

    takenSize = grphPowerOfTwo(2 * items + 2);
    nameSize = grphPowerOfTwo(2 * (items + c->capacity[GRPH_TIME]) + 2);
    eventSize = grphPowerOfTwo(2 * (uint64_t)c->capacity[GRPH_EMIT] + 2);
    c->capacity[GRPH_EMIT] = eventSize / 2 - 1;
    c->textCapacity = (uint32_t)texts;
    c->items = Arena_Alloc(c->arena, ((uint32_t)items + 1) * (uint32_t)sizeof(GrphItem), 8);
    c->pending = Arena_Alloc(c->arena, ((uint32_t)items + 1) * (uint32_t)sizeof(uint32_t), 8);
    c->taken = Arena_Alloc(c->arena, takenSize * (uint32_t)sizeof(uint32_t), 8);
    c->names = Arena_Alloc(c->arena, nameSize * (uint32_t)sizeof(GrphName), 8);
    c->events = Arena_Alloc(c->arena, eventSize * (uint32_t)sizeof(GrphEventKey), 8);
    c->symbolHandles = Arena_Alloc(c->arena, (c->capacity[GRPH_SYMB] + 1) * (uint32_t)sizeof(uint32_t), 8);
    c->symbolValues = Arena_Alloc(c->arena, (c->capacity[GRPH_SYMB] + 1) * (uint32_t)sizeof(uint32_t), 8);
    c->symbolRoots = Arena_Alloc(c->arena, (c->capacity[GRPH_SYMB] + 1) * (uint32_t)sizeof(uint32_t), 8);
    doc->texts = Arena_Alloc(c->arena, c->textCapacity * (uint32_t)sizeof(DcStr), 8);

    if (!c->items || !c->pending || !c->taken || !c->names || !c->events || !c->symbolHandles || !c->symbolValues ||
        !c->symbolRoots || !doc->texts)
        return grphNoRoom(c);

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
            return grphNoRoom(c);

        doc->chunks[chunk].records =
            Arena_Alloc(c->arena, (c->capacity[chunk] + 1) * Grph_ChunkSpec((GrphChunk)chunk)->structSize, 8);

        if (!doc->chunks[chunk].records)
            return grphNoRoom(c);

        Dc_memset(doc->chunks[chunk].records, 0, (c->capacity[chunk] + 1) * Grph_ChunkSpec((GrphChunk)chunk)->structSize);
    }

    return DC_OK;
}

static DcStatus grphTop(GrphCompiling *c)
{
    uint32_t version = grphMember(c, c->root, "grph");
    double number;

    if (grphType(c, c->root) != GRPH_JSON_OBJECT)
        return grphRefuse(c, GRPH_TEXT_FAULT_TYPE, c->root);

    if (!GrphTextJson_Number(c->json, version, &number) || number != GRPH_VERSION)
        return grphRefuse(c, GRPH_TEXT_FAULT_VERSION, c->root);

    return grphKnown(c, c->root, s_top, GRPH_ARRAY_COUNT(s_top));
}

DcStatus GrphText_Compile(DcStr text, Arena *arena, GrphDoc *doc, GrphTextFaultAt *fault)
{
    GrphCompiling c;
    GrphJson json;
    DcStatus status;

    Dc_memset(&c, 0, sizeof(c));
    Dc_memset(doc, 0, sizeof(*doc));
    fault->fault = GRPH_TEXT_FAULT_NONE;
    fault->at = 0;
    c.json = &json;
    c.arena = arena;
    c.doc = doc;
    c.fault = fault;
    status = GrphTextJson_Parse(&json, text, arena);

    if (status == DC_ERR_NO_SPACE)
        return grphNoRoom(&c);

    if (status != DC_OK)
    {
        fault->fault = GRPH_TEXT_FAULT_JSON;
        return DC_ERR_INVALID;
    }

    c.root = GrphTextJson_Root(&json);
    status = grphTop(&c);
    grphCount(&c);

    if (status == DC_OK)
        status = grphAllocate(&c);

    if (status == DC_OK)
        status = grphPoints(&c);

    if (status == DC_OK)
        status = grphSection(&c, "styles", GRPH_NAME_STYLE, GRPH_STYL, s_styleKeys, GRPH_ARRAY_COUNT(s_styleKeys),
                             grphMakeStyle);

    if (status == DC_OK)
        status = grphSection(&c, "textStyles", GRPH_NAME_TEXT_STYLE, GRPH_TSTY, s_textStyleKeys,
                             GRPH_ARRAY_COUNT(s_textStyleKeys), grphMakeTextStyle);

    if (status == DC_OK)
        status = grphSection(&c, "paths", GRPH_NAME_PATH, GRPH_PATH, s_pathKeys, GRPH_ARRAY_COUNT(s_pathKeys), 0);

    if (status == DC_OK)
        status = grphSection(&c, "groups", GRPH_NAME_GROUP, GRPH_GRUP, s_groupKeys, GRPH_ARRAY_COUNT(s_groupKeys), 0);

    if (status == DC_OK)
        status = grphSection(&c, "texts", GRPH_NAME_TEXT, GRPH_TEXT, s_textKeys, GRPH_ARRAY_COUNT(s_textKeys), 0);

    if (status == DC_OK)
        status = grphDeclareSymbols(&c);

    if (status == DC_OK)
        status = grphSection(&c, "instances", GRPH_NAME_INSTANCE, GRPH_INST, s_instanceKeys,
                             GRPH_ARRAY_COUNT(s_instanceKeys), 0);

    if (status == DC_OK)
        status = grphPaths(&c);

    if (status == DC_OK)
        status = grphGroups(&c);

    if (status == DC_OK)
        status = grphLabels(&c);

    if (status == DC_OK)
        status = grphSymbolRootsLookedUp(&c);

    if (status == DC_OK)
        status = grphInstances(&c);

    if (status == DC_OK)
        status = grphTags(&c);

    if (status == DC_OK)
        status = grphBehaviours(&c);

    if (status != DC_OK)
        return status;

    grphGiveIds(&c);
    grphResolveDrawing(&c);
    grphResolveBehaviour(&c);
    doc->version = GRPH_VERSION;
    return DC_OK;
}
