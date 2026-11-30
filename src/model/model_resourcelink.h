/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef MODEL_RESOURCELINK_H
#define MODEL_RESOURCELINK_H

/* The REST API's resource links, as deCONZ v2's rest_resourcelinks.cpp keeps them: a client's
   named list of addresses, kept and never acted on. Each is its id and its JSON as deCONZ v2's
   resourcelinks table holds it, its members in deCONZ v2's order (json_canon.h), in one pool of
   text; an id once given or read is not given again in a run. Pure; the caller's struct. */

#include <stdint.h>
#include "dc_str.h"
#include "dc_text_pool.h"
#include "json_parse.h"

#ifndef MODEL_RESOURCELINKS_MAX
#define MODEL_RESOURCELINKS_MAX 100         /* deCONZ v2's MAX_RESOURCELINKS; a build's DECONZ_RESOURCELINKS_MAX */
#endif
#define MODEL_RESOURCELINK_TEXT_MAX 4096u   /* one link's JSON */
#define MODEL_RESOURCELINK_POOL_BYTES (MODEL_RESOURCELINKS_MAX * 1280u)
#define MODEL_RESOURCELINK_TOKENS (MODEL_RESOURCELINK_TEXT_MAX + 1u)  /* cj's tokens of a link's JSON: one an octet at most */
#define MODEL_RESOURCELINK_IDS 65536u

typedef enum ModelResourceLinkRefusal
{
    MODEL_RESOURCELINK_REFUSED_NONE = 0,
    MODEL_RESOURCELINK_REFUSED_NOT_FOUND = 1,
    MODEL_RESOURCELINK_REFUSED_TOO_LONG = 2,    /* its JSON past MODEL_RESOURCELINK_TEXT_MAX */
    MODEL_RESOURCELINK_REFUSED_FULL = 3,        /* no entry, no id or no room in the pool */
    MODEL_RESOURCELINK_REFUSED_UNREADABLE = 4   /* a row's JSON no object, or of a member twice */
} ModelResourceLinkRefusal;

/* A call's values, each a JSON value as deCONZ v2 writes it; empty: not given. */
typedef struct ModelResourceLinkInput
{
    DcStr classid;
    DcStr description;
    DcStr links;
    DcStr name;
    DcStr recycle;
} ModelResourceLinkInput;

typedef struct ModelResourceLink
{
    uint16_t id;                            /* 0: a free entry */
    uint8_t isSaveDue;                      /* its row to write, or to delete */
    uint8_t isDeleted;                      /* its row to delete, then the entry freed */
} ModelResourceLink;

typedef struct ModelResourceLinkStats
{
    uint32_t full;
    uint32_t tooLong;
    uint32_t unreadable;                    /* a row taken back that is no JSON object, of a member twice, or of
                                               an id another has */
} ModelResourceLinkStats;

typedef struct ModelResourceLinks
{
    ModelResourceLink entries[MODEL_RESOURCELINKS_MAX];
    char pool[MODEL_RESOURCELINK_POOL_BYTES];
    DcTextSlot slots[MODEL_RESOURCELINKS_MAX];  /* each link's JSON, by its entry */
    DcTextPool texts;
    uint8_t held[MODEL_RESOURCELINK_IDS / 8];   /* ids given or read in this run */
    char text[MODEL_RESOURCELINK_TEXT_MAX + 1]; /* a link's JSON while it is written, and its terminator */
    JsonParseToken tokens[MODEL_RESOURCELINK_TOKENS];
    ModelResourceLinkStats stats;
} ModelResourceLinks;

void ModelResourceLinks_Init(ModelResourceLinks *links);

/* The link of id, a deleted one not; 0 for none. */
const ModelResourceLink *ModelResourceLinks_Find(const ModelResourceLinks *links, uint16_t id);

/* The link's JSON. */
DcStr ModelResourceLinks_Text(const ModelResourceLinks *links, const ModelResourceLink *link);

/* A link made as deCONZ v2's createResourcelinks makes it: the input's values, type "Link", owner
   the key that makes it, description "" and recycle false where not given; its id the lowest from 1
   not given in this run. Its id, or 0 and *refusal. */
uint16_t ModelResourceLinks_Make(ModelResourceLinks *links, const ModelResourceLinkInput *input, DcStr owner,
                                 ModelResourceLinkRefusal *refusal);

/* The input's values set on the link of id, as deCONZ v2's updateResourcelinks sets them; its row
   written again also when the input gives none. On a refusal the link is as it was. */
ModelResourceLinkRefusal ModelResourceLinks_Set(ModelResourceLinks *links, uint16_t id,
                                                const ModelResourceLinkInput *input);

/* The link of id deleted, its row to be deleted, its id not given again in this run. 0 for none. */
int ModelResourceLinks_Delete(ModelResourceLinks *links, uint16_t id);

/* The link's row with the store: none due; a deleted one's entry free. */
void ModelResourceLinks_Saved(ModelResourceLink *link);

/* The ids rows hold, each bit of held an id, not given in this run, whether their rows are taken
   back or not. */
void ModelResourceLinks_HoldIds(ModelResourceLinks *links, const uint8_t held[MODEL_RESOURCELINK_IDS / 8]);

/* A row of deCONZ v2's resourcelinks table taken back, its id held, its JSON written in deCONZ v2's
   order, description "" where it is missing, null, a list or an object, as deCONZ v2's load sets
   it. 0, counted, for JSON that is no object or has a member twice, an id another link has, or no
   room. */
int ModelResourceLinks_Restore(ModelResourceLinks *links, uint16_t id, DcStr json);

#endif /* MODEL_RESOURCELINK_H */
