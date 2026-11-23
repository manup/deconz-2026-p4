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

/* A resource item: one item of a compiled DDF's sub-device with its
   value, typed by its generic item's datatype, read and set as a DDF script reads and
   sets Item.val in legacy deCONZ. The read is legacy's DJS_GetItemVal; the set is
   ResourceItem::setValue (resource.cpp) on the QVariant DJS_SetItemVal makes, with
   Qt's own conversions, which test/fixtures/items holds as Qt answers them.

   Time items (ISO 8601 timestamp) are not served yet: legacy formats them by name and
   in local time. Pure; the caller's struct. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"
#include "dc_str.h"
#include "ddf_compile.h"
#include "js_value.h"

#define MODEL_ITEM_TEXT_MAX 128         /* a String item's longest text and its terminator */
#define MODEL_ITEM_TEXT_FIELD DC_TEXT_SIZE(MODEL_ITEM_TEXT_MAX - 1)

typedef enum ModelItemType
{
    MODEL_ITEM_OTHER = 0,           /* Double, Array: legacy reads none ("unsupported ApiDataType") */
    MODEL_ITEM_BOOL = 1,
    MODEL_ITEM_INTEGER = 2,         /* UInt8 to Int32 */
    MODEL_ITEM_INTEGER64 = 3,       /* Int64, UInt64: set as the others, read as a decimal string */
    MODEL_ITEM_REAL = 4,            /* Double: set, never read */
    MODEL_ITEM_STRING = 5,          /* String, TimePattern */
    MODEL_ITEM_TIME = 6
} ModelItemType;

typedef enum ModelItemResult
{
    MODEL_ITEM_REFUSED = 0,         /* setValue returned false: a TypeError in the script */
    MODEL_ITEM_SET = 1,             /* the same value again */
    MODEL_ITEM_CHANGED = 2
} ModelItemResult;

typedef struct ModelItem
{
    const DdfItem *ddf;
    uint8_t type;                   /* ModelItemType */
    uint8_t isSet;                  /* set once, its default or static value included */
    uint8_t isHeard;                /* set from the device in this run, by a frame and its script, or restored */
    uint8_t isUnsupported;          /* its read answered UNSUPPORTED_ATTRIBUTE: not read again in the run */
    uint8_t isScriptErrorTold;      /* a run of its script failed, told once in the run */
    uint32_t heardAtMs;             /* when, while isHeard */
    uint32_t heardCount;            /* times set from the device in this run: a state change sees each */
    uint8_t isAnswered;             /* its read was answered in this run, its value set or not */
    uint32_t answeredAtMs;          /* when, while isAnswered */
    uint8_t isParseReady;           /* its parse function took a first frame: legacy's setParseFunction */
    uint8_t isRestored;             /* its value read back from zll.db, not heard since; heardAtMs its row's time */
    uint8_t isStoreDue;             /* set since it was kept, as legacy's needStore */
    uint8_t isChangedSinceKept;     /* to another value: its row holds another */
    uint8_t hasStored;              /* storedAtS is its row's time */
    int64_t changedAtS;             /* the wall clock's seconds at its last change */
    int64_t storedAtS;
    uint8_t hasRange;               /* an integer's validMin and validMax, by its name (model_item.c) */
    int32_t rangeMin;
    int32_t rangeMax;
    int64_t number;                 /* a bool as 0 or 1, an integer */
    double real;
    uint8_t text[MODEL_ITEM_TEXT_FIELD];   /* a String item's, a DcText field (DC_TEXT_GET) */
} ModelItem;

ModelItemType ModelItem_TypeOf(const char *datatype);

/* The item of ddf, whose names are atoms of atoms, with its static value or else its
   default, when it has one. */
void ModelItem_Init(ModelItem *item, const DdfItem *ddf, const DcAtoms *atoms);

/* Item.val: a bool, a number, or a string in arena; DC_ERR_INVALID for a type legacy
   does not read, a TypeError. */
DcStatus ModelItem_Get(const ModelItem *item, Arena *arena, JsValue *out);

/* Item.val = value, value a bool, a number or a string. A String item's text longer
   than MODEL_ITEM_TEXT_MAX - 1 is refused, where legacy would take it. */
ModelItemResult ModelItem_Set(ModelItem *item, const JsValue *value);

/* QVariant::toBool of the value as DJS makes one: a bool, a number as a double, a string
   as a QString (empty, "0" and "false" but for case false). Another type is false. */
int ModelItem_QtBool(const JsValue *value);

/* A double as Qt's QVariant::toString writes it (QString::number(d, 'g', shortest)),
   terminated; its length. */
uint32_t ModelItem_QtNumber(double d, char *out, uint32_t cap);

/* text as a String item keeps it when a script sets it: QString(QLatin1String(text))
   .trimmed() (DJS_SetItemVal, setValue), the octets of QChar::isSpace's Latin-1 spaces off
   both ends. */
DcStr ModelItem_Trimmed(DcStr text);

/* The value as the log shows it, terminated; its length. */
uint32_t ModelItem_Text(const ModelItem *item, char *out, uint32_t cap);

#endif /* MODEL_ITEM_H */
