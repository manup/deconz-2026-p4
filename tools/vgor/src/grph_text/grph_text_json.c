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

#define GRPH_JSON_TOKENS_MAX (1024u * 1024u)
#define GRPH_JSON_DEPTH_MAX 256
#define GRPH_DIGITS_MAX 32

static int grphIsBegin(const cj_token *token)
{
    return token->type == CJ_TOKEN_OBJECT_BEG || token->type == CJ_TOKEN_ARRAY_BEG;
}

static int grphIsEnd(const cj_token *token)
{
    return token->type == CJ_TOKEN_OBJECT_END || token->type == CJ_TOKEN_ARRAY_END;
}

static int grphIsSeparator(const cj_token *token)
{
    return token->type == CJ_TOKEN_ITEM_SEP || token->type == CJ_TOKEN_NAME_SEP;
}

/* Where each object and array ends, by a walk with a stack of those still open. */
static DcStatus grphFindEnds(GrphJson *json, Arena *arena)
{
    uint32_t open[GRPH_JSON_DEPTH_MAX];
    uint32_t depth = 0;
    uint32_t i;

    json->ends = Arena_Alloc(arena, (json->count + 1) * (uint32_t)sizeof(uint32_t), 8);

    if (!json->ends)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < json->count; i++)
    {
        json->ends[i] = i;

        if (grphIsBegin(&json->tokens[i]))
        {
            if (depth == GRPH_JSON_DEPTH_MAX)
                return DC_ERR_INVALID;

            open[depth] = i;
            depth++;
        }
        else if (grphIsEnd(&json->tokens[i]))
        {
            if (depth == 0)
                return DC_ERR_INVALID;

            depth--;
            json->ends[open[depth]] = i;
        }
    }

    if (depth != 0)
        return DC_ERR_INVALID;

    return DC_OK;
}

DcStatus GrphTextJson_Parse(GrphJson *json, DcStr text, Arena *arena)
{
    cj_ctx ctx;
    uint32_t capacity = text.length + 2;

    if (capacity > GRPH_JSON_TOKENS_MAX)
        capacity = GRPH_JSON_TOKENS_MAX;

    Dc_memset(json, 0, sizeof(*json));
    json->text = text.text;
    json->length = text.length;
    json->tokens = Arena_Alloc(arena, capacity * (uint32_t)sizeof(cj_token), 8);

    if (!json->tokens)
        return DC_ERR_NO_SPACE;

    cj_parse_init(&ctx, text.text, text.length, json->tokens, capacity);
    cj_parse(&ctx);

    if (ctx.status == CJ_PARSE_TOKENS_EXHAUSTED)
        return DC_ERR_NO_SPACE;

    if (ctx.status != CJ_OK || ctx.tokens_pos == 0)
        return DC_ERR_INVALID;

    json->count = (uint32_t)ctx.tokens_pos;
    return grphFindEnds(json, arena);
}

uint32_t GrphTextJson_Root(const GrphJson *json)
{
    if (json->count == 0)
        return GRPH_JSON_NONE;

    return 0;
}

static DcStr grphRaw(const GrphJson *json, uint32_t value)
{
    const cj_token *token = &json->tokens[value];

    return DcStr_Make(json->text + token->pos, (uint32_t)token->len);
}

GrphJsonType GrphTextJson_Type(const GrphJson *json, uint32_t value)
{
    DcStr raw;

    if (value == GRPH_JSON_NONE || value >= json->count)
        return GRPH_JSON_ABSENT;

    switch (json->tokens[value].type)
    {
    case CJ_TOKEN_OBJECT_BEG:
        return GRPH_JSON_OBJECT;

    case CJ_TOKEN_ARRAY_BEG:
        return GRPH_JSON_ARRAY;

    case CJ_TOKEN_STRING:
        return GRPH_JSON_STRING;

    case CJ_TOKEN_PRIMITIVE:
        raw = grphRaw(json, value);

        if (DcStr_EqualText(raw, "true"))
            return GRPH_JSON_TRUE;

        if (DcStr_EqualText(raw, "false"))
            return GRPH_JSON_FALSE;

        if (DcStr_EqualText(raw, "null"))
            return GRPH_JSON_NULL;

        return GRPH_JSON_NUMBER;

    default:
        return GRPH_JSON_ABSENT;
    }
}

uint32_t GrphTextJson_Offset(const GrphJson *json, uint32_t value)
{
    if (value >= json->count)
        return 0;

    if (json->tokens[value].type == CJ_TOKEN_STRING)
        return (uint32_t)json->tokens[value].pos - 1;

    return (uint32_t)json->tokens[value].pos;
}

/* The token after a value, past its contents when it is an object or an array. */
static uint32_t grphAfter(const GrphJson *json, uint32_t value)
{
    if (grphIsBegin(&json->tokens[value]))
        return json->ends[value] + 1;

    return value + 1;
}

