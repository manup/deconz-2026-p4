/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_digest.h"
#include "dc_mem.h"
#include "u_sstream_ex.h"
#include "rest_groups.h"
#include "rest_resource_json.h"

#define REST_GROUPS_SCRATCH_MAX 4096    /* a group's JSON, its etag hashed from it */

static char s_scratch[REST_GROUPS_SCRATCH_MAX];

void RestGroups_Route(const RestRoute *route, HttpMethod method, RestGroupsRoute *out)
{
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    Dc_memset(out, 0, sizeof(*out));

    if (route->partCount == 3)
    {
        out->kind = REST_GROUPS_LIST;
        out->isMethodKnown = isGet;
    }
    else if (route->partCount == 4)
    {
        out->kind = REST_GROUPS_GROUP;
        out->isMethodKnown = isGet;

        /* legacy's All group is /groups/0 */
        out->id = RestResource_Id(route->parts[3]);
        out->hasId = out->id != 0 || DcStr_EqualText(route->parts[3], "0");
    }
}

const ModelGroup *RestGroups_Find(const Model *model, uint16_t id)
{
    uint16_t address = id;
    uint32_t i;

    if (id == 0)
        address = model->groups.allAddress;

    for (i = 0; address != 0 && i < model->groups.count; i++)
    {
        if (model->groups.groups[i].address == address && !model->groups.groups[i].isDeleted)
            return &model->groups.groups[i];
    }

    return 0;
}

/* 1 when the light entry lists the group of address */
static int restGroupsHasLight(const ModelRestId *light, uint16_t address)
{
    uint32_t i;

    for (i = 0; i < light->groupCount; i++)
    {
        if (light->groups[i] == address)
            return 1;
    }

    return 0;
}

/* a light's item of name, its value's; 0 when it has none */
static const ModelItem *restGroupsLightItem(const Model *model, uint16_t id, const char *name)
{
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t resource;
    uint32_t i;

    device = RestResource_Find(model, 1, id, &resource);

    if (!device)
        return 0;

    sub = &model->resources[device->firstResource + resource];

    for (i = 0; i < sub->itemCount; i++)
    {
        if (DcStr_EqualText(DcAtoms_Text(model->atoms, model->items[sub->firstItem + i].def->name), name))
            return Model_Value(model, &model->items[sub->firstItem + i]);
    }

    return 0;
}

/* a text list of ids, as a group's row keeps it ("1,2"), as a JSON list of strings */
static void restGroupsIdList(DcStr text, JsonWrite *out)
{
    uint32_t start = 0;
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; i <= text.length; i++)
    {
        if (i < text.length && text.text[i] != ',')
            continue;

        if (i > start)
            JsonWrite_String(out, DcStr_Make(text.text + start, i - start));

        start = i + 1;
    }

    JsonWrite_ArrayEnd(out);
}

/* The group's object, its etag included when etag is given. */
static void restGroupsWrite(const Model *model, const ModelGroup *group, uint16_t id, const char *etag, JsonWrite *out)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    const ModelGroupAction *action = &group->action;
    const ModelRestId *light;
    const ModelItem *on;
    const ModelItem *reachable;
    U_SStream ss;
    DcStr type = DC_TEXT_GET(group->type);
    DcStr colormode = DC_STR("hs");
    int64_t bri = 127;
    int64_t sat = 127;
    uint32_t onCount = 0;
    uint32_t reachableCount = 0;
    uint32_t i;

    if (type.length == 0)
        type = DC_STR("LightGroup");

    if (action->isSet)
    {
        bri = action->bri;
        sat = action->sat;
    }

    if (action->isSet && action->colormode[0] != '\0')
        colormode = DcStr_Bounded(action->colormode, sizeof(action->colormode));

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("action"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("alert"));
    JsonWrite_String(out, DC_STR("none"));
    JsonWrite_Key(out, DC_STR("bri"));
    JsonWrite_Int(out, bri);
    JsonWrite_Key(out, DC_STR("colormode"));
    JsonWrite_String(out, colormode);
    JsonWrite_Key(out, DC_STR("ct"));
    JsonWrite_Int(out, action->ct);
    JsonWrite_Key(out, DC_STR("effect"));
    JsonWrite_String(out, DC_STR("none"));
    JsonWrite_Key(out, DC_STR("hue"));
    JsonWrite_Int(out, action->hue);
    JsonWrite_Key(out, DC_STR("on"));
    JsonWrite_Bool(out, action->on);
    JsonWrite_Key(out, DC_STR("sat"));
    JsonWrite_Int(out, sat);
    JsonWrite_Key(out, DC_STR("scene"));
    JsonWrite_String(out, DC_STR(""));
    JsonWrite_Key(out, DC_STR("xy"));
    JsonWrite_ArrayBegin(out);
    JsonWrite_Double(out, (double)action->x / 65535.0);
    JsonWrite_Double(out, (double)action->y / 65535.0);
    JsonWrite_ArrayEnd(out);
    JsonWrite_ObjectEnd(out);

    if (DcStr_EqualText(type, "Room"))
    {
        JsonWrite_Key(out, DC_STR("class"));
        JsonWrite_String(out, DC_TEXT_GET(group->className));
    }

    JsonWrite_Key(out, DC_STR("devicemembership"));
    restGroupsIdList(DC_TEXT_GET(group->deviceMembership), out);

    if (etag)
    {
        JsonWrite_Key(out, DC_STR("etag"));
        JsonWrite_String(out, DcStr_Bounded(etag, REST_RESOURCE_ETAG_LENGTH));
    }

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));

    /* its lights: each that lists it, as legacy's groupToMap walks its nodes */
    JsonWrite_Key(out, DC_STR("lights"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < model->lights.count; i++)
    {
        light = &model->lights.entries[i];

        if (!restGroupsHasLight(light, group->address))
            continue;

        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, light->id);
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));

        /* any_on and all_on of its reachable lights, as legacy's handleGroupEvent counts them */
        on = restGroupsLightItem(model, light->id, "state/on");
        reachable = restGroupsLightItem(model, light->id, "state/reachable");

        if (on && on->isSet && reachable && reachable->isSet && reachable->number != 0)
        {
            reachableCount++;
            onCount += on->number != 0;
        }
    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_TEXT_GET(group->name));
    JsonWrite_Key(out, DC_STR("scenes"));
    JsonWrite_ArrayBegin(out);
    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("all_on"));
    JsonWrite_Bool(out, reachableCount > 0 && onCount == reachableCount);
    JsonWrite_Key(out, DC_STR("any_on"));
    JsonWrite_Bool(out, onCount > 0);
    JsonWrite_ObjectEnd(out);
    JsonWrite_Key(out, DC_STR("type"));
    JsonWrite_String(out, type);

    if (DC_TEXT_GET(group->uniqueId).length > 0)
    {
        JsonWrite_Key(out, DC_STR("uniqueid"));
        JsonWrite_String(out, DC_TEXT_GET(group->uniqueId));
    }

    JsonWrite_ObjectEnd(out);
}

