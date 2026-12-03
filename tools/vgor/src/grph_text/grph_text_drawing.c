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

static DcStatus grphNewPointAt(GrphCompiling *c, uint32_t at, GrphPoint *point)
{
    uint32_t x;
    uint32_t y = 0;
    uint32_t z = 0;
    DcStatus status;

    if (GrphTextValue_Type(c, at) != JSJSON_ARRAY)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, at);

    status = GrphTextValue_ScaledOrZero(c, JsJson_At(c->json, at, 0), 10.0, GRPH_TYPE_I32, &x);

    if (status == DC_OK)
        status = GrphTextValue_ScaledOrZero(c, JsJson_At(c->json, at, 1), 10.0, GRPH_TYPE_I32, &y);

    if (status == DC_OK)
        status = GrphTextValue_NumberScaled(c, JsJson_At(c->json, at, 2), 0.0, 10.0, GRPH_TYPE_I32, &z);

    point->x = (int32_t)x;
    point->y = (int32_t)y;
    point->z = (int32_t)z;
    return status;
}

/* A point named, or given as coordinates: a point of its own, given an id once all are. */
static DcStatus grphPoint(GrphCompiling *c, uint32_t value, uint32_t *handle)
{
    GrphPoint *point;
    uint32_t record;
    DcStatus status;

    if (GrphTextValue_Type(c, value) != JSJSON_ARRAY)
        return GrphTextNames_Lookup(c, value, GRPH_NAME_BIT(GRPH_NAME_POINT), handle);

    status = GrphTextNames_NewRecord(c, GRPH_PNTS, &record, (void **)&point);

    if (status == DC_OK)
        status = grphNewPointAt(c, value, point);

    if (status == DC_OK)
        status = GrphTextNames_Claim(c, GRPH_PNTS, record, JSJSON_NONE, handle);

    return status;
}

static DcStatus grphPoints(GrphCompiling *c)
{
    uint32_t section = GrphTextValue_Member(c, c->root, "points");
    GrphPoint *point;
    uint32_t key;
    uint32_t value;
    uint32_t at;
    uint32_t record;
    uint32_t handle;
    DcStr name;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
    {
        value = JsJson_Value(c->json, key);
        at = value;

        if (GrphTextValue_Type(c, value) == JSJSON_OBJECT)
            at = GrphTextValue_Member(c, value, "at");

        status = GrphTextValue_String(c, key, &name);

        if (status == DC_OK)
            status = GrphTextNames_Declare(c, GRPH_NAME_POINT, GRPH_PNTS, key, name, value, s_pointKeys,
                                 GRPH_ARRAY_COUNT(s_pointKeys), &record, (void **)&point, &handle);

        if (status == DC_OK)
            status = grphNewPointAt(c, at, point);
    }

    c->namedPoints = c->doc->chunks[GRPH_PNTS].count;
    return status;
}

static DcStatus grphStyle(GrphCompiling *c, uint32_t value, GrphStyle *style)
{
    uint32_t width;
    uint32_t stroke = 0;
    uint32_t fill = 0;
    DcStatus status;

    status = GrphTextValue_NumberScaled(c, GrphTextValue_Member(c, value, "width"), 0.0, 10.0, GRPH_TYPE_I32, &width);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "stroke"), GRPH_TYPE_U16, &stroke);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "fill"), GRPH_TYPE_U16, &fill);

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "fillKind"), "none", GRPH_STYL, "fillKind", &style->fillKind);

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "line"), "solid", GRPH_STYL, "line", &style->line);

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "cap"), "butt", GRPH_STYL, "cap", &style->cap);

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "join"), "miter", GRPH_STYL, "join", &style->join);

    style->width = (int32_t)width;
    style->stroke = (uint16_t)stroke;
    style->fill = (uint16_t)fill;
    return status;
}

