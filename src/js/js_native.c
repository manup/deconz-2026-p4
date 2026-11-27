/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "js_native.h"
#include "dc_mem.h"
#include "pl.h"
#include "u_sstream_ex.h"

#define JS_KEY_MAX 64                   /* a property or member name looked up */
#define JS_TEXT_MAX 32                  /* a number as text */
#define JS_PADSTART_MAX 32              /* legacy's Utils.padStart caps the length at 32 */
#define JS_MS_PER_DAY 86400000.0
#define JS_RADIX_FRACTION_DIGITS 20

/* The built-ins: objects and functions by id; a method's object rides in JsValue.self. */
typedef enum JsNativeId
{
    JS_N_NONE = 0,
    JS_N_MATH, JS_N_MATH_ROUND, JS_N_MATH_MAX, JS_N_MATH_MIN, JS_N_MATH_POW, JS_N_MATH_LOG10, JS_N_MATH_FLOOR,
    JS_N_MATH_CEIL, JS_N_MATH_ABS, JS_N_MATH_ATAN, JS_N_MATH_SQRT,
    JS_N_STRING, JS_N_STRING_FROMCHARCODE, JS_N_NUMBER, JS_N_PARSEINT, JS_N_ISNAN, JS_N_JSON, JS_N_JSON_STRINGIFY,
    JS_N_DATE, JS_N_ERROR, JS_N_TYPEERROR, JS_N_RANGEERROR, JS_N_UTILS, JS_N_UTILS_PADSTART, JS_N_UTILS_LOG10,
    JS_N_TOSTRING, JS_N_SLICE, JS_N_PADSTART, JS_N_INDEXOF, JS_N_TOUPPERCASE, JS_N_SPLIT, JS_N_JOIN, JS_N_PUSH,
    JS_N_GETTIME, JS_N_R_ITEM, JS_N_R_HASCLUSTER, JS_N_FRAME_AT, JS_N_FRAME_LENGTH, JS_N_FRAME_VALUE
} JsNativeId;

typedef struct JsNamed
{
    const char *name;
    uint16_t id;
} JsNamed;

static const JsNamed s_globals[] = {
    { "Math", JS_N_MATH }, { "String", JS_N_STRING }, { "Number", JS_N_NUMBER }, { "parseInt", JS_N_PARSEINT },
    { "isNaN", JS_N_ISNAN }, { "JSON", JS_N_JSON }, { "Date", JS_N_DATE }, { "Error", JS_N_ERROR },
    { "TypeError", JS_N_TYPEERROR }, { "RangeError", JS_N_RANGEERROR }, { "Utils", JS_N_UTILS }
};

static const JsNamed s_math[] = {
    { "round", JS_N_MATH_ROUND }, { "max", JS_N_MATH_MAX }, { "min", JS_N_MATH_MIN }, { "pow", JS_N_MATH_POW },
    { "log10", JS_N_MATH_LOG10 }, { "floor", JS_N_MATH_FLOOR }, { "ceil", JS_N_MATH_CEIL }, { "abs", JS_N_MATH_ABS },
    { "atan", JS_N_MATH_ATAN }, { "sqrt", JS_N_MATH_SQRT }
};

static const JsNamed s_stringMethods[] = {
    { "toString", JS_N_TOSTRING }, { "slice", JS_N_SLICE }, { "padStart", JS_N_PADSTART }, { "indexOf", JS_N_INDEXOF },
    { "toUpperCase", JS_N_TOUPPERCASE }, { "split", JS_N_SPLIT }
};

static const JsNamed s_arrayMethods[] = {
    { "toString", JS_N_TOSTRING }, { "join", JS_N_JOIN }, { "push", JS_N_PUSH }, { "indexOf", JS_N_INDEXOF }
};

DcStatus JsRun_Raise(JsRun *run, JsErrorKind kind, const char *message)
{
    if (run->error->kind == JS_ERROR_NONE)
    {
        run->error->kind = kind;
        run->error->message = message;
    }

    return DC_ERR_INVALID;
}

DcStatus JsRun_NoSpace(JsRun *run)
{
    JsRun_Raise(run, JS_ERROR_LIMIT, "the run's memory ran out");
    return DC_ERR_NO_SPACE;
}

static int jsIs(const char *text, uint32_t length, const char *name)
{
    uint32_t nameLength = Dc_strnlen(name, JS_KEY_MAX);

    return length == nameLength && Dc_memcmp(text, name, length) == 0;
}

static uint16_t jsFind(const JsNamed *table, uint32_t count, const char *text, uint32_t length)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (jsIs(text, length, table[i].name))
            return table[i].id;
    }

    return JS_N_NONE;
}

static JsValue jsNative(uint16_t id)
{
    JsValue value = Js_Undefined();

    value.type = JS_NATIVE;
    value.native = id;
    return value;
}

static JsValue jsHost(JsHostObject host)
{
    JsValue value = Js_Undefined();

    value.type = JS_HOST;
    value.host = (uint8_t)host;
    return value;
}

/* A method of self, which is copied into the arena to ride along. */
static DcStatus jsMethod(JsRun *run, uint16_t id, const JsValue *self, JsValue *out)
{
    JsValue *copy = (JsValue *)Arena_Alloc(run->arena, (uint32_t)sizeof(JsValue), ARENA_ALIGN_MAX);

    if (!copy)
        return JsRun_NoSpace(run);

    *copy = *self;
    *out = jsNative(id);
    out->self = copy;
    return DC_OK;
}

