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
#include "rule_action_inner.h"

/* "/groups/<id>/scenes/<sid><rest>" into out */
static DcStr ruleActionSceneAddress(uint16_t id, uint8_t scene, const char *rest, char *out, uint32_t cap)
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
static void ruleActionSceneDuplicate(RuleActionWrite *write, DcStr address, const char *what)
{
    char path[RULE_ACTION_TEXT_MAX];
    U_SStream ss;

    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_strn(&ss, address.text, address.length);
    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, what);
    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_DUPLICATE, address, "resource, ", path, ", already exists", "");
}

/* legacy's storeScene's refusal: bridge busy (951) "gateway busy" */
static void ruleActionSceneBusy(RuleActionWrite *write, DcStr address)
{
    RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_BRIDGE_BUSY, address, "gateway busy", "", "", "");
}

/* a new scene's key refused: invalid value at /groups/<id>/scenes/<key> */
static int ruleActionNewSceneRefused(RuleActionWrite *write, uint16_t id, const JsonKey *key)
{
    char address[RULE_ACTION_ADDRESS_MAX];

    (void)RuleActionInner_Address("/groups/", id, "/scenes", key->name, address, sizeof(address));
    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                          "invalid value, ", key->text, ", for parameter, ", address);
    return 0;
}

/* a new scene's name, trimmed, of legacy's length and no other's of the group, and its id,
   none another scene has: 1, or 0 and the fault */
static int ruleActionNewSceneKeys(RuleActionWrite *write, const ModelGroup *group, uint16_t id, DcStr at, DcStr *name,
                                  uint8_t *sceneId)
{
    const ModelScenes *scenes = &write->in->model->scenes;
    const ModelScene *other;
    const JsonKey *key = JsonKeys_Find(&write->keys, "name");
    uint32_t i;

    *name = DC_STR("");
    *sceneId = 0;

    if (key)
        *name = DcStr_Trimmed(JsonKey_Text(key));

    if (key && (key->value != JSON_KEY_STRING || name->length > MODEL_SCENE_NAME_MAX))
        return ruleActionNewSceneRefused(write, id, key);

    for (i = 0; key && i < RULE_ACTION_SCENE_IDS; i++)
    {
        other = ModelScenes_FindConst(scenes, group->address, (uint8_t)i);

        if (other && !other->isDeleted && DcStr_Equal(DC_TEXT_GET(other->name), *name))
        {
            ruleActionSceneDuplicate(write, at, key->text);
            return 0;
        }
    }

    key = JsonKeys_Find(&write->keys, "id");

    if (!key)
        return 1;

    if (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 || key->number >= RULE_ACTION_SCENE_IDS)
        return ruleActionNewSceneRefused(write, id, key);

    *sceneId = (uint8_t)key->number;
    other = ModelScenes_FindConst(scenes, group->address, *sceneId);

    if (other && !other->isDeleted)
    {
        ruleActionSceneDuplicate(write, at, key->text);
        return 0;
    }

    return 1;
}

int RuleActionScene_Create(RuleActionWrite *write, uint16_t id, const char *body, uint32_t length)
{
    const ModelGroup *group = ModelGroups_ById(&write->in->model->groups, id);
    char scenes[RULE_ACTION_ADDRESS_MAX];
    char address[RULE_ACTION_ADDRESS_MAX];
    DcStr at;
    DcStr name;
    uint8_t sceneId;
    uint8_t made;

    if (!group)
        return 0;

    at = RuleActionInner_Address("/groups/", id, "/scenes", 0, scenes, sizeof(scenes));

    if (JsonKeys_Parse(body, length, &write->keys) != DC_OK || write->keys.count == 0)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON,
                              RuleActionInner_Address("/groups/", id, "", 0, address, sizeof(address)),
                              "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (!ruleActionNewSceneKeys(write, group, id, at, &name, &sceneId))
        return 1;

    made = write->in->sink->makeScene(group->address, sceneId, name);

    if (made == 0)
        ruleActionSceneBusy(write, at);
    else
        RuleActionInner_SuccessId(write, made);

    return 1;
}

/* the scene a recall's next or prev names: after the group's last recalled among its scenes, as
   legacy's recallScene steps; 0 when it has none */
