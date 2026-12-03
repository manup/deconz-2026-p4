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
#include "jsjson.h"

#define JSJSON_TOKENS_MAX (1024u * 1024u)
#define JSJSON_DEPTH_MAX 256

static int jsjsonIsBegin(const cj_token *token)
{
    return token->type == CJ_TOKEN_OBJECT_BEG || token->type == CJ_TOKEN_ARRAY_BEG;
}

static int jsjsonIsEnd(const cj_token *token)
{
    return token->type == CJ_TOKEN_OBJECT_END || token->type == CJ_TOKEN_ARRAY_END;
}

static int jsjsonIsSeparator(const cj_token *token)
{
    return token->type == CJ_TOKEN_ITEM_SEP || token->type == CJ_TOKEN_NAME_SEP;
}

/* Where each object and array ends, by a walk with a stack of those still open. */
static DcStatus jsjsonFindEnds(JsJson *json, Arena *arena)
{
    uint32_t open[JSJSON_DEPTH_MAX];
    uint32_t depth = 0;
    uint32_t i;

    json->ends = Arena_Alloc(arena, (json->count + 1) * (uint32_t)sizeof(uint32_t), 8);

    if (!json->ends)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < json->count; i++)
    {
        json->ends[i] = i;

        if (jsjsonIsBegin(&json->tokens[i]))
        {
            if (depth == JSJSON_DEPTH_MAX)
                return DC_ERR_INVALID;

            open[depth] = i;
            depth++;
        }
        else if (jsjsonIsEnd(&json->tokens[i]))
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

DcStatus JsJson_Parse(JsJson *json, DcStr text, Arena *arena)
{
    cj_ctx ctx;
    uint32_t capacity = text.length + 2;

    if (capacity > JSJSON_TOKENS_MAX)
        capacity = JSJSON_TOKENS_MAX;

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
    return jsjsonFindEnds(json, arena);
}

uint32_t JsJson_Root(const JsJson *json)
{
    if (json->count == 0)
        return JSJSON_NONE;

    return 0;
}

static DcStr jsjsonRaw(const JsJson *json, uint32_t value)
{
    const cj_token *token = &json->tokens[value];

    return DcStr_Make(json->text + token->pos, (uint32_t)token->len);
}

JsJsonType JsJson_Type(const JsJson *json, uint32_t value)
{
    DcStr raw;

    if (value == JSJSON_NONE || value >= json->count)
        return JSJSON_ABSENT;

    switch (json->tokens[value].type)
    {
    case CJ_TOKEN_OBJECT_BEG:
        return JSJSON_OBJECT;

    case CJ_TOKEN_ARRAY_BEG:
        return JSJSON_ARRAY;

    case CJ_TOKEN_STRING:
        return JSJSON_STRING;

    case CJ_TOKEN_PRIMITIVE:
        raw = jsjsonRaw(json, value);

        if (DcStr_EqualText(raw, "true"))
            return JSJSON_TRUE;

        if (DcStr_EqualText(raw, "false"))
            return JSJSON_FALSE;

        if (DcStr_EqualText(raw, "null"))
            return JSJSON_NULL;

        return JSJSON_NUMBER;

    default:
        return JSJSON_ABSENT;
    }
}

uint32_t JsJson_Offset(const JsJson *json, uint32_t value)
{
    if (value >= json->count)
        return 0;

    if (json->tokens[value].type == CJ_TOKEN_STRING)
        return (uint32_t)json->tokens[value].pos - 1;

    return (uint32_t)json->tokens[value].pos;
}

/* The token after a value, past its contents when it is an object or an array. */
static uint32_t jsjsonAfter(const JsJson *json, uint32_t value)
{
    if (jsjsonIsBegin(&json->tokens[value]))
        return json->ends[value] + 1;

    return value + 1;
}

uint32_t JsJson_First(const JsJson *json, uint32_t container)
{
    uint32_t first;

    if (JsJson_Type(json, container) != JSJSON_OBJECT && JsJson_Type(json, container) != JSJSON_ARRAY)
        return JSJSON_NONE;

    first = container + 1;

    if (first >= json->ends[container])
        return JSJSON_NONE;

    return first;
}

uint32_t JsJson_Value(const JsJson *json, uint32_t key)
{
    if (key + 2 >= json->count || json->tokens[key + 1].type != CJ_TOKEN_NAME_SEP)
        return JSJSON_NONE;

    return key + 2;
}

uint32_t JsJson_Next(const JsJson *json, uint32_t container, uint32_t item)
{
    uint32_t next;

    if (item == JSJSON_NONE)
        return JSJSON_NONE;

    if (json->tokens[container].type == CJ_TOKEN_OBJECT_BEG)
        item = JsJson_Value(json, item);

    if (item == JSJSON_NONE)
        return JSJSON_NONE;

    next = jsjsonAfter(json, item);

    while (next < json->ends[container] && jsjsonIsSeparator(&json->tokens[next]))
        next++;

    if (next >= json->ends[container])
        return JSJSON_NONE;

    return next;
}

uint32_t JsJson_Member(const JsJson *json, uint32_t object, const char *name)
{
    uint32_t key;

    if (JsJson_Type(json, object) != JSJSON_OBJECT)
        return JSJSON_NONE;

    for (key = JsJson_First(json, object); key != JSJSON_NONE; key = JsJson_Next(json, object, key))
    {
        if (DcStr_EqualText(jsjsonRaw(json, key), name))
            return JsJson_Value(json, key);
    }

    return JSJSON_NONE;
}

uint32_t JsJson_At(const JsJson *json, uint32_t array, uint32_t index)
{
    uint32_t item;
    uint32_t i = 0;

    if (JsJson_Type(json, array) != JSJSON_ARRAY)
        return JSJSON_NONE;

    for (item = JsJson_First(json, array); item != JSJSON_NONE; item = JsJson_Next(json, array, item))
    {
        if (i == index)
            return item;

        i++;
    }

    return JSJSON_NONE;
}

uint32_t JsJson_Count(const JsJson *json, uint32_t container)
{
    uint32_t item;
    uint32_t count = 0;

    for (item = JsJson_First(json, container); item != JSJSON_NONE;
         item = JsJson_Next(json, container, item))
        count++;

    return count;
}

static int jsjsonHexDigit(char c, uint32_t *value)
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
static int jsjsonHexUnit(DcStr raw, uint32_t at, uint32_t *unit)
{
    uint32_t digit;
    uint32_t i;

    *unit = 0;

    if (at + 4 > raw.length)
        return 0;

    for (i = 0; i < 4; i++)
    {
        if (!jsjsonHexDigit(raw.text[at + i], &digit))
            return 0;

        *unit = (*unit << 4) | digit;
    }

    return 1;
}

/* An escape at raw's offset at, past its backslash, written as UTF-8; how many octets it
   took, 0 when it is no escape. A surrogate without its pair is written as U+FFFD, as
   JavaScript's TextEncoder writes it. */
static uint32_t jsjsonUnescape(DcStr raw, uint32_t at, U_SStream *ss)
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

    if (raw.text[at] != 'u' || !jsjsonHexUnit(raw, at + 1, &unit))
        return 0;

    if (unit >= 0xD800 && unit < 0xDC00 && at + 11 <= raw.length && raw.text[at + 5] == '\\' &&
        raw.text[at + 6] == 'u' && jsjsonHexUnit(raw, at + 7, &low) && low >= 0xDC00 && low < 0xE000)
    {
        U_sstream_put_utf8(ss, 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00));
        return 11;
    }

    if (unit >= 0xD800 && unit < 0xE000)
        unit = 0xFFFD;

    U_sstream_put_utf8(ss, unit);
    return 5;
}

