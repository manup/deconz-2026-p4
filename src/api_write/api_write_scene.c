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
#include "u_sstream_ex.h"
#include "api_write_inner.h"

/* "/groups/<id>/scenes/<sid><rest>" into out */
static DcStr apiWriteSceneAddress(uint16_t id, uint8_t scene, const char *rest, char *out, uint32_t cap)
{
    U_SStream ss;

    U_sstream_init(&ss, out, cap);
    U_sstream_put_str(&ss, "/groups/");
    U_sstream_put_ulonglong(&ss, id);
    U_sstream_put_str(&ss, "/scenes/");
    U_sstream_put_ulonglong(&ss, scene);
    U_sstream_put_str(&ss, rest);
    return DcStr_Make(out, U_sstream_pos(&ss));
}

/* legacy's "resource, /groups/<id>/scenes/<what>, already exists" at /groups/<id>/scenes */
static void apiWriteSceneDuplicate(ApiWrite *write, DcStr address, const char *what)
{
    char path[API_WRITE_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_strn(&ss, address.text, address.length);
    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, what);
    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_DUPLICATE, address, "resource, ", path, ", already exists", "");
}

/* legacy's storeScene's refusal: bridge busy (951) "gateway busy" */
static void apiWriteSceneBusy(ApiWrite *write, DcStr address)
{
    ApiWriteInner_Fault(write, 503, API_WRITE_ERR_BRIDGE_BUSY, address, "gateway busy", "", "", "");
}

/* a new scene's key refused: invalid value at /groups/<id>/scenes/<key> */
static int apiWriteNewSceneRefused(ApiWrite *write, uint16_t id, const JsonKey *key)
{
    char address[API_WRITE_ADDRESS_MAX];

    (void)ApiWriteInner_Address("/groups/", id, "/scenes", key->name, address, sizeof(address));
    ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                          "invalid value, ", key->text, ", for parameter, ", address);
    return 0;
}

/* a new scene's name, trimmed, of legacy's length and no other's of the group, and its id,
   none another scene has: 1, or 0 and the fault */
static int apiWriteNewSceneKeys(ApiWrite *write, const ModelGroup *group, uint16_t id, DcStr at, DcStr *name,
                                  uint8_t *sceneId)
{
    const ModelScenes *scenes = &write->in->state.model->scenes;
    const ModelScene *other;
    const JsonKey *key = JsonKeys_Find(&write->keys, "name");
    uint8_t ids[MODEL_SCENE_MAX];
    uint32_t count = ModelScenes_Ids(scenes, group->address, ids);
    uint32_t i;

    *name = DC_STR("");
    *sceneId = 0;

    if (key)
        *name = DcStr_Trimmed(JsonKey_Text(key));

    if (key && (key->value != JSON_KEY_STRING || name->length > MODEL_SCENE_NAME_MAX))
        return apiWriteNewSceneRefused(write, id, key);

    for (i = 0; key && i < count; i++)
    {
        other = ModelScenes_FindConst(scenes, group->address, ids[i]);

        if (DcStr_Equal(DC_TEXT_GET(other->name), *name))
        {
            apiWriteSceneDuplicate(write, at, key->text);
            return 0;
        }
    }

    key = JsonKeys_Find(&write->keys, "id");

    if (!key)
        return 1;

    if (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 || key->number >= MODEL_SCENE_IDS)
        return apiWriteNewSceneRefused(write, id, key);

    *sceneId = (uint8_t)key->number;
    other = ModelScenes_FindConst(scenes, group->address, *sceneId);

    if (other && !other->isDeleted)
    {
        apiWriteSceneDuplicate(write, at, key->text);
        return 0;
    }

    return 1;
}

int ApiWriteScene_Create(ApiWrite *write, uint16_t id, DcStr body)
{
    const ModelGroup *group = ModelGroups_ById(&write->in->state.model->groups, id);
    char scenes[API_WRITE_ADDRESS_MAX];
    char address[API_WRITE_ADDRESS_MAX];
    DcStr at;
    DcStr name;
    uint8_t sceneId;
    uint8_t made;

    if (!group)
        return 0;

    at = ApiWriteInner_Address("/groups/", id, "/scenes", 0, scenes, sizeof(scenes));

    if (JsonKeys_Parse(body, &write->keys) != DC_OK || write->keys.count == 0)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON,
                              ApiWriteInner_Address("/groups/", id, "", 0, address, sizeof(address)),
                              "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (!apiWriteNewSceneKeys(write, group, id, at, &name, &sceneId))
        return 1;

    made = write->in->sink->makeScene(group->address, sceneId, name);

    if (made == 0)
        apiWriteSceneBusy(write, at);
    else
        ApiWriteInner_SuccessId(write, made);

    return 1;
}

/* the scene a recall's next or prev names: after the group's last recalled among its scenes, as
   legacy's recallScene steps; 0 when it has none */
