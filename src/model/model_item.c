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
#include "dc_time.h"
#include "json_write.h"
#include "model_item.h"
#include "pl.h"
#include "u_sstream_ex.h"

#define MODEL_INT64_LIMIT 9223372036854775808.0
#define MODEL_VALUE_TEXT_MAX (MODEL_ITEM_TEXT_MAX + 32) /* any value's text: a String item's, or a number's */

typedef struct ModelDatatype
{
    const char *name;
    const char *apiName;            /* deCONZ v2's ApiDataType as its introspection names it */
    uint8_t type;                   /* ModelItemType */
    int64_t min;                    /* an integer's */
    int64_t max;
} ModelDatatype;

/* The item files' datatypes; a UInt64 is kept as an int64, so its half above INT64_MAX is not. */
static const ModelDatatype s_datatypes[] = {
    { "Bool", "bool", MODEL_ITEM_BOOL, 0, 0 },
    { "UInt8", "uint8", MODEL_ITEM_INTEGER, 0, 255 },
    { "UInt16", "uint16", MODEL_ITEM_INTEGER, 0, 65535 },
    { "UInt32", "uint32", MODEL_ITEM_INTEGER, 0, 4294967295LL },
    { "UInt64", "uint64", MODEL_ITEM_INTEGER64, 0, INT64_MAX },
    { "Int8", "int8", MODEL_ITEM_INTEGER, -128, 127 },
    { "Int16", "int16", MODEL_ITEM_INTEGER, -32768, 32767 },
    { "Int32", "int32", MODEL_ITEM_INTEGER, -2147483647LL - 1, 2147483647LL },
    { "Int64", "int64", MODEL_ITEM_INTEGER64, INT64_MIN, INT64_MAX },
    { "Double", "double", MODEL_ITEM_REAL, 0, 0 },
    { "String", "string", MODEL_ITEM_STRING, 0, 0 },
    { "TimePattern", "timepattern", MODEL_ITEM_STRING, 0, 0 },
    { "ISO 8601 timestamp", "time", MODEL_ITEM_TIME, 0, 0 }
};

static const ModelDatatype *modelDatatype(const char *datatype)
{
    uint32_t i;

    for (i = 0; datatype && i < sizeof(s_datatypes) / sizeof(s_datatypes[0]); i++)
    {
        if (Dc_streq(datatype, s_datatypes[i].name))
            return &s_datatypes[i];
    }

    return 0;
}

ModelItemType ModelItem_TypeOf(const char *datatype)
{
    const ModelDatatype *found = modelDatatype(datatype);

    if (!found)
        return MODEL_ITEM_OTHER;

    return (ModelItemType)found->type;
}

int ModelItem_BoundsOf(const char *datatype, int64_t *min, int64_t *max)
{
    const ModelDatatype *found = modelDatatype(datatype);

    if (!found || (found->type != MODEL_ITEM_INTEGER && found->type != MODEL_ITEM_INTEGER64))
        return 0;

    *min = found->min;
    *max = found->max;
    return 1;
}

void ModelItem_Define(ModelItemDef *def, DcAtom name, const char *datatype)
{
    const ModelDatatype *found = modelDatatype(datatype);

    Dc_memset(def, 0, sizeof(*def));
    def->name = name;
    def->type = MODEL_ITEM_OTHER;

    if (!found)
        return;

    def->type = found->type;
    def->datatype = (uint8_t)(found - s_datatypes + 1);
    def->valueMin = found->min;
    def->valueMax = found->max;
}

const char *ModelItem_ApiType(const ModelItemDef *def)
{
    if (def->datatype == 0 || def->datatype > sizeof(s_datatypes) / sizeof(s_datatypes[0]))
        return "unknown";

    return s_datatypes[def->datatype - 1].apiName;
}

/* The formats a time item's file may give, without their Z. */
static const char *const s_timeFormats[] = {
    0, "YYYY-MM-DDThh:mm:ss", "YYYY-MM-DDThh:mm:ss.sss", "YYYY-MM-DDThh:mm"
};

DcStatus ModelItem_DefineTime(ModelItemDef *def, const char *format, const char *zone)
{
    uint32_t length;
    uint32_t i;
    int hasZ;

    def->timeFormat = MODEL_TIME_NONE;
    def->timeHasZ = 0;

    if (!format)
        return DC_ERR_INVALID;

    length = Dc_strnlen(format, 32);
    hasZ = length > 0 && format[length - 1] == 'Z';

    if (hasZ)
        length--;

    for (i = 1; i < sizeof(s_timeFormats) / sizeof(s_timeFormats[0]); i++)
    {
        if (DcStr_Equal(DcStr_Make(format, length), DcStr_Bounded(s_timeFormats[i], 32)))
            break;
    }

    if (i == sizeof(s_timeFormats) / sizeof(s_timeFormats[0]) || (zone && !Dc_streq(zone, "UTC")))
        return DC_ERR_INVALID;

    if (!zone && !hasZ)
        return DC_ERR_UNSUPPORTED;

    def->timeFormat = (uint8_t)i;
    def->timeHasZ = (uint8_t)hasZ;
    return DC_OK;
}