DcStatus JsJson_String(const JsJson *json, uint32_t value, Arena *arena, DcStr *out)
{
    DcStr raw;
    U_SStream ss;
    char *text;
    uint32_t at = 0;
    uint32_t took;

    if (value >= json->count || json->tokens[value].type != CJ_TOKEN_STRING)
        return DC_ERR_INVALID;

    raw = jsjsonRaw(json, value);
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

        took = jsjsonUnescape(raw, at + 1, &ss);

        if (took == 0)
            return DC_ERR_INVALID;

        at += 1 + took;
    }

    *out = DcStr_Make(text, U_sstream_pos(&ss));
    return DC_OK;
}

int JsJson_Number(const JsJson *json, uint32_t value, double *out)
{
    DcStr raw;
    uint32_t used;

    if (JsJson_Type(json, value) != JSJSON_NUMBER)
        return 0;

    raw = jsjsonRaw(json, value);
    return Pl_ParseDecimal(raw.text, raw.length, out, &used) == DC_OK && used == raw.length;
}

int JsJson_IsTruthy(const JsJson *json, uint32_t value)
{
    double number;

    switch (JsJson_Type(json, value))
    {
    case JSJSON_ABSENT:
    case JSJSON_NULL:
    case JSJSON_FALSE:
        return 0;

    case JSJSON_NUMBER:
        return JsJson_Number(json, value, &number) && number != 0.0;

    case JSJSON_STRING:
        return json->tokens[value].len != 0;

    default:
        return 1;
    }
}