DcStatus JsNative_Global(JsRun *run, const char *name, uint32_t length, JsValue *out)
{
    const JsHost *host = run->host;
    uint16_t id = jsFind(s_globals, sizeof(s_globals) / sizeof(s_globals[0]), name, length);

    if (id != JS_N_NONE)
        *out = jsNative(id);
    else if (jsIs(name, length, "undefined"))
        *out = Js_Undefined();
    else if (jsIs(name, length, "NaN"))
        *out = Js_Number(Js_NaN());
    else if (jsIs(name, length, "Infinity"))
        *out = Js_Number(Pl_Infinity());
    else if (jsIs(name, length, "SrcEp"))
        *out = Js_Number(host->srcEp);
    else if (jsIs(name, length, "ClusterId"))
        *out = Js_Number(host->clusterId);
    else if (jsIs(name, length, "R"))
        *out = jsHost(JS_HOST_R);
    else if (host->hasItem && jsIs(name, length, "Item"))
        *out = jsHost(JS_HOST_ITEM);
    else if (host->hasAttr && jsIs(name, length, "Attr"))
        *out = jsHost(JS_HOST_ATTR);
    else if (host->hasFrame && jsIs(name, length, "ZclFrame"))
        *out = jsHost(JS_HOST_ZCLFRAME);
    else if (host->hasParam && jsIs(name, length, "Param"))
        *out = jsHost(JS_HOST_PARAM);
    else
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

/* The key as text: a string's own, anything else ToString. */
static DcStatus jsKeyText(JsRun *run, const JsValue *key, JsValue *text)
{
    if (Js_ToString(run->arena, key, text) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* An array index the key names, 15.4: 1 with it, 0 when it names none. */
static int jsIndexOf(const JsValue *key, uint32_t *index)
{
    double number;
    uint32_t i;

    if (key->type == JS_NUMBER)
    {
        number = key->number;

        if (number < 0 || number >= 4294967295.0 || number != Pl_Floor(number))
            return 0;

        *index = (uint32_t)number;
        return 1;
    }

    if (key->type != JS_STRING || key->length == 0 || (key->length > 1 && key->text[0] == '0'))
        return 0;

    *index = 0;

    for (i = 0; i < key->length; i++)
    {
        if (key->text[i] < '0' || key->text[i] > '9' || i == 10)
            return 0;

        *index = *index * 10 + (uint32_t)(key->text[i] - '0');
    }

    return 1;
}

static DcStatus jsHostMember(JsRun *run, const JsValue *base, const JsValue *name, JsValue *out)
{
    const JsHost *host = run->host;
    DcStatus status = DC_ERR_NOT_FOUND;
    JsValue array;
    JsValue element;
    uint32_t i;

    *out = Js_Undefined();

    switch (base->host)
    {
    case JS_HOST_ITEM:
    case JS_HOST_RITEM:
        if (!jsIs(name->text, name->length, "val"))
            break;

        /* legacy's DJS_GetItemVal: no item is a ReferenceError, a type it does not give a TypeError */
        if (host->itemGet && base->host == JS_HOST_ITEM)
            status = host->itemGet(host->context, run->arena, 0, out);
        else if (host->itemGet)
            status = host->itemGet(host->context, run->arena, base->text, out);

        if (status == DC_ERR_NOT_FOUND)
            return JsRun_Raise(run, JS_ERROR_REFERENCE, "item not defined");

        if (status == DC_ERR_NO_SPACE)
            return JsRun_NoSpace(run);

        if (status != DC_OK)
            return JsRun_Raise(run, JS_ERROR_TYPE, "unsupported ApiDataType");

        return DC_OK;

    case JS_HOST_ATTR:
        if (host->attrGet)
            status = host->attrGet(host->context, run->arena, name->text, out);

        break;

    case JS_HOST_PARAM:
        if (host->paramGet)
            status = host->paramGet(host->context, run->arena, name->text, out);

        break;

    case JS_HOST_ZCLFRAME:
        if (jsIs(name->text, name->length, "at"))
            return jsMethod(run, JS_N_FRAME_AT, base, out);

        if (host->frameLength && jsIs(name->text, name->length, "length"))
            return jsMethod(run, JS_N_FRAME_LENGTH, base, out);

        if (host->frameValue && jsIs(name->text, name->length, "value"))
            return jsMethod(run, JS_N_FRAME_VALUE, base, out);

        if (host->frameGet)
            status = host->frameGet(host->context, name->text, out);

        break;

    case JS_HOST_R:
        if (jsIs(name->text, name->length, "item"))
            return jsMethod(run, JS_N_R_ITEM, base, out);

        if (jsIs(name->text, name->length, "hasCluster"))
            return jsMethod(run, JS_N_R_HASCLUSTER, base, out);

        if (!jsIs(name->text, name->length, "endpoints"))
            break;

        if (Js_NewObject(run->arena, JS_ARRAY, &array) != DC_OK)
            return JsRun_NoSpace(run);

        for (i = 0; i < host->endpointCount && i < JS_ENDPOINTS_MAX; i++)
        {
            element = Js_Number(host->endpoints[i]);

            if (Js_Push(run->arena, array.object, &element) != DC_OK)
                return JsRun_NoSpace(run);
        }

        *out = array;
        return DC_OK;

    default:
        break;
    }

    if (status == DC_ERR_NOT_FOUND)
    {
        *out = Js_Undefined();
        return DC_OK;
    }

    if (status == DC_ERR_NO_SPACE)
        return JsRun_NoSpace(run);

    if (status != DC_OK)
        return JsRun_Raise(run, JS_ERROR_TYPE, "the host could not answer");

    return DC_OK;
}

static DcStatus jsNativeMember(const JsValue *base, const JsValue *name, JsValue *out)
{
    uint16_t id = JS_N_NONE;

    *out = Js_Undefined();

    if (base->native == JS_N_MATH)
    {
        if (jsIs(name->text, name->length, "PI"))
        {
            *out = Js_Number(3.141592653589793);
            return DC_OK;
        }

        id = jsFind(s_math, sizeof(s_math) / sizeof(s_math[0]), name->text, name->length);
    }
    else if (base->native == JS_N_STRING && jsIs(name->text, name->length, "fromCharCode"))
    {
        id = JS_N_STRING_FROMCHARCODE;
    }
    else if (base->native == JS_N_JSON && jsIs(name->text, name->length, "stringify"))
    {
        id = JS_N_JSON_STRINGIFY;
    }
    else if (base->native == JS_N_UTILS && jsIs(name->text, name->length, "padStart"))
    {
        id = JS_N_UTILS_PADSTART;
    }
    else if (base->native == JS_N_UTILS && jsIs(name->text, name->length, "log10"))
    {
        id = JS_N_UTILS_LOG10;
    }

    if (id != JS_N_NONE)
        *out = jsNative(id);

    return DC_OK;
}

DcStatus JsNative_Get(JsRun *run, const JsValue *base, const JsValue *key, JsValue *out)
{
    const JsValue *found;
    JsValue name;
    uint32_t index;
    uint16_t id;

    *out = Js_Undefined();

    if (base->type == JS_UNDEFINED || base->type == JS_NULL)
        return JsRun_Raise(run, JS_ERROR_TYPE, "a property of undefined or null");

    if (jsKeyText(run, key, &name) != DC_OK)
        return DC_ERR_NO_SPACE;

    switch (base->type)
    {
    case JS_STRING:
        if (jsIs(name.text, name.length, "length"))
        {
            *out = Js_Number(base->length);
            return DC_OK;
        }

        if (jsIndexOf(&name, &index))
        {
            if (index < base->length)
                return Js_NewString(run->arena, base->text + index, 1, out);

            return DC_OK;
        }

        id = jsFind(s_stringMethods, sizeof(s_stringMethods) / sizeof(s_stringMethods[0]), name.text, name.length);

        if (id != JS_N_NONE)
            return jsMethod(run, id, base, out);

        return DC_OK;

    case JS_ARRAY:
        if (jsIs(name.text, name.length, "length"))
        {
            *out = Js_Number(base->object->count);
            return DC_OK;
        }

        if (jsIndexOf(&name, &index))
        {
            if (index < base->object->count)
                *out = base->object->elements[index];

            return DC_OK;
        }

        id = jsFind(s_arrayMethods, sizeof(s_arrayMethods) / sizeof(s_arrayMethods[0]), name.text, name.length);

        if (id != JS_N_NONE)
            return jsMethod(run, id, base, out);

        return DC_OK;

    case JS_OBJECT:
        found = Js_Property(base->object, name.text, name.length);

        if (found)
            *out = *found;
        else if (jsIs(name.text, name.length, "toString"))
            return jsMethod(run, JS_N_TOSTRING, base, out);

        return DC_OK;

    case JS_NUMBER:
    case JS_BOOL:
        if (jsIs(name.text, name.length, "toString"))
            return jsMethod(run, JS_N_TOSTRING, base, out);

        return DC_OK;

    case JS_DATE:
        if (jsIs(name.text, name.length, "getTime"))
            return jsMethod(run, JS_N_GETTIME, base, out);

        return DC_OK;

    case JS_ERROR:
        if (jsIs(name.text, name.length, "message"))
            *out = Js_StaticString(base->text, base->length);
        else if (jsIs(name.text, name.length, "name"))
            *out = Js_StaticString(Js_ErrorName((JsErrorKind)base->native),
                                   Dc_strnlen(Js_ErrorName((JsErrorKind)base->native), JS_KEY_MAX));

        return DC_OK;

    case JS_HOST:
        return jsHostMember(run, base, &name, out);

    case JS_NATIVE:
        return jsNativeMember(base, &name, out);

    default:
        return DC_OK;
    }
}

DcStatus JsNative_Set(JsRun *run, const JsValue *base, const JsValue *key, const JsValue *value)
{
    const JsHost *host = run->host;
    const char *itemName = 0;
    JsValue name;
    uint32_t index;
    DcStatus status;

    if (base->type == JS_UNDEFINED || base->type == JS_NULL)
        return JsRun_Raise(run, JS_ERROR_TYPE, "a property set on undefined or null");

    if (jsKeyText(run, key, &name) != DC_OK)
        return DC_ERR_NO_SPACE;

    if (base->type == JS_OBJECT)
    {
        if (Js_SetProperty(run->arena, base->object, name.text, name.length, value) != DC_OK)
            return JsRun_NoSpace(run);

        return DC_OK;
    }

    if (base->type == JS_ARRAY && jsIndexOf(&name, &index))
    {
        if (Js_SetElement(run->arena, base->object, index, value) != DC_OK)
            return JsRun_NoSpace(run);

        return DC_OK;
    }

    /* a function script's Attr takes its members */
    if (base->type == JS_HOST && base->host == JS_HOST_ATTR && host->attrSet)
    {
        status = host->attrSet(host->context, run->arena, name.text, value);

        if (status == DC_ERR_NO_SPACE)
            return JsRun_NoSpace(run);

        return DC_OK;
    }

    /* an item's val has a setter; Attr.val and everything else none, which non-strict code ignores */
    if (base->type != JS_HOST || !jsIs(name.text, name.length, "val") ||
        (base->host != JS_HOST_ITEM && base->host != JS_HOST_RITEM))
        return DC_OK;

    /* legacy's DJS_SetItemVal: a bool, a number or a string, and an item to take it */
    if (value->type != JS_BOOL && value->type != JS_NUMBER && value->type != JS_STRING)
        return JsRun_Raise(run, JS_ERROR_TYPE, "failed to set Item.val");

    if (!host->itemSet)
        return JsRun_Raise(run, JS_ERROR_REFERENCE, "item not defined");

    if (base->host == JS_HOST_RITEM)
        itemName = base->text;

    status = host->itemSet(host->context, itemName, value);

    if (status == DC_ERR_NOT_FOUND)
        return JsRun_Raise(run, JS_ERROR_REFERENCE, "item not defined");

    if (status != DC_OK)
        return JsRun_Raise(run, JS_ERROR_TYPE, "failed to set Item.val");

    return DC_OK;
}

/* 15.8.2.15: the nearest integer, a half up; -0 stays, and a negative above -0.5 is -0. */
static double jsRound(double x)
{
    double r;

    if (Js_IsNaN(x) || x == Pl_Infinity() || x == -Pl_Infinity() || x == 0)
        return x;

    r = Pl_Floor(x);

    if (x - r >= 0.5)
        r += 1;

    if (r == 0 && x < 0)
        return -0.0;

    return r;
}

static double jsArgNumber(const JsValue *args, uint32_t count, uint32_t i)
{
    if (i >= count)
        return Js_NaN();

    return Js_ToNumber(&args[i]);
}

/* 15.8.2.11 and 15.8.2.12: NaN wins, and no argument is the identity, -Infinity or Infinity. */
static double jsMaxMin(const JsValue *args, uint32_t count, int isMax)
{
    double result = -Pl_Infinity();
    double x;
    uint32_t i;

    if (!isMax)
        result = Pl_Infinity();

    for (i = 0; i < count; i++)
    {
        x = Js_ToNumber(&args[i]);

        if (Js_IsNaN(x))
            return x;

        if ((isMax && x > result) || (!isMax && x < result))
            result = x;
    }

    return result;
}

static DcStatus jsMath(uint16_t id, const JsValue *args, uint32_t count, JsValue *out)
{
    double x = jsArgNumber(args, count, 0);

    switch (id)
    {
    case JS_N_MATH_ROUND: *out = Js_Number(jsRound(x)); break;
    case JS_N_MATH_MAX: *out = Js_Number(jsMaxMin(args, count, 1)); break;
    case JS_N_MATH_MIN: *out = Js_Number(jsMaxMin(args, count, 0)); break;
    case JS_N_MATH_POW: *out = Js_Number(Pl_Pow(x, jsArgNumber(args, count, 1))); break;
    case JS_N_MATH_LOG10: *out = Js_Number(Pl_Log10(x)); break;
    case JS_N_UTILS_LOG10: *out = Js_Number(Pl_Log10(x)); break;
    case JS_N_MATH_FLOOR: *out = Js_Number(Pl_Floor(x)); break;
    case JS_N_MATH_CEIL: *out = Js_Number(Pl_Ceil(x)); break;
    case JS_N_MATH_ATAN: *out = Js_Number(Pl_Atan(x)); break;
    case JS_N_MATH_SQRT: *out = Js_Number(Pl_Sqrt(x)); break;
    default:
        if (x < 0)
            x = -x;

        *out = Js_Number(x);
        break;
    }

    return DC_OK;
}

/* 15.1.2.2 */
static DcStatus jsParseInt(JsRun *run, const JsValue *args, uint32_t count, JsValue *out)
{
    JsValue text;
    double value = 0;
    double sign = 1;
    int32_t radix = 0;
    uint32_t i = 0;
    uint32_t digits = 0;
    int digit;

    if (count == 0)
        text = Js_StaticString("undefined", 9);
    else if (Js_ToString(run->arena, &args[0], &text) != DC_OK)
        return JsRun_NoSpace(run);

    if (count > 1)
        radix = Js_ToInt32(Js_ToNumber(&args[1]));

    while (i < text.length && (text.text[i] == ' ' || text.text[i] == '\t' || text.text[i] == '\n' ||
                               text.text[i] == '\r' || text.text[i] == '\v' || text.text[i] == '\f'))
        i++;

    if (i < text.length && (text.text[i] == '+' || text.text[i] == '-'))
    {
        if (text.text[i] == '-')
            sign = -1;

        i++;
    }

    if ((radix == 0 || radix == 16) && i + 1 < text.length && text.text[i] == '0' &&
        (text.text[i + 1] == 'x' || text.text[i + 1] == 'X'))
    {
        radix = 16;
        i += 2;
    }

    if (radix == 0)
        radix = 10;

    if (radix < 2 || radix > 36)
    {
        *out = Js_Number(Js_NaN());
        return DC_OK;
    }

    for (; i < text.length; i++)
    {
        digit = U_digit_value(text.text[i], (unsigned)radix);

        if (digit < 0)
            break;

        value = value * radix + digit;
        digits++;
    }

    if (digits == 0)
        *out = Js_Number(Js_NaN());
    else
        *out = Js_Number(sign * value);

    return DC_OK;
}

/* Number.prototype.toString(radix), 15.7.4.2: base 10 as 9.8.1, any other its digits. */
static DcStatus jsNumberToString(JsRun *run, double number, int32_t radix, JsValue *out)
{
    static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    char text[128];
    char integerDigits[80];
    uint32_t count = 0;
    uint32_t at = 0;
    uint32_t i;
    double integer;
    double fraction;
    int isNegative = number < 0;

    if (radix == 10 || Js_IsNaN(number) || number == Pl_Infinity() || number == -Pl_Infinity())
    {
        at = Js_NumberText(number, text, sizeof(text));
        return Js_NewString(run->arena, text, at, out);
    }

    if (isNegative)
        number = -number;

    integer = Pl_Floor(number);
    fraction = number - integer;

    do
    {
        integerDigits[count] = digits[(uint32_t)Pl_Fmod(integer, radix)];
        count++;
        integer = Pl_Floor(integer / radix);
    }
    while (integer > 0 && count < sizeof(integerDigits));

    if (isNegative)
    {
        text[at] = '-';
        at++;
    }

    while (count > 0)
    {
        count--;
        text[at] = integerDigits[count];
        at++;
    }

    if (fraction > 0)
    {
        text[at] = '.';
        at++;

        for (i = 0; i < JS_RADIX_FRACTION_DIGITS && fraction > 0; i++)
        {
            fraction *= radix;
            text[at] = digits[(uint32_t)Pl_Floor(fraction)];
            at++;
            fraction -= Pl_Floor(fraction);
        }
    }

    return Js_NewString(run->arena, text, at, out);
}

static DcStatus jsToStringMethod(JsRun *run, const JsValue *self, const JsValue *args, uint32_t count, JsValue *out)
{
    int32_t radix = 10;

    if (self->type == JS_NUMBER && count > 0 && args[0].type != JS_UNDEFINED)
    {
        radix = Js_ToInt32(Js_ToNumber(&args[0]));

        if (radix < 2 || radix > 36)
            return JsRun_Raise(run, JS_ERROR_RANGE, "a radix out of 2 to 36");

        return jsNumberToString(run, self->number, radix, out);
    }

    if (Js_ToString(run->arena, self, out) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* 15.5.4.13's start and end, from the end when negative, within 0 and length. */
static uint32_t jsSliceBound(const JsValue *args, uint32_t count, uint32_t i, uint32_t length, uint32_t absent)
{
    double x;

    if (i >= count || args[i].type == JS_UNDEFINED)
        return absent;

    x = Js_ToNumber(&args[i]);

    if (Js_IsNaN(x))
        return 0;

    if (x < 0)
        x = Pl_Ceil(x) + length;
    else
        x = Pl_Floor(x);

    if (x < 0)
        return 0;

    if (x > length)
        return length;

    return (uint32_t)x;
}

static DcStatus jsSlice(JsRun *run, const JsValue *self, const JsValue *args, uint32_t count, JsValue *out)
{
    uint32_t start = jsSliceBound(args, count, 0, self->length, 0);
    uint32_t end = jsSliceBound(args, count, 1, self->length, self->length);

    if (end < start)
        end = start;

    if (Js_NewString(run->arena, self->text + start, end - start, out) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* duk_get_int: NaN 0, the rest truncated and clamped to an int32 */
static int32_t jsClampInt(double number)
{
    if (Js_IsNaN(number))
        return 0;

    if (number >= 2147483647.0)
        return INT32_MAX;

    if (number <= -2147483648.0)
        return INT32_MIN;

    return (int32_t)number;
}

/* legacy's Utils.padStart, which String.prototype.padStart calls (device_js_duktape.cpp).
   The polyfill hands it a fill always, so a fill that is given is a string or a TypeError,
   undefined too; fill 0 is none given, a space. */
static DcStatus jsPadStart(JsRun *run, const JsValue *text, const JsValue *length, const JsValue *fill, JsValue *out)
{
    const char *filler = " ";
    uint32_t fillLength = 1;
    int32_t maxLength;
    char *padded;
    uint32_t i;

    if (text->length == 0)
        return JsRun_Raise(run, JS_ERROR_TYPE, "Utils.padStart: str.length MUST be > 0");

    if (length->type != JS_NUMBER)
        return JsRun_Raise(run, JS_ERROR_TYPE, "Utils.padStart: maxLength MUST be a number");

    maxLength = jsClampInt(length->number);

    if (maxLength > JS_PADSTART_MAX)
        return JsRun_Raise(run, JS_ERROR_TYPE, "Utils.padStart: maxLength MUST be < 32");

    if (maxLength <= (int32_t)text->length)
    {
        *out = *text;
        return DC_OK;
    }

    if (fill)
    {
        if (fill->type != JS_STRING)
            return JsRun_Raise(run, JS_ERROR_TYPE, "Utils.padStart: fillString MUST be a string");

        filler = fill->text;
        fillLength = fill->length;

        if (fillLength == 0)
        {
            *out = *text;
            return DC_OK;
        }
    }

    padded = (char *)Arena_Alloc(run->arena, (uint32_t)maxLength + 1, 1);

    if (!padded)
        return JsRun_NoSpace(run);

    for (i = 0; i < (uint32_t)maxLength - text->length; i++)
        padded[i] = filler[i % fillLength];

    Dc_memcpy(padded + i, text->text, text->length);
    padded[maxLength] = '\0';
    *out = Js_StaticString(padded, (uint32_t)maxLength);
    return DC_OK;
}

static DcStatus jsIndexOfMethod(JsRun *run, const JsValue *self, const JsValue *args, uint32_t count, JsValue *out)
{
    JsValue search = Js_Undefined();
    JsValue text;
    uint32_t start = 0;
    uint32_t i;

    if (count > 0)
        search = args[0];

    if (self->type == JS_ARRAY)
    {
        for (i = 0; i < self->object->count; i++)
        {
            if (Js_StrictEquals(&self->object->elements[i], &search))
            {
                *out = Js_Number(i);
                return DC_OK;
            }
        }

        *out = Js_Number(-1);
        return DC_OK;
    }

    if (Js_ToString(run->arena, &search, &text) != DC_OK)
        return JsRun_NoSpace(run);

    if (count > 1)
        start = jsSliceBound(args, count, 1, self->length, 0);

    for (i = start; i + text.length <= self->length; i++)
    {
        if (Dc_memcmp(self->text + i, text.text, text.length) == 0)
        {
            *out = Js_Number(i);
            return DC_OK;
        }
    }

    *out = Js_Number(-1);
    return DC_OK;
}

static DcStatus jsUpperCase(JsRun *run, const JsValue *self, JsValue *out)
{
    char *text;
    uint32_t i;

    if (Js_NewString(run->arena, self->text, self->length, out) != DC_OK)
        return JsRun_NoSpace(run);

    text = (char *)out->text;

    for (i = 0; i < out->length; i++)
    {
        if (text[i] >= 'a' && text[i] <= 'z')
            text[i] = (char)(text[i] - 'a' + 'A');
    }

    return DC_OK;
}

static DcStatus jsPushPart(JsRun *run, JsObject *array, const char *text, uint32_t length)
{
    JsValue part;

    if (Js_NewString(run->arena, text, length, &part) != DC_OK || Js_Push(run->arena, array, &part) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* 15.5.4.14 with a string separator, or none. */
static DcStatus jsSplit(JsRun *run, const JsValue *self, const JsValue *args, uint32_t count, JsValue *out)
{
    JsValue separator;
    uint32_t start = 0;
    uint32_t i;

    if (Js_NewObject(run->arena, JS_ARRAY, out) != DC_OK)
        return JsRun_NoSpace(run);

    if (count == 0 || args[0].type == JS_UNDEFINED)
        return jsPushPart(run, out->object, self->text, self->length);

    if (Js_ToString(run->arena, &args[0], &separator) != DC_OK)
        return JsRun_NoSpace(run);

    if (separator.length == 0)
    {
        for (i = 0; i < self->length; i++)
        {
            if (jsPushPart(run, out->object, self->text + i, 1) != DC_OK)
                return DC_ERR_NO_SPACE;
        }

        return DC_OK;
    }

    for (i = 0; i + separator.length <= self->length; i++)
    {
        if (Dc_memcmp(self->text + i, separator.text, separator.length) != 0)
            continue;

        if (jsPushPart(run, out->object, self->text + start, i - start) != DC_OK)
            return DC_ERR_NO_SPACE;

        i += separator.length - 1;
        start = i + 1;
    }

    return jsPushPart(run, out->object, self->text + start, self->length - start);
}

static DcStatus jsJoin(JsRun *run, const JsValue *self, const JsValue *args, uint32_t count, JsValue *out)
{
    JsValue separator = Js_StaticString(",", 1);
    JsValue text = Js_StaticString("", 0);
    JsValue element;
    uint32_t i;

    if (count > 0 && args[0].type != JS_UNDEFINED && Js_ToString(run->arena, &args[0], &separator) != DC_OK)
        return JsRun_NoSpace(run);

    for (i = 0; i < self->object->count; i++)
    {
        if (i != 0 && Js_Concat(run->arena, &text, &separator, &text) != DC_OK)
            return JsRun_NoSpace(run);

        if (self->object->elements[i].type == JS_UNDEFINED || self->object->elements[i].type == JS_NULL)
            continue;

        if (Js_ToString(run->arena, &self->object->elements[i], &element) != DC_OK ||
            Js_Concat(run->arena, &text, &element, &text) != DC_OK)
            return JsRun_NoSpace(run);
    }

    *out = text;
    return DC_OK;
}

static DcStatus jsAppendText(JsRun *run, JsValue *text, const char *more, uint32_t length)
{
    JsValue tail = Js_StaticString(more, length);

    if (Js_Concat(run->arena, text, &tail, text) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* 15.12.3's Quote. */
static DcStatus jsQuote(JsRun *run, JsValue *text, const JsValue *string)
{
    char escape[7];
    U_SStream ss;
    uint32_t i;
    uint8_t c;
    DcStatus status = jsAppendText(run, text, "\"", 1);

    for (i = 0; i < string->length && status == DC_OK; i++)
    {
        c = (uint8_t)string->text[i];

        if (c == '"' || c == '\\')
        {
            escape[0] = '\\';
            escape[1] = (char)c;
            status = jsAppendText(run, text, escape, 2);
        }
        else if (c == '\n')
            status = jsAppendText(run, text, "\\n", 2);
        else if (c == '\r')
            status = jsAppendText(run, text, "\\r", 2);
        else if (c == '\t')
            status = jsAppendText(run, text, "\\t", 2);
        else if (c == '\b')
            status = jsAppendText(run, text, "\\b", 2);
        else if (c == '\f')
            status = jsAppendText(run, text, "\\f", 2);
        else if (c < 0x20)
        {
            U_sstream_init(&ss, escape, sizeof(escape));
            U_sstream_put_str(&ss, "\\u");
            U_sstream_put_hex_u64(&ss, c, 4, 0);
            status = jsAppendText(run, text, escape, U_sstream_pos(&ss));
        }
        else
            status = jsAppendText(run, text, (const char *)&string->text[i], 1);
    }

    if (status != DC_OK)
        return status;

    return jsAppendText(run, text, "\"", 1);
}

/* 15.12.3's Str, for what a DDF hands it: 1 when value has a JSON form, 0 for undefined and the like. */
static DcStatus jsStringify(JsRun *run, JsValue *text, const JsValue *value, uint32_t depth, int *hasForm)
{
    const JsObject *object = value->object;
    JsValue part;
    JsValue key;
    uint32_t i;
    int isFirst = 1;
    int hasPart = 0;

    *hasForm = 1;

    if (depth > JS_DEPTH_MAX)
        return JsRun_Raise(run, JS_ERROR_TYPE, "JSON.stringify of a structure too deep");

    switch (value->type)
    {
    case JS_NULL:
        return jsAppendText(run, text, "null", 4);

    case JS_BOOL:
        if (value->number != 0)
            return jsAppendText(run, text, "true", 4);

        return jsAppendText(run, text, "false", 5);

    case JS_NUMBER:
        if (Js_IsNaN(value->number) || value->number == Pl_Infinity() || value->number == -Pl_Infinity())
            return jsAppendText(run, text, "null", 4);

        if (Js_ToString(run->arena, value, &part) != DC_OK)
            return JsRun_NoSpace(run);

        return jsAppendText(run, text, part.text, part.length);

    case JS_STRING:
        return jsQuote(run, text, value);

    case JS_ARRAY:
        if (jsAppendText(run, text, "[", 1) != DC_OK)
            return DC_ERR_NO_SPACE;

        for (i = 0; i < object->count; i++)
        {
            if (i != 0 && jsAppendText(run, text, ",", 1) != DC_OK)
                return DC_ERR_NO_SPACE;

            if (jsStringify(run, text, &object->elements[i], depth + 1, &hasPart) != DC_OK)
                return DC_ERR_INVALID;

            if (!hasPart && jsAppendText(run, text, "null", 4) != DC_OK)
                return DC_ERR_NO_SPACE;
        }

        return jsAppendText(run, text, "]", 1);

    case JS_OBJECT:
        if (jsAppendText(run, text, "{", 1) != DC_OK)
            return DC_ERR_NO_SPACE;

        for (i = 0; i < object->count; i++)
        {
            part = Js_StaticString("", 0);

            if (jsStringify(run, &part, &object->properties[i].value, depth + 1, &hasPart) != DC_OK)
                return DC_ERR_INVALID;

            if (!hasPart)
                continue;

            key = Js_StaticString(object->properties[i].key, object->properties[i].keyLength);

            if ((!isFirst && jsAppendText(run, text, ",", 1) != DC_OK) || jsQuote(run, text, &key) != DC_OK ||
                jsAppendText(run, text, ":", 1) != DC_OK || jsAppendText(run, text, part.text, part.length) != DC_OK)
                return DC_ERR_NO_SPACE;

            isFirst = 0;
        }

        return jsAppendText(run, text, "}", 1);

    default:
        *hasForm = 0;
        return DC_OK;
    }
}

static DcStatus jsJsonStringify(JsRun *run, const JsValue *args, uint32_t count, JsValue *out)
{
    JsValue text = Js_StaticString("", 0);
    int hasForm = 0;
    DcStatus status;

    if (count == 0)
    {
        *out = Js_Undefined();
        return DC_OK;
    }

    status = jsStringify(run, &text, &args[0], 0, &hasForm);

    if (status != DC_OK)
        return status;

    *out = text;

    if (!hasForm)
        *out = Js_Undefined();

    return DC_OK;
}

/* 15.5.3.2, its code units as UTF-8. */
static DcStatus jsFromCharCode(JsRun *run, const JsValue *args, uint32_t count, JsValue *out)
{
    char *text = (char *)Arena_Alloc(run->arena, count * 3 + 1, 1);
    uint32_t at = 0;
    uint32_t code;
    uint32_t i;

    if (!text)
        return JsRun_NoSpace(run);

    for (i = 0; i < count; i++)
    {
        code = Js_ToUint32(Js_ToNumber(&args[i])) & 0xffff;

        if (code < 0x80)
        {
            text[at] = (char)code;
            at++;
        }
        else if (code < 0x800)
        {
            text[at] = (char)(0xc0 | (code >> 6));
            text[at + 1] = (char)(0x80 | (code & 0x3f));
            at += 2;
        }
        else
        {
            text[at] = (char)(0xe0 | (code >> 12));
            text[at + 1] = (char)(0x80 | ((code >> 6) & 0x3f));
            text[at + 2] = (char)(0x80 | (code & 0x3f));
            at += 3;
        }
    }

    text[at] = '\0';
    *out = Js_StaticString(text, at);
    return DC_OK;
}

static int jsDigits(const char *s, uint32_t n, int32_t *out)
{
    uint32_t i;

    *out = 0;

    for (i = 0; i < n; i++)
    {
        if (s[i] < '0' || s[i] > '9')
            return 0;

        *out = *out * 10 + (s[i] - '0');
    }

    return 1;
}

/* Days from 1970-01-01 to a civil date (H. Hinnant's days_from_civil). */
static double jsDays(int32_t year, int32_t month, int32_t day)
{
    int32_t era;
    int32_t yoe;
    int32_t doy;
    int32_t doe;

    if (month <= 2)
        year -= 1;

    era = year / 400;

    if (year < 0 && year % 400 != 0)
        era -= 1;

    yoe = year - era * 400;

    if (month > 2)
        doy = (153 * (month - 3) + 2) / 5 + day - 1;
    else
        doy = (153 * (month + 9) + 2) / 5 + day - 1;

    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (double)era * 146097 + doe - 719468;
}

/* 15.9.1.15's format, as Duktape reads it: YYYY-MM-DD, then THH:mm, :ss and .sss, then Z or
   +-hh:mm; without a zone it is UTC, as Duktape takes it (ddf-js-survey.md §7.9). NaN for anything else. */
static double jsParseDate(const JsValue *text)
{
    const char *s = text->text;
    uint32_t n = text->length;
    int32_t year;
    int32_t month;
    int32_t day;
    int32_t hour = 0;
    int32_t minute = 0;
    int32_t second = 0;
    int32_t ms = 0;
    int32_t zoneHour = 0;
    int32_t zoneMinute = 0;
    double offset = 0;
    uint32_t at = 10;

    if (n < 10 || s[4] != '-' || s[7] != '-' || !jsDigits(s, 4, &year) || !jsDigits(s + 5, 2, &month) ||
        !jsDigits(s + 8, 2, &day) || month < 1 || month > 12 || day < 1 || day > 31)
        return Js_NaN();

    if (at < n && s[at] == 'T')
    {
        if (n < at + 6 || s[at + 3] != ':' || !jsDigits(s + at + 1, 2, &hour) || !jsDigits(s + at + 4, 2, &minute))
            return Js_NaN();

        at += 6;

        if (at < n && s[at] == ':')
        {
            if (n < at + 3 || !jsDigits(s + at + 1, 2, &second))
                return Js_NaN();

            at += 3;
        }

        if (at < n && s[at] == '.')
        {
            if (n < at + 4 || !jsDigits(s + at + 1, 3, &ms))
                return Js_NaN();

            at += 4;
        }

        if (at < n && s[at] == 'Z')
        {
            at++;
        }
        else if (at < n && (s[at] == '+' || s[at] == '-'))
        {
            if (n < at + 6 || s[at + 3] != ':' || !jsDigits(s + at + 1, 2, &zoneHour) ||
                !jsDigits(s + at + 4, 2, &zoneMinute))
                return Js_NaN();

            offset = (zoneHour * 60.0 + zoneMinute) * 60000.0;

            if (s[at] == '+')
                offset = -offset;

            at += 6;
        }
    }

    if (at != n || hour > 24 || minute > 59 || second > 59)
        return Js_NaN();

    return jsDays(year, month, day) * JS_MS_PER_DAY + ((hour * 60.0 + minute) * 60.0 + second) * 1000.0 + ms + offset;
}

DcStatus JsNative_New(JsRun *run, const JsValue *callee, const JsValue *args, uint32_t count, JsValue *out)
{
    JsValue message = Js_StaticString("", 0);

    *out = Js_Undefined();

    if (callee->type != JS_NATIVE)
        return JsRun_Raise(run, JS_ERROR_TYPE, "new of what is no constructor");

    if (callee->native == JS_N_DATE)
    {
        out->type = JS_DATE;
        out->number = run->host->nowMs;

        if (count > 0 && args[0].type == JS_STRING)
            out->number = jsParseDate(&args[0]);
        else if (count > 0)
            out->number = Js_ToNumber(&args[0]);

        return DC_OK;
    }

    if (callee->native != JS_N_ERROR && callee->native != JS_N_TYPEERROR && callee->native != JS_N_RANGEERROR)
        return JsRun_Raise(run, JS_ERROR_TYPE, "new of what is no constructor");

    if (count > 0 && args[0].type != JS_UNDEFINED && Js_ToString(run->arena, &args[0], &message) != DC_OK)
        return JsRun_NoSpace(run);

    out->type = JS_ERROR;
    out->native = JS_ERROR_THROWN;

    if (callee->native == JS_N_TYPEERROR)
        out->native = JS_ERROR_TYPE;
    else if (callee->native == JS_N_RANGEERROR)
        out->native = JS_ERROR_RANGE;

    out->text = message.text;
    out->length = message.length;
    return DC_OK;
}

/* A new RItem each call, as legacy's: its own copy of the name tells it from every other. */
static DcStatus jsRItem(JsRun *run, const JsValue *args, uint32_t count, JsValue *out)
{
    JsValue name;
    JsValue copy;

    /* legacy's DJS_GetResourceItem: "suffix MUST be a string" */
    if (count == 0 || args[0].type != JS_STRING)
        return JsRun_Raise(run, JS_ERROR_TYPE, "R.item(suffix) suffix MUST be a string");

    name = args[0];

    if (Js_NewString(run->arena, name.text, name.length, &copy) != DC_OK)
        return JsRun_NoSpace(run);

    *out = jsHost(JS_HOST_RITEM);
    out->text = copy.text;
    out->length = copy.length;
    return DC_OK;
}

static DcStatus jsFrameAt(JsRun *run, const JsValue *args, uint32_t count, JsValue *out)
{
    const JsHost *host = run->host;
    double index = jsArgNumber(args, count, 0);
    uint8_t octet = 0;

    if (!host->frameAt || Js_IsNaN(index) || index < 0 ||
        host->frameAt(host->context, (uint32_t)index, &octet) != DC_OK)
        return JsRun_Raise(run, JS_ERROR_RANGE, "ZclFrame.at() out of the frame");

    *out = Js_Number(octet);
    return DC_OK;
}

/* ZclFrame.length(offset, type), or its value when isValue */
static DcStatus jsFrameValue(JsRun *run, int isValue, const JsValue *args, uint32_t count, JsValue *out)
{
    const JsHost *host = run->host;
    double offset = jsArgNumber(args, count, 0);
    double type = jsArgNumber(args, count, 1);
    uint32_t length = 0;
    DcStatus status;

    if (Js_IsNaN(offset) || offset < 0 || Js_IsNaN(type) || type < 0 || type > 0xff)
        return JsRun_Raise(run, JS_ERROR_RANGE, "ZclFrame: no value there");

    if (isValue)
        status = host->frameValue(host->context, run->arena, (uint32_t)offset, (uint32_t)type, out);
    else
        status = host->frameLength(host->context, (uint32_t)offset, (uint32_t)type, &length);

    if (status == DC_ERR_NO_SPACE)
        return JsRun_NoSpace(run);

    if (status != DC_OK)
        return JsRun_Raise(run, JS_ERROR_RANGE, "ZclFrame: no value there");

    if (!isValue)
        *out = Js_Number(length);

    return DC_OK;
}

static DcStatus jsMethodCall(JsRun *run, const JsValue *callee, const JsValue *args, uint32_t count, JsValue *out)
{
    const JsValue *self = callee->self;
    const JsHost *host = run->host;
    JsValue undefined = Js_Undefined();
    JsValue text;
    uint32_t i;

    switch (callee->native)
    {
    case JS_N_TOSTRING:
        return jsToStringMethod(run, self, args, count, out);

    case JS_N_SLICE:
        return jsSlice(run, self, args, count, out);

    case JS_N_PADSTART:
        if (Js_ToString(run->arena, self, &text) != DC_OK)
            return JsRun_NoSpace(run);

        if (count == 0)
            return jsPadStart(run, &text, &undefined, &undefined, out);

        if (count == 1)
            return jsPadStart(run, &text, &args[0], &undefined, out);

        return jsPadStart(run, &text, &args[0], &args[1], out);

    case JS_N_INDEXOF:
        return jsIndexOfMethod(run, self, args, count, out);

    case JS_N_TOUPPERCASE:
        return jsUpperCase(run, self, out);

    case JS_N_SPLIT:
        return jsSplit(run, self, args, count, out);

    case JS_N_JOIN:
        return jsJoin(run, self, args, count, out);

    case JS_N_PUSH:
        for (i = 0; i < count; i++)
        {
            if (Js_Push(run->arena, self->object, &args[i]) != DC_OK)
                return JsRun_NoSpace(run);
        }

        *out = Js_Number(self->object->count);
        return DC_OK;

    case JS_N_GETTIME:
        *out = Js_Number(self->number);
        return DC_OK;

    case JS_N_R_ITEM:
        return jsRItem(run, args, count, out);

    case JS_N_R_HASCLUSTER:
        *out = Js_Bool(host->hasCluster &&
                       host->hasCluster(host->context, Js_ToUint32(jsArgNumber(args, count, 0)),
                                        Js_ToUint32(jsArgNumber(args, count, 1))));
        return DC_OK;

    case JS_N_FRAME_LENGTH:
    case JS_N_FRAME_VALUE:
        return jsFrameValue(run, callee->native == JS_N_FRAME_VALUE, args, count, out);

    default:
        return jsFrameAt(run, args, count, out);
    }
}

DcStatus JsNative_Call(JsRun *run, const JsValue *callee, const JsValue *args, uint32_t count, JsValue *out)
{
    *out = Js_Undefined();

    if (callee->type != JS_NATIVE)
        return JsRun_Raise(run, JS_ERROR_TYPE, "a call of what is no function");

    if (callee->self)
        return jsMethodCall(run, callee, args, count, out);

    switch (callee->native)
    {
    case JS_N_MATH_ROUND: case JS_N_MATH_MAX: case JS_N_MATH_MIN: case JS_N_MATH_POW: case JS_N_MATH_LOG10:
    case JS_N_MATH_FLOOR: case JS_N_MATH_CEIL: case JS_N_MATH_ABS: case JS_N_MATH_ATAN: case JS_N_MATH_SQRT:
    case JS_N_UTILS_LOG10:
        return jsMath(callee->native, args, count, out);

    case JS_N_STRING:
        if (count == 0)
        {
            *out = Js_StaticString("", 0);
            return DC_OK;
        }

        if (Js_ToString(run->arena, &args[0], out) != DC_OK)
            return JsRun_NoSpace(run);

        return DC_OK;

    case JS_N_NUMBER:
        *out = Js_Number(0);

        if (count > 0)
            *out = Js_Number(Js_ToNumber(&args[0]));

        return DC_OK;

    case JS_N_PARSEINT:
        return jsParseInt(run, args, count, out);

    case JS_N_ISNAN:
        *out = Js_Bool(Js_IsNaN(jsArgNumber(args, count, 0)));
        return DC_OK;

    case JS_N_STRING_FROMCHARCODE:
        return jsFromCharCode(run, args, count, out);

    case JS_N_JSON_STRINGIFY:
        return jsJsonStringify(run, args, count, out);

    case JS_N_UTILS_PADSTART:
        if (count < 2)
            return JsRun_Raise(run, JS_ERROR_TYPE, "Utils.padStart: missing args");

        if (args[0].type != JS_STRING)
            return JsRun_Raise(run, JS_ERROR_TYPE, "Utils.padStart: str MUST be a string");

        if (count == 2)
            return jsPadStart(run, &args[0], &args[1], 0, out);

        return jsPadStart(run, &args[0], &args[1], &args[2], out);

    case JS_N_ERROR: case JS_N_TYPEERROR: case JS_N_RANGEERROR:
        return JsNative_New(run, callee, args, count, out);

    default:
        return JsRun_Raise(run, JS_ERROR_TYPE, "a call of what is no function");
    }
}

DcStatus Js_Stringify(Arena *arena, const JsValue *value, JsValue *out)
{
    static const JsHost none;
    JsError error;
    JsRun run;

    Dc_memset(&run, 0, sizeof(run));
    Dc_memset(&error, 0, sizeof(error));
    run.host = &none;
    run.arena = arena;
    run.error = &error;
    return jsJsonStringify(&run, value, 1, out);
}

DcStatus JsNative_In(JsRun *run, const JsValue *key, const JsValue *object, int *isIn)
{
    JsValue name;
    uint32_t index;

    if (object->type != JS_OBJECT && object->type != JS_ARRAY)
        return JsRun_Raise(run, JS_ERROR_TYPE, "'in' of what is no object");

    if (jsKeyText(run, key, &name) != DC_OK)
        return DC_ERR_NO_SPACE;

    if (object->type == JS_ARRAY)
        *isIn = jsIs(name.text, name.length, "length") || (jsIndexOf(&name, &index) && index < object->object->count);
    else
        *isIn = Js_Property(object->object, name.text, name.length) != 0;

    return DC_OK;
}
