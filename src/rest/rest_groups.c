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
#include "group.h"
#include "u_sstream_ex.h"
#include "json_parse.h"
#include "json_keys.h"
#include "rest_groups.h"
#include "rest_resource_json.h"
#include "rule_action.h"

#define REST_GROUPS_SCRATCH_MAX 4096    /* a group's JSON, its etag hashed from it */
#define REST_GROUPS_NAME_MAX 32         /* legacy's longest name of a group */
#define REST_GROUPS_LIST_TOKENS 160     /* a list of ids in a body */

static char s_scratch[REST_GROUPS_SCRATCH_MAX];
/* What one write takes and answers; the REST thread's alone. */
static RuleActionWrite s_action;

/* the write's answers, or for no such group or scene not found: 0 */
static int restGroupsAnswer(int isFound, RestAnswer *answer)
{
    if (isFound)
        RestApi_WriteAnswers(answer, &s_action);

    return isFound;
}

void RestGroups_Route(const RestRoute *route, HttpMethod method, RestGroupsRoute *out)
{
    int isGet = method == HTTP_METHOD_GET || method == HTTP_METHOD_HEAD;

    Dc_memset(out, 0, sizeof(*out));

    if (route->partCount == 3)
    {
        out->kind = REST_GROUPS_LIST;
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;
    }
    else if (route->partCount >= 5 && route->partCount <= 7 && DcStr_EqualText(route->parts[4], "scenes"))
    {
        out->id = RestId_Parse(route->parts[3]);
        out->hasId = out->id != 0 || DcStr_EqualText(route->parts[3], "0");
        out->kind = REST_GROUPS_SCENES;
        out->isMethodKnown = isGet || method == HTTP_METHOD_POST;

        if (route->partCount >= 6)
        {
            uint16_t scene = RestId_Parse(route->parts[5]);

            out->sceneText = route->parts[5];
            out->hasScene = (scene != 0 && scene < 256) || DcStr_EqualText(route->parts[5], "0");
            out->scene = (uint8_t)scene;
            out->kind = REST_GROUPS_SCENE;
            out->isMethodKnown = isGet || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH ||
                                 method == HTTP_METHOD_DELETE;
        }

        if (route->partCount == 7 && DcStr_EqualText(route->parts[6], "store"))
        {
            out->kind = REST_GROUPS_SCENE_STORE;
            out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
        }
        else if (route->partCount == 7 && DcStr_EqualText(route->parts[6], "recall"))
        {
            out->kind = REST_GROUPS_SCENE_RECALL;
            out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;

            if (DcStr_EqualText(route->parts[5], "next"))
                out->step = 1;
            else if (DcStr_EqualText(route->parts[5], "prev"))
                out->step = -1;
        }
        else if (route->partCount == 7)
        {
            out->kind = REST_GROUPS_NONE;
        }
    }
    else if (route->partCount == 5 && DcStr_EqualText(route->parts[4], "action"))
    {
        out->kind = REST_GROUPS_ACTION;
        out->isMethodKnown = method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH;
        out->id = RestId_Parse(route->parts[3]);
        out->hasId = out->id != 0 || DcStr_EqualText(route->parts[3], "0");
    }
    else if (route->partCount == 4)
    {
        out->kind = REST_GROUPS_GROUP;
        out->isMethodKnown = isGet || method == HTTP_METHOD_PUT || method == HTTP_METHOD_PATCH ||
                             method == HTTP_METHOD_DELETE;

        /* legacy's All group is /groups/0 */
        out->id = RestId_Parse(route->parts[3]);
        out->hasId = out->id != 0 || DcStr_EqualText(route->parts[3], "0");
    }
}

const ModelGroup *RestGroups_Find(const Model *model, uint16_t id)
{
    const ModelGroup *group;
    uint16_t address = id;

    if (id == 0)
        address = model->groups.allAddress;

    group = ModelGroups_Of(&model->groups, address);

    if (group && group->isDeleted)
        return 0;

    return group;
}