static DcStatus grphTextStyle(GrphCompiling *c, uint32_t value, GrphTextStyle *style)
{
    double weight;
    uint32_t size;
    uint32_t colour = 0;
    uint32_t hundreds = 0;
    DcStatus status;

    status = GrphTextValue_NumberScaled(c, GrphTextValue_Member(c, value, "size"), 4.0, 10.0, GRPH_TYPE_I32, &size);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "colour"), GRPH_TYPE_U16, &colour);

    if (status == DC_OK)
        status = GrphTextValue_NumberOr(c, GrphTextValue_Member(c, value, "weight"), 400.0, &weight);

    if (status == DC_OK)
        status = GrphTextValue_Fit(c, GrphTextValue_Member(c, value, "weight"), GrphTextValue_Round(weight / 100.0), GRPH_TYPE_U8, &hundreds);

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "align"), "left", GRPH_TSTY, "align", &style->align);

    style->size = (int32_t)size;
    style->colour = (uint16_t)colour;
    style->weight = (uint8_t)hundreds;
    return status;
}

static DcStatus grphSection(GrphCompiling *c, const char *sectionName, GrphNameKind kind, GrphChunk chunk,
                            const char *const *keys, uint32_t keyCount,
                            DcStatus (*make)(GrphCompiling *c, uint32_t value, void *record))
{
    uint32_t section = GrphTextValue_Member(c, c->root, sectionName);
    uint32_t key;
    uint32_t value;
    uint32_t record;
    uint32_t handle;
    void *at;
    DcStr name;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
    {
        value = JsJson_Value(c->json, key);
        status = GrphTextValue_String(c, key, &name);

        if (status == DC_OK && GrphTextValue_Type(c, value) != JSJSON_OBJECT)
            status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

        if (status == DC_OK)
            status = GrphTextNames_Declare(c, kind, chunk, key, name, value, keys, keyCount, &record, &at, &handle);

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
    uint32_t max = JsJson_Member(c->json, value, "max");
    uint32_t min = 0;
    uint32_t initial = 0;
    uint32_t maximum = 1;
    DcStatus status;

    status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "kind"), "number", GRPH_INPT, "kind", &input->kind);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "min"), GRPH_TYPE_I32, &min);

    if (status == DC_OK && GrphTextValue_Type(c, max) != JSJSON_ABSENT)
        status = GrphTextValue_Whole(c, max, GRPH_TYPE_I32, &maximum);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "initial"), GRPH_TYPE_I32, &initial);

    input->min = (int32_t)min;
    input->max = (int32_t)maximum;
    input->initial = (int32_t)initial;
    return status;
}

static DcStatus grphSymbolInputs(GrphCompiling *c, uint32_t value, GrphSymbol *symbol, uint32_t handle)
{
    uint32_t inputs = GrphTextValue_Member(c, value, "inputs");
    GrphInput *input;
    uint32_t key;
    uint32_t inputValue;
    uint32_t record;
    uint32_t inputHandle;
    DcStr name;
    DcStatus status = DC_OK;

    symbol->first = c->doc->chunks[GRPH_INPT].count;

    for (key = JsJson_First(c->json, inputs); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, inputs, key))
    {
        inputValue = JsJson_Value(c->json, key);
        status = GrphTextValue_KnownObject(c, inputValue, s_inputKeys, GRPH_ARRAY_COUNT(s_inputKeys));

        if (status == DC_OK)
            status = GrphTextNames_NewRecord(c, GRPH_INPT, &record, (void **)&input);

        if (status == DC_OK)
            status = GrphTextValue_String(c, key, &name);

        if (status == DC_OK)
            status = GrphTextValue_Text(c, key, name, &input->name);

        if (status == DC_OK)
            status = grphInput(c, inputValue, input);

        if (status == DC_OK)
            status = GrphTextNames_Claim(c, GRPH_INPT, record, GrphTextValue_Member(c, inputValue, "id"), &inputHandle);

        if (status == DC_OK)
            status = GrphTextNames_AddName(c, GRPH_NAME_INPUT, handle, name, key, inputHandle);
    }

    symbol->count = c->doc->chunks[GRPH_INPT].count - symbol->first;
    return status;
}

