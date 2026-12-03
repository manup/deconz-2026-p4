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
#include "pl.h"
#include "u_sstream_ex.h"
#include "grph_text_inner.h"

static const char *const s_faults[GRPH_TEXT_FAULT_COUNT] = {
    "compiled",
    "not JSON",
    "\"grph\" is not 0",
    "a key of no meaning here",
    "a key given twice",
    "a value of the wrong type",
    "a number its field cannot hold",
    "an id no whole number from 1 to 2^32 - 1",
    "an id given twice",
    "a name given to two objects of its kind",
    "names no object of a kind it may name",
    "names objects of two kinds it may name; rename one",
    "no value of its enumeration",
    "a segment not line, move, arc, circle or cubic",
    "no property of that name",
    "no input of that name in its symbol",
    "no state of that name in its machine",
    "no timeline of that name in its symbol",
    "a machine without its initial state",
    "too large for vgor's memory"
};

const char *GrphText_FaultText(GrphTextFault fault)
{
    return s_faults[fault];
}

DcStatus GrphTextValue_Refuse(GrphCompiling *c, GrphTextFault fault, uint32_t value)
{
    c->fault->fault = fault;
    c->fault->at = JsJson_Offset(c->json, value);
    return DC_ERR_INVALID;
}

DcStatus GrphTextValue_NoRoom(GrphCompiling *c)
{
    c->fault->fault = GRPH_TEXT_FAULT_TOO_LARGE;
    c->fault->at = 0;
    return DC_ERR_INVALID;
}

uint32_t GrphTextValue_Member(const GrphCompiling *c, uint32_t object, const char *name)
{
    return JsJson_Member(c->json, object, name);
}

JsJsonType GrphTextValue_Type(const GrphCompiling *c, uint32_t value)
{
    return JsJson_Type(c->json, value);
}

int GrphTextValue_IsNullish(const GrphCompiling *c, uint32_t value)
{
    return GrphTextValue_Type(c, value) == JSJSON_ABSENT || GrphTextValue_Type(c, value) == JSJSON_NULL;
}

double GrphTextValue_Round(double value)
{
    double whole = Pl_Floor(value);

    if (value - whole >= 0.5)
        whole += 1.0;

    return whole;
}

DcStatus GrphTextValue_Known(GrphCompiling *c, uint32_t object, const char *const *keys, uint32_t keyCount)
{
    uint32_t seen = 0;
    uint32_t key;
    uint32_t i;
    DcStr name;

    for (key = JsJson_First(c->json, object); key != JSJSON_NONE; key = JsJson_Next(c->json, object, key))
    {
        name = DcStr_Make(c->json->text + c->json->tokens[key].pos, (uint32_t)c->json->tokens[key].len);

        for (i = 0; i < keyCount && !DcStr_EqualText(name, keys[i]); i++)
            continue;

        if (i == keyCount)
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_KEY_UNKNOWN, key);

        if (seen & (1u << i))
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_KEY_TWICE, key);

        seen |= 1u << i;
    }

    return DC_OK;
}

DcStatus GrphTextValue_KnownObject(GrphCompiling *c, uint32_t object, const char *const *keys, uint32_t keyCount)
{
    if (GrphTextValue_Type(c, object) != JSJSON_OBJECT)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, object);

    return GrphTextValue_Known(c, object, keys, keyCount);
}

DcStatus GrphTextValue_NumberOr(GrphCompiling *c, uint32_t value, double fallback, double *out)
{
    *out = fallback;

    if (!JsJson_IsTruthy(c->json, value))
        return DC_OK;

    if (!JsJson_Number(c->json, value, out))
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    return DC_OK;
}

DcStatus GrphTextValue_NumberNullish(GrphCompiling *c, uint32_t value, double fallback, double *out)
{
    *out = fallback;

    if (GrphTextValue_IsNullish(c, value))
        return DC_OK;

    if (!JsJson_Number(c->json, value, out))
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    return DC_OK;
}

DcStatus GrphTextValue_Fit(GrphCompiling *c, uint32_t value, double number, GrphType type, uint32_t *out)
{
    double low = 0.0;
    double high = 4294967295.0;

    switch (type)
    {
    case GRPH_TYPE_U8:
        high = 255.0;
        break;

    case GRPH_TYPE_U16:
        high = 65535.0;
        break;

    case GRPH_TYPE_I16:
        low = -32768.0;
        high = 32767.0;
        break;

    case GRPH_TYPE_I32:
        low = -2147483648.0;
        high = 2147483647.0;
        break;

    case GRPH_TYPE_U32:
    case GRPH_TYPE_TEXT:
        break;
    }

    if (!(number >= low && number <= high) || Pl_Floor(number) != number)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_RANGE, value);

    if (number < 0.0)
        *out = (uint32_t)(int32_t)number;
    else
        *out = (uint32_t)number;

    return DC_OK;
}

DcStatus GrphTextValue_Whole(GrphCompiling *c, uint32_t value, GrphType type, uint32_t *out)
{
    double number;
    DcStatus status = GrphTextValue_NumberOr(c, value, 0.0, &number);

    if (status != DC_OK)
        return status;

    return GrphTextValue_Fit(c, value, number, type, out);
}

DcStatus GrphTextValue_Scaled(GrphCompiling *c, uint32_t value, double number, double scale, GrphType type, uint32_t *out)
{
    return GrphTextValue_Fit(c, value, GrphTextValue_Round(number * scale), type, out);
}

