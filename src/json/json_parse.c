/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "json_parse.h"

static int jsonParseHasType(const JsonParse *json, cj_token_ref ref, cj_token_type type)
{
    if (json->ctx.status != CJ_OK || ref >= json->ctx.tokens_pos)
        return 0;

    return json->ctx.tokens[ref].type == type;
}

static int jsonParseIsValue(cj_token_type type)
{
    return type == CJ_TOKEN_STRING || type == CJ_TOKEN_PRIMITIVE || type == CJ_TOKEN_ARRAY_BEG ||
           type == CJ_TOKEN_OBJECT_BEG;
}

DcStatus JsonParse_Document(JsonParse *json, const char *text, uint32_t length, cj_token *tokens, uint32_t tokenMax)
{
    cj_parse_init(&json->ctx, text, (cj_size)length, tokens, (cj_size)tokenMax);
    cj_parse(&json->ctx);

    if (json->ctx.status == CJ_PARSE_TOKENS_EXHAUSTED)
        return DC_ERR_NO_SPACE;

    if (json->ctx.status != CJ_OK || json->ctx.tokens_pos == 0)
        return DC_ERR_INVALID;

    return DC_OK;
}

int JsonParse_IsObject(const JsonParse *json, cj_token_ref ref)
{
    return jsonParseHasType(json, ref, CJ_TOKEN_OBJECT_BEG);
}

int JsonParse_IsArray(const JsonParse *json, cj_token_ref ref)
{
    return jsonParseHasType(json, ref, CJ_TOKEN_ARRAY_BEG);
}

int JsonParse_IsString(const JsonParse *json, cj_token_ref ref)
{
    return jsonParseHasType(json, ref, CJ_TOKEN_STRING);
}

cj_token_ref JsonParse_Member(JsonParse *json, cj_token_ref object, const char *key)
{
    if (!JsonParse_IsObject(json, object))
        return JSON_PARSE_NONE;

    return cj_value_ref(&json->ctx, object, key);
}

uint32_t JsonParse_Count(const JsonParse *json, cj_token_ref array)
{
    uint32_t count = 0;
    cj_size i;

    if (!JsonParse_IsArray(json, array))
        return 0;

    for (i = array + 1; i < json->ctx.tokens_pos; i++)
    {
        if (json->ctx.tokens[i].parent == array && jsonParseIsValue(json->ctx.tokens[i].type))
            count++;
    }

    return count;
}

cj_token_ref JsonParse_Element(const JsonParse *json, cj_token_ref array, uint32_t index)
{
    uint32_t seen = 0;
    cj_size i;

    if (!JsonParse_IsArray(json, array))
        return JSON_PARSE_NONE;

    for (i = array + 1; i < json->ctx.tokens_pos; i++)
    {
        if (json->ctx.tokens[i].parent != array || !jsonParseIsValue(json->ctx.tokens[i].type))
            continue;

        if (seen == index)
            return i;

        seen++;
    }

    return JSON_PARSE_NONE;
}

int JsonParse_String(JsonParse *json, cj_token_ref ref, char *out, uint32_t cap)
{
    if (!JsonParse_IsString(json, ref) || cap == 0)
        return 0;

    return cj_copy_ref_utf8(&json->ctx, out, (cj_size)cap, ref) == 1;
}

DcStr JsonParse_Extent(const JsonParse *json, cj_token_ref ref)
{
    const cj_token *first;
    const cj_token *token;
    uint32_t depth = 0;
    cj_token_ref i;

    if (json->ctx.status != CJ_OK || ref >= json->ctx.tokens_pos)
        return DcStr_Make("", 0);

    first = &json->ctx.tokens[ref];

    /* a string's token is its text alone, its quotes beside it */
    if (first->type == CJ_TOKEN_STRING)
        return DcStr_Make((const char *)json->ctx.buf + first->pos - 1, first->len + 2);

    if (first->type != CJ_TOKEN_OBJECT_BEG && first->type != CJ_TOKEN_ARRAY_BEG)
        return JsonParse_Raw(json, ref);

    for (i = ref; i < json->ctx.tokens_pos; i++)
    {
        token = &json->ctx.tokens[i];

        if (token->type == CJ_TOKEN_OBJECT_BEG || token->type == CJ_TOKEN_ARRAY_BEG)
            depth++;
        else if (token->type == CJ_TOKEN_OBJECT_END || token->type == CJ_TOKEN_ARRAY_END)
            depth--;

        if (depth == 0)
            return DcStr_Make((const char *)json->ctx.buf + first->pos, token->pos + token->len - first->pos);
    }

    return DcStr_Make("", 0);
}

DcStr JsonParse_Raw(const JsonParse *json, cj_token_ref ref)
{
    const cj_token *token;

    if (json->ctx.status != CJ_OK || ref >= json->ctx.tokens_pos)
        return DcStr_Make("", 0);

    token = &json->ctx.tokens[ref];
    return DcStr_Make((const char *)json->ctx.buf + token->pos, token->len);
}

int JsonParse_Long(JsonParse *json, cj_token_ref ref, long *out)
{
    long number;

    if (!jsonParseHasType(json, ref, CJ_TOKEN_PRIMITIVE) || cj_ref_to_long(&json->ctx, &number, ref) != 1)
        return 0;

    *out = number;
    return 1;
}

int JsonParse_Bool(const JsonParse *json, cj_token_ref ref, int *out)
{
    DcStr word = JsonParse_Raw(json, ref);

    if (!jsonParseHasType(json, ref, CJ_TOKEN_PRIMITIVE))
        return 0;

    if (DcStr_Equal(word, DC_STR("true")))
        *out = 1;
    else if (DcStr_Equal(word, DC_STR("false")))
        *out = 0;
    else
        return 0;

    return 1;
}

int JsonParse_IsPrimitive(const JsonParse *json, cj_token_ref ref)
{
    return jsonParseHasType(json, ref, CJ_TOKEN_PRIMITIVE);
}

cj_token_ref JsonParse_NextMember(const JsonParse *json, cj_token_ref object, cj_token_ref after, cj_token_ref *value)
{
    cj_size at = object + 1;

    *value = JSON_PARSE_NONE;

    if (json->ctx.status != CJ_OK || object >= json->ctx.tokens_pos)
        return JSON_PARSE_NONE;

    /* past the member named after and its value */
    if (after != JSON_PARSE_NONE)
        at = after + 3;

    for (; at + 2 < json->ctx.tokens_pos; at++)
    {
        if (json->ctx.tokens[at].parent == object && json->ctx.tokens[at + 1].type == CJ_TOKEN_NAME_SEP)
        {
            *value = at + 2;
            return at;
        }
    }

    return JSON_PARSE_NONE;
}