static DcStatus grphDeclareSymbols(GrphCompiling *c)
{
    uint32_t section = GrphTextValue_Member(c, c->root, "symbols");
    GrphSymbol *symbol;
    uint32_t key;
    uint32_t value;
    uint32_t record;
    uint32_t handle;
    DcStr name;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
    {
        value = JsJson_Value(c->json, key);
        status = GrphTextValue_String(c, key, &name);

        if (status == DC_OK && GrphTextValue_Type(c, value) != JSJSON_OBJECT)
            status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

        if (status == DC_OK)
            status = GrphTextNames_Declare(c, GRPH_NAME_SYMBOL, GRPH_SYMB, key, name, value, s_symbolKeys,
                                 GRPH_ARRAY_COUNT(s_symbolKeys), &record, (void **)&symbol, &handle);

        if (status == DC_OK)
            status = GrphTextValue_Text(c, key, name, &symbol->name);

        if (status == DC_OK)
        {
            c->symbolHandles[record] = handle;
            c->symbolValues[record] = value;
            status = grphSymbolInputs(c, value, symbol, handle);
        }
    }

    return status;
}

/* An arc's or a circle's turn given as "ccw": counter-clockwise; anything else clockwise. */
static int grphIsCcw(GrphCompiling *c, uint32_t value)
{
    DcStr turn;

    return GrphTextValue_Type(c, value) == JSJSON_STRING && GrphTextValue_String(c, value, &turn) == DC_OK &&
           DcStr_EqualText(turn, "ccw");
}

static DcStatus grphSegment(GrphCompiling *c, uint32_t value, uint32_t start, GrphSegment *segment)
{
    uint32_t kind = JsJson_At(c->json, value, 0);
    uint32_t a = JsJson_At(c->json, value, 1);
    uint32_t b = JsJson_At(c->json, value, 2);
    uint32_t d = JsJson_At(c->json, value, 3);
    DcStr name;
    DcStatus status;

    if (GrphTextValue_Type(c, value) != JSJSON_ARRAY)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    if (GrphTextValue_Type(c, kind) != JSJSON_STRING)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_SEGMENT, value);

    status = GrphTextValue_String(c, kind, &name);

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

        if (grphIsCcw(c, d))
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

        if (grphIsCcw(c, b))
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

    return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_SEGMENT, kind);
}

static DcStatus grphPaths(GrphCompiling *c)
{
    uint32_t section = GrphTextValue_Member(c, c->root, "paths");
    GrphSegment *segment;
    GrphPath *path;
    uint32_t key;
    uint32_t value;
    uint32_t segments;
    uint32_t item;
    uint32_t record = 0;
    uint32_t order;
    uint32_t segmentRecord;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
    {
        value = JsJson_Value(c->json, key);
        path = GrphTextNames_RecordAt(c->doc, GRPH_PATH, record);
        status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "group"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &path->group);

        if (status == DC_OK)
            status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "style"), GRPH_NAME_BIT(GRPH_NAME_STYLE), &path->style);

        if (status == DC_OK)
            status = grphPoint(c, GrphTextValue_Member(c, value, "start"), &path->start);

        if (status == DC_OK && JsJson_IsTruthy(c->json, GrphTextValue_Member(c, value, "closed")))
            path->flags = GRPH_PATH_CLOSED;

        if (status == DC_OK)
            status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "order"), GRPH_TYPE_I16, &order);

        path->order = (int16_t)order;
        segments = GrphTextValue_Member(c, value, "segments");
        path->first = c->doc->chunks[GRPH_SEGS].count;

        for (item = JsJson_First(c->json, segments); item != JSJSON_NONE && status == DC_OK;
             item = JsJson_Next(c->json, segments, item))
        {
            status = GrphTextNames_NewRecord(c, GRPH_SEGS, &segmentRecord, (void **)&segment);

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

    if (GrphTextValue_Type(c, value) == JSJSON_ARRAY)
    {
        status = GrphTextValue_ScaledOrZero(c, JsJson_At(c->json, value, 0), 1000.0, GRPH_TYPE_I32, &x);

        if (status == DC_OK)
            status = GrphTextValue_ScaledOrZero(c, JsJson_At(c->json, value, 1), 1000.0, GRPH_TYPE_I32, &y);
    }
    else
    {
        status = GrphTextValue_NumberNullish(c, value, 1.0, &both);

        if (status == DC_OK)
            status = GrphTextValue_Scaled(c, value, both, 1000.0, GRPH_TYPE_I32, &x);

        y = x;
    }

    *scaleX = (int32_t)x;
    *scaleY = (int32_t)y;
    return status;
}

