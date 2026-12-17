/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "ddf_index.h"
#include "dc_digest.h"
#include "dc_mem.h"
#include "dc_str.h"

#define DDF_ROOT 0                      /* the document's first token */

static const char *const s_statusNames[] = { "", "Draft", "Bronze", "Silver", "Gold" };

static int ddfEqualCaseless(const char *a, const char *b)
{
    return DcStr_EqualCaseless(DcStr_Bounded(a, DDF_POOL_BYTES), DcStr_Bounded(b, DDF_POOL_BYTES));
}

/* deCONZ v2's match of a manufacturer name: exactly, or but for ASCII case when it is all
   ASCII; a name of other octets only exactly. */
static int ddfSameManufacturer(DcStr a, DcStr b)
{
    uint32_t i;

    if (!DcStr_EqualCaseless(a, b))
        return 0;

    for (i = 0; i < a.length; i++)
    {
        if ((uint8_t)a.text[i] >= 0x80)
            return DcStr_Equal(a, b);
    }

    return 1;
}

/* The text's offset in the pool, 0 when it does not fit (offset 0 is the empty string). */
static uint32_t ddfPoolAdd(DdfIndex *index, const char *text)
{
    uint32_t length = Dc_strnlen(text, DDF_POOL_BYTES);
    uint32_t offset = index->poolUsed;

    if (length >= DDF_POOL_BYTES - index->poolUsed)
        return 0;

    Dc_memcpy(index->pool + offset, text, length + 1);
    index->poolUsed += length + 1;
    return offset;
}

void DdfIndex_Init(DdfIndex *index, DcAtoms *atoms)
{
    index->atoms = atoms;
    index->entryCount = 0;
    index->pairCount = 0;
    index->constantCount = 0;
    index->pool[0] = '\0';
    index->poolUsed = 1;
    Dc_memset(&index->stats, 0, sizeof(index->stats));
}

static DcStatus ddfAddConstantGroup(DdfIndex *index, JsonParse *json, const char *group)
{
    cj_token_ref object = JsonParse_Member(json, DDF_ROOT, group);
    char name[DDF_ID_MAX];
    char value[DDF_ID_MAX];
    DdfConstant *constant;
    cj_size i;

    if (!JsonParse_IsObject(json, object))
        return DC_ERR_INVALID;

    /* a member is a name token, its separator and its value */
    for (i = object + 1; i + 2 < json->ctx.tokens_pos; i++)
    {
        if (json->ctx.tokens[i].parent != object || json->ctx.tokens[i + 1].type != CJ_TOKEN_NAME_SEP)
            continue;

        if (!JsonParse_String(json, i, name, sizeof(name)) || !JsonParse_String(json, i + 2, value, sizeof(value)))
            return DC_ERR_INVALID;

        if (index->constantCount == DDF_CONSTANT_MAX)
            return DC_ERR_NO_SPACE;

        constant = &index->constants[index->constantCount];
        constant->name = ddfPoolAdd(index, name);
        constant->value = ddfPoolAdd(index, value);

        if (constant->name == 0 || constant->value == 0)
            return DC_ERR_NO_SPACE;

        index->constantCount++;
    }

    return DC_OK;
}

DcStatus DdfIndex_AddConstants(DdfIndex *index, const char *text, uint32_t length, cj_token *tokens,
                               uint32_t tokenMax)
{
    JsonParse json;
    DcStatus status;

    status = JsonParse_Document(&json, text, length, tokens, tokenMax);

    if (status == DC_OK)
        status = ddfAddConstantGroup(index, &json, "manufacturers");

    if (status == DC_OK)
        status = ddfAddConstantGroup(index, &json, "device-types");

    return status;
}

const char *DdfIndex_Resolve(const DdfIndex *index, const char *text)
{
    uint32_t i;

    if (text[0] != '$')
        return text;

    for (i = 0; i < index->constantCount; i++)
    {
        if (DcStr_Equal(DcStr_Bounded(index->pool + index->constants[i].name, DDF_ID_MAX),
                        DcStr_Bounded(text, DDF_ID_MAX)))
            return index->pool + index->constants[i].value;
    }

    return text;
}

