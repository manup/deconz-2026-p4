/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef GRPH_TEXT_INNER_H
#define GRPH_TEXT_INNER_H

/* What grph_text's files share: the compiling of a text, its objects by name and handle,
   and each file's functions the others call. */

#include <stdint.h>
#include "grph_text.h"
#include "jsjson.h"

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
    const JsJson *json;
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
    GrphEventKey *events;       /* the events made, by their name and value */
    uint32_t eventMask;
    uint32_t *symbolHandles;    /* each symbol record's handle */
    uint32_t *symbolValues;     /* and its object in the text */
    uint32_t *rootSymbols;      /* by a group's handle, the first symbol whose root it is */
    uint32_t textCapacity;
} GrphCompiling;

/* grph_text_value.c: the text's values read as the form reads them, JavaScript's rules where
   it leans on them, and fitted to their fields */

DcStatus GrphTextValue_Refuse(GrphCompiling *c, GrphTextFault fault, uint32_t value);
DcStatus GrphTextValue_NoRoom(GrphCompiling *c);
uint32_t GrphTextValue_Member(const GrphCompiling *c, uint32_t object, const char *name);
JsJsonType GrphTextValue_Type(const GrphCompiling *c, uint32_t value);
int GrphTextValue_IsNullish(const GrphCompiling *c, uint32_t value);
/* Math.round's: the nearest whole number, a half up. */
double GrphTextValue_Round(double value);
/* Every key of object one of keys, each once. */
DcStatus GrphTextValue_Known(GrphCompiling *c, uint32_t object, const char *const *keys, uint32_t keyCount);
DcStatus GrphTextValue_KnownObject(GrphCompiling *c, uint32_t object, const char *const *keys, uint32_t keyCount);
/* A number, the fallback for a value JavaScript takes as false, as `value || fallback`. */
DcStatus GrphTextValue_NumberOr(GrphCompiling *c, uint32_t value, double fallback, double *out);
/* A number, the fallback for none or null, as `value ?? fallback`. */
DcStatus GrphTextValue_NumberNullish(GrphCompiling *c, uint32_t value, double fallback, double *out);
/* A number its field's type holds whole, its bits; refused for one it does not. */
DcStatus GrphTextValue_Fit(GrphCompiling *c, uint32_t value, double number, GrphType type, uint32_t *out);
/* A field as the format's writer takes it: none or false 0, else a whole number it holds. */
DcStatus GrphTextValue_Whole(GrphCompiling *c, uint32_t value, GrphType type, uint32_t *out);
/* A number in a unit of the text, as tenths, thousandths: round(number × scale). */
DcStatus GrphTextValue_Scaled(GrphCompiling *c, uint32_t value, double number, double scale, GrphType type, uint32_t *out);
DcStatus GrphTextValue_NumberScaled(GrphCompiling *c, uint32_t value, double fallback, double scale, GrphType type,
                                 uint32_t *out);
/* A number in a unit of the text that has no fallback of its own: none or null 0. */
DcStatus GrphTextValue_ScaledOrZero(GrphCompiling *c, uint32_t value, double scale, GrphType type, uint32_t *out);
DcStatus GrphTextValue_String(GrphCompiling *c, uint32_t value, DcStr *out);
/* A text into the document, its index: 0 for the empty text. */
DcStatus GrphTextValue_Text(GrphCompiling *c, uint32_t value, DcStr text, uint32_t *index);
/* A string field, `value || ''`. */
DcStatus GrphTextValue_StringOr(GrphCompiling *c, uint32_t value, uint32_t *index);
/* A field's value by its name in its enumeration, the fallback's for a value JavaScript
   takes as false, as `value || fallback`; no fallback, 0, for an enumeration without one. */
DcStatus GrphTextValue_Enum(GrphCompiling *c, uint32_t value, const char *fallback, GrphChunk chunk, const char *field,
                            uint8_t *out);
/* As GrphTextValue_Enum, the fallback for none alone, as `[x = fallback] = …` takes it. */
DcStatus GrphTextValue_EnumOrAbsent(GrphCompiling *c, uint32_t value, const char *fallback, GrphChunk chunk,
                                    const char *field, uint8_t *out);
/* A value as JavaScript's String() writes it: a string itself, a number, true, false,
   null, or "undefined" for none. */
DcStatus GrphTextValue_StringOf(GrphCompiling *c, uint32_t value, uint32_t *index);

/* grph_text_names.c: objects named, given their ids, and found by name */

uint32_t GrphTextNames_HashName(GrphNameKind kind, uint32_t scope, DcStr name);
uint32_t GrphTextNames_FindName(const GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name);
/* A new record of chunk, zeroed, its index. */
DcStatus GrphTextNames_NewRecord(GrphCompiling *c, GrphChunk chunk, uint32_t *record, void **at);
/* An object's id: the one given, once and whole, else one given once all are known. */
DcStatus GrphTextNames_Claim(GrphCompiling *c, GrphChunk chunk, uint32_t record, uint32_t explicitId, uint32_t *handle);
DcStatus GrphTextNames_AddName(GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name, uint32_t key,
                            uint32_t handle);
/* A named object of the file: its keys known, its name its kind's alone, its id claimed. */
DcStatus GrphTextNames_Declare(GrphCompiling *c, GrphNameKind kind, GrphChunk chunk, uint32_t key, DcStr name,
                            uint32_t source, const char *const *keys, uint32_t keyCount, uint32_t *record,
                            void **at, uint32_t *handle);
/* A reference by name to an object of one of kinds: its handle, 0 for none or null. */
DcStatus GrphTextNames_Lookup(GrphCompiling *c, uint32_t value, uint32_t kinds, uint32_t *handle);
void *GrphTextNames_RecordAt(const GrphDoc *doc, GrphChunk chunk, uint32_t record);
uint32_t GrphTextNames_IdOf(const GrphCompiling *c, uint32_t handle);
/* Every object without an id given the lowest free one, in the order they were met. */
void GrphTextNames_GiveIds(GrphCompiling *c);

/* grph_text_drawing.c: the drawing's sections */

/* An input of a symbol by its name: 0 for none or null; refused when it has none so named. */
DcStatus GrphTextDrawing_InputOf(GrphCompiling *c, uint32_t symbol, uint32_t value, uint32_t *handle);

/* Every named object of the drawing declared and given its id or a place in the order
   ids are given: points, styles, text styles, paths, groups, labels, symbols with their
   inputs, instances. */
DcStatus GrphTextDrawing_Declare(GrphCompiling *c);
/* The drawing's objects made in the order ids are given, the points given as coordinates
   among them. */
DcStatus GrphTextDrawing_Make(GrphCompiling *c);

/* grph_text_behaviour.c: each symbol's hits, drives, timelines and machines */

/* Each symbol's hits, drives, timelines and machines, made in the order its symbols come. */
DcStatus GrphTextBehaviour_Make(GrphCompiling *c);

#endif /* GRPH_TEXT_INNER_H */
