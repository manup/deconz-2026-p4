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
#include "dc_str.h"
#include "model_item.h"
#include "pl.h"
#include "u_sstream_ex.h"

#define MODEL_INT64_LIMIT 9223372036854775808.0     /* 2^63 */
#define MODEL_VALUE_TEXT_MAX (MODEL_ITEM_TEXT_MAX + 32) /* any value's text: a String item's, or a number's */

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

DcStr ModelItem_Trimmed(DcStr text)
{
    modelTrim(&text.text, &text.length, 0);
    return text;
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

/* text, but for ASCII case, is word, which is lower case */
static int modelEqualsFolded(const char *text, uint32_t length, const char *word)
{
    return DcStr_EqualCaseless(DcStr_Make(text, length), DcStr_Bounded(word, length + 1));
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

/* QString::number(d, 'g', QLocale::FloatingPointShortest), measured: the shortest digits,
   plain or with an exponent of two digits at least, whichever is shorter, plain on a tie. */
static void modelPutQtNumber(U_SStream *ss, double d)
{
    char digits[24];
    uint32_t k = 0;
    int32_t n = 0;
    int32_t x;
    uint32_t plain;
    uint32_t scientific;
    uint32_t i;

    if (d != d)
    {
        U_sstream_put_str(ss, "nan");
        return;
    }

    if (d < 0)
    {
        U_sstream_put_char(ss, '-');
        d = -d;
    }

    if (d == Pl_Infinity())
    {
        U_sstream_put_str(ss, "inf");
        return;
    }

    if (d == 0 || Pl_ShortestDigits(d, digits, sizeof(digits), &k, &n) != DC_OK)
    {
        U_sstream_put_char(ss, '0');
        return;
    }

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
        U_sstream_put_char(ss, digits[0]);

        if (k > 1)
            U_sstream_put_char(ss, '.');

        U_sstream_put_strn(ss, digits + 1, k - 1);
        U_sstream_put_char(ss, 'e');

        if (x < 0)
        {
            U_sstream_put_char(ss, '-');
            x = -x;
        }
        else
        {
            U_sstream_put_char(ss, '+');
        }

        if (x < 10)
            U_sstream_put_char(ss, '0');

        U_sstream_put_ulonglong(ss, (unsigned long long)x);
        return;
    }

    if (n <= 0)
    {
        U_sstream_put_str(ss, "0.");

        for (i = 0; i < (uint32_t)(-n); i++)
            U_sstream_put_char(ss, '0');
    }

    for (i = 0; i < k; i++)
    {
        if ((int32_t)i == n && n > 0)
            U_sstream_put_char(ss, '.');

        U_sstream_put_char(ss, digits[i]);
    }

    for (i = k; (int32_t)i < n; i++)
        U_sstream_put_char(ss, '0');
}

/* text, at most cap - 1 octets of it, into out, terminated; the length written. The one
   place a value's text is cut: for the log. */
static uint32_t modelCopyCut(const char *text, uint32_t length, char *out, uint32_t cap)
{
    if (cap == 0)
        return 0;

    if (length >= cap)
        length = cap - 1;

    Dc_memcpy(out, text, length);
    out[length] = '\0';
    return length;
}

/* QVariant::toString().trimmed() into the item; 0 when it does not fit. */
static int modelSetText(ModelItem *item, const ModelVariant *v, int *isChanged)
{
    char text[MODEL_ITEM_TEXT_MAX];
    const char *from = text;
    U_SStream ss;
    uint32_t length;

    U_sstream_init(&ss, text, sizeof(text));

    if (v->type == JS_BOOL && v->number != 0)
        U_sstream_put_str(&ss, "true");
    else if (v->type == JS_BOOL)
        U_sstream_put_str(&ss, "false");
    else if (v->type == JS_NUMBER)
        modelPutQtNumber(&ss, v->number);

    length = U_sstream_pos(&ss);

    if (v->type != JS_BOOL && v->type != JS_NUMBER)
    {
        from = v->text;
        length = v->length;
    }

    modelTrim(&from, &length, 0);

    if (length >= MODEL_ITEM_TEXT_MAX)
        return 0;

    *isChanged = !DcStr_Equal(DC_TEXT_GET(item->text), DcStr_Make(from, length));
    (void)DC_TEXT_SET(item->text, DcStr_Make(from, length));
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

int ModelItem_QtBool(const JsValue *value)
{
    ModelVariant v;

    if (value->type != JS_BOOL && value->type != JS_NUMBER && value->type != JS_STRING)
        return 0;

    v.type = value->type;
    v.number = value->number;
    v.text = value->text;
    v.length = value->length;
    return modelToBool(&v);
}

void ModelItem_Init(ModelItem *item, const DdfItem *ddf, const DcAtoms *atoms)
{
    const char *name = DcAtoms_Text(atoms, ddf->name).text;
    ModelVariant v;
    uint32_t i;

    Dc_memset(item, 0, sizeof(*item));
    item->ddf = ddf;
    item->type = MODEL_ITEM_OTHER;

    if (ddf->datatype != 0)
        item->type = (uint8_t)ModelItem_TypeOf(DcAtoms_Text(atoms, ddf->datatype).text);

    for (i = 0; ddf->name != 0 && i < sizeof(s_ranges) / sizeof(s_ranges[0]); i++)
    {
        if (Dc_streq(name, s_ranges[i].name))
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
    DcStr text;
    char decimal[24];
    U_SStream ss;

    switch (item->type)
    {
    case MODEL_ITEM_BOOL:
        *out = Js_Bool(item->number != 0);
        return DC_OK;

    case MODEL_ITEM_INTEGER:
        *out = Js_Number((double)item->number);
        return DC_OK;

    case MODEL_ITEM_INTEGER64:
        U_sstream_init(&ss, decimal, sizeof(decimal));
        U_sstream_put_longlong(&ss, item->number);
        return Js_NewString(arena, decimal, U_sstream_pos(&ss), out);

    case MODEL_ITEM_STRING:
        text = DC_TEXT_GET(item->text);
        return Js_NewString(arena, text.text, text.length, out);

    default:
        return DC_ERR_INVALID;
    }
}

uint32_t ModelItem_QtNumber(double d, char *out, uint32_t cap)
{
    char text[MODEL_VALUE_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    modelPutQtNumber(&ss, d);
    return modelCopyCut(text, U_sstream_pos(&ss), out, cap);
}

uint32_t ModelItem_Text(const ModelItem *item, char *out, uint32_t cap)
{
    char text[MODEL_VALUE_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));

    if (item->type == MODEL_ITEM_BOOL && item->number != 0)
        U_sstream_put_str(&ss, "true");
    else if (item->type == MODEL_ITEM_BOOL)
        U_sstream_put_str(&ss, "false");
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        U_sstream_put_longlong(&ss, item->number);
    else if (item->type == MODEL_ITEM_REAL)
        modelPutQtNumber(&ss, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        U_sstream_put_strn(&ss, DC_TEXT_GET(item->text).text, DC_TEXT_GET(item->text).length);
    else
        U_sstream_put_char(&ss, '?');

    return modelCopyCut(text, U_sstream_pos(&ss), out, cap);
}
