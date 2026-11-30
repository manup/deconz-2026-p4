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
#include "u_sstream_ex.h"
#include "api_write_inner.h"

#define API_WRITE_RESOURCELINK_TOO_LONG "resource link too long"

/* A key deCONZ v2 takes, the kind of its value, and whether a PUT takes it too. */
typedef struct ApiWriteResourceLinkKey
{
    const char *name;
    uint8_t value;                          /* JsonKeyValue; a list for links */
    uint8_t isPut;
} ApiWriteResourceLinkKey;

static const ApiWriteResourceLinkKey s_keys[] = {
    { "classid", JSON_KEY_NUMBER, 1 },
    { "description", JSON_KEY_STRING, 1 },
    { "links", JSON_KEY_OTHER, 1 },
    { "name", JSON_KEY_STRING, 1 },
    { "recycle", JSON_KEY_BOOL, 1 },
    { "type", JSON_KEY_STRING, 0 },
};

static const char *const s_required[] = { "name", "classid", "links" };

static DcStr apiWriteResourceLinkAt(const char *name, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/resourcelinks/");
    U_sstream_put_str(&ss, name);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

static const ApiWriteResourceLinkKey *apiWriteResourceLinkKey(const char *name, int isPut)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_keys) / sizeof(s_keys[0]); i++)
    {
        if (Dc_streq(s_keys[i].name, name) && (s_keys[i].isPut || !isPut))
            return &s_keys[i];
    }

    return 0;
}

static int apiWriteResourceLinkIsKind(JsonParse *json, const JsonKey *key, const ApiWriteResourceLinkKey *taken)
{
    if (taken->value == JSON_KEY_OTHER)
        return key->value == JSON_KEY_OTHER && JsonParse_IsArray(json, key->ref);

    return key->value == taken->value;
}

/* a POST's keys it requires, each one missing an error in deCONZ v2's order; 1 when none is */
static int apiWriteResourceLinkRequired(ApiWrite *write)
{
    char address[API_WRITE_ADDRESS_MAX];
    uint32_t i;

    for (i = 0; i < sizeof(s_required) / sizeof(s_required[0]); i++)
    {
        if (JsonKeys_Find(&write->keys, s_required[i]))
            continue;

        ApiWriteInner_Error(write, API_WRITE_ERR_MISSING_PARAMETER,
                            apiWriteResourceLinkAt(s_required[i], address, sizeof(address)),
                            "invalid/missing parameters in body", "", "", "");
        write->status = 400;
    }

    return write->status == 200;
}

/* each key one of deCONZ v2's of its kind, every other an error in the keys' order; 1 when all are */
static int apiWriteResourceLinkChecked(ApiWrite *write, JsonParse *json, int isPut)
{
    const ApiWriteResourceLinkKey *taken;
    const JsonKey *key;
    char address[API_WRITE_ADDRESS_MAX];
    DcStr at;
    uint32_t i;

    for (i = 0; i < write->keys.count; i++)
    {
        key = &write->keys.keys[i];
        taken = apiWriteResourceLinkKey(key->name, isPut);
        at = apiWriteResourceLinkAt(key->name, address, sizeof(address));

        if (!taken)
            ApiWriteInner_Error(write, API_WRITE_ERR_PARAMETER_NOT_AVAILABLE, at, "parameter, ", key->name,
                                ", not available", "");
        else if (!apiWriteResourceLinkIsKind(json, key, taken))
            ApiWriteInner_Error(write, API_WRITE_ERR_INVALID_VALUE, at, "invalid value, ", key->text,
                                ", for parameter, ", key->name);
        else
            continue;

        write->status = 400;
    }

    return write->status == 200;
}

/* the keys' values as deCONZ v2 writes them: classid a double, links without spaces; 0 when one
   does not fit */
static int apiWriteResourceLinkValues(ApiWrite *write, JsonParse *json)
{
    ApiWriteResourceLinkBody *body = &write->resourceLink;
    const JsonKey *key;
    JsonWrite out;
    uint32_t length;

    Dc_memset(&body->input, 0, sizeof(body->input));
    key = JsonKeys_Find(&write->keys, "classid");

    if (key)
    {
        length = JsonWrite_DoubleText(key->number, body->classid, sizeof(body->classid));

        if (length == 0)
            return 0;

        body->input.classid = DcStr_Make(body->classid, length);
    }

    key = JsonKeys_Find(&write->keys, "links");

    if (key)
    {
        JsonWrite_Init(&out, body->links, sizeof(body->links));

        if (JsonCanon_Write(json, key->ref, 0, 0, &out) != DC_OK || JsonWrite_Finish(&out, &body->input.links) != DC_OK)
            return 0;
    }

    key = JsonKeys_Find(&write->keys, "description");

    if (key)
        body->input.description = key->raw;

    key = JsonKeys_Find(&write->keys, "name");

    if (key)
        body->input.name = key->raw;

    key = JsonKeys_Find(&write->keys, "recycle");

    if (key)
        body->input.recycle = key->raw;

    return 1;
}

