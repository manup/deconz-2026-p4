/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include <stdint.h>
#include "dc_mem.h"
#include "model_item.h"
#include "pl.h"

#define MODEL_INT64_LIMIT 9223372036854775808.0     /* 2^63 */

/* The ranges legacy's setValue checks: those of resource.cpp's descriptor table, which
   wins over a generic item's (DDF_ReadItemFile adds one only for a name it lacks). A
   generic item's own "range" is never read, as range.at(0).toString() of a JSON number
   is empty. */
typedef struct ModelRange
{
    const char *name;
    int32_t min;
    int32_t max;
} ModelRange;

static const ModelRange s_ranges[] = {
    { "state/battery", 0, 100 },
    { "state/floortemperature", -27315, 32767 },
    { "state/humidity", 0, 10000 },
    { "state/humidity_bis", 0, 10000 },
    { "state/lightlevel", 0, 65534 },
    { "state/pressure", 0, 32767 },
    { "state/pressure_bis", 0, 32767 },
    { "state/speed", 0, 255 },
    { "state/temperature", -27315, 32767 },
    { "state/temperature_bis", -27315, 32767 },
    { "config/armed_away_entry_delay", 0, 255 },
    { "config/armed_away_exit_delay", 0, 255 },
    { "config/armed_away_trigger_duration", 0, 255 },
    { "config/armed_night_entry_delay", 0, 255 },
    { "config/armed_night_exit_delay", 0, 255 },
    { "config/armed_night_trigger_duration", 0, 255 },
    { "config/armed_stay_entry_delay", 0, 255 },
    { "config/armed_stay_exit_delay", 0, 255 },
    { "config/armed_stay_trigger_duration", 0, 255 },
    { "config/battery", 0, 100 },
    { "config/battery_bis", 0, 100 },
    { "config/color/gradient/pixel_count", 5, 50 },
    { "config/coolsetpoint", 700, 3500 },
    { "config/disarmed_entry_delay", 0, 255 },
    { "config/disarmed_exit_delay", 0, 255 },
    { "config/heatsetpoint", 500, 3200 },
    { "config/unoccupiedheatsetpoint", 500, 3200 },
    { "config/sunriseoffset", -120, 120 },
    { "config/sunsetoffset", -120, 120 },
    { "config/temperature", -27315, 32767 },
    { "config/tholddark", 0, 65534 },
    { "config/tholdoffset", 1, 65534 },
};

/* The JavaScript value as the QVariant DJS_SetItemVal makes of it: a bool, a double or a QString. */
typedef struct ModelVariant
{
    uint8_t type;                   /* JS_BOOL, JS_NUMBER or JS_STRING */
    double number;
    const char *text;
    uint32_t length;
} ModelVariant;

ModelItemType ModelItem_TypeOf(const char *datatype)
{
    static const char *const integers[] = { "UInt8", "UInt16", "UInt32", "Int8", "Int16", "Int32" };
    uint32_t i;

    if (!datatype)
        return MODEL_ITEM_OTHER;

    for (i = 0; i < sizeof(integers) / sizeof(integers[0]); i++)
    {
        if (Dc_streq(datatype, integers[i]))
            return MODEL_ITEM_INTEGER;
    }

    if (Dc_streq(datatype, "Bool"))
        return MODEL_ITEM_BOOL;

    if (Dc_streq(datatype, "UInt64") || Dc_streq(datatype, "Int64"))
        return MODEL_ITEM_INTEGER64;

    if (Dc_streq(datatype, "Double"))
        return MODEL_ITEM_REAL;

    if (Dc_streq(datatype, "String") || Dc_streq(datatype, "TimePattern"))
        return MODEL_ITEM_STRING;

    if (Dc_streq(datatype, "ISO 8601 timestamp"))
        return MODEL_ITEM_TIME;

    return MODEL_ITEM_OTHER;
}

/* Space as QString::trimmed and toDouble skip it, QChar::isSpace over Latin-1 (0x85 and
   0xA0 too), or, isAscii, as toLongLong does, measured: the ASCII ones only. */
static int modelIsSpace(char c, int isAscii)
{
    uint8_t u = (uint8_t)c;

    if (u == ' ' || (u >= 0x09 && u <= 0x0d))
        return 1;

    return !isAscii && (u == 0x85 || u == 0xa0);
}

static void modelTrim(const char **text, uint32_t *length, int isAscii)
{
    while (*length > 0 && modelIsSpace((*text)[0], isAscii))
    {
        (*text)++;
        (*length)--;
    }

    while (*length > 0 && modelIsSpace((*text)[*length - 1], isAscii))
        (*length)--;
}