uint32_t GrphTextJson_First(const GrphJson *json, uint32_t container)
{
    uint32_t first;

    if (GrphTextJson_Type(json, container) != GRPH_JSON_OBJECT && GrphTextJson_Type(json, container) != GRPH_JSON_ARRAY)
        return GRPH_JSON_NONE;

    first = container + 1;

    if (first >= json->ends[container])
        return GRPH_JSON_NONE;

    return first;
}

uint32_t GrphTextJson_Value(const GrphJson *json, uint32_t key)
{
    if (key + 2 >= json->count || json->tokens[key + 1].type != CJ_TOKEN_NAME_SEP)
        return GRPH_JSON_NONE;

    return key + 2;
}

uint32_t GrphTextJson_Next(const GrphJson *json, uint32_t container, uint32_t item)
{
    uint32_t next;

    if (item == GRPH_JSON_NONE)
        return GRPH_JSON_NONE;

    if (json->tokens[container].type == CJ_TOKEN_OBJECT_BEG)
        item = GrphTextJson_Value(json, item);

    if (item == GRPH_JSON_NONE)
        return GRPH_JSON_NONE;

    next = grphAfter(json, item);

    while (next < json->ends[container] && grphIsSeparator(&json->tokens[next]))
        next++;

    if (next >= json->ends[container])
        return GRPH_JSON_NONE;

    return next;
}

uint32_t GrphTextJson_Member(const GrphJson *json, uint32_t object, const char *name)
{
    uint32_t key;

    if (GrphTextJson_Type(json, object) != GRPH_JSON_OBJECT)
        return GRPH_JSON_NONE;

    for (key = GrphTextJson_First(json, object); key != GRPH_JSON_NONE; key = GrphTextJson_Next(json, object, key))
    {
        if (DcStr_EqualText(grphRaw(json, key), name))
            return GrphTextJson_Value(json, key);
    }

    return GRPH_JSON_NONE;
}

uint32_t GrphTextJson_At(const GrphJson *json, uint32_t array, uint32_t index)
{
    uint32_t item;
    uint32_t i = 0;

    if (GrphTextJson_Type(json, array) != GRPH_JSON_ARRAY)
        return GRPH_JSON_NONE;

    for (item = GrphTextJson_First(json, array); item != GRPH_JSON_NONE; item = GrphTextJson_Next(json, array, item))
    {
        if (i == index)
            return item;

        i++;
    }

    return GRPH_JSON_NONE;
}

uint32_t GrphTextJson_Count(const GrphJson *json, uint32_t container)
{
    uint32_t item;
    uint32_t count = 0;

    for (item = GrphTextJson_First(json, container); item != GRPH_JSON_NONE;
         item = GrphTextJson_Next(json, container, item))
        count++;

    return count;
}

static int grphHexDigit(char c, uint32_t *value)
{
    if (c >= '0' && c <= '9')
        *value = (uint32_t)(c - '0');
    else if (c >= 'a' && c <= 'f')
        *value = (uint32_t)(c - 'a' + 10);
    else if (c >= 'A' && c <= 'F')
        *value = (uint32_t)(c - 'A' + 10);
    else
        return 0;

    return 1;
}

/* The four hex digits of a \u escape at raw's offset at. */
static int grphHexUnit(DcStr raw, uint32_t at, uint32_t *unit)
{
    uint32_t digit;
    uint32_t i;

    *unit = 0;

    if (at + 4 > raw.length)
        return 0;

    for (i = 0; i < 4; i++)
    {
        if (!grphHexDigit(raw.text[at + i], &digit))
            return 0;

        *unit = (*unit << 4) | digit;
    }

    return 1;
}

/* An escape at raw's offset at, past its backslash, written as UTF-8; how many octets it
   took, 0 when it is no escape. A surrogate without its pair is written as U+FFFD, as
   JavaScript's TextEncoder writes it. */
static uint32_t grphUnescape(DcStr raw, uint32_t at, U_SStream *ss)
{
    static const char plain[] = "\"\\/bfnrt";
    static const char meant[] = "\"\\/\b\f\n\r\t";
    uint32_t unit;
    uint32_t low;
    uint32_t i;

    for (i = 0; i < sizeof(plain) - 1; i++)
    {
        if (raw.text[at] == plain[i])
        {
            U_sstream_put_char(ss, meant[i]);
            return 1;
        }
    }

    if (raw.text[at] != 'u' || !grphHexUnit(raw, at + 1, &unit))
        return 0;

    if (unit >= 0xD800 && unit < 0xDC00 && at + 11 <= raw.length && raw.text[at + 5] == '\\' &&
        raw.text[at + 6] == 'u' && grphHexUnit(raw, at + 7, &low) && low >= 0xDC00 && low < 0xE000)
    {
        U_sstream_put_utf8(ss, 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00));
        return 11;
    }

    if (unit >= 0xD800 && unit < 0xE000)
        unit = 0xFFFD;

    U_sstream_put_utf8(ss, unit);
    return 5;
}