/* A body read as deCONZ v2 reads it, any JSON value, one that is no object of no key, and checked;
   its values in write->resourceLink. 0, the write answered, when it is refused. */
static int apiWriteResourceLinkRead(ApiWrite *write, DcStr body, DcStr at, int isPut)
{
    JsonParse json;
    DcStatus status;

    write->keys.count = 0;
    status = JsonParse_Document(&json, body.text, body.length, write->tokens, MODEL_RESOURCELINK_TOKENS);

    /* more tokens than a link's longest JSON has, one an octet */
    if (status == DC_ERR_NO_SPACE)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, at, API_WRITE_RESOURCELINK_TOO_LONG, "", "", "");
        return 0;
    }

    /* more keys than the reader holds, or a name too long, as invalid JSON as every write of p4's */
    if (status == DC_OK && JsonParse_IsObject(&json, 0))
        status = JsonKeys_Read(&json, 0, &write->keys);

    if (status != DC_OK)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, DC_STR("/resourcelinks"),
                            "body contains invalid JSON", "", "", "");
        return 0;
    }

    if ((!isPut && !apiWriteResourceLinkRequired(write)) || !apiWriteResourceLinkChecked(write, &json, isPut))
        return 0;

    if (!apiWriteResourceLinkValues(write, &json))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, at, API_WRITE_RESOURCELINK_TOO_LONG, "", "", "");
        return 0;
    }

    return 1;
}

static void apiWriteResourceLinkRefused(ApiWrite *write, ModelResourceLinkRefusal refusal, DcStr at)
{
    if (refusal == MODEL_RESOURCELINK_REFUSED_FULL)
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_TOO_MANY_ITEMS, at, "too many items in list", "", "", "");
    else
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, at, API_WRITE_RESOURCELINK_TOO_LONG, "", "", "");
}

void ApiWriteResourceLink_Create(ApiWrite *write, DcStr owner, DcStr body)
{
    const ApiWriteSink *sink = write->in->sink;
    ModelResourceLinkRefusal refusal;
    DcStr at = DC_STR("/resourcelinks");
    uint16_t id;

    if (!apiWriteResourceLinkRead(write, body, at, 0))
        return;

    id = sink->makeResourceLink(&write->resourceLink.input, owner, &refusal);

    if (id == 0)
        apiWriteResourceLinkRefused(write, refusal, at);
    else
        ApiWriteInner_SuccessId(write, id);
}

/* a set key's value as the link holds it */
static DcStr apiWriteResourceLinkValue(const ApiWrite *write, const char *name)
{
    const ModelResourceLinkInput *input = &write->resourceLink.input;

    if (Dc_streq(name, "classid"))
        return input->classid;

    if (Dc_streq(name, "description"))
        return input->description;

    if (Dc_streq(name, "links"))
        return input->links;

    if (Dc_streq(name, "name"))
        return input->name;

    return input->recycle;
}

int ApiWriteResourceLink_Set(ApiWrite *write, uint16_t id, DcStr body)
{
    const ApiWriteSink *sink = write->in->sink;
    const char *name;
    char address[API_WRITE_ADDRESS_MAX];
    char keyAddress[API_WRITE_ADDRESS_MAX];
    ModelResourceLinkRefusal refusal;
    DcStr at;
    uint32_t i;

    /* an unknown link before its body, as deCONZ v2 */
    if (!ModelResourceLinks_Find(&write->in->state.model->resourceLinks, id))
        return 0;

    at = ApiWriteInner_Address("/resourcelinks/", id, "", 0, address, sizeof(address));

    if (!apiWriteResourceLinkRead(write, body, at, 1))
        return 1;

    refusal = sink->setResourceLink(id, &write->resourceLink.input);

    if (refusal == MODEL_RESOURCELINK_REFUSED_NOT_FOUND)
        return 0;

    if (refusal != MODEL_RESOURCELINK_REFUSED_NONE)
    {
        apiWriteResourceLinkRefused(write, refusal, at);
        return 1;
    }

    for (i = 0; i < write->keys.count; i++)
    {
        name = write->keys.keys[i].name;
        ApiWriteInner_SuccessOf(write, ApiWriteInner_Address("/resourcelinks/", id, "", name, keyAddress,
                                                             sizeof(keyAddress)),
                                apiWriteResourceLinkValue(write, name), 0);
    }

    return 1;
}

int ApiWriteResourceLink_Delete(ApiWrite *write, uint16_t id)
{
    const ApiWriteSink *sink = write->in->sink;
    char text[48];
    U_SStream ss;

    if (!sink->deleteResourceLink(id))
        return 0;

    /* deCONZ v2's success of a text alone */
    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "/resourcelinks/");
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, " deleted.");
    ApiWriteInner_SuccessText(write, DC_STR(""), DcStr_Make(text, U_sstream_pos(&ss)));
    return 1;
}