/* a light's item of name, its value's; 0 when it has none */
static const ModelItem *restGroupsLightItem(const Model *model, uint16_t id, const char *name)
{
    const ModelResource *sub;
    const ModelDevice *device;
    uint32_t resource;
    uint32_t i;

    device = Model_ByRestId(model, 1, id, &resource);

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
    char text[REST_ID_TEXT_MAX];
    const ModelGroupAction *action = &group->action;
    const ModelRestId *light;
    U_SStream ss;
    DcStr type = DC_TEXT_GET(group->type);
    DcStr colormode = DC_STR("hs");
    int64_t bri = 127;
    int64_t sat = 127;
    uint32_t i;
    int anyOn;
    int allOn;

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

    if (action->hasScene)
    {
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, action->scene);
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    }
    else
    {
        JsonWrite_String(out, DC_STR(""));
    }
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
        JsonWrite_String(out, DcStr_Bounded(etag, REST_API_ETAG_LENGTH));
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

        if (!ModelRestId_HasGroup(light, group->address))
            continue;

        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, light->id);
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));

    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_TEXT_GET(group->name));
    /* its scenes, legacy's id, name, transitiontime and lightcount, by their id */
    JsonWrite_Key(out, DC_STR("scenes"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < 256; i++)
    {
        const ModelScene *scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

        if (!scene || scene->isDeleted)
            continue;

        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, i);
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("id"));
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_Key(out, DC_STR("lightcount"));
        JsonWrite_Int(out, scene->lightCount);
        JsonWrite_Key(out, DC_STR("name"));
        JsonWrite_String(out, DC_TEXT_GET(scene->name));
        JsonWrite_Key(out, DC_STR("transitiontime"));
        JsonWrite_Int(out, scene->tt);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_ObjectBegin(out);
    Group_State(model, group->address, &anyOn, &allOn);
    JsonWrite_Key(out, DC_STR("all_on"));
    JsonWrite_Bool(out, allOn);
    JsonWrite_Key(out, DC_STR("any_on"));
    JsonWrite_Bool(out, anyOn);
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
    char etag[REST_API_ETAG_LENGTH + 1];
    const ModelGroup *group = RestGroups_Find(model, id);
    JsonWrite scratch;
    DcStr text;

    if (!group)
        return 0;

    /* the etag of all it shows but it, as a light's */
    JsonWrite_Init(&scratch, s_scratch, sizeof(s_scratch));
    restGroupsWrite(model, group, group->address, 0, &scratch);

    if (JsonWrite_Finish(&scratch, &text) != DC_OK)
        text = DcStr_Make("", 0);

    RestApi_Etag(text, etag);
    restGroupsWrite(model, group, group->address, etag, out);
    return 1;
}