int RestGroups_Group(const Model *model, uint16_t id, JsonWrite *out)
{
    char etag[REST_RESOURCE_ETAG_LENGTH + 1];
    const ModelGroup *group = RestGroups_Find(model, id);
    JsonWrite scratch;
    U_SStream ss;
    DcStr text;

    if (!group)
        return 0;

    /* the etag of all it shows but it, as a light's */
    JsonWrite_Init(&scratch, s_scratch, sizeof(s_scratch));
    restGroupsWrite(model, group, group->address, 0, &scratch);

    if (JsonWrite_Finish(&scratch, &text) != DC_OK)
        text = DcStr_Make("", 0);

    U_sstream_init(&ss, etag, sizeof(etag));
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(DC_FNV1A_64_OFFSET, text.text, text.length), 16, 0);
    U_sstream_put_hex_u64(&ss, DcFnv1a_64(0x84222325cbf29ce4u, text.text, text.length), 16, 0);
    restGroupsWrite(model, group, group->address, etag, out);
    return 1;
}

void RestGroups_List(const Model *model, JsonWrite *out)
{
    char texts[MODEL_GROUP_MAX][REST_RESOURCE_ID_TEXT_MAX];
    uint16_t ids[MODEL_GROUP_MAX];
    uint32_t order[MODEL_GROUP_MAX];
    const ModelGroup *group;
    U_SStream ss;
    uint32_t count = 0;
    uint32_t swap;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < model->groups.count; i++)
    {
        group = &model->groups.groups[i];

        if (group->isDeleted || group->address == model->groups.allAddress)
            continue;

        ids[count] = group->address;
        U_sstream_init(&ss, texts[count], REST_RESOURCE_ID_TEXT_MAX);
        U_sstream_put_ulonglong(&ss, group->address);
        order[count] = count;
        count++;
    }

    /* by the id's text, as a QMap orders legacy's keys */
    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && JsonWrite_KeyCompare(DcStr_Bounded(texts[order[j - 1]], REST_RESOURCE_ID_TEXT_MAX),
                                                  DcStr_Bounded(texts[order[j]], REST_RESOURCE_ID_TEXT_MAX)) > 0; j--)
        {
            swap = order[j];
            order[j] = order[j - 1];
            order[j - 1] = swap;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, DcStr_Bounded(texts[order[i]], REST_RESOURCE_ID_TEXT_MAX));
        (void)RestGroups_Group(model, ids[order[i]], out);
    }

    JsonWrite_ObjectEnd(out);
}

void RestGroups_OfLight(const Model *model, uint16_t lightId, JsonWrite *out)
{
    char text[REST_RESOURCE_ID_TEXT_MAX];
    const ModelRestId *light = ModelRestIds_ById(&model->lights, lightId);
    U_SStream ss;
    uint32_t i;

    JsonWrite_ArrayBegin(out);

    for (i = 0; light && i < light->groupCount; i++)
    {
        U_sstream_init(&ss, text, sizeof(text));

        if (light->groups[i] == model->groups.allAddress)
            U_sstream_put_ulonglong(&ss, 0);
        else
            U_sstream_put_ulonglong(&ss, light->groups[i]);

        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    }

    JsonWrite_ArrayEnd(out);
}
