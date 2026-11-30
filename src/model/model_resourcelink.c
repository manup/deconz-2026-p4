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
#include "json_write.h"
#include "model_resourcelink.h"

DC_STATIC_ASSERT(model_resourcelinks_ids, MODEL_RESOURCELINKS_MAX >= 1 && MODEL_RESOURCELINKS_MAX < MODEL_RESOURCELINK_IDS);

void ModelResourceLinks_Init(ModelResourceLinks *links)
{
    Dc_memset(links, 0, sizeof(*links));
    DcTextPool_Init(&links->texts, links->pool, sizeof(links->pool), links->slots, MODEL_RESOURCELINKS_MAX);
}

static uint32_t modelResourceLinkSlot(const ModelResourceLinks *links, const ModelResourceLink *link)
{
    return (uint32_t)(link - links->entries);
}

static int modelResourceLinkIsHeld(const ModelResourceLinks *links, uint16_t id)
{
    return (links->held[id / 8u] >> (id % 8u)) & 1u;
}

static void modelResourceLinkHold(ModelResourceLinks *links, uint16_t id)
{
    links->held[id / 8u] |= (uint8_t)(1u << (id % 8u));
}

void ModelResourceLinks_HoldIds(ModelResourceLinks *links, const uint8_t held[MODEL_RESOURCELINK_IDS / 8])
{
    uint32_t i;

    for (i = 0; i < MODEL_RESOURCELINK_IDS / 8; i++)
        links->held[i] |= held[i];
}

static ModelResourceLink *modelResourceLinkFind(ModelResourceLinks *links, uint16_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < MODEL_RESOURCELINKS_MAX; i++)
    {
        if (links->entries[i].id == id && !links->entries[i].isDeleted)
            return &links->entries[i];
    }

    return 0;
}

const ModelResourceLink *ModelResourceLinks_Find(const ModelResourceLinks *links, uint16_t id)
{
    return modelResourceLinkFind((ModelResourceLinks *)links, id);
}

DcStr ModelResourceLinks_Text(const ModelResourceLinks *links, const ModelResourceLink *link)
{
    return DcTextPool_Text(&links->texts, modelResourceLinkSlot(links, link));
}

static ModelResourceLink *modelResourceLinkFree(ModelResourceLinks *links)
{
    uint32_t i;

    for (i = 0; i < MODEL_RESOURCELINKS_MAX; i++)
    {
        if (links->entries[i].id == 0)
            return &links->entries[i];
    }

    return 0;
}

/* the lowest id from 1 not given or read in this run, as deCONZ v2's search of its list, whose
   deleted links stay in it until the stop; 0 for none */
static uint16_t modelResourceLinkFreeId(const ModelResourceLinks *links)
{
    uint32_t id;

    for (id = 1; id < MODEL_RESOURCELINK_IDS; id++)
    {
        if (!modelResourceLinkIsHeld(links, (uint16_t)id))
            return (uint16_t)id;
    }

    return 0;
}

/* text kept as the link's JSON in place of its own; FULL, its own kept, when the pool has no room */
static ModelResourceLinkRefusal modelResourceLinkKeep(ModelResourceLinks *links, ModelResourceLink *link, DcStr text)
{
    if (!DcTextPool_Keep(&links->texts, modelResourceLinkSlot(links, link), text))
    {
        links->stats.full++;
        return MODEL_RESOURCELINK_REFUSED_FULL;
    }

    return MODEL_RESOURCELINK_REFUSED_NONE;
}

static void modelResourceLinkMember(JsonWrite *out, DcStr name, DcStr value, DcStr fallback)
{
    JsonWrite_Key(out, name);

    if (value.length > 0)
        JsonWrite_Raw(out, value);
    else
        JsonWrite_Raw(out, fallback);
}

uint16_t ModelResourceLinks_Make(ModelResourceLinks *links, const ModelResourceLinkInput *input, DcStr owner,
                                 ModelResourceLinkRefusal *refusal)
{
    ModelResourceLink *link = modelResourceLinkFree(links);
    uint16_t id = modelResourceLinkFreeId(links);
    JsonWrite out;
    DcStr text;

    if (!link || id == 0)
    {
        links->stats.full++;
        *refusal = MODEL_RESOURCELINK_REFUSED_FULL;
        return 0;
    }

    /* deCONZ v2's QVariantMap: its members in their names' order */
    JsonWrite_Init(&out, links->text, sizeof(links->text));
    JsonWrite_ObjectBegin(&out);
    modelResourceLinkMember(&out, DC_STR("classid"), input->classid, DC_STR("0"));
    modelResourceLinkMember(&out, DC_STR("description"), input->description, DC_STR("\"\""));
    modelResourceLinkMember(&out, DC_STR("links"), input->links, DC_STR("[]"));
    modelResourceLinkMember(&out, DC_STR("name"), input->name, DC_STR("\"\""));
    JsonWrite_Key(&out, DC_STR("owner"));
    JsonWrite_String(&out, owner);
    modelResourceLinkMember(&out, DC_STR("recycle"), input->recycle, DC_STR("false"));
    modelResourceLinkMember(&out, DC_STR("type"), DC_STR("\"Link\""), DC_STR(""));
    JsonWrite_ObjectEnd(&out);

    if (JsonWrite_Finish(&out, &text) != DC_OK)
    {
        links->stats.tooLong++;
        *refusal = MODEL_RESOURCELINK_REFUSED_TOO_LONG;
        return 0;
    }

    *refusal = modelResourceLinkKeep(links, link, text);

    if (*refusal != MODEL_RESOURCELINK_REFUSED_NONE)
        return 0;

    link->id = id;
    link->isSaveDue = 1;
    modelResourceLinkHold(links, id);
    return id;
}

