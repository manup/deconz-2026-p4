/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_ITEM_H
#define MODEL_ITEM_H

/* A resource item: its definition and its value, typed by its definition's datatype,
   set by p4's own rules of what each type takes,
   whoever sets it: a DDF's script through the device layer, a request, a kept row.

   A time item holds milliseconds since 1970 and is written as its item file's format says;
   one of local time is not served yet, no offset being known. Pure; the caller's struct. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "dc_atom.h"

#define MODEL_ITEM_TEXT_MAX 128         /* a String item's longest text and its terminator */
#define MODEL_ITEM_TEXT_FIELD DC_TEXT_SIZE(MODEL_ITEM_TEXT_MAX - 1)

typedef enum ModelItemType
{
    MODEL_ITEM_OTHER = 0,           /* Array, or a datatype not known */
    MODEL_ITEM_BOOL = 1,
    MODEL_ITEM_INTEGER = 2,         /* UInt8 to Int32 */
    MODEL_ITEM_INTEGER64 = 3,       /* Int64, UInt64 */
    MODEL_ITEM_REAL = 4,            /* Double */
    MODEL_ITEM_STRING = 5,          /* String, TimePattern */
    MODEL_ITEM_TIME = 6
} ModelItemType;

typedef enum ModelItemResult
{
    MODEL_ITEM_REFUSED = 0,         /* not a value of its type, or out of its range: a TypeError in a script */
    MODEL_ITEM_SET = 1,             /* the same value again */
    MODEL_ITEM_CHANGED = 2
} ModelItemResult;

/* How a time item is written: its item file's format, all in UTC. */
typedef enum ModelTimeFormat
{
    MODEL_TIME_NONE = 0,            /* not served: a local time, or not a time */
    MODEL_TIME_SECONDS = 1,         /* YYYY-MM-DDThh:mm:ss */
    MODEL_TIME_MILLISECONDS = 2,    /* YYYY-MM-DDThh:mm:ss.sss */
    MODEL_TIME_MINUTES = 3          /* YYYY-MM-DDThh:mm */
} ModelTimeFormat;

/* What stamps a time item with the wall clock, its item file's stamp. */
typedef enum ModelItemStamp
{
    MODEL_STAMP_NONE = 0,
    MODEL_STAMP_HEARD = 1,          /* "heard": a frame or a poll from the device, at most once a stamp's interval */
    MODEL_STAMP_ANNOUNCED = 2,      /* "announced": the device's Device_annce */
    MODEL_STAMP_STATE = 3           /* "state": a frame that set a state/ item of its resource */
} ModelItemStamp;

/* A value as the model takes it: an item's default, or what is set. */
typedef enum ModelValueKind
{
    MODEL_VALUE_NONE = 0,
    MODEL_VALUE_BOOL = 1,
    MODEL_VALUE_NUMBER = 2,
    MODEL_VALUE_STRING = 3
} ModelValueKind;

typedef struct ModelValue
{
    uint8_t kind;                   /* ModelValueKind */
    double number;                  /* a bool as 0 or 1 */
    DcStr text;
} ModelValue;

/* What an item is, by its name, from its item file:
   the same for every resource that has it. */
typedef struct ModelItemDef
{
    DcAtom name;
    uint8_t type;                   /* ModelItemType, of its datatype */
    uint8_t datatype;               /* its datatype's row in the item files' datatypes, from 1; 0: none known */
    int64_t valueMin;               /* an integer's, its datatype's */
    int64_t valueMax;
    char access;                    /* 'R', 'W', 'B' for RW; 0: not stated */
    uint8_t isPublic;
    uint8_t hasRange;               /* an integer's */
    int64_t rangeMin;
    int64_t rangeMax;
    uint8_t timeFormat;             /* a time's ModelTimeFormat */
    uint8_t timeHasZ;               /* a time written with Z */
    uint8_t stamp;                  /* a time's ModelItemStamp */
    uint32_t stampIntervalS;        /* a heard stamp's least seconds between two */
    uint8_t isNotKept;              /* its file's "keep": false: no row written, none read back */
    uint8_t keepExceptCount;        /* its file's "keep.except": the values it is not kept at */
    int64_t keepExcept[4];
} ModelItemDef;