/* A string, or an array of strings: how many, 0 when it is neither or holds anything else. */
static uint32_t ddfListCount(JsonParse *json, cj_token_ref ref)
{
    uint32_t count;
    uint32_t i;

    if (JsonParse_IsString(json, ref))
        return 1;

    count = JsonParse_Count(json, ref);

    for (i = 0; i < count; i++)
    {
        if (!JsonParse_IsString(json, JsonParse_Element(json, ref, i)))
            return 0;
    }

    return count;
}

static cj_token_ref ddfListAt(JsonParse *json, cj_token_ref ref, uint32_t i)
{
    if (JsonParse_IsString(json, ref))
        return ref;

    return JsonParse_Element(json, ref, i);
}

static DdfStatus ddfStatusOf(JsonParse *json, cj_token_ref ref)
{
    char text[DDF_ID_MAX];
    uint32_t i;

    if (!JsonParse_String(json, ref, text, sizeof(text)))
        return DDF_STATUS_UNKNOWN;

    for (i = DDF_STATUS_DRAFT; i <= DDF_STATUS_GOLD; i++)
    {
        if (ddfEqualCaseless(text, s_statusNames[i]))
            return (DdfStatus)i;
    }

    return DDF_STATUS_UNKNOWN;
}

static int ddfIsTrue(JsonParse *json, cj_token_ref ref)
{
    const cj_token *token;

    if (ref >= json->ctx.tokens_pos)
        return 0;

    token = &json->ctx.tokens[ref];
    return token->type == CJ_TOKEN_PRIMITIVE && token->len == 4 && json->ctx.buf[token->pos] == 't';
}

/* The pairs of a device DDF into the table; DC_ERR_INVALID or DC_ERR_NO_SPACE leave it as it was. */
static DcStatus ddfAddPairs(DdfIndex *index, JsonParse *json, cj_token_ref models, cj_token_ref names,
                            DdfEntry *entry)
{
    char model[DDF_ID_MAX];
    char name[DDF_ID_MAX];
    uint32_t count = ddfListCount(json, models);
    DdfPair *pair;
    uint32_t i;

    if (count == 0 || count != ddfListCount(json, names))
        return DC_ERR_INVALID;

    if (index->pairCount + count > DDF_PAIR_MAX)
        return DC_ERR_NO_SPACE;

    entry->firstPair = index->pairCount;
    entry->pairCount = count;

    for (i = 0; i < count; i++)
    {
        if (!JsonParse_String(json, ddfListAt(json, models, i), model, sizeof(model)) ||
            !JsonParse_String(json, ddfListAt(json, names, i), name, sizeof(name)))
            return DC_ERR_INVALID;

        pair = &index->pairs[index->pairCount + i];
        pair->entry = index->entryCount;

        if (DcAtoms_Add(index->atoms, DcStr_Bounded(model, sizeof(model)), &pair->model) != DC_OK ||
            DcAtoms_Add(index->atoms, DcStr_Bounded(DdfIndex_Resolve(index, name), DDF_POOL_BYTES),
                        &pair->manufacturer) != DC_OK)
            return DC_ERR_NO_SPACE;
    }

    return DC_OK;
}

