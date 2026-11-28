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
#include "json_write.h"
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
    char path[128];
    U_SStream ss;

    U_sstream_init(&ss, path, sizeof(path));
    U_sstream_put_strn(&ss, address.text, address.length);
    U_sstream_put_str(&ss, "/");
    U_sstream_put_str(&ss, what);
    RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_DUPLICATE, address, "resource, ", path, ", already exists", "");
}

int RuleAction_SceneCreate(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                           const char *body, uint32_t length)
{
    const ModelGroup *group = RuleActionInner_Group(model, id);
    const ModelScene *other;
    const JsonKey *key;
    char scenes[RULE_ACTION_ADDRESS_MAX];
    char address[RULE_ACTION_ADDRESS_MAX];
    DcStr at;
    DcStr name = DC_STR("");
    uint8_t sceneId = 0;
    uint8_t made;
    uint32_t i;

    RuleActionInner_Begin(write, model, 0, sink);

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

    key = RuleActionInner_Key(&write->keys, "name");

    if (key)
    {
        name = RuleActionInner_Trimmed(key);

        if (key->value != JSON_KEY_STRING || name.length > MODEL_SCENE_NAME_MAX)
        {
            (void)RuleActionInner_Address("/groups/", id, "/scenes/name", 0, address, sizeof(address));
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                                  "invalid value, ", key->text, ", for parameter, ", address);
            return 1;
        }

        /* a name another scene of the group has */
        for (i = 0; i < 256; i++)
        {
            other = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

            if (other && !other->isDeleted && DcStr_Equal(DC_TEXT_GET(other->name), name))
            {
                ruleActionSceneDuplicate(write, at, key->text);
                return 1;
            }
        }
    }

    key = RuleActionInner_Key(&write->keys, "id");

    if (key)
    {
        if (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 || key->number > 255)
        {
            (void)RuleActionInner_Address("/groups/", id, "/scenes/id", 0, address, sizeof(address));
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DcStr_Bounded(address, sizeof(address)),
                                  "invalid value, ", key->text, ", for parameter, ", address);
            return 1;
        }

        sceneId = (uint8_t)key->number;
        other = ModelScenes_FindConst(&model->scenes, group->address, sceneId);

        if (other && !other->isDeleted)
        {
            ruleActionSceneDuplicate(write, at, key->text);
            return 1;
        }
    }

    made = sink->sceneMake(sink->context, group->address, sceneId, name);

    if (made == 0)
    {
        RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_BRIDGE_BUSY, at, "gateway busy", "", "", "");
        return 1;
    }

    RuleActionInner_SuccessId(write, made);
    return 1;
}

/* the scene a recall's next or prev names: after the group's last recalled among its scenes, as
   legacy's recallScene steps; 0 when it has none */
static int ruleActionSceneStep(const Model *model, const ModelGroup *group, int step, uint8_t *out)
{
    uint8_t ids[256];
    uint32_t count = 0;
    uint32_t i;
    int index = -1;
    const ModelScene *scene;

    for (i = 0; i < 256; i++)
    {
        scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)i);

        if (!scene || scene->isDeleted)
            continue;

        if (group->action.hasScene && group->action.scene == i)
            index = (int)count;

        ids[count++] = (uint8_t)i;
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

/* the scene of text, a recall's next or prev among them: 1 and *out, or 0 for none */
static int ruleActionSceneOf(const Model *model, const ModelGroup *group, DcStr text, RuleActionSceneCall call,
                             uint8_t *out)
{
    const ModelScene *scene;
    uint16_t id = 0;

    if (call == RULE_ACTION_SCENE_RECALL && DcStr_EqualText(text, "next"))
        return ruleActionSceneStep(model, group, 1, out);

    if (call == RULE_ACTION_SCENE_RECALL && DcStr_EqualText(text, "prev"))
        return ruleActionSceneStep(model, group, -1, out);

    if (!RuleActionInner_Id(text, &id) || id > 255)
        return 0;

    scene = ModelScenes_FindConst(&model->scenes, group->address, (uint8_t)id);

    if (!scene || scene->isDeleted)
        return 0;

    *out = (uint8_t)id;
    return 1;
}

int RuleAction_Scene(RuleActionWrite *write, const Model *model, const RuleActionSink *sink, uint16_t id,
                     DcStr sceneText, RuleActionSceneCall call, const char *body, uint32_t length)
{
    const ModelGroup *group = RuleActionInner_Group(model, id);
    const JsonKey *key;
    char sceneAddress[RULE_ACTION_ADDRESS_MAX];
    char parameter[RULE_ACTION_ADDRESS_MAX];
    char name[RULE_ACTION_TEXT_MAX];
    JsonWrite json;
    DcStr written;
    DcStr at;
    uint8_t sceneId = 0;
    uint16_t tt = 0;
    int hasTt = 0;

    RuleActionInner_Begin(write, model, 0, sink);

    if (!group || !ruleActionSceneOf(model, group, sceneText, call, &sceneId))
        return 0;

    at = ruleActionSceneAddress(id, sceneId, "", sceneAddress, sizeof(sceneAddress));

    if (call == RULE_ACTION_SCENE_DELETE)
    {
        (void)sink->sceneDelete(sink->context, group->address, sceneId);
        RuleActionInner_SuccessId(write, sceneId);
        return 1;
    }

    if (call == RULE_ACTION_SCENE_RECALL)
    {
        if (!sink->sceneRecall(sink->context, group->address, sceneId))
            RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_BRIDGE_BUSY, at, "gateway busy", "", "", "");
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
    {
        key = RuleActionInner_Key(&write->keys, "transitiontime");

        if (key && (key->value != JSON_KEY_NUMBER || !key->isInteger || key->number < 0 || key->number > 65535))
        {
            RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE,
                                  ruleActionSceneAddress(id, sceneId, "/transitiontime", parameter, sizeof(parameter)),
                                  "invalid value, ", key->text, ", for parameter transitiontime", "");
            return 1;
        }

        if (key)
        {
            hasTt = 1;
            tt = (uint16_t)key->number;
        }

        if (!sink->sceneStore(sink->context, group->address, sceneId, hasTt, tt))
            RuleActionInner_Fault(write, 503, RULE_ACTION_ERR_BRIDGE_BUSY, at, "gateway busy", "", "", "");
        else
            RuleActionInner_SuccessId(write, sceneId);

        return 1;
    }

    /* PUT …/scenes/<sid>: its name */
    key = RuleActionInner_Key(&write->keys, "name");
    (void)ruleActionSceneAddress(id, sceneId, "/name", parameter, sizeof(parameter));

    if (key && (key->value != JSON_KEY_STRING || RuleActionInner_Trimmed(key).length > MODEL_SCENE_NAME_MAX))
    {
        RuleActionInner_Fault(write, 400, RULE_ACTION_ERR_INVALID_VALUE, DcStr_Bounded(parameter, sizeof(parameter)),
                              "invalid value, ", key->text, ", for parameter, ", parameter);
        return 1;
    }

    if (key && RuleActionInner_Trimmed(key).length > 0 &&
        sink->sceneName(sink->context, group->address, sceneId, RuleActionInner_Trimmed(key)))
    {
        JsonWrite_Init(&json, name, sizeof(name));
        JsonWrite_String(&json, RuleActionInner_Trimmed(key));

        if (JsonWrite_Finish(&json, &written) == DC_OK)
            RuleActionInner_Success(write, DcStr_Bounded(parameter, sizeof(parameter)), written, 0);
    }

    return 1;
}