/* the member of name set to value, when it is given */
static uint32_t modelResourceLinkSetMember(JsonCanonMember *members, uint32_t count, const char *name, DcStr value)
{
    if (value.length == 0)
        return count;

    members[count].name = name;
    members[count].raw = value;
    return count + 1;
}

/* text, a JSON object, written again in deCONZ v2's order with members set, as the link's JSON */
static ModelResourceLinkRefusal modelResourceLinkRewrite(ModelResourceLinks *links, ModelResourceLink *link,
                                                         DcStr text, const JsonCanonMember *members, uint32_t count)
{
    JsonParse json;
    JsonWrite out;
    DcStr written;
    DcStatus status;

    status = JsonParse_Document(&json, text.text, text.length, links->tokens, MODEL_RESOURCELINK_TOKENS);

    if (status == DC_OK && !JsonParse_IsObject(&json, 0))
        status = DC_ERR_INVALID;

    if (status == DC_OK)
    {
        JsonWrite_Init(&out, links->text, sizeof(links->text));
        status = JsonCanon_Write(&json, 0, members, count, &out);
    }

    if (status == DC_OK)
        status = JsonWrite_Finish(&out, &written);

    if (status == DC_ERR_INVALID)
    {
        links->stats.unreadable++;
        return MODEL_RESOURCELINK_REFUSED_UNREADABLE;
    }

    if (status != DC_OK)
    {
        links->stats.tooLong++;
        return MODEL_RESOURCELINK_REFUSED_TOO_LONG;
    }

    return modelResourceLinkKeep(links, link, written);
}

ModelResourceLinkRefusal ModelResourceLinks_Set(ModelResourceLinks *links, uint16_t id,
                                                const ModelResourceLinkInput *input)
{
    ModelResourceLink *link = modelResourceLinkFind(links, id);
    JsonCanonMember members[5];
    ModelResourceLinkRefusal refusal;
    uint32_t count = 0;

    if (!link)
        return MODEL_RESOURCELINK_REFUSED_NOT_FOUND;

    count = modelResourceLinkSetMember(members, count, "classid", input->classid);
    count = modelResourceLinkSetMember(members, count, "description", input->description);
    count = modelResourceLinkSetMember(members, count, "links", input->links);
    count = modelResourceLinkSetMember(members, count, "name", input->name);
    count = modelResourceLinkSetMember(members, count, "recycle", input->recycle);
    refusal = modelResourceLinkRewrite(links, link, ModelResourceLinks_Text(links, link), members, count);

    if (refusal == MODEL_RESOURCELINK_REFUSED_NONE)
        link->isSaveDue = 1;

    return refusal;
}

int ModelResourceLinks_Delete(ModelResourceLinks *links, uint16_t id)
{
    ModelResourceLink *link = modelResourceLinkFind(links, id);
    uint32_t slot;

    if (!link)
        return 0;

    slot = modelResourceLinkSlot(links, link);
    DcTextPool_Free(&links->texts, slot);
    link->isDeleted = 1;
    link->isSaveDue = 1;
    return 1;
}

void ModelResourceLinks_Saved(ModelResourceLink *link)
{
    link->isSaveDue = 0;

    if (link->isDeleted)
        Dc_memset(link, 0, sizeof(*link));
}

int ModelResourceLinks_Restore(ModelResourceLinks *links, uint16_t id, DcStr json)
{
    ModelResourceLink *link = modelResourceLinkFree(links);
    JsonCanonMember description;
    JsonParseRef ref;
    JsonParse parsed;
    uint32_t count = 0;

    if (id == 0)
        return 0;

    modelResourceLinkHold(links, id);

    if (modelResourceLinkFind(links, id))
    {
        links->stats.unreadable++;
        return 0;
    }

    if (!link)
    {
        links->stats.full++;
        return 0;
    }

    /* description "" where QVariant::toString gives none, as deCONZ v2's load sets it */
    if (JsonParse_Document(&parsed, json.text, json.length, links->tokens, MODEL_RESOURCELINK_TOKENS) == DC_OK &&
        JsonParse_IsObject(&parsed, 0))
    {
        ref = JsonParse_Member(&parsed, 0, "description");

        if (ref == JSON_PARSE_NONE ||
            (!JsonParse_IsString(&parsed, ref) &&
             (!JsonParse_IsPrimitive(&parsed, ref) || DcStr_EqualText(JsonParse_Raw(&parsed, ref), "null"))))
        {
            description.name = "description";
            description.raw = DC_STR("\"\"");
            count = 1;
        }
    }

    link->id = id;

    if (modelResourceLinkRewrite(links, link, json, &description, count) != MODEL_RESOURCELINK_REFUSED_NONE)
    {
        DcTextPool_Free(&links->texts, modelResourceLinkSlot(links, link));
        link->id = 0;
        return 0;
    }

    return 1;
}