static DcStatus ddfAddEntry(DdfIndex *index, JsonParse *json, const char *text, uint32_t length, const char *path,
                            DdfLocation location)
{
    char matchExpr[DDF_MATCHEXPR_MAX];
    cj_token_ref models = JsonParse_Member(json, DDF_ROOT, "modelid");
    cj_token_ref ref;
    DdfEntry entry;
    DcStatus status;

    if (models == JSON_PARSE_NONE)
        return DC_ERR_NOT_FOUND;

    if (index->entryCount == DDF_INDEX_MAX)
        return DC_ERR_NO_SPACE;

    Dc_memset(&entry, 0, sizeof(entry));
    entry.length = length;
    entry.hash = DcFnv1a_64(DC_FNV1A_64_OFFSET, text, length);
    entry.location = (uint8_t)location;
    entry.status = (uint8_t)ddfStatusOf(json, JsonParse_Member(json, DDF_ROOT, "status"));
    entry.isSleeper = (uint8_t)ddfIsTrue(json, JsonParse_Member(json, DDF_ROOT, "sleeper"));
    status = ddfAddPairs(index, json, models, JsonParse_Member(json, DDF_ROOT, "manufacturername"), &entry);

    if (status != DC_OK)
        return status;

    ref = JsonParse_Member(json, DDF_ROOT, "matchexpr");

    if (ref != JSON_PARSE_NONE)
    {
        if (!JsonParse_String(json, ref, matchExpr, sizeof(matchExpr)))
            return DC_ERR_INVALID;

        entry.matchExpr = ddfPoolAdd(index, matchExpr);

        if (entry.matchExpr == 0)
            return DC_ERR_NO_SPACE;
    }

    entry.path = ddfPoolAdd(index, path);

    if (entry.path == 0)
        return DC_ERR_NO_SPACE;

    index->pairCount += entry.pairCount;
    index->entries[index->entryCount] = entry;
    index->entryCount++;
    return DC_OK;
}

DcStatus DdfIndex_AddFile(DdfIndex *index, const char *text, uint32_t length, const char *path, DdfLocation location,
                          cj_token *tokens, uint32_t tokenMax)
{
    uint32_t poolBefore = index->poolUsed;
    JsonParse json;
    DcStatus status;

    status = JsonParse_Document(&json, text, length, tokens, tokenMax);

    if (status == DC_OK && !JsonParse_IsObject(&json, DDF_ROOT))
        status = DC_ERR_INVALID;

    if (status == DC_OK)
        status = ddfAddEntry(index, &json, text, length, path, location);

    /* a file not taken leaves nothing of itself */
    if (status != DC_OK)
        index->poolUsed = poolBefore;

    if (status == DC_OK)
        index->stats.added++;
    else if (status == DC_ERR_NOT_FOUND)
        index->stats.notDevices++;
    else if (status == DC_ERR_NO_SPACE)
        index->stats.full++;
    else
        index->stats.refused++;

    return status;
}

static int ddfHasCandidate(const DdfMatch *match, uint32_t entry)
{
    uint32_t i;

    for (i = 0; i < match->count; i++)
    {
        if (match->candidates[i] == entry)
            return 1;
    }

    return 0;
}

/* The first candidate, replaced by a later one while it is a Draft, or by a user's over a
   system one. Untested, a candidate with a matchexpr is not chosen. */
static void ddfChoose(const DdfIndex *index, DdfMatch *match, int isTested)
{
    const DdfEntry *best;
    const DdfEntry *entry;
    uint32_t i;

    for (i = 0; i < match->count; i++)
    {
        entry = &index->entries[match->candidates[i]];

        if (entry->matchExpr != 0 && !isTested)
        {
            match->withScript++;
            continue;
        }

        if (!match->hasChoice)
        {
            match->hasChoice = 1;
            match->chosen = match->candidates[i];
            continue;
        }

        best = &index->entries[match->chosen];

        if (best->status == DDF_STATUS_DRAFT ||
            (entry->location == DDF_LOCATION_USER && best->location == DDF_LOCATION_SYSTEM))
            match->chosen = match->candidates[i];
    }

    match->isTentative = match->hasChoice && match->withScript != 0;
}

/* 1 when the entry was tested false already: a DDF of two pairs that both match is evaluated once */
static int ddfWasLeftOut(const uint32_t *falseEntries, uint32_t count, uint32_t entry)
{
    uint32_t i;

    for (i = 0; i < count && i < DDF_MATCH_MAX; i++)
    {
        if (falseEntries[i] == entry)
            return 1;
    }

    return 0;
}