DcStatus GrphTextValue_NumberScaled(GrphCompiling *c, uint32_t value, double fallback, double scale, GrphType type,
                                 uint32_t *out)
{
    double number;
    DcStatus status = GrphTextValue_NumberOr(c, value, fallback, &number);

    if (status != DC_OK)
        return status;

    return GrphTextValue_Scaled(c, value, number, scale, type, out);
}

DcStatus GrphTextValue_ScaledOrZero(GrphCompiling *c, uint32_t value, double scale, GrphType type, uint32_t *out)
{
    double number = 0.0;

    if (!GrphTextValue_IsNullish(c, value) && !JsJson_Number(c->json, value, &number))
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    return GrphTextValue_Scaled(c, value, number, scale, type, out);
}

DcStatus GrphTextValue_String(GrphCompiling *c, uint32_t value, DcStr *out)
{
    DcStatus status = JsJson_String(c->json, value, c->arena, out);

    if (status == DC_ERR_NO_SPACE)
        return GrphTextValue_NoRoom(c);

    if (status != DC_OK)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);

    return DC_OK;
}

DcStatus GrphTextValue_Text(GrphCompiling *c, uint32_t value, DcStr text, uint32_t *index)
{
    GrphDoc *doc = c->doc;

    *index = 0;

    if (text.length == 0)
        return DC_OK;

    if (text.length > GRPH_TEXT_OCTETS_MAX)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_RANGE, value);

    if (doc->textCount == c->textCapacity)
        return GrphTextValue_NoRoom(c);

    doc->texts[doc->textCount] = text;
    *index = doc->textCount;
    doc->textCount++;
    return DC_OK;
}

DcStatus GrphTextValue_StringOr(GrphCompiling *c, uint32_t value, uint32_t *index)
{
    DcStr text;
    DcStatus status;

    *index = 0;

    if (!JsJson_IsTruthy(c->json, value))
        return DC_OK;

    status = GrphTextValue_String(c, value, &text);

    if (status != DC_OK)
        return status;

    return GrphTextValue_Text(c, value, text, index);
}

/* The value of name in a chunk's field's enumeration. */
static int grphEnumValue(GrphChunk chunk, const char *field, DcStr name, uint8_t *out)
{
    const GrphEnum *enums;
    uint32_t count;
    uint32_t e;
    uint32_t i;

    enums = Grph_Enums(&count);

    for (e = 0; e < count; e++)
    {
        if (enums[e].chunk != chunk || !Dc_streq(enums[e].field, field))
            continue;

        for (i = 0; i < enums[e].count; i++)
        {
            if (enums[e].names[i] && DcStr_EqualText(name, enums[e].names[i]))
            {
                *out = (uint8_t)i;
                return 1;
            }
        }
    }

    return 0;
}

static DcStatus grphEnumOf(GrphCompiling *c, uint32_t value, const char *fallback, int isFallback, GrphChunk chunk,
                           const char *field, uint8_t *out)
{
    DcStr name;
    DcStatus status;

    if (isFallback && grphEnumValue(chunk, field, DcStr_Bounded(fallback, GRPH_TEXT_OCTETS_MAX), out))
        return DC_OK;

    if (GrphTextValue_Type(c, value) != JSJSON_STRING)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_ENUM, value);

    status = GrphTextValue_String(c, value, &name);

    if (status != DC_OK)
        return status;

    if (!grphEnumValue(chunk, field, name, out))
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_ENUM, value);

    return DC_OK;
}

DcStatus GrphTextValue_Enum(GrphCompiling *c, uint32_t value, const char *fallback, GrphChunk chunk, const char *field,
                            uint8_t *out)
{
    return grphEnumOf(c, value, fallback, fallback && !JsJson_IsTruthy(c->json, value), chunk, field, out);
}

DcStatus GrphTextValue_EnumOrAbsent(GrphCompiling *c, uint32_t value, const char *fallback, GrphChunk chunk,
                                    const char *field, uint8_t *out)
{
    return grphEnumOf(c, value, fallback, GrphTextValue_Type(c, value) == JSJSON_ABSENT, chunk, field, out);
}

DcStatus GrphTextValue_StringOf(GrphCompiling *c, uint32_t value, uint32_t *index)
{
    char digits[32];
    char *copy;
    U_SStream ss;
    double number;
    DcStr text;
    DcStatus status;

    switch (GrphTextValue_Type(c, value))
    {
    case JSJSON_STRING:
        status = GrphTextValue_String(c, value, &text);

        if (status != DC_OK)
            return status;

        return GrphTextValue_Text(c, value, text, index);

    case JSJSON_NUMBER:
        if (!JsJson_Number(c->json, value, &number))
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_RANGE, value);

        U_sstream_init(&ss, digits, sizeof(digits));
        JsJson_PutNumber(&ss, number);
        copy = Arena_Alloc(c->arena, U_sstream_pos(&ss), 1);

        if (!copy)
            return GrphTextValue_NoRoom(c);

        Dc_memcpy(copy, digits, U_sstream_pos(&ss));
        return GrphTextValue_Text(c, value, DcStr_Make(copy, U_sstream_pos(&ss)), index);

    case JSJSON_TRUE:
        return GrphTextValue_Text(c, value, DC_STR("true"), index);

    case JSJSON_FALSE:
        return GrphTextValue_Text(c, value, DC_STR("false"), index);

    case JSJSON_NULL:
        return GrphTextValue_Text(c, value, DC_STR("null"), index);

    case JSJSON_ABSENT:
        return GrphTextValue_Text(c, value, DC_STR("undefined"), index);

    default:
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_TYPE, value);
    }
}