DcStatus GrphTextJson_String(const GrphJson *json, uint32_t value, Arena *arena, DcStr *out)
{
    DcStr raw;
    U_SStream ss;
    char *text;
    uint32_t at = 0;
    uint32_t took;

    if (value >= json->count || json->tokens[value].type != CJ_TOKEN_STRING)
        return DC_ERR_INVALID;

    raw = grphRaw(json, value);
    *out = raw;

    if (!DcStr_Contains(raw, DC_STR("\\")))
        return DC_OK;

    text = Arena_Alloc(arena, raw.length + 1, 1);

    if (!text)
        return DC_ERR_NO_SPACE;

    U_sstream_init(&ss, text, raw.length + 1);

    while (at < raw.length)
    {
        if (raw.text[at] != '\\')
        {
            U_sstream_put_char(&ss, raw.text[at]);
            at++;
            continue;
        }

        took = grphUnescape(raw, at + 1, &ss);

        if (took == 0)
            return DC_ERR_INVALID;

        at += 1 + took;
    }

    *out = DcStr_Make(text, U_sstream_pos(&ss));
    return DC_OK;
}

int GrphTextJson_Number(const GrphJson *json, uint32_t value, double *out)
{
    DcStr raw;
    uint32_t used;

    if (GrphTextJson_Type(json, value) != GRPH_JSON_NUMBER)
        return 0;

    raw = grphRaw(json, value);
    return Pl_ParseDecimal(raw.text, raw.length, out, &used) == DC_OK && used == raw.length;
}

int GrphTextJson_IsTruthy(const GrphJson *json, uint32_t value)
{
    double number;

    switch (GrphTextJson_Type(json, value))
    {
    case GRPH_JSON_ABSENT:
    case GRPH_JSON_NULL:
    case GRPH_JSON_FALSE:
        return 0;

    case GRPH_JSON_NUMBER:
        return GrphTextJson_Number(json, value, &number) && number != 0.0;

    case GRPH_JSON_STRING:
        return json->tokens[value].len != 0;

    default:
        return 1;
    }
}

static void grphPutZeros(U_SStream *ss, int32_t count)
{
    int32_t i;

    for (i = 0; i < count; i++)
        U_sstream_put_char(ss, '0');
}

void GrphTextJson_PutNumber(U_SStream *ss, double value)
{
    char digits[GRPH_DIGITS_MAX];
    uint32_t k;
    int32_t n;

    if (value == 0.0)
    {
        U_sstream_put_char(ss, '0');
        return;
    }

    if (value < 0.0)
    {
        U_sstream_put_char(ss, '-');
        value = -value;
    }

    if (Pl_ShortestDigits(value, digits, sizeof(digits), &k, &n) != DC_OK)
    {
        U_sstream_put_str(ss, "null");
        return;
    }

    if ((int32_t)k <= n && n <= 21)
    {
        U_sstream_put_strn(ss, digits, k);
        grphPutZeros(ss, n - (int32_t)k);
    }
    else if (n > 0 && n <= 21)
    {
        U_sstream_put_strn(ss, digits, (unsigned)n);
        U_sstream_put_char(ss, '.');
        U_sstream_put_strn(ss, digits + n, k - (uint32_t)n);
    }
    else if (n > -6 && n <= 0)
    {
        U_sstream_put_str(ss, "0.");
        grphPutZeros(ss, -n);
        U_sstream_put_strn(ss, digits, k);
    }
    else
    {
        U_sstream_put_char(ss, digits[0]);

        if (k > 1)
        {
            U_sstream_put_char(ss, '.');
            U_sstream_put_strn(ss, digits + 1, k - 1);
        }

        U_sstream_put_char(ss, 'e');

        if (n - 1 >= 0)
            U_sstream_put_char(ss, '+');

        U_sstream_put_long(ss, n - 1);
    }
}

void GrphTextJson_PutString(U_SStream *ss, DcStr text)
{
    static const char hex[] = "0123456789abcdef";
    uint8_t c;
    uint32_t i;

    U_sstream_put_char(ss, '"');

    for (i = 0; i < text.length; i++)
    {
        c = (uint8_t)text.text[i];

        if (c == '"' || c == '\\')
        {
            U_sstream_put_char(ss, '\\');
            U_sstream_put_char(ss, (char)c);
        }
        else if (c == '\b')
        {
            U_sstream_put_str(ss, "\\b");
        }
        else if (c == '\f')
        {
            U_sstream_put_str(ss, "\\f");
        }
        else if (c == '\n')
        {
            U_sstream_put_str(ss, "\\n");
        }
        else if (c == '\r')
        {
            U_sstream_put_str(ss, "\\r");
        }
        else if (c == '\t')
        {
            U_sstream_put_str(ss, "\\t");
        }
        else if (c < 0x20)
        {
            U_sstream_put_str(ss, "\\u00");
            U_sstream_put_char(ss, hex[c >> 4]);
            U_sstream_put_char(ss, hex[c & 0x0F]);
        }
        else
        {
            U_sstream_put_char(ss, (char)c);
        }
    }

    U_sstream_put_char(ss, '"');
}
