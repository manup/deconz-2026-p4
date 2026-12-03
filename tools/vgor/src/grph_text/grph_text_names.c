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
#include "grph_text_inner.h"

uint32_t GrphTextNames_HashName(GrphNameKind kind, uint32_t scope, DcStr name)
{
    uint32_t hash = 2166136261u ^ (uint32_t)kind ^ (scope * 2654435761u);
    uint32_t i = 0;

    for (i = 0; i < name.length; i++)
    {
        hash ^= (uint8_t)name.text[i];
        hash *= 16777619u;
    }

    return hash;
}

static GrphName *grphNameSlot(const GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name)
{
    GrphName *slot;
    uint32_t at = GrphTextNames_HashName(kind, scope, name) & c->nameMask;

    for (;;)
    {
        slot = &c->names[at];

        if (slot->handle == 0 || (slot->kind == kind && slot->scope == scope && DcStr_Equal(slot->name, name)))
            return slot;

        at = (at + 1) & c->nameMask;
    }
}

uint32_t GrphTextNames_FindName(const GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name)
{
    return grphNameSlot(c, kind, scope, name)->handle;
}

static int grphIsTaken(const GrphCompiling *c, uint32_t id)
{
    uint32_t at = (id * 2654435761u) & c->takenMask;

    while (c->taken[at] != 0)
    {
        if (c->taken[at] == id)
            return 1;

        at = (at + 1) & c->takenMask;
    }

    return 0;
}

static void grphTake(GrphCompiling *c, uint32_t id)
{
    uint32_t at = (id * 2654435761u) & c->takenMask;

    while (c->taken[at] != 0 && c->taken[at] != id)
        at = (at + 1) & c->takenMask;

    c->taken[at] = id;
}

DcStatus GrphTextNames_NewRecord(GrphCompiling *c, GrphChunk chunk, uint32_t *record, void **at)
{
    GrphRecords *records = &c->doc->chunks[chunk];

    if (records->count == c->capacity[chunk])
        return GrphTextValue_NoRoom(c);

    *record = records->count;
    *at = (uint8_t *)records->records + (uint64_t)records->count * Grph_ChunkSpec(chunk)->structSize;
    records->count++;
    return DC_OK;
}

DcStatus GrphTextNames_Claim(GrphCompiling *c, GrphChunk chunk, uint32_t record, uint32_t explicitId, uint32_t *handle)
{
    GrphItem *item = &c->items[c->itemCount];
    double number;

    item->chunk = chunk;
    item->record = record;
    item->id = 0;
    c->itemCount++;
    *handle = c->itemCount;

    if (GrphTextValue_Type(c, explicitId) == JSJSON_ABSENT)
    {
        c->pending[c->pendingCount] = *handle;
        c->pendingCount++;
        return DC_OK;
    }

    if (!JsJson_Number(c->json, explicitId, &number) || number < 1.0 || number > 4294967295.0 ||
        Pl_Floor(number) != number)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_ID, explicitId);

    if (grphIsTaken(c, (uint32_t)number))
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_ID_TWICE, explicitId);

    item->id = (uint32_t)number;
    grphTake(c, item->id);
    return DC_OK;
}

DcStatus GrphTextNames_AddName(GrphCompiling *c, GrphNameKind kind, uint32_t scope, DcStr name, uint32_t key,
                            uint32_t handle)
{
    GrphName *slot = grphNameSlot(c, kind, scope, name);

    if (slot->handle != 0)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_NAME_TWICE, key);

    slot->kind = kind;
    slot->scope = scope;
    slot->name = name;
    slot->handle = handle;
    return DC_OK;
}

DcStatus GrphTextNames_Declare(GrphCompiling *c, GrphNameKind kind, GrphChunk chunk, uint32_t key, DcStr name,
                            uint32_t source, const char *const *keys, uint32_t keyCount, uint32_t *record,
                            void **at, uint32_t *handle)
{
    DcStatus status = DC_OK;

    if (GrphTextValue_Type(c, source) == JSJSON_OBJECT && keys)
        status = GrphTextValue_Known(c, source, keys, keyCount);

    if (status == DC_OK && GrphTextNames_FindName(c, kind, 0, name) != 0)
        status = GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_NAME_TWICE, key);

    if (status == DC_OK)
        status = GrphTextNames_NewRecord(c, chunk, record, at);

    if (status == DC_OK)
        status = GrphTextNames_Claim(c, chunk, *record, GrphTextValue_Member(c, source, "id"), handle);

    if (status == DC_OK)
        status = GrphTextNames_AddName(c, kind, 0, name, key, *handle);

    return status;
}

DcStatus GrphTextNames_Lookup(GrphCompiling *c, uint32_t value, uint32_t kinds, uint32_t *handle)
{
    DcStr name;
    uint32_t found = 0;
    uint32_t kind = 0;
    uint32_t h = 0;
    DcStatus status;

    *handle = 0;

    if (GrphTextValue_IsNullish(c, value))
        return DC_OK;

    if (GrphTextValue_Type(c, value) != JSJSON_STRING)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_NAME_UNKNOWN, value);

    status = GrphTextValue_String(c, value, &name);

    if (status != DC_OK)
        return status;

    for (kind = 0; kind <= GRPH_NAME_MACHINE; kind++)
    {
        if ((kinds & GRPH_NAME_BIT(kind)) == 0)
            continue;

        h = GrphTextNames_FindName(c, (GrphNameKind)kind, 0, name);

        if (h == 0)
            continue;

        if (found != 0)
            return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_NAME_AMBIGUOUS, value);

        found = h;
    }

    if (found == 0)
        return GrphTextValue_Refuse(c, GRPH_TEXT_FAULT_NAME_UNKNOWN, value);

    *handle = found;
    return DC_OK;
}

void *GrphTextNames_RecordAt(const GrphDoc *doc, GrphChunk chunk, uint32_t record)
{
    return (uint8_t *)doc->chunks[chunk].records + (uint64_t)record * Grph_ChunkSpec(chunk)->structSize;
}

DcStr GrphTextNames_KeyName(const GrphCompiling *c, uint32_t key)
{
    return DcStr_Make(c->json->text + c->json->tokens[key].pos, (uint32_t)c->json->tokens[key].len);
}

DcStatus GrphTextNames_KeyText(GrphCompiling *c, uint32_t key, DcStr *name)
{
    return GrphTextValue_String(c, key, name);
}

uint32_t GrphTextNames_IdOf(const GrphCompiling *c, uint32_t handle)
{
    if (handle == 0)
        return 0;

    return c->items[handle - 1].id;
}

void GrphTextNames_GiveIds(GrphCompiling *c)
{
    uint32_t next = 1;
    uint32_t i = 0;

    for (i = 0; i < c->pendingCount; i++)
    {
        while (grphIsTaken(c, next))
            next++;

        c->items[c->pending[i] - 1].id = next;
        grphTake(c, next);
    }

    for (i = 0; i < c->itemCount; i++)
        *(uint32_t *)GrphTextNames_RecordAt(c->doc, c->items[i].chunk, c->items[i].record) = c->items[i].id;
}
