/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "js_value.h"
#include "dc_mem.h"
#include "pl.h"

#define JS_NUMBER_TEXT_MAX 32           /* "-1.2345678901234567e-308" and its terminator */
#define JS_TWO_32 4294967296.0
#define JS_TWO_31 2147483648.0
#define JS_FIRST_CAPACITY 4

static const char *const s_errorNames[] = { "Error", "SyntaxError", "ReferenceError", "TypeError", "RangeError",
                                            "Error", "RangeError" };

const char *Js_ErrorName(JsErrorKind kind)
{
    if ((uint32_t)kind >= sizeof(s_errorNames) / sizeof(s_errorNames[0]))
        return "Error";

    return s_errorNames[kind];
}

JsValue Js_Undefined(void)
{
    JsValue value;

    Dc_memset(&value, 0, sizeof(value));
    value.type = JS_UNDEFINED;
    return value;
}

JsValue Js_Number(double number)
{
    JsValue value = Js_Undefined();

    value.type = JS_NUMBER;
    value.number = number;
    return value;
}

JsValue Js_Bool(int isTrue)
{
    JsValue value = Js_Undefined();

    value.type = JS_BOOL;
    value.number = isTrue != 0;
    return value;
}

JsValue Js_Null(void)
{
    JsValue value = Js_Undefined();

    value.type = JS_NULL;
    return value;
}

JsValue Js_StaticString(const char *text, uint32_t length)
{
    JsValue value = Js_Undefined();

    value.type = JS_STRING;
    value.text = text;
    value.length = length;
    return value;
}

int Js_IsNaN(double number)
{
    return number != number;
}

static double jsNaN(void)
{
    double zero = 0;

    return zero / zero;
}

static int jsIsInfinite(double number)
{
    return number == Pl_Infinity() || number == -Pl_Infinity();
}

int Js_ToBoolean(const JsValue *value)
{
    switch (value->type)
    {
    case JS_UNDEFINED:
    case JS_NULL:
        return 0;

    case JS_BOOL:
        return value->number != 0;

    case JS_NUMBER:
        return value->number != 0 && !Js_IsNaN(value->number);

    case JS_STRING:
        return value->length != 0;

    default:
        return 1;
    }
}

