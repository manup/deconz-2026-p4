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
#include "json_write.h"
#include "pl.h"
#include "json_keys.h"

/* A key's value, and its text as deCONZ v2's QVariant::toString gives it: a bool's and a
   number's as written, a string's its text, "" for any other. */
static int restBodyValue(JsonParse *json, JsonParseRef ref, JsonKey *key)
{
    DcStr written = JsonParse_Raw(json, ref);
    uint32_t used = 0;
    double parsed;
    uint32_t length = written.length;

    key->value = JSON_KEY_OTHER;
    key->text[0] = '\0';
    key->raw = JsonParse_Extent(json, ref);
    key->ref = ref;

    if (JsonParse_IsString(json, ref))
    {
        key->value = JSON_KEY_STRING;

        if (!JsonParse_String(json, ref, key->text, sizeof(key->text)))
            key->text[0] = '\0';

        return 1;
    }

    if (!JsonParse_IsPrimitive(json, ref) || length == 0)
        return 1;

    if (length >= sizeof(key->text))
        length = sizeof(key->text) - 1;

    Dc_memcpy(key->text, written.text, length);
    key->text[length] = '\0';

    if (key->text[0] == 't' || key->text[0] == 'f')
    {
        key->value = JSON_KEY_BOOL;
        key->number = (double)(key->text[0] == 't');
        return 1;
    }

    if (key->text[0] == 'n')
    {
        key->text[0] = '\0';
        return 1;
    }

    if (Pl_ParseDecimal(key->text, length, &parsed, &used) != DC_OK || used != length || length != written.length)
        return 1;

    key->value = JSON_KEY_NUMBER;
    key->number = parsed;
    key->isInteger = parsed == (double)(int64_t)parsed;
    return 1;
}

DcStatus JsonKeys_Read(JsonParse *json, JsonParseRef object, JsonKeys *out)
{
    JsonKey key;
    JsonParseRef name = JSON_PARSE_NONE;
    JsonParseRef value;
    uint32_t i;
    uint32_t j;

    out->count = 0;

    /* each member: its name, then its value */
    while ((name = JsonParse_NextMember(json, object, name, &value)) != JSON_PARSE_NONE)
    {
        if (out->count == JSON_KEYS_MAX)
            return DC_ERR_NO_SPACE;

        Dc_memset(&key, 0, sizeof(key));

        if (!JsonParse_String(json, name, key.name, sizeof(key.name)))
            return DC_ERR_NO_SPACE;

        (void)restBodyValue(json, value, &key);

        /* in a QMap's order of the names; a name twice, the last */
        i = 0;

        while (i < out->count && JsonWrite_KeyCompare(DcStr_Bounded(out->keys[i].name, sizeof(key.name)),
                                                      DcStr_Bounded(key.name, sizeof(key.name))) < 0)
            i++;

        if (i < out->count && Dc_streq(out->keys[i].name, key.name))
        {
            out->keys[i] = key;
        }
        else
        {
            for (j = out->count; j > i; j--)
                out->keys[j] = out->keys[j - 1];

            out->keys[i] = key;
            out->count++;
        }
    }

    return DC_OK;
}

DcStatus JsonKeys_Parse(DcStr body, JsonKeys *out)
{
    JsonParse json;
    DcStatus status;

    out->count = 0;
    status = JsonParse_Document(&json, body.text, body.length, out->tokens, JSON_KEYS_TOKENS);

    /* a body too large for the tokens is no space, not invalid */
    if (status != DC_OK)
        return status;

    if (!JsonParse_IsObject(&json, 0))
        return DC_ERR_INVALID;

    status = JsonKeys_Read(&json, 0, out);

    if (status == DC_OK && out->count == 0)
        return DC_ERR_INVALID;

    return status;
}

const JsonKey *JsonKeys_Find(const JsonKeys *keys, const char *name)
{
    uint32_t i;

    for (i = 0; i < keys->count; i++)
    {
        if (Dc_streq(keys->keys[i].name, name))
            return &keys->keys[i];
    }

    return 0;
}

DcStr JsonKey_Text(const JsonKey *key)
{
    return DcStr_Bounded(key->text, sizeof(key->text));
}