void RestGroups_List(const Model *model, JsonWrite *out)
{
    char text[REST_ID_TEXT_MAX];
    uint16_t ids[MODEL_GROUP_MAX];
    const ModelGroup *group;
    uint32_t count = 0;
    uint32_t i;

    for (i = 0; i < model->groups.count; i++)
    {
        group = &model->groups.groups[i];

        if (!group->isDeleted && group->address != model->groups.allAddress)
            ids[count++] = group->address;
    }

    RestId_Sort(ids, count);
    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(out, RestId_Text(ids[i], text));
        (void)RestGroups_Group(model, ids[i], out);
    }

    JsonWrite_ObjectEnd(out);
}
void RestGroups_OfLight(const Model *model, uint16_t lightId, JsonWrite *out)
{
    char text[REST_ID_TEXT_MAX];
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

void RestGroups_Create(const Model *model, const char *body, uint32_t length, const RuleActionSink *sink,
                       RestAnswer *answer)
{
    RuleAction_GroupCreate(&s_action, model, sink, body, length);
    RestApi_WriteAnswers(answer, &s_action);
}
int RestGroups_Set(const Model *model, uint16_t id, const char *body, uint32_t length, const RuleActionSink *sink,
                   RestAnswer *answer)
{
    return restGroupsAnswer(RuleAction_GroupSet(&s_action, model, sink, id, body, length), answer);
}
int RestGroups_Delete(const Model *model, uint16_t id, const RuleActionSink *sink, RestAnswer *answer)
{
    return restGroupsAnswer(RuleAction_GroupDelete(&s_action, model, sink, id), answer);
}
int RestGroups_Act(const Model *model, uint16_t id, const char *body, uint32_t length, const RuleActionSink *sink,
                   RestAnswer *answer)
{
    return restGroupsAnswer(RuleAction_GroupAction(&s_action, model, sink, id, body, length), answer);
}

int RestGroups_Event(const Model *model, uint16_t address, JsonWrite *out)
{
    char text[REST_ID_TEXT_MAX];
    U_SStream ss;
    uint16_t id = address;
    int anyOn;
    int allOn;

    /* legacy's All group is /groups/0, its id its address as groupToMap's */
    if (address == model->groups.allAddress)
        id = 0;

    if (!RestGroups_Find(model, id))
        return 0;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, address);

    Group_State(model, address, &anyOn, &allOn);
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("e"));
    JsonWrite_String(out, DC_STR("changed"));
    JsonWrite_Key(out, DC_STR("id"));
    JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
    JsonWrite_Key(out, DC_STR("r"));
    JsonWrite_String(out, DC_STR("groups"));
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("all_on"));
    JsonWrite_Bool(out, allOn);
    JsonWrite_Key(out, DC_STR("any_on"));
    JsonWrite_Bool(out, anyOn);
    JsonWrite_ObjectEnd(out);
    JsonWrite_Key(out, DC_STR("t"));
    JsonWrite_String(out, DC_STR("event"));
    JsonWrite_ObjectEnd(out);
    return 1;
}

/* 1 when a's decimal text comes before b's, as a QVariantMap orders its keys */
static int restGroupsTextBefore(uint32_t a, uint32_t b)
{
    char ta[4] = { 0, 0, 0, 0 };
    char tb[4] = { 0, 0, 0, 0 };
    U_SStream ss;

    U_sstream_init(&ss, ta, sizeof(ta));
    U_sstream_put_ulonglong(&ss, a);
    U_sstream_init(&ss, tb, sizeof(tb));
    U_sstream_put_ulonglong(&ss, b);
    return Dc_memcmp(ta, tb, sizeof(ta)) < 0;
}

int RestGroups_Scenes(const Model *model, uint16_t id, JsonWrite *out)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    const ModelScene *scene;
    char text[REST_ID_TEXT_MAX];
    uint8_t ids[256];
    uint32_t count = 0;
    U_SStream ss;
    uint32_t i;
    uint32_t j;
    uint8_t sid;

    if (!group)
        return 0;

    for (i = 0; i < 256; i++)
    {
        scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

        if (scene && !scene->isDeleted)
            ids[count++] = (uint8_t)i;
    }

    /* legacy's QVariantMap: its keys in the order of their text */
    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && restGroupsTextBefore(ids[j], ids[j - 1]); j--)
        {
            sid = ids[j];
            ids[j] = ids[j - 1];
            ids[j - 1] = sid;
        }
    }

    JsonWrite_ObjectBegin(out);

    for (i = 0; i < count; i++)
    {
        scene = ModelScenes_FindConst(&model->scenes, group->address, ids[i]);
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, ids[i]);
        JsonWrite_Key(out, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("lights"));
        JsonWrite_ArrayBegin(out);

        for (j = 0; j < scene->lightCount; j++)
        {
            U_sstream_init(&ss, text, sizeof(text));
            U_sstream_put_ulonglong(&ss, scene->lights[j].lightId);
            JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
        }

        JsonWrite_ArrayEnd(out);
        JsonWrite_Key(out, DC_STR("name"));
        JsonWrite_String(out, DC_TEXT_GET(scene->name));
        JsonWrite_Key(out, DC_STR("transitiontime"));
        JsonWrite_Int(out, scene->tt);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ObjectEnd(out);
    return 1;
}