static DcStatus grphGroup(GrphCompiling *c, uint32_t value, GrphGroup *group)
{
    uint32_t origin = GrphTextValue_Member(c, value, "origin");
    uint32_t rotation = 0;
    uint32_t opacity = 0;
    uint32_t order = 0;
    double fraction;
    DcStatus status;

    status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "parent"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &group->parent);

    if (status == DC_OK && JsJson_IsTruthy(c->json, origin))
        status = grphPoint(c, origin, &group->origin);

    if (status == DC_OK)
        status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "clip"), GRPH_NAME_BIT(GRPH_NAME_PATH), &group->clip);

    if (status == DC_OK)
        status = GrphTextValue_NumberScaled(c, GrphTextValue_Member(c, value, "rotation"), 0.0, 1000.0, GRPH_TYPE_I32, &rotation);

    if (status == DC_OK)
        status = grphScale(c, GrphTextValue_Member(c, value, "scale"), &group->scaleX, &group->scaleY);

    if (status == DC_OK)
        status = GrphTextValue_NumberNullish(c, GrphTextValue_Member(c, value, "opacity"), 1.0, &fraction);

    if (status == DC_OK)
        status = GrphTextValue_Scaled(c, GrphTextValue_Member(c, value, "opacity"), fraction, 1000.0, GRPH_TYPE_I32, &opacity);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "order"), GRPH_TYPE_I16, &order);

    if (status == DC_OK && JsJson_IsTruthy(c->json, GrphTextValue_Member(c, value, "symbol")))
        group->flags = GRPH_GROUP_SYMBOL;

    group->rotation = (int32_t)rotation;
    group->opacity = (int32_t)opacity;
    group->order = (int16_t)order;
    return status;
}

static DcStatus grphGroups(GrphCompiling *c)
{
    uint32_t section = GrphTextValue_Member(c, c->root, "groups");
    uint32_t key;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
    {
        status = grphGroup(c, JsJson_Value(c->json, key), GrphTextNames_RecordAt(c->doc, GRPH_GRUP, record));
        record++;
    }

    return status;
}

/* The symbol a group is drawn in: the first whose root, as its text names it, is the group
   or one of its parents, 64 deep at most. */
static uint32_t grphSymbolOf(const GrphCompiling *c, uint32_t group)
{
    const GrphGroup *record;
    uint32_t depth;

    for (depth = 0; group != 0 && depth < GRPH_GROUP_DEPTH_MAX; depth++)
    {
        if (c->rootSymbols[group] != 0)
            return c->rootSymbols[group];

        record = GrphTextNames_RecordAt(c->doc, GRPH_GRUP, c->items[group - 1].record);
        group = record->parent;
    }

    return 0;
}

/* Each root group's first symbol, as the text names the root. */
static void grphFindRootSymbols(GrphCompiling *c)
{
    uint32_t root;
    uint32_t group;
    uint32_t s;
    DcStr name;

    Dc_memset(c->rootSymbols, 0, (c->itemCount + 1) * (uint32_t)sizeof(uint32_t));

    for (s = 0; s < c->doc->chunks[GRPH_SYMB].count; s++)
    {
        root = GrphTextValue_Member(c, c->symbolValues[s], "root");

        if (JsJson_String(c->json, root, c->arena, &name) != DC_OK)
            continue;

        group = GrphTextNames_FindName(c, GRPH_NAME_GROUP, 0, name);

        if (group != 0 && c->rootSymbols[group] == 0)
            c->rootSymbols[group] = c->symbolHandles[s];
    }
}

DcStatus GrphTextDrawing_InputOf(GrphCompiling *c, uint32_t symbol, uint32_t value, uint32_t *handle)
{
    DcStr name;
    DcStatus status;

    *handle = 0;

    if (GrphTextValue_IsNullish(c, value))
        return DC_OK;

    if (symbol == 0 || GrphTextValue_Type(c, value) != JSJSON_STRING)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_INPUT, value);

    status = GrphTextValue_String(c, value, &name);

    if (status != DC_OK)
        return status;

    *handle = GrphTextNames_FindName(c, GRPH_NAME_INPUT, symbol, name);

    if (*handle == 0)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_INPUT, value);

    return DC_OK;
}

