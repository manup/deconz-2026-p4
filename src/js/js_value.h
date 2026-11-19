/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JS_VALUE_H
#define JS_VALUE_H

/* The values of the DDF JavaScript and ECMA-262 5.1's conversions
   between them (clause 9), what the DDFs need of them: numbers are doubles, strings
   are byte strings in the run's arena, objects and arrays live there too. A host
   object (Item, Attr, R, an item R.item() named, ZclFrame) is a reference the host
   answers for (js_run.h); a native is a built-in function or object by its id.

   Every string a run makes is terminated, its length not counting the terminator. A
   conversion that needs memory takes it from the run's arena and answers DC_ERR_NO_SPACE
   when there is none. */

#include <stdint.h>
#include "arena.h"
#include "dc_status.h"

#define JS_NUMBER_TEXT_MAX 32           /* "-1.2345678901234567e-308" and its terminator */

typedef enum JsType
{
    JS_UNDEFINED = 0,
    JS_NULL,
    JS_BOOL,
    JS_NUMBER,
    JS_STRING,
    JS_OBJECT,
    JS_ARRAY,
    JS_HOST,                        /* `host` names which; an item's name is `text` */
    JS_NATIVE,                      /* `native` names which; a method also has its `self` */
    JS_ERROR,                       /* an Error made by `new TypeError(...)` and the like: `native`, `text` */
    JS_DATE                         /* `number`, milliseconds since 1970 in UTC */
} JsType;

typedef enum JsHostObject
{
    JS_HOST_NONE = 0,
    JS_HOST_ITEM,                   /* the global Item, the item the script is for */
    JS_HOST_ATTR,
    JS_HOST_R,
    JS_HOST_RITEM,                  /* R.item(name) */
    JS_HOST_ZCLFRAME,
    JS_HOST_PARAM,                  /* a command's Param, its parameters (docs/internals/ddf-commands.md) */
    JS_HOST_TARGET                  /* a command's Target, its targets' values for its send */
} JsHostObject;

struct JsObject;

typedef struct JsValue
{
    uint8_t type;                   /* JsType */
    uint8_t host;                   /* JsHostObject */
    uint16_t native;                /* js_run.c's table */
    double number;                  /* a number, a bool as 0 or 1, a date */
    const char *text;               /* a string, terminated */
    uint32_t length;
    struct JsObject *object;        /* an object or an array */
    const struct JsValue *self;     /* a method's object, in the run's arena */
} JsValue;

typedef struct JsProperty
{
    const char *key;
    uint32_t keyLength;
    JsValue value;
} JsProperty;

/* An object's properties in the order made, or an array's elements. */
typedef struct JsObject
{
    uint32_t count;
    uint32_t capacity;
    JsProperty *properties;         /* an object's */
    JsValue *elements;              /* an array's */
} JsObject;

typedef enum JsErrorKind
{
    JS_ERROR_NONE = 0,
    JS_ERROR_SYNTAX,
    JS_ERROR_REFERENCE,
    JS_ERROR_TYPE,
    JS_ERROR_RANGE,
    JS_ERROR_THROWN,                /* a throw of something other than one of the above */
    JS_ERROR_LIMIT                  /* the run's steps, its depth or its memory ran out */
} JsErrorKind;

typedef struct JsError
{
    JsErrorKind kind;
    const char *message;            /* a fixed text, or the message a script threw */
    uint32_t position;              /* in the source, where a syntax error is */
} JsError;

/* The names ECMA-262 gives the error kinds: "TypeError", ... */
const char *Js_ErrorName(JsErrorKind kind);

JsValue Js_Undefined(void);
JsValue Js_Number(double number);
JsValue Js_Bool(int isTrue);
JsValue Js_Null(void);
/* A string value of text, which must outlive the run. */
JsValue Js_StaticString(const char *text, uint32_t length);

int Js_IsNaN(double number);

/* 9.2, 9.3 (with 9.3.1 for strings), 9.5, 9.6. */
int Js_ToBoolean(const JsValue *value);
double Js_ToNumber(const JsValue *value);
int32_t Js_ToInt32(double number);
uint32_t Js_ToUint32(double number);
/* 9.8, and 9.8.1 for numbers; an object or array as its toString would give it. */
DcStatus Js_ToString(Arena *arena, const JsValue *value, JsValue *out);
/* 9.8.1 into out, terminated, its length; JS_NUMBER_TEXT_MAX octets hold any number,
   and fewer may hold none (0). */
uint32_t Js_NumberText(double number, char *out, uint32_t cap);

/* 11.9.3 and 11.9.6. */
DcStatus Js_LooseEquals(Arena *arena, const JsValue *a, const JsValue *b, int *isEqual);
int Js_StrictEquals(const JsValue *a, const JsValue *b);

/* A new string in arena: a copy of text, or two joined. */
DcStatus Js_NewString(Arena *arena, const char *text, uint32_t length, JsValue *out);
DcStatus Js_Concat(Arena *arena, const JsValue *a, const JsValue *b, JsValue *out);

/* Objects and arrays in arena: made empty, a property set or found, an element pushed or set. */
DcStatus Js_NewObject(Arena *arena, JsType type, JsValue *out);
DcStatus Js_SetProperty(Arena *arena, JsObject *object, const char *key, uint32_t keyLength, const JsValue *value);
const JsValue *Js_Property(const JsObject *object, const char *key, uint32_t keyLength);
DcStatus Js_Push(Arena *arena, JsObject *array, const JsValue *value);
DcStatus Js_SetElement(Arena *arena, JsObject *array, uint32_t index, const JsValue *value);

#endif /* JS_VALUE_H */
