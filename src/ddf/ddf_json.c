/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_json.h"

static int ddfJsonHasType(const DdfJson *json, cj_token_ref ref, cj_token_type type)
{
    if (json->ctx.status != CJ_OK || ref >= json->ctx.tokens_pos)
        return 0;

    return json->ctx.tokens[ref].type == type;
}

static int ddfJsonIsValue(cj_token_type type)
{
    return type == CJ_TOKEN_STRING || type == CJ_TOKEN_PRIMITIVE || type == CJ_TOKEN_ARRAY_BEG ||
           type == CJ_TOKEN_OBJECT_BEG;
}

DcStatus DdfJson_Parse(DdfJson *json, const char *text, uint32_t length, cj_token *tokens, uint32_t tokenMax)
{
    cj_parse_init(&json->ctx, text, (cj_size)length, tokens, (cj_size)tokenMax);
    cj_parse(&json->ctx);

    if (json->ctx.status == CJ_PARSE_TOKENS_EXHAUSTED)
        return DC_ERR_NO_SPACE;

    if (json->ctx.status != CJ_OK || json->ctx.tokens_pos == 0)
        return DC_ERR_INVALID;

    return DC_OK;
}

int DdfJson_IsObject(const DdfJson *json, cj_token_ref ref)
{
    return ddfJsonHasType(json, ref, CJ_TOKEN_OBJECT_BEG);
}

int DdfJson_IsArray(const DdfJson *json, cj_token_ref ref)
{
    return ddfJsonHasType(json, ref, CJ_TOKEN_ARRAY_BEG);
}

int DdfJson_IsString(const DdfJson *json, cj_token_ref ref)
{
    return ddfJsonHasType(json, ref, CJ_TOKEN_STRING);
}

cj_token_ref DdfJson_Member(DdfJson *json, cj_token_ref object, const char *key)
{
    if (!DdfJson_IsObject(json, object))
        return DDF_JSON_NONE;

    return cj_value_ref(&json->ctx, object, key);
}

uint32_t DdfJson_Count(const DdfJson *json, cj_token_ref array)
{
    uint32_t count = 0;
    cj_size i;

    if (!DdfJson_IsArray(json, array))
        return 0;

    for (i = array + 1; i < json->ctx.tokens_pos; i++)
    {
        if (json->ctx.tokens[i].parent == array && ddfJsonIsValue(json->ctx.tokens[i].type))
            count++;
    }

    return count;
}

cj_token_ref DdfJson_Element(const DdfJson *json, cj_token_ref array, uint32_t index)
{
    uint32_t seen = 0;
    cj_size i;

    if (!DdfJson_IsArray(json, array))
        return DDF_JSON_NONE;

    for (i = array + 1; i < json->ctx.tokens_pos; i++)
    {
        if (json->ctx.tokens[i].parent != array || !ddfJsonIsValue(json->ctx.tokens[i].type))
            continue;

        if (seen == index)
            return i;

        seen++;
    }

    return DDF_JSON_NONE;
}

int DdfJson_String(DdfJson *json, cj_token_ref ref, char *out, uint32_t cap)
{
    if (!DdfJson_IsString(json, ref) || cap == 0)
        return 0;

    return cj_copy_ref_utf8(&json->ctx, out, (cj_size)cap, ref) == 1;
}