/* qRound64, measured: the nearest, a half away from zero, exact (0.49999999999999994 is 0),
   saturated at the ends (arm64's conversion; out of range it is undefined in Qt, and x86
   gives INT64_MIN instead), NaN 0. */
static int64_t modelRound64(double d)
{
    double magnitude = d;
    double whole;

    if (d != d)
        return 0;

    if (d < 0)
        magnitude = -d;

    whole = Pl_Floor(magnitude);

    if (magnitude - whole >= 0.5)
        whole += 1;

    if (whole >= MODEL_INT64_LIMIT && d < 0)
        return INT64_MIN;

    if (whole >= MODEL_INT64_LIMIT)
        return INT64_MAX;

    if (d < 0)
        return -(int64_t)whole;

    return (int64_t)whole;
}

/* An int of the low 32 bits, as QVariant::toInt takes a long long. */
static int64_t modelLow32(int64_t n)
{
    uint32_t low = (uint32_t)((uint64_t)n & 0xffffffffu);

    if (low >= 0x80000000u)
        return (int64_t)low - 0x100000000LL;

    return (int64_t)low;
}

static int modelEqualsFolded(const char *text, uint32_t length, const char *word)
{
    uint32_t i;
    char c;

    for (i = 0; i < length; i++)
    {
        c = text[i];

        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');

        if (word[i] == '\0' || c != word[i])
            return 0;
    }

    return word[length] == '\0';
}

/* QVariant::toBool */
static int modelToBool(const ModelVariant *v)
{
    if (v->type == JS_BOOL)
        return v->number != 0;

    if (v->type == JS_NUMBER)
        return modelRound64(v->number) != 0;

    if (v->length == 0 || (v->length == 1 && v->text[0] == '0'))
        return 0;

    return !modelEqualsFolded(v->text, v->length, "false");
}

/* QVariant::toInt(&ok): through a long long, a string's in base 10. */
static int modelToInt(const ModelVariant *v, int64_t *out)
{
    const char *text = v->text;
    uint32_t length = v->length;
    uint64_t magnitude = 0;
    uint64_t limit = (uint64_t)INT64_MAX;
    int isNegative = 0;
    uint32_t i = 0;

    if (v->type == JS_BOOL)
    {
        *out = (int64_t)(v->number != 0);
        return 1;
    }

    if (v->type == JS_NUMBER)
    {
        if (v->number != v->number)
            return 0;

        *out = modelLow32(modelRound64(v->number));
        return 1;
    }

    modelTrim(&text, &length, 1);

    if (length > 0 && (text[0] == '+' || text[0] == '-'))
    {
        isNegative = text[0] == '-';
        i = 1;
    }

    if (isNegative)
        limit++;

    if (i == length)
        return 0;

    for (; i < length; i++)
    {
        if (text[i] < '0' || text[i] > '9')
            return 0;

        if (magnitude > (limit - (uint64_t)(text[i] - '0')) / 10)
            return 0;

        magnitude = magnitude * 10 + (uint64_t)(text[i] - '0');
    }

    if (isNegative)
        *out = modelLow32((int64_t)(0 - magnitude));
    else
        *out = modelLow32((int64_t)magnitude);

    return 1;
}

/* QVariant::toDouble(&ok): a string as QString::toDouble reads one, trimmed, "inf" and "nan" too. */
static int modelToDouble(const ModelVariant *v, double *out)
{
    const char *text = v->text;
    uint32_t length = v->length;
    uint32_t used = 0;
    double sign = 1;

    if (v->type != JS_STRING)
    {
        *out = v->number;
        return 1;
    }

    modelTrim(&text, &length, 0);

    if (length > 0 && (text[0] == '+' || text[0] == '-') && length > 1 &&
        (modelEqualsFolded(text + 1, length - 1, "inf") || modelEqualsFolded(text + 1, length - 1, "nan")))
    {
        if (text[0] == '-')
            sign = -1;

        text++;
        length--;
    }

    if (modelEqualsFolded(text, length, "inf"))
    {
        *out = sign * Pl_Infinity();
        return 1;
    }

    if (modelEqualsFolded(text, length, "nan"))
    {
        *out = Pl_Infinity() - Pl_Infinity();
        return 1;
    }

    if (length == 0 || Pl_ParseDecimal(text, length, out, &used) != DC_OK || used != length)
        return 0;

    return 1;
}

static uint32_t modelPut(char *out, uint32_t cap, uint32_t at, char c)
{
    if (at < cap)
        out[at] = c;

    return at + 1;
}