static int apiWriteSceneStep(const Model *model, const ModelGroup *group, int step, uint8_t *out)
{
    uint8_t ids[MODEL_SCENE_MAX];
    uint32_t count = ModelScenes_Ids(&model->scenes, group->address, ids);
    uint32_t i;
    int index = -1;

    for (i = 0; group->action.hasScene && i < count; i++)
    {
        if (ids[i] == group->action.scene)
            index = (int)i;
    }

    if (count == 0)
        return 0;

    if (index == -1 || count == 1)
        index = 0;
    else if (step < 0 && index > 0)
        index--;
    else if (step < 0)
        index = (int)count - 1;
    else if (index < (int)count - 1)
        index++;
    else
        index = 0;

    *out = ids[index];
    return 1;
}

/* the scene of the route, a recall's next or prev among them: 1 and *out, or 0 for none */
static int apiWriteSceneOf(const Model *model, const ModelGroup *group, const ApiRoute *route,
                             ApiWriteSceneCall call, uint8_t *out)
{
    const ModelScene *scene;

    if (call == API_WRITE_SCENE_RECALL && DcStr_EqualText(route->sceneText, "next"))
        return apiWriteSceneStep(model, group, 1, out);

    if (call == API_WRITE_SCENE_RECALL && DcStr_EqualText(route->sceneText, "prev"))
        return apiWriteSceneStep(model, group, -1, out);

    if (!route->hasScene)
        return 0;

    scene = ModelScenes_FindConst(&model->scenes, group->address, route->scene);

    if (!scene || scene->isDeleted)
        return 0;

    *out = route->scene;
    return 1;
}

/* PUT …/scenes/<sid>/store: stored again, at a transitiontime of the body's when it has one */
static void apiWriteSceneStore(ApiWrite *write, const ModelGroup *group, uint16_t id, uint8_t sceneId,
                                 DcStr at)
{
    const JsonKey *key = JsonKeys_Find(&write->keys, "transitiontime");
    char parameter[API_WRITE_ADDRESS_MAX];
    uint16_t tt = 0;

    if (key && (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 ||
                key->number > UINT16_MAX))
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE,
                              apiWriteSceneAddress(id, sceneId, "/transitiontime", parameter, sizeof(parameter)),
                              "invalid value, ", key->text, ", for parameter transitiontime", "");
        return;
    }

    if (key)
        tt = (uint16_t)key->number;

    if (!write->in->sink->storeScene(group->address, sceneId, key != 0, tt))
        apiWriteSceneBusy(write, at);
    else
        ApiWriteInner_SuccessId(write, sceneId);
}

/* PUT …/scenes/<sid>: its name, trimmed, of legacy's length */
static void apiWriteSceneName(ApiWrite *write, const ModelGroup *group, uint16_t id, uint8_t sceneId)
{
    const JsonKey *key = JsonKeys_Find(&write->keys, "name");
    char parameter[API_WRITE_ADDRESS_MAX];
    DcStr at = apiWriteSceneAddress(id, sceneId, "/name", parameter, sizeof(parameter));
    DcStr name;

    if (!key)
        return;

    name = DcStr_Trimmed(JsonKey_Text(key));

    if (key->value != JSON_KEY_STRING || name.length > MODEL_SCENE_NAME_MAX)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_VALUE, at, "invalid value, ", key->text,
                              ", for parameter, ", parameter);
        return;
    }

    if (name.length > 0 && write->in->sink->nameScene(group->address, sceneId, name))
        ApiWriteInner_SuccessText(write, at, name);
}

int ApiWriteScene_Write(ApiWrite *write, const ApiRoute *route, ApiWriteSceneCall call, DcStr body)
{
    uint16_t id = route->id;
    const Model *model = write->in->state.model;
    const ApiWriteSink *sink = write->in->sink;
    const ModelGroup *group = ModelGroups_ById(&model->groups, id);
    char sceneAddress[API_WRITE_ADDRESS_MAX];
    uint8_t sceneId = 0;
    DcStr at;

    if (!group || !apiWriteSceneOf(model, group, route, call, &sceneId))
        return 0;

    at = apiWriteSceneAddress(id, sceneId, "", sceneAddress, sizeof(sceneAddress));

    if (call == API_WRITE_SCENE_DELETE)
    {
        (void)sink->deleteScene(group->address, sceneId);
        ApiWriteInner_SuccessId(write, sceneId);
        return 1;
    }

    if (call == API_WRITE_SCENE_RECALL)
    {
        if (!sink->recallScene(group->address, sceneId))
            apiWriteSceneBusy(write, at);
        else
            ApiWriteInner_SuccessId(write, sceneId);

        return 1;
    }

    write->keys.count = 0;

    if (body.length > 0 && JsonKeys_Parse(body, &write->keys) != DC_OK)
    {
        ApiWriteInner_Fault(write, 400, API_WRITE_ERR_INVALID_JSON, at, "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (call == API_WRITE_SCENE_STORE)
        apiWriteSceneStore(write, group, id, sceneId, at);
    else
        apiWriteSceneName(write, group, id, sceneId);

    return 1;
}