static DcStatus grphLabel(GrphCompiling *c, uint32_t value, GrphLabel *label)
{
    uint32_t input = GrphTextValue_Member(c, value, "input");
    uint32_t maxWidth = 0;
    uint32_t order = 0;
    uint32_t decimals = 0;
    uint32_t divisor = 0;
    double number;
    DcStatus status;

    status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "group"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &label->group);

    if (status == DC_OK)
        status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "style"), GRPH_NAME_BIT(GRPH_NAME_TEXT_STYLE), &label->style);

    if (status == DC_OK)
        status = grphPoint(c, GrphTextValue_Member(c, value, "at"), &label->anchor);

    if (status == DC_OK)
        status = GrphTextValue_NumberScaled(c, GrphTextValue_Member(c, value, "maxWidth"), 0.0, 10.0, GRPH_TYPE_I32, &maxWidth);

    if (status == DC_OK)
        status = GrphTextValue_StringOr(c, GrphTextValue_Member(c, value, "text"), &label->text);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "order"), GRPH_TYPE_I16, &order);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "decimals"), GRPH_TYPE_U8, &decimals);

    if (status == DC_OK && JsJson_IsTruthy(c->json, input))
        status = GrphTextDrawing_InputOf(c, grphSymbolOf(c, label->group), input, &label->input);

    if (status == DC_OK)
        status = GrphTextValue_NumberOr(c, GrphTextValue_Member(c, value, "divisor"), JsJson_IsTruthy(c->json, input), &number);

    if (status == DC_OK)
        status = GrphTextValue_Fit(c, GrphTextValue_Member(c, value, "divisor"), number, GRPH_TYPE_I32, &divisor);

    label->maxWidth = (int32_t)maxWidth;
    label->order = (int16_t)order;
    label->decimals = (uint8_t)decimals;
    label->divisor = (int32_t)divisor;
    return status;
}

static DcStatus grphLabels(GrphCompiling *c)
{
    uint32_t section = GrphTextValue_Member(c, c->root, "texts");
    uint32_t key;
    uint32_t record;
    DcStatus status = DC_OK;

    grphFindRootSymbols(c);

    record = 0;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
    {
        status = grphLabel(c, JsJson_Value(c->json, key), GrphTextNames_RecordAt(c->doc, GRPH_TEXT, record));
        record++;
    }

    return status;
}

static DcStatus grphSymbolRootsLookedUp(GrphCompiling *c)
{
    GrphSymbol *symbol;
    uint32_t s;
    DcStatus status = DC_OK;

    for (s = 0; s < c->doc->chunks[GRPH_SYMB].count && status == DC_OK; s++)
    {
        symbol = GrphTextNames_RecordAt(c->doc, GRPH_SYMB, s);
        status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, c->symbolValues[s], "root"), GRPH_NAME_BIT(GRPH_NAME_GROUP),
                            &symbol->root);
    }

    return status;
}

static DcStatus grphInstance(GrphCompiling *c, uint32_t value, GrphInstance *instance)
{
    uint32_t file = GrphTextValue_Member(c, value, "file");
    uint32_t mirror = GrphTextValue_Member(c, value, "mirror");
    uint32_t rotation = 0;
    uint32_t order = 0;
    DcStr flags;
    DcStatus status;

    status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "group"), GRPH_NAME_BIT(GRPH_NAME_GROUP), &instance->group);

    if (status == DC_OK && !JsJson_IsTruthy(c->json, file))
        status = GrphTextNames_Lookup(c, GrphTextValue_Member(c, value, "symbol"), GRPH_NAME_BIT(GRPH_NAME_SYMBOL), &instance->symbol);

    if (status == DC_OK)
        status = GrphTextValue_StringOr(c, file, &instance->file);

    if (status == DC_OK && JsJson_IsTruthy(c->json, file))
        status = GrphTextValue_StringOr(c, GrphTextValue_Member(c, value, "symbol"), &instance->symbolName);

    if (status == DC_OK)
        status = grphPoint(c, GrphTextValue_Member(c, value, "at"), &instance->position);

    if (status == DC_OK)
        status = GrphTextValue_NumberScaled(c, GrphTextValue_Member(c, value, "rotation"), 0.0, 1000.0, GRPH_TYPE_I32, &rotation);

    if (status == DC_OK)
        status = grphScale(c, GrphTextValue_Member(c, value, "scale"), &instance->scaleX, &instance->scaleY);

    if (status == DC_OK && JsJson_IsTruthy(c->json, mirror))
    {
        status = GrphTextValue_String(c, mirror, &flags);

        if (status == DC_OK && DcStr_Contains(flags, DC_STR("x")))
            instance->flags |= GRPH_INSTANCE_MIRROR_X;

        if (status == DC_OK && DcStr_Contains(flags, DC_STR("y")))
            instance->flags |= GRPH_INSTANCE_MIRROR_Y;
    }

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "order"), GRPH_TYPE_I16, &order);

    instance->rotation = (int32_t)rotation;
    instance->order = (int16_t)order;
    return status;
}