static uint32_t modelPutText(char *out, uint32_t cap, uint32_t at, const char *text)
{
    for (; *text; text++)
        at = modelPut(out, cap, at, *text);

    return at;
}

static uint32_t modelPutDecimal(char *out, uint32_t cap, uint32_t at, uint64_t n)
{
    char digits[20];
    uint32_t count = 0;

    do
    {
        digits[count] = (char)('0' + n % 10);
        count++;
        n /= 10;
    } while (n > 0);

    while (count > 0)
    {
        count--;
        at = modelPut(out, cap, at, digits[count]);
    }

    return at;
}

static uint32_t modelPutInteger(char *out, uint32_t cap, uint32_t at, int64_t n)
{
    if (n >= 0)
        return modelPutDecimal(out, cap, at, (uint64_t)n);

    at = modelPut(out, cap, at, '-');
    return modelPutDecimal(out, cap, at, 0 - (uint64_t)n);
}

/* QString::number(d, 'g', QLocale::FloatingPointShortest), measured: the shortest digits,
   plain or with an exponent of two digits at least, whichever is shorter, plain on a tie. */
static uint32_t modelPutQtNumber(char *out, uint32_t cap, uint32_t at, double d)
{
    char digits[24];
    uint32_t k = 0;
    int32_t n = 0;
    int32_t x;
    uint32_t plain;
    uint32_t scientific;
    uint32_t i;

    if (d != d)
        return modelPutText(out, cap, at, "nan");

    if (d < 0)
    {
        at = modelPut(out, cap, at, '-');
        d = -d;
    }

    if (d == Pl_Infinity())
        return modelPutText(out, cap, at, "inf");

    if (d == 0 || Pl_ShortestDigits(d, digits, sizeof(digits), &k, &n) != DC_OK)
        return modelPutText(out, cap, at, "0");

    /* value = 0.d1..dk x 10^n */
    x = n - 1;

    if (n >= (int32_t)k)
        plain = (uint32_t)n;
    else if (n > 0)
        plain = k + 1;
    else
        plain = 2 + (uint32_t)(-n) + k;

    scientific = k + 2 + 2;

    if (k > 1)
        scientific++;

    if (x >= 100 || x <= -100)
        scientific++;

    if (scientific < plain)
    {
        at = modelPut(out, cap, at, digits[0]);

        if (k > 1)
            at = modelPut(out, cap, at, '.');

        for (i = 1; i < k; i++)
            at = modelPut(out, cap, at, digits[i]);

        at = modelPut(out, cap, at, 'e');

        if (x < 0)
        {
            at = modelPut(out, cap, at, '-');
            x = -x;
        }
        else
        {
            at = modelPut(out, cap, at, '+');
        }

        if (x < 10)
            at = modelPut(out, cap, at, '0');

        return modelPutDecimal(out, cap, at, (uint64_t)x);
    }

    if (n <= 0)
    {
        at = modelPutText(out, cap, at, "0.");

        for (i = 0; i < (uint32_t)(-n); i++)
            at = modelPut(out, cap, at, '0');
    }

    for (i = 0; i < k; i++)
    {
        if ((int32_t)i == n && n > 0)
            at = modelPut(out, cap, at, '.');

        at = modelPut(out, cap, at, digits[i]);
    }

    for (i = k; (int32_t)i < n; i++)
        at = modelPut(out, cap, at, '0');

    return at;
}

/* QVariant::toString().trimmed() into the item; 0 when it does not fit. */
static int modelSetText(ModelItem *item, const ModelVariant *v, int *isChanged)
{
    char text[MODEL_ITEM_TEXT_MAX];
    const char *from = text;
    uint32_t length;

    if (v->type == JS_BOOL && v->number != 0)
        length = modelPutText(text, sizeof(text), 0, "true");
    else if (v->type == JS_BOOL)
        length = modelPutText(text, sizeof(text), 0, "false");
    else if (v->type == JS_NUMBER)
        length = modelPutQtNumber(text, sizeof(text), 0, v->number);
    else
    {
        from = v->text;
        length = v->length;
    }

    modelTrim(&from, &length, 0);

    if (length >= MODEL_ITEM_TEXT_MAX)
        return 0;

    *isChanged = length != item->textLength || Dc_memcmp(item->text, from, length) != 0;
    Dc_memcpy(item->text, from, length);
    item->text[length] = '\0';
    item->textLength = length;
    return 1;
}