static int ruleActionSceneStep(const Model *model, const ModelGroup *group, int step, uint8_t *out)
{
    uint8_t ids[RULE_ACTION_SCENE_IDS];
    uint32_t count = 0;
    uint32_t i;
    int index = -1;
    const ModelScene *scene;

    for (i = 0; i < RULE_ACTION_SCENE_IDS; i++)
    {
        scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

        if (!scene || scene->isDeleted)
            continue;

        if (group->action.hasScene && group->action.scene == i)
            index = (int)count;

        ids[count] = (uint8_t)i;
        count++;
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
static int ruleActionSceneOf(const Model *model, const ModelGroup *group, const ApiRoute *route,
                             RuleActionSceneCall call, uint8_t *out)
{
    const ModelScene *scene;

    if (call == RULE_ACTION_SCENE_RECALL && DcStr_EqualText(route->sceneText, "next"))
        return ruleActionSceneStep(model, group, 1, out);

    if (call == RULE_ACTION_SCENE_RECALL && DcStr_EqualText(route->sceneText, "prev"))
        return ruleActionSceneStep(model, group, -1, out);

    if (!route->hasScene)
        return 0;

    scene = ModelScenes_FindConst(&model->scenes, group->address, route->scene);

    if (!scene || scene->isDeleted)
        return 0;

    *out = route->scene;
    return 1;
}

/* PUT …/scenes/<sid>/store: stored again, at a transitiontime of the body's when it has one */
static void ruleActionSceneStore(RuleActionWrite *write, const ModelGroup *group, uint16_t id, uint8_t sceneId,
                                 DcStr at)
{
    const JsonKey *key = JsonKeys_Find(&write->keys, "transitiontime");
    char parameter[RULE_ACTION_ADDRESS_MAX];
    uint16_t tt = 0;

    if (key && (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 ||
                key->number > RULE_ACTION_UINT16_MAX))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE,
                              ruleActionSceneAddress(id, sceneId, "/transitiontime", parameter, sizeof(parameter)),
                              "invalid value, ", key->text, ", for parameter transitiontime", "");
        return;
    }

    if (key)
        tt = (uint16_t)key->number;

    if (!write->in->sink->storeScene(group->address, sceneId, key != 0, tt))
        ruleActionSceneBusy(write, at);
    else
        RuleActionInner_SuccessId(write, sceneId);
}

/* PUT …/scenes/<sid>: its name, trimmed, of legacy's length */
static void ruleActionSceneName(RuleActionWrite *write, const ModelGroup *group, uint16_t id, uint8_t sceneId)
{
    const JsonKey *key = JsonKeys_Find(&write->keys, "name");
    char parameter[RULE_ACTION_ADDRESS_MAX];
    DcStr at = ruleActionSceneAddress(id, sceneId, "/name", parameter, sizeof(parameter));
    DcStr name;

    if (!key)
        return;

    name = DcStr_Trimmed(JsonKey_Text(key));

    if (key->value != JSON_KEY_STRING || name.length > MODEL_SCENE_NAME_MAX)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, at, "invalid value, ", key->text,
                              ", for parameter, ", parameter);
        return;
    }

    if (name.length > 0 && write->in->sink->nameScene(group->address, sceneId, name))
        RuleActionInner_SuccessText(write, at, name);
}

int RuleActionScene_Write(RuleActionWrite *write, const ApiRoute *route, RuleActionSceneCall call, const char *body,
                          uint32_t length)
{
    uint16_t id = route->id;
    const Model *model = write->in->model;
    const RuleActionSink *sink = write->in->sink;
    const ModelGroup *group = ModelGroups_ById(&model->groups, id);
    char sceneAddress[RULE_ACTION_ADDRESS_MAX];
    uint8_t sceneId = 0;
    DcStr at;

    if (!group || !ruleActionSceneOf(model, group, route, call, &sceneId))
        return 0;

    at = ruleActionSceneAddress(id, sceneId, "", sceneAddress, sizeof(sceneAddress));

    if (call == RULE_ACTION_SCENE_DELETE)
    {
        (void)sink->deleteScene(group->address, sceneId);
        RuleActionInner_SuccessId(write, sceneId);
        return 1;
    }

    if (call == RULE_ACTION_SCENE_RECALL)
    {
        if (!sink->recallScene(group->address, sceneId))
            ruleActionSceneBusy(write, at);
        else
            RuleActionInner_SuccessId(write, sceneId);

        return 1;
    }

    write->keys.count = 0;

    if (length > 0 && JsonKeys_Parse(body, length, &write->keys) != DC_OK)
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_JSON, at, "body contains invalid JSON", "", "", "");
        return 1;
    }

    if (call == RULE_ACTION_SCENE_STORE)
        ruleActionSceneStore(write, group, id, sceneId, at);
    else
        ruleActionSceneName(write, group, id, sceneId);

    return 1;
}