typedef struct ModelItem
{
    const ModelItemDef *def;
    uint8_t type;                   /* ModelItemType, its definition's */
    uint8_t isPublic;               /* shown by the REST API: its definition's, or its DDF's */
    uint8_t isStatic;               /* its value its DDF's, never the device's */
    int32_t refreshS;               /* its DDF's refresh interval, which paces its keeping; -1: none */
    uint8_t hasRange;               /* an integer's: its definition's, or its DDF's for this device */
    int64_t rangeMin;
    int64_t rangeMax;
    uint8_t isSet;                  /* set once, its default or static value included */
    uint8_t isHeard;                /* set from the device in this run, by a frame and its script, or restored */
    uint32_t heardAtMs;             /* when, while isHeard */
    uint32_t heardCount;            /* times set from the device in this run: a state change sees each */
    uint8_t isRestored;             /* its value read back from zll.db, not heard since; heardAtMs its row's time */
    uint8_t isStoreDue;             /* set since it was kept, as legacy's needStore */
    uint8_t isChangedSinceKept;     /* to another value: its row holds another */
    uint8_t hasStored;              /* storedAtS is its row's time */
    int64_t changedAtS;             /* the wall clock's seconds at its last change */
    int64_t setAtS;                 /* at its last set, a change or not: legacy's lastSet */
    int64_t storedAtS;
    int64_t number;                 /* a bool as 0 or 1, an integer, a time's milliseconds since 1970 */
    double real;
    uint8_t text[MODEL_ITEM_TEXT_FIELD];   /* a String item's, a DcText field (DC_TEXT_GET) */
    uint16_t cascadeFrom;           /* a sub-device's item of a cascaded name: its device's item, as
                                       model->deviceItems' index + 1; 0: none */
    uint8_t isReference;            /* with cascadeFrom: no value of its own, the device's read */
} ModelItem;

ModelItemType ModelItem_TypeOf(const char *datatype);
/* 1 and an integer datatype's bounds in *min, *max; 0 for any other. */
int ModelItem_BoundsOf(const char *datatype, int64_t *min, int64_t *max);
/* Its datatype as deCONZ v2's introspection names it, "uint8" for UInt8, "time" for an ISO 8601
   timestamp; "unknown" for none known. */
const char *ModelItem_ApiType(const ModelItemDef *def);
/* A definition of name of the item files' datatype, its type and an integer's bounds;
   the rest of it the caller's. */
void ModelItem_Define(ModelItemDef *def, DcAtom name, const char *datatype);

/* A time's format and zone of its item file: format one of the four patterns of
   ModelTimeFormat, a Z after it saying UTC, as zone "UTC" does. DC_ERR_UNSUPPORTED for a
   local time, which is not served; DC_ERR_INVALID for another pattern or zone. */
DcStatus ModelItem_DefineTime(ModelItemDef *def, const char *format, const char *zone);

/* A time's stamp of its item file, "heard", "announced" or "state", and a heard one's
   interval in seconds; DC_ERR_INVALID for another, or for a stamp of no time served. */
DcStatus ModelItem_DefineStamp(ModelItemDef *def, const char *stamp, uint32_t intervalS);

/* An item of def, with no value. */
void ModelItem_Init(ModelItem *item, const ModelItemDef *def);

/* item = value, as each type takes one: a Bool a bool or a
   number, not 0 true; an integer a number, rounded to the nearest, a half away from zero,
   within its datatype and its range; a Double a finite number; a String a string, ASCII
   spaces off both ends, a number as p4's JSON writes it, a bool as true or false, and
   shorter than MODEL_ITEM_TEXT_MAX; a time a string DcTime_Parse reads, after 1970, UTC
   when it gives no zone, and served. Any other value is refused, and the item keeps its
   own. */
ModelItemResult ModelItem_Set(ModelItem *item, const ModelValue *value);

/* A time item = epochMs, the wall clock's at a stamp: refused for one not served, or not
   after 1970. */
ModelItemResult ModelItem_SetTime(ModelItem *item, int64_t epochMs);

/* item = a kept row's text, as ModelItem_Text writes it and legacy's toString did: a
   Bool's true or false (1 or 0), an integer's decimal digits, a Double's number, a
   String's text, a time's text in any form a time takes; then as ModelItem_Set. */
ModelItemResult ModelItem_SetText(ModelItem *item, DcStr text);


/* The value as the log shows it and a kept row holds it, terminated; its length. A time
   in its format; a time not served "?". */
uint32_t ModelItem_Text(const ModelItem *item, char *out, uint32_t cap);

/* An item a resource is made with: its definition, and what its producer, the DDF, says
   of it there. */
typedef struct ModelItemSpec
{
    const ModelItemDef *def;
    uint8_t isPublic;
    uint8_t isStatic;
    int32_t refreshS;               /* -1: none */
    uint8_t hasRange;               /* its definition's, or narrower for this device */
    int64_t rangeMin;
    int64_t rangeMax;
    ModelValue defaultValue;        /* or the static value, when isStatic */
    uint8_t hasSource;              /* its DDF gives it a parse, read or write function, or it is static */
} ModelItemSpec;

#endif /* MODEL_ITEM_H */