static ModelItemResult modelSetVariant(ModelItem *item, const ModelVariant *v)
{
    int isChanged = 0;
    int64_t n = 0;
    double d = 0;

    switch (item->type)
    {
    case MODEL_ITEM_STRING:
        if (!modelSetText(item, v, &isChanged))
            return MODEL_ITEM_REFUSED;

        break;

    case MODEL_ITEM_BOOL:
        n = (int64_t)modelToBool(v);
        isChanged = n != item->number;
        item->number = n;
        break;

    case MODEL_ITEM_REAL:
        if (!modelToDouble(v, &d))
            return MODEL_ITEM_REFUSED;

        isChanged = !(d == item->real);
        item->real = d;
        break;

    case MODEL_ITEM_INTEGER:
    case MODEL_ITEM_INTEGER64:
        if (!modelToInt(v, &n))
            return MODEL_ITEM_REFUSED;

        if (item->hasRange && (n < item->rangeMin || n > item->rangeMax))
            return MODEL_ITEM_REFUSED;

        isChanged = n != item->number;
        item->number = n;
        break;

    default:
        return MODEL_ITEM_REFUSED;
    }

    item->isSet = 1;

    if (isChanged)
        return MODEL_ITEM_CHANGED;

    return MODEL_ITEM_SET;
}

ModelItemResult ModelItem_Set(ModelItem *item, const JsValue *value)
{
    ModelVariant v;

    if (value->type != JS_BOOL && value->type != JS_NUMBER && value->type != JS_STRING)
        return MODEL_ITEM_REFUSED;

    v.type = value->type;
    v.number = value->number;
    v.text = value->text;
    v.length = value->length;
    return modelSetVariant(item, &v);
}

void ModelItem_Init(ModelItem *item, const DdfItem *ddf)
{
    ModelVariant v;
    uint32_t i;

    Dc_memset(item, 0, sizeof(*item));
    item->ddf = ddf;
    item->type = (uint8_t)ModelItem_TypeOf(ddf->datatype);

    for (i = 0; ddf->name && i < sizeof(s_ranges) / sizeof(s_ranges[0]); i++)
    {
        if (Dc_streq(ddf->name, s_ranges[i].name))
        {
            item->hasRange = 1;
            item->rangeMin = s_ranges[i].min;
            item->rangeMax = s_ranges[i].max;
        }
    }

    if (ddf->defaultValue.kind == DDF_VALUE_NONE)
        return;

    Dc_memset(&v, 0, sizeof(v));
    v.type = JS_NUMBER;
    v.number = (double)ddf->defaultValue.number;

    if (ddf->defaultValue.kind == DDF_VALUE_BOOL)
        v.type = JS_BOOL;

    if (ddf->defaultValue.kind == DDF_VALUE_STRING && ddf->defaultValue.text)
    {
        v.type = JS_STRING;
        v.text = ddf->defaultValue.text;
        v.length = Dc_strnlen(v.text, MODEL_ITEM_TEXT_MAX);
    }

    (void)modelSetVariant(item, &v);
}

DcStatus ModelItem_Get(const ModelItem *item, Arena *arena, JsValue *out)
{
    char decimal[24];
    uint32_t length;

    switch (item->type)
    {
    case MODEL_ITEM_BOOL:
        *out = Js_Bool(item->number != 0);
        return DC_OK;

    case MODEL_ITEM_INTEGER:
        *out = Js_Number((double)item->number);
        return DC_OK;

    case MODEL_ITEM_INTEGER64:
        length = modelPutInteger(decimal, sizeof(decimal), 0, item->number);
        return Js_NewString(arena, decimal, length, out);

    case MODEL_ITEM_STRING:
        return Js_NewString(arena, item->text, item->textLength, out);

    default:
        return DC_ERR_INVALID;
    }
}

uint32_t ModelItem_QtNumber(double d, char *out, uint32_t cap)
{
    uint32_t at;

    if (cap == 0)
        return 0;

    at = modelPutQtNumber(out, cap, 0, d);

    if (at >= cap)
        at = cap - 1;

    out[at] = '\0';
    return at;
}

uint32_t ModelItem_Text(const ModelItem *item, char *out, uint32_t cap)
{
    uint32_t at = 0;

    if (cap == 0)
        return 0;

    if (item->type == MODEL_ITEM_BOOL && item->number != 0)
        at = modelPutText(out, cap, at, "true");
    else if (item->type == MODEL_ITEM_BOOL)
        at = modelPutText(out, cap, at, "false");
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        at = modelPutInteger(out, cap, at, item->number);
    else if (item->type == MODEL_ITEM_REAL)
        at = modelPutQtNumber(out, cap, at, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        at = modelPutText(out, cap, at, item->text);
    else
        at = modelPutText(out, cap, at, "?");

    if (at >= cap)
        at = cap - 1;

    out[at] = '\0';
    return at;
}