/* The stamps a time item's file may name, by ModelItemStamp. */
static const char *const s_stamps[] = { 0, "heard", "announced", "state" };

DcStatus ModelItem_DefineStamp(ModelItemDef *def, const char *stamp, uint32_t intervalS)
{
    uint32_t i;

    def->stamp = MODEL_STAMP_NONE;
    def->stampIntervalS = 0;

    if (!stamp || def->type != MODEL_ITEM_TIME || def->timeFormat == MODEL_TIME_NONE)
        return DC_ERR_INVALID;

    for (i = 1; i < sizeof(s_stamps) / sizeof(s_stamps[0]); i++)
    {
        if (Dc_streq(stamp, s_stamps[i]))
        {
            def->stamp = (uint8_t)i;
            def->stampIntervalS = intervalS;
            return DC_OK;
        }
    }

    return DC_ERR_INVALID;
}

/* The nearest integer, a half away from zero; 0 when d is not finite or is out of an int64. */
static int modelRound(double d, int64_t *out)
{
    double magnitude = d;
    double whole;

    if (d < 0)
        magnitude = -d;

    if (d != d || magnitude >= MODEL_INT64_LIMIT)
        return 0;

    whole = Pl_Floor(magnitude);

    if (magnitude - whole >= 0.5)
        whole += 1;

    if (whole >= MODEL_INT64_LIMIT)
        return 0;

    *out = (int64_t)whole;

    if (d < 0)
        *out = -(int64_t)whole;

    return 1;
}

/* The text of a value a String item takes: a string trimmed, a number as p4's JSON writes
   it, a bool as true or false; 0 for one with none. */
static int modelTextOf(const ModelValue *value, char *storage, uint32_t cap, DcStr *out)
{
    uint32_t length;

    switch (value->kind)
    {
    case MODEL_VALUE_STRING:
        *out = DcStr_Trimmed(value->text);
        return 1;

    case MODEL_VALUE_BOOL:
        *out = DC_STR("false");

        if (value->number != 0)
            *out = DC_STR("true");

        return 1;

    case MODEL_VALUE_NUMBER:
        length = JsonWrite_DoubleText(value->number, storage, cap);
        *out = DcStr_Make(storage, length);
        return length > 0;

    default:
        return 0;
    }
}