int RestGroups_Scene(const Model *model, uint16_t id, uint8_t sceneId, JsonWrite *out)
{
    const ModelGroup *group = RestGroups_Find(model, id);
    const ModelScene *scene = 0;
    const ModelSceneLight *light;
    char text[REST_ID_TEXT_MAX];
    U_SStream ss;
    double x;
    double y;
    uint32_t i;

    if (group)
        scene = ModelScenes_FindConst(&model->scenes, group->address, sceneId);

    if (!scene || scene->isDeleted)
        return 0;

    JsonWrite_ObjectBegin(out);
    JsonWrite_Key(out, DC_STR("lights"));
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < scene->lightCount; i++)
    {
        light = &scene->lights[i];
        U_sstream_init(&ss, text, sizeof(text));
        U_sstream_put_ulonglong(&ss, light->lightId);
        JsonWrite_ObjectBegin(out);
        JsonWrite_Key(out, DC_STR("bri"));
        JsonWrite_Int(out, light->bri);

        /* its colour of a light that has one, as legacy's hasColor asks */
        if (restGroupsLightItem(model, light->lightId, "state/colormode"))
        {
            JsonWrite_Key(out, DC_STR("colormode"));
            JsonWrite_String(out, DcStr_Bounded(light->colormode, sizeof(light->colormode)));

            if (Dc_streq(light->colormode, "ct"))
            {
                JsonWrite_Key(out, DC_STR("ct"));
                JsonWrite_Int(out, light->ct);
            }
            else if (Dc_streq(light->colormode, "hs"))
            {
                JsonWrite_Key(out, DC_STR("hue"));
                JsonWrite_Int(out, light->ehue);
            }
        }

        JsonWrite_Key(out, DC_STR("id"));
        JsonWrite_String(out, DcStr_Make(text, U_sstream_pos(&ss)));
        JsonWrite_Key(out, DC_STR("on"));
        JsonWrite_Bool(out, light->on);

        if (restGroupsLightItem(model, light->lightId, "state/colormode") && Dc_streq(light->colormode, "hs"))
        {
            JsonWrite_Key(out, DC_STR("sat"));
            JsonWrite_Int(out, light->sat);
        }

        JsonWrite_Key(out, DC_STR("transitiontime"));
        JsonWrite_Int(out, light->tt);

        /* legacy's x and y, of 65535, at most 0.9961 */
        if (restGroupsLightItem(model, light->lightId, "state/colormode") && Dc_streq(light->colormode, "xy"))
        {
            x = (double)light->x / 65535.0;
            y = (double)light->y / 65535.0;

            if (x > 0.9961)
                x = 0.9961;

            if (y > 0.9961)
                y = 0.9961;

            JsonWrite_Key(out, DC_STR("x"));
            JsonWrite_Double(out, x);
            JsonWrite_Key(out, DC_STR("y"));
            JsonWrite_Double(out, y);
        }

        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ArrayEnd(out);
    JsonWrite_Key(out, DC_STR("name"));
    JsonWrite_String(out, DC_TEXT_GET(scene->name));
    JsonWrite_Key(out, DC_STR("state"));
    JsonWrite_Int(out, 0);
    JsonWrite_ObjectEnd(out);
    return 1;
}

int RestGroups_SceneCreate(const Model *model, uint16_t id, const char *body, uint32_t length,
                           const RuleActionSink *sink, RestAnswer *answer)
{
    return restGroupsAnswer(RuleAction_SceneCreate(&s_action, model, sink, id, body, length), answer);
}
int RestGroups_SceneSet(const Model *model, const RestGroupsRoute *path, HttpMethod method, const char *body,
                        uint32_t length, const RuleActionSink *sink, RestAnswer *answer)
{
    RuleActionSceneCall call = RULE_ACTION_SCENE_NAME;

    if (path->kind == REST_GROUPS_SCENE_STORE)
        call = RULE_ACTION_SCENE_STORE;
    else if (path->kind == REST_GROUPS_SCENE_RECALL)
        call = RULE_ACTION_SCENE_RECALL;
    else if (method == HTTP_METHOD_DELETE)
        call = RULE_ACTION_SCENE_DELETE;

    return restGroupsAnswer(RuleAction_Scene(&s_action, model, sink, path->id, path->sceneText, call, body, length),
                            answer);
}