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

static const char *const s_timelineKeys[] = { "id", "length", "tracks" };
static const char *const s_machineKeys[] = { "id", "initial", "states", "transitions" };
static const char *const s_stateKeys[] = { "id", "timeline", "mode", "input", "speed", "next", "event" };
static const char *const s_transitionKeys[] = { "from", "to", "input", "test", "a", "b", "crossfade", "event" };

static uint32_t grphHashEvent(DcStr name, double value)
{
    uint32_t hash = GrphTextNames_HashName(GRPH_NAME_POINT, (uint32_t)(int32_t)value, name);

    return hash;
}

/* An event a state or a transition sends: [name, value, id], one record for each that
   differs; 0 for none. */
static DcStatus grphEvent(GrphCompiling *c, uint32_t value, uint32_t *handle)
{
    uint32_t nameValue = JsJson_At(c->json, value, 0);
    uint32_t numberValue = JsJson_At(c->json, value, 1);
    uint32_t idValue = JsJson_At(c->json, value, 2);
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

    if (!JsJson_IsTruthy(c->json, value))
        return DC_OK;

    if (GrphTextValue_Type(c, value) != JSJSON_ARRAY)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    status = GrphTextValue_String(c, nameValue, &name);

    if (status == DC_OK && GrphTextValue_Type(c, numberValue) != JSJSON_ABSENT &&
        !JsJson_Number(c->json, numberValue, &number))
        status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, numberValue);

    hasId = GrphTextValue_Type(c, idValue) != JSJSON_ABSENT;

    if (status == DC_OK && hasId && !JsJson_Number(c->json, idValue, &id))
        status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_ID, idValue);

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

    status = GrphTextNames_NewRecord(c, GRPH_EMIT, &record, (void **)&event);

    if (status == DC_OK)
        status = GrphTextValue_Text(c, nameValue, name, &event->name);

    if (status == DC_OK)
        status = GrphTextValue_Fit(c, numberValue, number, GRPH_TYPE_I32, &bits);

    if (status == DC_OK)
        status = GrphTextNames_Claim(c, GRPH_EMIT, record, idValue, handle);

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

    if (GrphTextValue_Type(c, value) != JSJSON_STRING || JsJson_String(c->json, value, c->arena, &name) != DC_OK)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_PROPERTY, value);

    properties = Grph_Properties(&count);

    for (i = 0; i < count; i++)
    {
        if (DcStr_EqualText(name, properties[i].name))
        {
            *property = &properties[i];
            return DC_OK;
        }
    }

    return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_PROPERTY, value);
}

static DcStatus grphHits(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t hits = GrphTextValue_Member(c, value, "hits");
    GrphHit *hit;
    uint32_t item = 0;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (item = JsJson_First(c->json, hits); item != JSJSON_NONE && status == DC_OK;
         item = JsJson_Next(c->json, hits, item))
    {
        if (GrphTextValue_Type(c, item) != JSJSON_ARRAY)
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, item);

        status = GrphTextNames_NewRecord(c, GRPH_HITS, &record, (void **)&hit);

        if (status == DC_OK)
            status = GrphTextNames_Lookup(c, JsJson_At(c->json, item, 0), GRPH_HIT_OBJECT, &hit->object);

        if (status == DC_OK)
            status = GrphTextValue_Enum(c, JsJson_At(c->json, item, 1), 0, GRPH_HITS, "gesture", &hit->gesture);

        if (status == DC_OK)
            status = GrphTextDrawing_InputOf(c, symbol, JsJson_At(c->json, item, 2), &hit->input);
    }

    return status;
}

