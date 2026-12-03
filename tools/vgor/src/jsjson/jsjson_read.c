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

#define JSJSON_DEPTH_MAX 256
#define JSJSON_TOKENS_MIN 8          /* the fewest CJ parses with */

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

/* What a container waits for next: its tokens alternate as JSON's grammar has them. */
typedef enum JsJsonExpect
{
    JSJSON_EXPECT_KEY_OR_END = 0,   /* after { */
    JSJSON_EXPECT_KEY,              /* after a comma in an object */
    JSJSON_EXPECT_COLON,
    JSJSON_EXPECT_VALUE,            /* after a colon, or a comma in an array */
    JSJSON_EXPECT_VALUE_OR_END,     /* after [ */
    JSJSON_EXPECT_COMMA_OR_END
} JsJsonExpect;

typedef struct JsJsonWalk
{
    uint32_t open[JSJSON_DEPTH_MAX];
    uint8_t expect[JSJSON_DEPTH_MAX];
    uint32_t depth;
    int isRootDone;
} JsJsonWalk;

static int jsjsonIsValue(const cj_token *token)
{
    return token->type == CJ_TOKEN_STRING || token->type == CJ_TOKEN_PRIMITIVE || jsjsonIsBegin(token);
}

/* A value whole: its container waits for a comma or its end next; the root is done. */
static void jsjsonValueDone(JsJsonWalk *walk)
{
    if (walk->depth == 0)
        walk->isRootDone = 1;
    else
        walk->expect[walk->depth - 1] = JSJSON_EXPECT_COMMA_OR_END;
}

/* One token, in its place or not. */
static int jsjsonStep(JsJson *json, JsJsonWalk *walk, uint32_t i)
{
    const cj_token *token = &json->tokens[i];
    uint8_t *expect;
    int isObject;

    if (walk->isRootDone)
        return 0;

    if (walk->depth == 0)
    {
        if (!jsjsonIsValue(token))
            return 0;
    }
    else
    {
        expect = &walk->expect[walk->depth - 1];
        isObject = json->tokens[walk->open[walk->depth - 1]].type == CJ_TOKEN_OBJECT_BEG;

        if ((*expect == JSJSON_EXPECT_KEY_OR_END || *expect == JSJSON_EXPECT_KEY) && token->type == CJ_TOKEN_STRING)
        {
            *expect = JSJSON_EXPECT_COLON;
            return 1;
        }

        if (*expect == JSJSON_EXPECT_COLON)
        {
            *expect = JSJSON_EXPECT_VALUE;
            return token->type == CJ_TOKEN_NAME_SEP;
        }

        if (*expect == JSJSON_EXPECT_COMMA_OR_END && token->type == CJ_TOKEN_ITEM_SEP)
        {
            *expect = JSJSON_EXPECT_VALUE;

            if (isObject)
                *expect = JSJSON_EXPECT_KEY;

            return 1;
        }

        if (jsjsonIsEnd(token))
        {
            if (*expect != JSJSON_EXPECT_COMMA_OR_END && *expect != JSJSON_EXPECT_KEY_OR_END &&
                *expect != JSJSON_EXPECT_VALUE_OR_END)
                return 0;

            if (isObject != (token->type == CJ_TOKEN_OBJECT_END))
                return 0;

            walk->depth--;
            json->ends[walk->open[walk->depth]] = i;
            jsjsonValueDone(walk);
            return 1;
        }

        if ((*expect != JSJSON_EXPECT_VALUE && *expect != JSJSON_EXPECT_VALUE_OR_END) || !jsjsonIsValue(token))
            return 0;
    }

    if (!jsjsonIsBegin(token))
    {
        jsjsonValueDone(walk);
        return 1;
    }

    if (walk->depth == JSJSON_DEPTH_MAX)
        return 0;

    walk->open[walk->depth] = i;
    walk->expect[walk->depth] = JSJSON_EXPECT_KEY_OR_END;

    if (token->type == CJ_TOKEN_ARRAY_BEG)
        walk->expect[walk->depth] = JSJSON_EXPECT_VALUE_OR_END;

    walk->depth++;
    return 1;
}

/* The tokens held to JSON's grammar, and where each object and array ends. */
static DcStatus jsjsonCheck(JsJson *json, Arena *arena)
{
    JsJsonWalk walk;
    uint32_t i;

    json->ends = Arena_Alloc(arena, (json->count + 1) * (uint32_t)sizeof(uint32_t), 8);

    if (!json->ends)
        return DC_ERR_NO_SPACE;

    walk.depth = 0;
    walk.isRootDone = 0;

    for (i = 0; i < json->count; i++)
    {
        json->ends[i] = i;

        if (!jsjsonStep(json, &walk, i))
            return DC_ERR_INVALID;
    }

    if (!walk.isRootDone)
        return DC_ERR_INVALID;

    return DC_OK;
}

static int jsjsonIsStructural(char c)
{
    return c == '{' || c == '}' || c == '[' || c == ']' || c == ',' || c == ':';
}

static int jsjsonIsSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/* How many tokens CJ makes of text at most: each structural character, string and run of
   anything else one. */
static uint64_t jsjsonCountTokens(DcStr text)
{
    uint64_t count = 0;
    uint32_t at = 0;

    while (at < text.length)
    {
        if (jsjsonIsSpace(text.text[at]))
        {
            at++;
            continue;
        }

        count++;

        if (jsjsonIsStructural(text.text[at]))
        {
            at++;
            continue;
        }

        if (text.text[at] == '"')
        {
            at++;

            while (at < text.length && text.text[at] != '"')
            {
                if (text.text[at] == '\\')
                    at++;

                at++;
            }

            at++;
            continue;
        }

        while (at < text.length && !jsjsonIsStructural(text.text[at]) && !jsjsonIsSpace(text.text[at]) &&
               text.text[at] != '"')
            at++;
    }

    return count;
}

DcStatus JsJson_Parse(JsJson *json, DcStr text, Arena *arena)
{
    cj_ctx ctx;
    uint64_t capacity = jsjsonCountTokens(text) + 2;

    if (capacity < JSJSON_TOKENS_MIN)
        capacity = JSJSON_TOKENS_MIN;

    Dc_memset(json, 0, sizeof(*json));
    json->text = text.text;
    json->length = text.length;

    if (capacity * sizeof(cj_token) > 0xFFFFFFFFu)
        return DC_ERR_NO_SPACE;

    json->tokens = Arena_Alloc(arena, (uint32_t)(capacity * sizeof(cj_token)), 8);

    if (!json->tokens)
        return DC_ERR_NO_SPACE;

    cj_parse_init(&ctx, text.text, text.length, json->tokens, (cj_size)capacity);
    cj_parse(&ctx);

    if (ctx.status == CJ_PARSE_TOKENS_EXHAUSTED)
        return DC_ERR_NO_SPACE;

    if (ctx.status != CJ_OK || ctx.tokens_pos == 0)
        return DC_ERR_INVALID;

    json->count = (uint32_t)ctx.tokens_pos;
    return jsjsonCheck(json, arena);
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