static DcStatus grphInstances(GrphCompiling *c)
{
    uint32_t section = GrphTextValue_Member(c, c->root, "instances");
    uint32_t key;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, section); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, section, key))
    {
        status = grphInstance(c, JsJson_Value(c->json, key), GrphTextNames_RecordAt(c->doc, GRPH_INST, record));
        record++;
    }

    return status;
}

static DcStatus grphTags(GrphCompiling *c)
{
    uint32_t section = GrphTextValue_Member(c, c->root, "tags");
    GrphTag *tag;
    uint32_t item;
    uint32_t record;
    uint32_t key;
    DcStr text;
    DcStatus status = DC_OK;

    for (item = JsJson_First(c->json, section); item != JSJSON_NONE && status == DC_OK;
         item = JsJson_Next(c->json, section, item))
    {
        if (GrphTextValue_Type(c, item) != JSJSON_ARRAY)
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, item);

        key = JsJson_At(c->json, item, 1);
        status = GrphTextNames_NewRecord(c, GRPH_TAGS, &record, (void **)&tag);

        if (status == DC_OK)
            status = GrphTextNames_Lookup(c, JsJson_At(c->json, item, 0), GRPH_ANY_OBJECT, &tag->object);

        if (status == DC_OK)
            status = GrphTextValue_String(c, key, &text);

        if (status == DC_OK)
            status = GrphTextValue_Text(c, key, text, &tag->key);

        if (status == DC_OK)
            status = GrphTextValue_StringOf(c, JsJson_At(c->json, item, 2), &tag->value);
    }

    return status;
}

DcStatus GrphTextDrawing_Declare(GrphCompiling *c)
{
    DcStatus status = grphPoints(c);

    if (status == DC_OK)
        status = grphSection(c, "styles", GRPH_NAME_STYLE, GRPH_STYL, s_styleKeys,
                                         GRPH_ARRAY_COUNT(s_styleKeys), grphMakeStyle);

    if (status == DC_OK)
        status = grphSection(c, "textStyles", GRPH_NAME_TEXT_STYLE, GRPH_TSTY, s_textStyleKeys,
                                         GRPH_ARRAY_COUNT(s_textStyleKeys), grphMakeTextStyle);

    if (status == DC_OK)
        status = grphSection(c, "paths", GRPH_NAME_PATH, GRPH_PATH, s_pathKeys,
                                         GRPH_ARRAY_COUNT(s_pathKeys), 0);

    if (status == DC_OK)
        status = grphSection(c, "groups", GRPH_NAME_GROUP, GRPH_GRUP, s_groupKeys,
                                         GRPH_ARRAY_COUNT(s_groupKeys), 0);

    if (status == DC_OK)
        status = grphSection(c, "texts", GRPH_NAME_TEXT, GRPH_TEXT, s_textKeys,
                                         GRPH_ARRAY_COUNT(s_textKeys), 0);

    if (status == DC_OK)
        status = grphDeclareSymbols(c);

    if (status == DC_OK)
        status = grphSection(c, "instances", GRPH_NAME_INSTANCE, GRPH_INST, s_instanceKeys,
                                         GRPH_ARRAY_COUNT(s_instanceKeys), 0);

    return status;
}

DcStatus GrphTextDrawing_Make(GrphCompiling *c)
{
    DcStatus status = grphPaths(c);

    if (status == DC_OK)
        status = grphGroups(c);

    if (status == DC_OK)
        status = grphLabels(c);

    if (status == DC_OK)
        status = grphSymbolRootsLookedUp(c);

    if (status == DC_OK)
        status = grphInstances(c);

    if (status == DC_OK)
        status = grphTags(c);

    return status;
}