static DcStatus grphDrives(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t drives = GrphTextValue_Member(c, value, "drives");
    const GrphProperty *property;
    GrphDrive *drive;
    uint32_t item = 0;
    uint32_t record = 0;
    DcStatus status = DC_OK;

    for (item = JsJson_First(c->json, drives); item != JSJSON_NONE && status == DC_OK;
         item = JsJson_Next(c->json, drives, item))
    {
        if (GrphTextValue_Type(c, item) != JSJSON_ARRAY)
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, item);

        status = grphPropertyOf(c, JsJson_At(c->json, item, 2), &property);

        if (status == DC_OK)
            status = GrphTextNames_NewRecord(c, GRPH_DRIV, &record, (void **)&drive);

        if (status == DC_OK)
            status = GrphTextDrawing_InputOf(c, symbol, JsJson_At(c->json, item, 0), &drive->input);

        if (status == DC_OK)
            status = GrphTextNames_Lookup(c, JsJson_At(c->json, item, 1), grphNameKindsOf(property->kinds), &drive->object);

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

        status = GrphTextNames_Lookup(c, value, kind, &bits);
        break;

    case GRPH_UNIT_MM:
        status = GrphTextValue_RequiredScaled(c, value, 10.0, GRPH_TYPE_I32, &bits);
        break;

    case GRPH_UNIT_DEG:
    case GRPH_UNIT_FRAC:
        status = GrphTextValue_RequiredScaled(c, value, 1000.0, GRPH_TYPE_I32, &bits);
        break;

    case GRPH_UNIT_FLAG:
        number = 0.0;

        if (GrphTextValue_Type(c, value) == JSJSON_TRUE)
            number = 1.0;
        else if (GrphTextValue_Type(c, value) == JSJSON_NUMBER)
            (void)JsJson_Number(c->json, value, &number);
        else if (GrphTextValue_Type(c, value) != JSJSON_FALSE && GrphTextValue_Type(c, value) != JSJSON_NULL)
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

        status = GrphTextValue_Fit(c, value, number, GRPH_TYPE_I32, &bits);
        break;

    default:
        status = GrphTextValue_Whole(c, value, GRPH_TYPE_I32, &bits);
        break;
    }

    *out = (int32_t)bits;
    return status;
}

static DcStatus grphKey(GrphCompiling *c, uint32_t value, const GrphProperty *property, GrphKey *key)
{
    static const double defaults[4] = { 0.0, 0.0, 1.0, 1.0 };
    uint32_t easing = JsJson_At(c->json, value, 2);
    uint32_t params = JsJson_At(c->json, value, 3);
    uint32_t parts[4];
    uint32_t time = 0;
    uint32_t i = 0;
    DcStatus status;

    if (GrphTextValue_Type(c, value) != JSJSON_ARRAY)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    status = GrphTextValue_Whole(c, JsJson_At(c->json, value, 0), GRPH_TYPE_U32, &time);

    if (status == DC_OK)
        status = grphKeyValue(c, JsJson_At(c->json, value, 1), property, &key->value);

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, easing, "linear", GRPH_KEYS, "easing", &key->easing);

    for (i = 0; i < 4 && status == DC_OK; i++)
    {
        if (GrphTextValue_Type(c, params) == JSJSON_ABSENT)
            status = GrphTextValue_Scaled(c, params, defaults[i], 1000.0, GRPH_TYPE_I16, &parts[i]);
        else
            status = GrphTextValue_RequiredScaled(c, JsJson_At(c->json, params, i), 1000.0, GRPH_TYPE_I16, &parts[i]);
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
    uint32_t keys = JsJson_At(c->json, value, 2);
    uint32_t item = 0;
    uint32_t record = 0;
    DcStatus status;

    if (GrphTextValue_Type(c, value) != JSJSON_ARRAY)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    status = grphPropertyOf(c, JsJson_At(c->json, value, 1), &property);

    if (status == DC_OK)
        status = GrphTextNames_Lookup(c, JsJson_At(c->json, value, 0), grphNameKindsOf(property->kinds), &track->object);

    if (status != DC_OK)
        return status;

    if (GrphTextValue_Type(c, keys) != JSJSON_ARRAY)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    track->property = property->code;
    track->first = c->doc->chunks[GRPH_KEYS].count;

    for (item = JsJson_First(c->json, keys); item != JSJSON_NONE && status == DC_OK;
         item = JsJson_Next(c->json, keys, item))
    {
        status = GrphTextNames_NewRecord(c, GRPH_KEYS, &record, (void **)&key);

        if (status == DC_OK)
            status = grphKey(c, item, property, key);
    }

    track->count = c->doc->chunks[GRPH_KEYS].count - track->first;
    return status;
}

/* A name within a symbol, "symbol/name", as the file's names of timelines and machines. */
static DcStatus grphScopedName(GrphCompiling *c, uint32_t symbol, DcStr name, DcStr *out)
{
    const GrphSymbol *record = GrphTextNames_RecordAt(c->doc, GRPH_SYMB, c->items[symbol - 1].record);
    DcStr symbolName = c->doc->texts[record->name];
    char *text = Arena_Alloc(c->arena, symbolName.length + 1 + name.length, 1);

    if (!text)
        return GrphTextValue_NoRoom(c);

    Dc_memcpy(text, symbolName.text, symbolName.length);
    text[symbolName.length] = '/';
    Dc_memcpy(text + symbolName.length + 1, name.text, name.length);
    *out = DcStr_Make(text, symbolName.length + 1 + name.length);
    return DC_OK;
}