/* the match of a model's atom and a manufacturer's text, its atom when it has one */
static void ddfMatch(const DdfIndex *index, DcAtom manufacturer, DcStr manufacturerText, DcAtom model,
                     uint32_t statusMask, DdfMatchTest test, void *context, DdfMatch *match)
{
    uint32_t falseEntries[DDF_MATCH_MAX];
    const DdfPair *pair;
    const DdfEntry *entry;
    DdfMatchVerdict verdict;
    uint32_t leftOut = 0;
    uint32_t i;

    Dc_memset(match, 0, sizeof(*match));

    for (i = 0; model != 0 && i < index->pairCount && match->count < DDF_MATCH_MAX; i++)
    {
        pair = &index->pairs[i];
        entry = &index->entries[pair->entry];

        if ((statusMask & DDF_STATUS_BIT(entry->status)) == 0 || ddfHasCandidate(match, pair->entry))
            continue;

        if (pair->model != model)
            continue;

        if ((manufacturer == 0 || pair->manufacturer != manufacturer) &&
            !ddfSameManufacturer(DcAtoms_Text(index->atoms, pair->manufacturer), manufacturerText))
            continue;

        if (test && entry->matchExpr != 0)
        {
            if (ddfWasLeftOut(falseEntries, leftOut, pair->entry))
                continue;

            verdict = test(context, pair->entry);

            if (verdict != DDF_MATCH_TRUE)
            {
                if (leftOut < DDF_MATCH_MAX)
                    falseEntries[leftOut] = pair->entry;

                leftOut++;

                if (verdict == DDF_MATCH_REFUSED)
                    match->refused++;
                else
                    match->scriptsFalse++;

                continue;
            }
        }

        match->candidates[match->count] = pair->entry;
        match->count++;
    }

    ddfChoose(index, match, test != 0);
}

void DdfIndex_MatchAtoms(const DdfIndex *index, DcAtom manufacturer, DcAtom model, uint32_t statusMask,
                         DdfMatchTest test, void *context, DdfMatch *match)
{
    ddfMatch(index, manufacturer, DcAtoms_Text(index->atoms, manufacturer), model, statusMask, test, context, match);
}

void DdfIndex_RefuseChosen(const DdfIndex *index, DdfMatch *match)
{
    uint32_t i;
    uint32_t kept = 0;

    for (i = 0; i < match->count; i++)
    {
        if (match->candidates[i] == match->chosen)
            continue;

        match->candidates[kept] = match->candidates[i];
        kept++;
    }

    match->count = kept;
    match->refused++;
    match->hasChoice = 0;
    match->withScript = 0;
    ddfChoose(index, match, 1);
}

void DdfIndex_Match(const DdfIndex *index, const char *manufacturer, const char *model, uint32_t statusMask,
                    DdfMatch *match)
{
    DcStr manufacturerText = DcStr_Bounded(manufacturer, DDF_ID_MAX);
    DcAtom manufacturerAtom = 0;
    DcAtom modelAtom = 0;

    (void)DcAtoms_Find(index->atoms, manufacturerText, &manufacturerAtom);
    (void)DcAtoms_Find(index->atoms, DcStr_Bounded(model, DDF_ID_MAX), &modelAtom);
    ddfMatch(index, manufacturerAtom, manufacturerText, modelAtom, statusMask, 0, 0, match);
}

const char *DdfIndex_Path(const DdfIndex *index, uint32_t entry)
{
    return index->pool + index->entries[entry].path;
}

int DdfIndex_IsUser(const DdfIndex *index, uint32_t entry)
{
    return index->entries[entry].location == DDF_LOCATION_USER;
}

const char *DdfIndex_MatchExpr(const DdfIndex *index, uint32_t entry)
{
    if (index->entries[entry].matchExpr == 0)
        return 0;

    return index->pool + index->entries[entry].matchExpr;
}
