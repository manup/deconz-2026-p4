/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A DDF's identity read from any text: the input itself, or, for half of the inputs,
   a real DDF's identity damaged at the places and with the octets the input gives, so
   that replay reaches past the parser into the pairs.

   Held: a file not added leaves the index as it was (entries, pairs, pool); one added
   adds one entry with one pair or more, its path and matchexpr terminated inside the
   pool and its pairs' names atoms; and a match on its first pair finds it, unless it
   names no model, and never chooses a DDF with a matchexpr. */

#include <string.h>
#include "fuzz.h"
#include "ddf_index.h"

#define FUZZ_DDF_MAX 1024

static const char s_template[] =
    "{\"schema\": \"devcap1.schema.json\", \"manufacturername\": [\"$MF_IKEA\", \"LEDVANCE\"], "
    "\"modelid\": [\"TRADFRI bulb GU10 WS 400lm\", \"PLUG EU EM T\"], \"status\": \"Gold\", "
    "\"sleeper\": false, \"matchexpr\": \"R.endpoints.length === 1\"}";

static const char s_constants[] = "{\"manufacturers\": {\"$MF_IKEA\": \"IKEA of Sweden\"}, \"device-types\": {}}";

static DdfIndex s_index;
static cj_token s_tokens[DDF_TOKEN_MAX];

static uint32_t fuzzText(const uint8_t *data, size_t size, char *text)
{
    FuzzInput in;
    uint32_t length;
    uint32_t edits;
    uint32_t i;

    Fuzz_Begin(&in, data, size);

    if ((Fuzz_Byte(&in) & 1) == 0)
    {
        length = (uint32_t)size;

        if (length > FUZZ_DDF_MAX)
            length = FUZZ_DDF_MAX;

        memcpy(text, data, length);
        return length;
    }

    length = (uint32_t)(sizeof(s_template) - 1);
    memcpy(text, s_template, length);
    edits = 1 + Fuzz_Byte(&in) % 4;

    for (i = 0; i < edits; i++)
        text[(Fuzz_Byte(&in) | (Fuzz_Byte(&in) << 8)) % length] = (char)Fuzz_Byte(&in);

    return length;
}

static int fuzzInPool(uint32_t offset)
{
    return offset < s_index.poolUsed && memchr(s_index.pool + offset, '\0', s_index.poolUsed - offset) != 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    char text[FUZZ_DDF_MAX];
    char model[DDF_ID_MAX];
    char manufacturer[DDF_ID_MAX];
    DcStr text0;
    const DdfEntry *entry;
    const DdfPair *pair;
    DdfMatch match;
    uint32_t length = fuzzText(data, size, text);
    uint32_t pool;
    uint32_t i;
    DcStatus status;

    DdfIndex_Init(&s_index, Fuzz_Atoms());
    DdfIndex_AddConstants(&s_index, s_constants, sizeof(s_constants) - 1, s_tokens, DDF_TOKEN_MAX);
    pool = s_index.poolUsed;
    status = DdfIndex_AddFile(&s_index, text, length, "fuzz.json", DDF_LOCATION_SYSTEM, s_tokens, DDF_TOKEN_MAX);

    if (status != DC_OK)
    {
        FUZZ_REQUIRE(status == DC_ERR_NOT_FOUND || status == DC_ERR_INVALID || status == DC_ERR_NO_SPACE);
        FUZZ_REQUIRE(s_index.entryCount == 0 && s_index.pairCount == 0 && s_index.poolUsed == pool);
        return 0;
    }

    entry = &s_index.entries[0];
    FUZZ_REQUIRE(s_index.entryCount == 1 && entry->pairCount >= 1 && s_index.pairCount == entry->pairCount);
    FUZZ_REQUIRE(fuzzInPool(entry->path) && strcmp(s_index.pool + entry->path, "fuzz.json") == 0);
    FUZZ_REQUIRE(entry->matchExpr == 0 || fuzzInPool(entry->matchExpr));

    for (i = 0; i < s_index.pairCount; i++)
    {
        pair = &s_index.pairs[i];
        text0 = DcAtoms_Text(s_index.atoms, pair->model);
        FUZZ_REQUIRE(pair->entry == 0 && text0.text[text0.length] == '\0' && text0.length < DDF_ID_MAX);
        text0 = DcAtoms_Text(s_index.atoms, pair->manufacturer);
        FUZZ_REQUIRE(text0.text[text0.length] == '\0');
    }

    text0 = DcAtoms_Text(s_index.atoms, s_index.pairs[0].model);
    memcpy(model, text0.text, text0.length + 1);
    text0 = DcAtoms_Text(s_index.atoms, s_index.pairs[0].manufacturer);
    memcpy(manufacturer, text0.text, text0.length + 1);
    DdfIndex_Match(&s_index, manufacturer, model, 0xffffffffu, &match);

    /* a pair of no model names no device: an atom 0 matches none */
    if (s_index.pairs[0].model == 0)
    {
        FUZZ_REQUIRE(match.count == 0 && !match.hasChoice);
        return 0;
    }

    FUZZ_REQUIRE(match.count == 1 && match.candidates[0] == 0);
    FUZZ_REQUIRE(!match.hasChoice || DdfIndex_MatchExpr(&s_index, match.chosen) == 0);
    FUZZ_REQUIRE(match.hasChoice == (entry->matchExpr == 0));
    return 0;
}