static DcStatus grphTimelines(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t timelines = GrphTextValue_Member(c, value, "timelines");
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

    for (key = JsJson_First(c->json, timelines); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, timelines, key))
    {
        tlValue = JsJson_Value(c->json, key);
        status = GrphTextNames_KeyText(c, key, &name);

        if (status == DC_OK && GrphTextValue_Type(c, tlValue) != JSJSON_OBJECT)
            status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, tlValue);

        if (status == DC_OK)
            status = grphScopedName(c, symbol, name, &scoped);

        if (status == DC_OK)
            status = GrphTextNames_Declare(c, GRPH_NAME_TIMELINE, GRPH_TIME, key, scoped, tlValue, s_timelineKeys,
                                 GRPH_ARRAY_COUNT(s_timelineKeys), &record, (void **)&timeline, &handle);

        if (status == DC_OK)
            status = GrphTextNames_AddName(c, GRPH_NAME_SYMBOL_TIMELINE, symbol, name, key, handle);
    }

    record = first;

    for (key = JsJson_First(c->json, timelines); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, timelines, key))
    {
        tlValue = JsJson_Value(c->json, key);
        timeline = GrphTextNames_RecordAt(c->doc, GRPH_TIME, record);
        timeline->symbol = symbol;
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, tlValue, "length"), GRPH_TYPE_U32, &timeline->length);
        tracks = GrphTextValue_Member(c, tlValue, "tracks");
        timeline->first = c->doc->chunks[GRPH_TRAK].count;

        for (item = JsJson_First(c->json, tracks); item != JSJSON_NONE && status == DC_OK;
             item = JsJson_Next(c->json, tracks, item))
        {
            status = GrphTextNames_NewRecord(c, GRPH_TRAK, &handle, (void **)&track);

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

    if (GrphTextValue_IsNullish(c, value))
        return DC_OK;

    if (GrphTextValue_Type(c, value) != JSJSON_STRING)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_STATE, value);

    status = GrphTextValue_String(c, value, &name);

    if (status != DC_OK || DcStr_EqualText(name, "*"))
        return status;

    *handle = GrphTextNames_FindName(c, GRPH_NAME_STATE, machine, name);

    if (*handle == 0)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_STATE, value);

    return DC_OK;
}

static DcStatus grphState(GrphCompiling *c, uint32_t value, uint32_t symbol, uint32_t machine, GrphState *state)
{
    uint32_t timeline = GrphTextValue_Member(c, value, "timeline");
    uint32_t speed = GrphTextValue_Member(c, value, "speed");
    uint32_t fraction = 0;
    double number;
    DcStr name;
    DcStatus status = DC_OK;

    if (JsJson_IsTruthy(c->json, timeline))
    {
        status = GrphTextValue_String(c, timeline, &name);

        if (status == DC_OK)
            state->timeline = GrphTextNames_FindName(c, GRPH_NAME_SYMBOL_TIMELINE, symbol, name);

        if (status == DC_OK && state->timeline == 0)
            status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TIMELINE, timeline);
    }

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "mode"), "once", GRPH_STAT, "mode", &state->mode);

    if (status == DC_OK)
        status = GrphTextDrawing_InputOf(c, symbol, GrphTextValue_Member(c, value, "input"), &state->input);

    if (status == DC_OK && GrphTextValue_Type(c, speed) != JSJSON_ABSENT)
    {
        status = GrphTextValue_NumberNullish(c, speed, 0.0, &number);

        if (status == DC_OK)
            status = GrphTextValue_Scaled(c, speed, number, 1000.0, GRPH_TYPE_I32, &fraction);
    }

    if (status == DC_OK)
        status = grphStateOf(c, machine, GrphTextValue_Member(c, value, "next"), &state->next);

    if (status == DC_OK)
        status = grphEvent(c, GrphTextValue_Member(c, value, "event"), &state->event);

    state->speed = (int32_t)fraction;
    return status;
}

static DcStatus grphTransition(GrphCompiling *c, uint32_t value, uint32_t symbol, uint32_t machine,
                               GrphTransition *transition)
{
    uint32_t a = 0;
    uint32_t b = 0;
    DcStatus status;

    status = GrphTextValue_KnownObject(c, value, s_transitionKeys, GRPH_ARRAY_COUNT(s_transitionKeys));

    if (status == DC_OK)
        status = grphStateOf(c, machine, GrphTextValue_Member(c, value, "from"), &transition->from);

    if (status == DC_OK)
        status = grphStateOf(c, machine, GrphTextValue_Member(c, value, "to"), &transition->to);

    if (status == DC_OK)
        status = GrphTextDrawing_InputOf(c, symbol, GrphTextValue_Member(c, value, "input"), &transition->input);

    if (status == DC_OK)
        status = GrphTextValue_Enum(c, GrphTextValue_Member(c, value, "test"), "any", GRPH_TRAN, "test", &transition->test);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "a"), GRPH_TYPE_I32, &a);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "b"), GRPH_TYPE_I32, &b);

    if (status == DC_OK)
        status = GrphTextValue_Whole(c, GrphTextValue_Member(c, value, "crossfade"), GRPH_TYPE_U32, &transition->crossfade);

    if (status == DC_OK)
        status = grphEvent(c, GrphTextValue_Member(c, value, "event"), &transition->event);

    transition->a = (int32_t)a;
    transition->b = (int32_t)b;
    return status;
}

