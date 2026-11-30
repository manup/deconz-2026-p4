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
#include "json_canon.h"

/* a member to write: its name as written, and its value's token or its raw text */
typedef struct JsonCanonEntry
{
    char name[JSON_CANON_NAME_MAX];
    uint32_t length;
    JsonParseRef value;
    DcStr raw;
} JsonCanonEntry;

/* 1 when a comes before b, as QMap orders its QString keys: by their UTF-16 code units, which
   for the names a key holds is their octets' order */
static int jsonCanonBefore(const JsonCanonEntry *a, const JsonCanonEntry *b)
{
    uint32_t n = a->length;
    int c;

    if (b->length < n)
        n = b->length;

    c = Dc_memcmp(a->name, b->name, n);
    return c < 0 || (c == 0 && a->length < b->length);
}

static void jsonCanonName(JsonCanonEntry *entry, const char *name)
{
    entry->length = Dc_strnlen(name, sizeof(entry->name) - 1);
    Dc_memcpy(entry->name, name, entry->length);
    entry->name[entry->length] = '\0';
}

static DcStatus jsonCanonValue(JsonParse *json, JsonParseRef ref, const JsonCanonMember *members, uint32_t count,
                               JsonWrite *out);

static DcStatus jsonCanonObject(JsonParse *json, JsonParseRef ref, const JsonCanonMember *members, uint32_t count,
                                JsonWrite *out)
{
    JsonCanonEntry entries[JSON_CANON_MEMBERS_MAX];
    JsonCanonEntry swap;
    JsonParseRef name = JSON_PARSE_NONE;
    JsonParseRef value;
    uint32_t used = 0;
    uint32_t i;
    uint32_t j;
    DcStatus status;

    for (;;)
    {
        name = JsonParse_NextMember(json, ref, name, &value);

        if (name == JSON_PARSE_NONE)
            break;

        if (used == JSON_CANON_MEMBERS_MAX ||
            !JsonParse_String(json, name, entries[used].name, sizeof(entries[used].name)))
            return DC_ERR_NO_SPACE;

        entries[used].length = Dc_strnlen(entries[used].name, sizeof(entries[used].name));
        entries[used].value = value;
        entries[used].raw = DC_STR("");
        used++;
    }

    /* the members set: in place of one there, or one more */
    for (i = 0; i < count; i++)
    {
        for (j = 0; j < used && !Dc_streq(entries[j].name, members[i].name); j++)
        {
        }

        if (j == used && used == JSON_CANON_MEMBERS_MAX)
            return DC_ERR_NO_SPACE;

        if (j == used)
            used++;

        jsonCanonName(&entries[j], members[i].name);
        entries[j].value = JSON_PARSE_NONE;
        entries[j].raw = members[i].raw;

        /* taken out */
        if (members[i].raw.length == 0)
        {
            entries[j] = entries[used - 1];
            used--;
        }
    }

    for (i = 1; i < used; i++)
    {
        for (j = i; j > 0 && jsonCanonBefore(&entries[j], &entries[j - 1]); j--)
        {
            swap = entries[j];
            entries[j] = entries[j - 1];
            entries[j - 1] = swap;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < used; i++)
    {
        JsonWrite_Key(out, DcStr_Make(entries[i].name, entries[i].length));

        if (entries[i].value == JSON_PARSE_NONE)
        {
            JsonWrite_Raw(out, entries[i].raw);
            continue;
        }

        status = jsonCanonValue(json, entries[i].value, 0, 0, out);

        if (status != DC_OK)
            return status;
    }

    JsonWrite_ObjectEnd(out);
    return DC_OK;
}

static DcStatus jsonCanonValue(JsonParse *json, JsonParseRef ref, const JsonCanonMember *members, uint32_t count,
                               JsonWrite *out)
{
    uint32_t i;
    DcStatus status;

    /* no deeper than the writer writes, so the recursion is bounded by it */
    if ((JsonParse_IsObject(json, ref) || JsonParse_IsArray(json, ref)) && out->depth >= JSON_DEPTH_MAX)
        return DC_ERR_NO_SPACE;

    if (JsonParse_IsObject(json, ref))
        return jsonCanonObject(json, ref, members, count, out);

    if (!JsonParse_IsArray(json, ref))
    {
        JsonWrite_Raw(out, JsonParse_Extent(json, ref));
        return DC_OK;
    }

    JsonWrite_ArrayBegin(out);

    for (i = 0; i < JsonParse_Count(json, ref); i++)
    {
        status = jsonCanonValue(json, JsonParse_Element(json, ref, i), 0, 0, out);

        if (status != DC_OK)
            return status;
    }

    JsonWrite_ArrayEnd(out);
    return DC_OK;
}

DcStatus JsonCanon_Write(JsonParse *json, JsonParseRef ref, const JsonCanonMember *members, uint32_t count,
                         JsonWrite *out)
{
    return jsonCanonValue(json, ref, members, count, out);
}