ModelItemResult ModelItem_Set(ModelItem *item, const ModelValue *value)
{
    char storage[MODEL_VALUE_TEXT_MAX];
    int isChanged = 0;
    int hasZone = 0;
    int64_t n = 0;
    DcStr text;

    switch (item->type)
    {
    case MODEL_ITEM_STRING:
        if (!modelTextOf(value, storage, sizeof(storage), &text) || text.length >= MODEL_ITEM_TEXT_MAX)
            return MODEL_ITEM_REFUSED;

        isChanged = !DcStr_Equal(DC_TEXT_GET(item->text), text);
        (void)DC_TEXT_SET(item->text, text);
        break;

    case MODEL_ITEM_BOOL:
        if ((value->kind != MODEL_VALUE_BOOL && value->kind != MODEL_VALUE_NUMBER) || value->number != value->number)
            return MODEL_ITEM_REFUSED;

        n = value->number != 0;
        isChanged = n != item->number;
        item->number = n;
        break;

    case MODEL_ITEM_REAL:
        if (value->kind != MODEL_VALUE_NUMBER || value->number != value->number ||
            value->number == Pl_Infinity() || value->number == -Pl_Infinity())
            return MODEL_ITEM_REFUSED;

        isChanged = !(value->number == item->real);
        item->real = value->number;
        break;

    case MODEL_ITEM_INTEGER:
    case MODEL_ITEM_INTEGER64:
        if (value->kind != MODEL_VALUE_NUMBER || !modelRound(value->number, &n) || n < item->def->valueMin ||
            n > item->def->valueMax || (item->hasRange && (n < item->rangeMin || n > item->rangeMax)))
            return MODEL_ITEM_REFUSED;

        isChanged = n != item->number;
        item->number = n;
        break;

    case MODEL_ITEM_TIME:
        if (value->kind != MODEL_VALUE_STRING || item->def->timeFormat == MODEL_TIME_NONE)
            return MODEL_ITEM_REFUSED;

        /* a time with no zone is UTC, as every time served is */
        text = DcStr_Trimmed(value->text);

        if (DcTime_Parse(text.text, text.length, &n, &hasZone) != DC_OK || n <= 0)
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

ModelItemResult ModelItem_SetTime(ModelItem *item, int64_t epochMs)
{
    if (item->type != MODEL_ITEM_TIME || item->def->timeFormat == MODEL_TIME_NONE || epochMs <= 0)
        return MODEL_ITEM_REFUSED;

    item->isSet = 1;

    if (epochMs == item->number)
        return MODEL_ITEM_SET;

    item->number = epochMs;
    return MODEL_ITEM_CHANGED;
}

/* A decimal integer, with a sign, all of text. */
static int modelParseInteger(DcStr text, int64_t *out)
{
    uint64_t magnitude = 0;
    uint64_t limit = (uint64_t)INT64_MAX;
    int isNegative = 0;
    uint32_t i = 0;

    if (text.length > 0 && (text.text[0] == '+' || text.text[0] == '-'))
    {
        isNegative = text.text[0] == '-';
        i = 1;
    }

    if (isNegative)
        limit++;

    if (i == text.length)
        return 0;

    for (; i < text.length; i++)
    {
        if (text.text[i] < '0' || text.text[i] > '9' || magnitude > (limit - (uint64_t)(text.text[i] - '0')) / 10)
            return 0;

        magnitude = magnitude * 10 + (uint64_t)(text.text[i] - '0');
    }

    *out = (int64_t)magnitude;

    if (isNegative)
        *out = (int64_t)(0 - magnitude);

    return 1;
}

ModelItemResult ModelItem_SetText(ModelItem *item, DcStr text)
{
    ModelValue value;
    int64_t n = 0;
    uint32_t used = 0;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_NUMBER;
    text = DcStr_Trimmed(text);

    switch (item->type)
    {
    case MODEL_ITEM_STRING:
    case MODEL_ITEM_TIME:
        value.kind = MODEL_VALUE_STRING;
        value.text = text;
        break;

    case MODEL_ITEM_BOOL:
        value.kind = MODEL_VALUE_BOOL;

        if (DcStr_EqualCaseless(text, DC_STR("true")) || DcStr_Equal(text, DC_STR("1")))
            value.number = 1;
        else if (!DcStr_EqualCaseless(text, DC_STR("false")) && !DcStr_Equal(text, DC_STR("0")))
            return MODEL_ITEM_REFUSED;

        break;

    case MODEL_ITEM_INTEGER:
    case MODEL_ITEM_INTEGER64:
        if (!modelParseInteger(text, &n) || n < item->def->valueMin || n > item->def->valueMax)
            return MODEL_ITEM_REFUSED;

        /* through a double, exact in an item's range: one wider is set as it is */
        if (n > (1LL << 53) || n < -(1LL << 53))
        {
            if (item->hasRange && (n < item->rangeMin || n > item->rangeMax))
                return MODEL_ITEM_REFUSED;

            item->isSet = 1;

            if (n == item->number)
                return MODEL_ITEM_SET;

            item->number = n;
            return MODEL_ITEM_CHANGED;
        }

        value.number = (double)n;
        break;

    case MODEL_ITEM_REAL:
        if (text.length == 0 || Pl_ParseDecimal(text.text, text.length, &value.number, &used) != DC_OK ||
            used != text.length)
            return MODEL_ITEM_REFUSED;

        break;

    default:
        return MODEL_ITEM_REFUSED;
    }

    return ModelItem_Set(item, &value);
}

void ModelItem_Init(ModelItem *item, const ModelItemDef *def)
{
    Dc_memset(item, 0, sizeof(*item));
    item->def = def;
    item->type = def->type;
    item->isPublic = def->isPublic;
    item->refreshS = -1;
    item->hasRange = def->hasRange;
    item->rangeMin = def->rangeMin;
    item->rangeMax = def->rangeMax;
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

/* A time in its format, into ss. */
static void modelTimeText(const ModelItem *item, U_SStream *ss)
{
    char text[DC_TIME_TEXT_LENGTH + 1];
    uint32_t length = DC_TIME_TEXT_LENGTH;

    DcTime_UtcText((uint64_t)item->number, text);

    if (item->def->timeFormat == MODEL_TIME_MINUTES)
        length = 16;

    U_sstream_put_strn(ss, text, length);

    if (item->def->timeFormat == MODEL_TIME_MILLISECONDS)
    {
        U_sstream_put_char(ss, '.');
        U_sstream_put_char(ss, (char)('0' + item->number / 100 % 10));
        U_sstream_put_char(ss, (char)('0' + item->number / 10 % 10));
        U_sstream_put_char(ss, (char)('0' + item->number % 10));
    }

    if (item->def->timeHasZ)
        U_sstream_put_char(ss, 'Z');
}

uint32_t ModelItem_Text(const ModelItem *item, char *out, uint32_t cap)
{
    char text[MODEL_VALUE_TEXT_MAX];
    char number[MODEL_VALUE_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));

    if (item->type == MODEL_ITEM_TIME && item->def->timeFormat != MODEL_TIME_NONE)
        modelTimeText(item, &ss);
    else if (item->type == MODEL_ITEM_BOOL && item->number != 0)
        U_sstream_put_str(&ss, "true");
    else if (item->type == MODEL_ITEM_BOOL)
        U_sstream_put_str(&ss, "false");
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        U_sstream_put_longlong(&ss, item->number);
    else if (item->type == MODEL_ITEM_REAL && JsonWrite_DoubleText(item->real, number, sizeof(number)) > 0)
        U_sstream_put_str(&ss, number);
    else if (item->type == MODEL_ITEM_STRING)
        U_sstream_put_strn(&ss, DC_TEXT_GET(item->text).text, DC_TEXT_GET(item->text).length);
    else
        U_sstream_put_char(&ss, '?');

    return modelCopyCut(text, U_sstream_pos(&ss), out, cap);
}