/* A machine's states, each given its id in their order and named within it, then each
   made; its initial state; its transitions. */
static DcStatus grphMachineBody(GrphCompiling *c, uint32_t value, uint32_t symbol, uint32_t handle,
                                GrphMachine *machine)
{
    uint32_t states = GrphTextValue_Member(c, value, "states");
    uint32_t transitions = GrphTextValue_Member(c, value, "transitions");
    GrphTransition *transition;
    GrphState *state;
    uint32_t key = 0;
    uint32_t item = 0;
    uint32_t record = 0;
    uint32_t stateHandle = 0;
    DcStr name;
    DcStatus status = DC_OK;

    machine->first = c->doc->chunks[GRPH_STAT].count;

    for (key = JsJson_First(c->json, states); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, states, key))
    {
        item = JsJson_Value(c->json, key);
        status = GrphTextValue_KnownObject(c, item, s_stateKeys, GRPH_ARRAY_COUNT(s_stateKeys));

        if (status == DC_OK)
            status = GrphTextValue_String(c, key, &name);

        if (status == DC_OK)
            status = GrphTextNames_NewRecord(c, GRPH_STAT, &record, (void **)&state);

        if (status == DC_OK)
            status = GrphTextNames_Claim(c, GRPH_STAT, record, GrphTextValue_Member(c, item, "id"), &stateHandle);

        if (status == DC_OK)
            status = GrphTextNames_AddName(c, GRPH_NAME_STATE, handle, name, key, stateHandle);
    }

    machine->count = c->doc->chunks[GRPH_STAT].count - machine->first;

    record = machine->first;

    for (key = JsJson_First(c->json, states); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, states, key))
    {
        status = grphState(c, JsJson_Value(c->json, key), symbol, handle, GrphTextNames_RecordAt(c->doc, GRPH_STAT, record));
        record++;
    }

    if (status == DC_OK)
        status = grphStateOf(c, handle, GrphTextValue_Member(c, value, "initial"), &machine->initial);

    if (status == DC_OK && machine->initial == 0)
        status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_NO_INITIAL, value);

    machine->firstTransition = c->doc->chunks[GRPH_TRAN].count;

    for (item = JsJson_First(c->json, transitions); item != JSJSON_NONE && status == DC_OK;
         item = JsJson_Next(c->json, transitions, item))
    {
        status = GrphTextNames_NewRecord(c, GRPH_TRAN, &record, (void **)&transition);

        if (status == DC_OK)
            status = grphTransition(c, item, symbol, handle, transition);
    }

    machine->transitionCount = c->doc->chunks[GRPH_TRAN].count - machine->firstTransition;
    return status;
}

static DcStatus grphMachines(GrphCompiling *c, uint32_t value, uint32_t symbol)
{
    uint32_t machines = GrphTextValue_Member(c, value, "machines");
    GrphMachine *machine;
    uint32_t key = 0;
    uint32_t mValue = 0;
    uint32_t record = 0;
    uint32_t handle = 0;
    DcStr name;
    DcStr scoped;
    DcStatus status = DC_OK;

    for (key = JsJson_First(c->json, machines); key != JSJSON_NONE && status == DC_OK;
         key = JsJson_Next(c->json, machines, key))
    {
        mValue = JsJson_Value(c->json, key);
        status = GrphTextNames_KeyText(c, key, &name);

        if (status == DC_OK && GrphTextValue_Type(c, mValue) != JSJSON_OBJECT)
            status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, mValue);

        if (status == DC_OK)
            status = grphScopedName(c, symbol, name, &scoped);

        if (status == DC_OK)
            status = GrphTextNames_Declare(c, GRPH_NAME_MACHINE, GRPH_STMC, key, scoped, mValue, s_machineKeys,
                                 GRPH_ARRAY_COUNT(s_machineKeys), &record, (void **)&machine, &handle);

        if (status == DC_OK)
        {
            machine->symbol = symbol;
            status = grphMachineBody(c, mValue, symbol, handle, machine);
        }
    }

    return status;
}

DcStatus GrphTextBehaviour_Make(GrphCompiling *c)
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