/* 7.2 and 7.3's white space and line terminators, the ASCII ones and U+00A0. */
static uint32_t jsSpaceAt(const char *text, uint32_t at, uint32_t length)
{
    char c = text[at];

    if (c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' || c == '\r')
        return 1;

    if (at + 1 < length && (uint8_t)c == 0xc2 && (uint8_t)text[at + 1] == 0xa0)
        return 2;

    return 0;
}

static int jsMatches(const char *text, uint32_t length, const char *word)
{
    uint32_t wordLength = Dc_strnlen(word, 16);

    return length == wordLength && Dc_memcmp(text, word, length) == 0;
}

static double jsHexText(const char *text, uint32_t length)
{
    double value = 0;
    uint32_t i;
    char c;

    if (length == 0)
        return jsNaN();

    for (i = 0; i < length; i++)
    {
        c = text[i];

        if (c >= '0' && c <= '9')
            value = value * 16 + (c - '0');
        else if (c >= 'a' && c <= 'f')
            value = value * 16 + (c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            value = value * 16 + (c - 'A' + 10);
        else
            return jsNaN();
    }

    return value;
}

/* 9.3.1: a string as a number, NaN when it is none. */
static double jsStringToNumber(const char *text, uint32_t length)
{
    uint32_t start = 0;
    uint32_t end = length;
    uint32_t width;
    uint32_t used = 0;
    double value = 0;

    while (start < end)
    {
        width = jsSpaceAt(text, start, end);

        if (width == 0)
            break;

        start += width;
    }

    while (end > start && jsSpaceAt(text, end - 1, end))
        end--;

    while (end > start + 1 && (uint8_t)text[end - 2] == 0xc2 && (uint8_t)text[end - 1] == 0xa0)
        end -= 2;

    if (start == end)
        return 0;

    if (end - start > 2 && text[start] == '0' && (text[start + 1] == 'x' || text[start + 1] == 'X'))
        return jsHexText(text + start + 2, end - start - 2);

    if (jsMatches(text + start, end - start, "Infinity") || jsMatches(text + start, end - start, "+Infinity"))
        return Pl_Infinity();

    if (jsMatches(text + start, end - start, "-Infinity"))
        return -Pl_Infinity();

    if (Pl_ParseDecimal(text + start, end - start, &value, &used) != DC_OK || used != end - start)
        return jsNaN();

    return value;
}

/* ToNumber of an array, through its toString: [] is 0, [x] is x's, more is NaN (a comma). */
static double jsArrayToNumber(const JsObject *array)
{
    const JsValue *only;

    if (array->count == 0)
        return 0;

    if (array->count > 1)
        return jsNaN();

    only = &array->elements[0];

    if (only->type == JS_UNDEFINED || only->type == JS_NULL)
        return 0;

    if (only->type == JS_BOOL)
        return jsNaN();

    return Js_ToNumber(only);
}

double Js_ToNumber(const JsValue *value)
{
    switch (value->type)
    {
    case JS_NULL:
        return 0;

    case JS_BOOL:
    case JS_NUMBER:
    case JS_DATE:
        return value->number;

    case JS_STRING:
        return jsStringToNumber(value->text, value->length);

    case JS_ARRAY:
        return jsArrayToNumber(value->object);

    default:
        return jsNaN();
    }
}

/* 9.5 and 9.6: the integer, then modulo 2^32. */
static double jsModulo32(double number)
{
    double integer;

    if (Js_IsNaN(number) || jsIsInfinite(number))
        return 0;

    integer = Pl_Floor(number);

    if (number < 0)
        integer = -Pl_Floor(-number);

    integer = Pl_Fmod(integer, JS_TWO_32);

    if (integer < 0)
        integer += JS_TWO_32;

    return integer;
}

int32_t Js_ToInt32(double number)
{
    double value = jsModulo32(number);

    if (value >= JS_TWO_31)
        value -= JS_TWO_32;

    return (int32_t)value;
}

uint32_t Js_ToUint32(double number)
{
    return (uint32_t)jsModulo32(number);
}

static uint32_t jsPut(char *out, uint32_t cap, uint32_t at, char c)
{
    if (at + 1 < cap)
        out[at] = c;

    return at + 1;
}

static uint32_t jsPutText(char *out, uint32_t cap, uint32_t at, const char *text)
{
    uint32_t i;

    for (i = 0; text[i] != '\0'; i++)
        at = jsPut(out, cap, at, text[i]);

    return at;
}

static uint32_t jsPutInteger(char *out, uint32_t cap, uint32_t at, uint32_t value)
{
    char digits[12];
    uint32_t count = 0;

    do
    {
        digits[count] = (char)('0' + value % 10);
        count++;
        value /= 10;
    }
    while (value != 0);

    while (count > 0)
    {
        count--;
        at = jsPut(out, cap, at, digits[count]);
    }

    return at;
}

/* 9.8.1 for a positive finite number, from its shortest digits d1..dk and n. */
static uint32_t jsPutPositive(char *out, uint32_t cap, uint32_t at, const char *digits, uint32_t k, int32_t n)
{
    uint32_t i;
    int32_t e;

    if ((int32_t)k <= n && n <= 21)
    {
        for (i = 0; i < k; i++)
            at = jsPut(out, cap, at, digits[i]);

        for (i = k; (int32_t)i < n; i++)
            at = jsPut(out, cap, at, '0');
    }
    else if (0 < n && n <= 21)
    {
        for (i = 0; i < k; i++)
        {
            if ((int32_t)i == n)
                at = jsPut(out, cap, at, '.');

            at = jsPut(out, cap, at, digits[i]);
        }
    }
    else if (-6 < n && n <= 0)
    {
        at = jsPutText(out, cap, at, "0.");

        for (e = n; e < 0; e++)
            at = jsPut(out, cap, at, '0');

        for (i = 0; i < k; i++)
            at = jsPut(out, cap, at, digits[i]);
    }
    else
    {
        at = jsPut(out, cap, at, digits[0]);

        if (k > 1)
            at = jsPut(out, cap, at, '.');

        for (i = 1; i < k; i++)
            at = jsPut(out, cap, at, digits[i]);

        e = n - 1;
        at = jsPut(out, cap, at, 'e');

        if (e < 0)
        {
            at = jsPut(out, cap, at, '-');
            e = -e;
        }
        else
        {
            at = jsPut(out, cap, at, '+');
        }

        at = jsPutInteger(out, cap, at, (uint32_t)e);
    }

    return at;
}

uint32_t Js_NumberText(double number, char *out, uint32_t cap)
{
    char digits[24];
    uint32_t at = 0;
    uint32_t k = 0;
    int32_t n = 0;

    if (Js_IsNaN(number))
        at = jsPutText(out, cap, at, "NaN");
    else if (number == 0)
        at = jsPut(out, cap, at, '0');
    else if (number == Pl_Infinity())
        at = jsPutText(out, cap, at, "Infinity");
    else if (number == -Pl_Infinity())
        at = jsPutText(out, cap, at, "-Infinity");
    else
    {
        if (number < 0)
        {
            at = jsPut(out, cap, at, '-');
            number = -number;
        }

        if (Pl_ShortestDigits(number, digits, sizeof(digits), &k, &n) == DC_OK)
            at = jsPutPositive(out, cap, at, digits, k, n);
    }

    if (at >= cap)
        at = cap - 1;

    out[at] = '\0';
    return at;
}

DcStatus Js_NewString(Arena *arena, const char *text, uint32_t length, JsValue *out)
{
    char *copy = (char *)Arena_Alloc(arena, length + 1, 1);

    if (!copy)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(copy, text, length);
    copy[length] = '\0';
    *out = Js_StaticString(copy, length);
    return DC_OK;
}

DcStatus Js_Concat(Arena *arena, const JsValue *a, const JsValue *b, JsValue *out)
{
    char *copy = (char *)Arena_Alloc(arena, a->length + b->length + 1, 1);

    if (!copy)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(copy, a->text, a->length);
    Dc_memcpy(copy + a->length, b->text, b->length);
    copy[a->length + b->length] = '\0';
    *out = Js_StaticString(copy, a->length + b->length);
    return DC_OK;
}

/* 15.4.4.5 with ",": undefined and null as nothing. */
static DcStatus jsJoinArray(Arena *arena, const JsObject *array, JsValue *out)
{
    static const char comma[] = ",";
    JsValue text = Js_StaticString("", 0);
    JsValue separator = Js_StaticString(comma, 1);
    JsValue element;
    DcStatus status = DC_OK;
    uint32_t i;

    for (i = 0; i < array->count && status == DC_OK; i++)
    {
        if (i != 0)
            status = Js_Concat(arena, &text, &separator, &text);

        if (status != DC_OK || array->elements[i].type == JS_UNDEFINED || array->elements[i].type == JS_NULL)
            continue;

        status = Js_ToString(arena, &array->elements[i], &element);

        if (status == DC_OK)
            status = Js_Concat(arena, &text, &element, &text);
    }

    *out = text;
    return status;
}

DcStatus Js_ToString(Arena *arena, const JsValue *value, JsValue *out)
{
    static const char object[] = "[object Object]";
    char number[JS_NUMBER_TEXT_MAX];
    JsValue name;
    JsValue message;
    uint32_t length;

    switch (value->type)
    {
    case JS_UNDEFINED:
        *out = Js_StaticString("undefined", 9);
        return DC_OK;

    case JS_NULL:
        *out = Js_StaticString("null", 4);
        return DC_OK;

    case JS_BOOL:
        if (value->number != 0)
            *out = Js_StaticString("true", 4);
        else
            *out = Js_StaticString("false", 5);

        return DC_OK;

    case JS_NUMBER:
        length = Js_NumberText(value->number, number, sizeof(number));
        return Js_NewString(arena, number, length, out);

    case JS_STRING:
        *out = *value;
        return DC_OK;

    case JS_ARRAY:
        return jsJoinArray(arena, value->object, out);

    case JS_ERROR:
        name = Js_StaticString(Js_ErrorName((JsErrorKind)value->native),
                               Dc_strnlen(Js_ErrorName((JsErrorKind)value->native), 32));

        if (value->length == 0)
        {
            *out = name;
            return DC_OK;
        }

        message = Js_StaticString(": ", 2);

        if (Js_Concat(arena, &name, &message, &name) != DC_OK)
            return DC_ERR_NO_SPACE;

        message = Js_StaticString(value->text, value->length);
        return Js_Concat(arena, &name, &message, out);

    default:
        *out = Js_StaticString(object, sizeof(object) - 1);
        return DC_OK;
    }
}

static int jsIsPrimitive(const JsValue *value)
{
    return value->type == JS_UNDEFINED || value->type == JS_NULL || value->type == JS_BOOL ||
           value->type == JS_NUMBER || value->type == JS_STRING;
}

static int jsSameString(const JsValue *a, const JsValue *b)
{
    return a->length == b->length && Dc_memcmp(a->text, b->text, a->length) == 0;
}

int Js_StrictEquals(const JsValue *a, const JsValue *b)
{
    if (a->type != b->type)
        return 0;

    switch (a->type)
    {
    case JS_UNDEFINED:
    case JS_NULL:
        return 1;

    case JS_BOOL:
    case JS_NUMBER:
        return a->number == b->number;

    case JS_STRING:
        return jsSameString(a, b);

    case JS_OBJECT:
    case JS_ARRAY:
        return a->object == b->object;

    case JS_HOST:
        /* each R.item() is an object of its own, as legacy's new RItem is: its name copied is its identity */
        return a->host == b->host && a->text == b->text;

    default:
        return a->native == b->native && a->self == b->self && a->text == b->text;
    }
}

/* 11.9.3, step by step: the same type compares strictly; null and undefined match each
   other only; a bool becomes its number; a number against a string compares numbers;
   an object against a number or a string compares its primitive. */
DcStatus Js_LooseEquals(Arena *arena, const JsValue *a, const JsValue *b, int *isEqual)
{
    JsValue primitive;

    if (a->type == b->type)
    {
        *isEqual = Js_StrictEquals(a, b);
        return DC_OK;
    }

    if ((a->type == JS_UNDEFINED || a->type == JS_NULL) && (b->type == JS_UNDEFINED || b->type == JS_NULL))
    {
        *isEqual = 1;
        return DC_OK;
    }

    if ((a->type == JS_NUMBER && b->type == JS_STRING) || (a->type == JS_STRING && b->type == JS_NUMBER))
    {
        *isEqual = Js_ToNumber(a) == Js_ToNumber(b);
        return DC_OK;
    }

    if (a->type == JS_BOOL)
    {
        primitive = Js_Number(a->number);
        return Js_LooseEquals(arena, &primitive, b, isEqual);
    }

    if (b->type == JS_BOOL)
    {
        primitive = Js_Number(b->number);
        return Js_LooseEquals(arena, a, &primitive, isEqual);
    }

    if ((a->type == JS_NUMBER || a->type == JS_STRING) && !jsIsPrimitive(b))
    {
        /* ToPrimitive with no hint: a date's is its string too, but no DDF compares one */
        if (Js_ToString(arena, b, &primitive) != DC_OK)
            return DC_ERR_NO_SPACE;

        return Js_LooseEquals(arena, a, &primitive, isEqual);
    }

    if ((b->type == JS_NUMBER || b->type == JS_STRING) && !jsIsPrimitive(a))
        return Js_LooseEquals(arena, b, a, isEqual);

    *isEqual = 0;
    return DC_OK;
}

DcStatus Js_NewObject(Arena *arena, JsType type, JsValue *out)
{
    JsObject *object = (JsObject *)Arena_Alloc(arena, (uint32_t)sizeof(JsObject), ARENA_ALIGN_MAX);

    if (!object)
        return DC_ERR_NO_SPACE;

    Dc_memset(object, 0, sizeof(*object));
    *out = Js_Undefined();
    out->type = (uint8_t)type;
    out->object = object;
    return DC_OK;
}

const JsValue *Js_Property(const JsObject *object, const char *key, uint32_t keyLength)
{
    uint32_t i;

    for (i = 0; i < object->count; i++)
    {
        if (object->properties[i].keyLength == keyLength && Dc_memcmp(object->properties[i].key, key, keyLength) == 0)
            return &object->properties[i].value;
    }

    return 0;
}

/* Room for one more, the old copied over: a bump arena frees nothing, so it doubles. */
static DcStatus jsGrow(Arena *arena, JsObject *object, uint32_t size, void **items)
{
    uint32_t capacity = object->capacity * 2;
    void *grown;

    if (object->count < object->capacity)
        return DC_OK;

    if (capacity == 0)
        capacity = JS_FIRST_CAPACITY;

    grown = Arena_Alloc(arena, capacity * size, ARENA_ALIGN_MAX);

    if (!grown)
        return DC_ERR_NO_SPACE;

    if (object->count != 0)
        Dc_memcpy(grown, *items, object->count * size);

    *items = grown;
    object->capacity = capacity;
    return DC_OK;
}

DcStatus Js_SetProperty(Arena *arena, JsObject *object, const char *key, uint32_t keyLength, const JsValue *value)
{
    JsProperty *property;
    uint32_t i;

    for (i = 0; i < object->count; i++)
    {
        property = &object->properties[i];

        if (property->keyLength == keyLength && Dc_memcmp(property->key, key, keyLength) == 0)
        {
            property->value = *value;
            return DC_OK;
        }
    }

    if (jsGrow(arena, object, (uint32_t)sizeof(JsProperty), (void **)&object->properties) != DC_OK)
        return DC_ERR_NO_SPACE;

    property = &object->properties[object->count];
    property->key = key;
    property->keyLength = keyLength;
    property->value = *value;
    object->count++;
    return DC_OK;
}

DcStatus Js_Push(Arena *arena, JsObject *array, const JsValue *value)
{
    if (jsGrow(arena, array, (uint32_t)sizeof(JsValue), (void **)&array->elements) != DC_OK)
        return DC_ERR_NO_SPACE;

    array->elements[array->count] = *value;
    array->count++;
    return DC_OK;
}

DcStatus Js_SetElement(Arena *arena, JsObject *array, uint32_t index, const JsValue *value)
{
    JsValue hole = Js_Undefined();

    while (array->count <= index)
    {
        if (Js_Push(arena, array, &hole) != DC_OK)
            return DC_ERR_NO_SPACE;
    }

    array->elements[index] = *value;
    return DC_OK;
}
