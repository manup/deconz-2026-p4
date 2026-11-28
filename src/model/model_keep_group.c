/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_keep.h"
#include "model_keep_inner.h"
#include "dc_mem.h"
#include "json_parse.h"
#include "json_write.h"
#include "u_sstream_ex.h"

/* legacy's group load: a gid in hex, a name, and only "deleted" a state that counts */
static void modelKeepGroupText(SqlStatement *statement, uint32_t column, uint8_t *field, uint32_t size)
{
    char text[MODEL_GROUP_LIST_TEXT_MAX + 1];
    uint32_t length = Sql_ColumnText(statement, column, text, sizeof(text));

    if (length < sizeof(text))
        (void)DcText_Set(field, size, DcStr_Make(text, length));
}

static void modelKeepTakeGroup(ModelKept *kept, SqlStatement *statement)
{
    char name[MODEL_GROUP_NAME_MAX + 1];
    char text[MODEL_KEEP_TEXT_MAX];
    ModelGroup *group;
    uint16_t address = 0;
    uint32_t length;
    int isGid;

    if (kept->groupCount >= MODEL_GROUP_MAX)
    {
        kept->groupsDropped++;
        return;
    }

    group = &kept->groups[kept->groupCount];
    Dc_memset(group, 0, sizeof(*group));
    length = Sql_ColumnText(statement, 0, text, sizeof(text));
    isGid = length < sizeof(text) && ModelGroups_ParseGid(text, &address);
    length = Sql_ColumnText(statement, 1, name, sizeof(name));

    /* legacy's load skips a group without a name */
    if (!isGid || length == 0 || length >= sizeof(name) || DC_TEXT_SET(group->name, DcStr_Make(name, length)) != DC_OK)
    {
        kept->unreadable++;
        return;
    }

    group->address = address;
    group->isDeleted = (uint8_t)Sql_ColumnIsText(statement, 2, "deleted");
    length = Sql_ColumnText(statement, 3, text, sizeof(text));

    /* a uniqueid too long for any of a device's is none */
    if (length < sizeof(text))
        (void)DC_TEXT_SET(group->uniqueId, DcStr_Make(text, length));

    /* legacy's columns of a group's REST face, a text too long left out */
    modelKeepGroupText(statement, 4, group->type, sizeof(group->type));
    modelKeepGroupText(statement, 5, group->className, sizeof(group->className));
    group->isHidden = (uint8_t)Sql_ColumnIsText(statement, 6, "true");
    modelKeepGroupText(statement, 7, group->lightSequence, sizeof(group->lightSequence));
    modelKeepGroupText(statement, 8, group->multiDeviceIds, sizeof(group->multiDeviceIds));
    modelKeepGroupText(statement, 9, group->deviceMembership, sizeof(group->deviceMembership));
    kept->groupCount++;
}

DcStatus ModelKeepInner_ReadGroups(SqlDb *db, ModelKept *kept)
{
    SqlStatement *statement;
    SqlStep step;

    char text[MODEL_KEEP_TEXT_MAX];
    unsigned long long address;
    const char *end;
    uint32_t length;
    int err;

    if (Sql_Prepare(db, "SELECT gid, name, state, uniqueid, type, class, hidden, lightsequence, mids, devicemembership "
                        "FROM groups",
                    &statement) != DC_OK &&
        Sql_Prepare(db, "SELECT gid, name, state, uniqueid FROM groups", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        modelKeepTakeGroup(kept, statement);
        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    /* legacy's All group, its config's group0 in decimal */
    if (ModelKeepInner_HasTable(db, "config2") &&
                                Sql_Prepare(db, "SELECT value FROM config2 WHERE key = 'group0'", &statement) == DC_OK)
    {
        if (Sql_Step(statement) == SQL_STEP_ROW)
        {
            length = Sql_ColumnText(statement, 0, text, sizeof(text));
            address = U_strtou64(text, length, 10, &end, &err);

            if (length > 0 && err == 0 && end == text + length && address > 0 && address < 0xfff8)
                kept->allGroup = (uint16_t)address;
        }

        Sql_Finalize(statement);
    }

    return DC_OK;
}

#define MODEL_KEEP_SCENE_TOKENS (MODEL_SCENE_LIGHTS_MAX * 28 + 2)   /* a scene's lights: twelve keys each */
#define MODEL_KEEP_SCENE_JSON_MAX (MODEL_SCENE_LIGHTS_MAX * 200)     /* its lights' text */

static int modelKeepSceneNumber(JsonParse *json, JsonParseRef object, const char *key, long max, long *out)
{
    JsonParseRef ref = JsonParse_Member(json, object, key);

    *out = 0;
    return ref == JSON_PARSE_NONE || (JsonParse_Long(json, ref, out) && *out >= 0 && *out <= max);
}

/* a scene's lights from legacy's text, as jsonToLights reads them; 0 for text it cannot read */
static int modelKeepSceneLights(ModelScene *scene, const char *text, uint32_t length)
{
    JsonParseToken tokens[MODEL_KEEP_SCENE_TOKENS];
    ModelSceneLight *light;
    JsonParseRef object;
    JsonParseRef ref;
    JsonParse json;
    const char *end;
    char lid[8];
    char cm[8];
    unsigned long long id;
    long value;
    int flag;
    int err;
    uint32_t i;

    if (JsonParse_Document(&json, text, length, tokens, MODEL_KEEP_SCENE_TOKENS) != DC_OK || !JsonParse_IsArray(&json, 0))
        return 0;

    for (i = 0; i < JsonParse_Count(&json, 0) && scene->lightCount < MODEL_SCENE_LIGHTS_MAX; i++)
    {
        object = JsonParse_Element(&json, 0, i);
        ref = JsonParse_Member(&json, object, "lid");

        if (!JsonParse_IsObject(&json, object) || ref == JSON_PARSE_NONE || !JsonParse_String(&json, ref, lid, sizeof(lid)))
            return 0;

        id = U_strtou64(lid, Dc_strnlen(lid, sizeof(lid)), 10, &end, &err);

        if (err != 0 || end != lid + Dc_strnlen(lid, sizeof(lid)) || id == 0 || id > 0xffff)
            return 0;

        light = &scene->lights[scene->lightCount];
        scene->lightCount++;
        Dc_memset(light, 0, sizeof(*light));
        light->lightId = (uint16_t)id;
        Dc_memcpy(light->colormode, "none", 5);
        ref = JsonParse_Member(&json, object, "on");
        flag = 0;

        if (ref != JSON_PARSE_NONE && JsonParse_Bool(&json, ref, &flag))
            light->on = (uint8_t)(flag != 0);

        ref = JsonParse_Member(&json, object, "cm");

        if (ref != JSON_PARSE_NONE && JsonParse_String(&json, ref, cm, sizeof(cm)) && Dc_strnlen(cm, sizeof(cm)) < 5)
            Dc_memcpy(light->colormode, cm, Dc_strnlen(cm, sizeof(cm)) + 1);

        ref = JsonParse_Member(&json, object, "cl");

        if (ref != JSON_PARSE_NONE && JsonParse_Bool(&json, ref, &flag))
            light->isColorloop = (uint8_t)(flag != 0);

        if (!modelKeepSceneNumber(&json, object, "bri", 255, &value))
            return 0;

        light->bri = (uint8_t)value;

        if (!modelKeepSceneNumber(&json, object, "tt", 0xffff, &value))
            return 0;

        light->tt = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "x", 0xffff, &value))
            return 0;

        light->x = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "y", 0xffff, &value))
            return 0;

        light->y = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "ehue", 0xffff, &value))
            return 0;

        light->ehue = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "sat", 255, &value))
            return 0;

        light->sat = (uint8_t)value;

        if (!modelKeepSceneNumber(&json, object, "ct", 0xffff, &value))
            return 0;

        light->ct = (uint16_t)value;

        if (!modelKeepSceneNumber(&json, object, "clTime", 0xffff, &value))
            return 0;

        light->colorloopTime = (uint16_t)value;
    }

    return 1;
}

DcStatus ModelKeepInner_ReadScenes(SqlDb *db, ModelKept *kept)
{
    static char lights[MODEL_KEEP_SCENE_JSON_MAX];
    char text[MODEL_KEEP_TEXT_MAX];
    char name[MODEL_SCENE_NAME_MAX + 2];
    SqlStatement *statement;
    ModelScene *scene;
    uint16_t group;
    const char *end;
    unsigned long long value;
    uint32_t length;
    uint32_t nameLength;
    SqlStep step;
    int err = 0;

    if (!ModelKeepInner_HasTable(db, "scenes"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT gid, sid, name, transitiontime, lights FROM scenes", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    for (; step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));

        if (length >= sizeof(text) || !ModelGroups_ParseGid(text, &group))
        {
            kept->unreadable++;
            continue;
        }

        /* sid "0x%02X" */
        length = Sql_ColumnText(statement, 1, text, sizeof(text));
        value = 256;
        err = 0;

        if (length > 2 && length < sizeof(text) && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
            value = U_strtou64(text + 2, length - 2, 16, &end, &err);

        nameLength = Sql_ColumnText(statement, 2, name, sizeof(name));

        if (value > 255 || err != 0 || nameLength >= sizeof(name))
        {
            kept->unreadable++;
            continue;
        }

        scene = ModelScenes_Add(&kept->scenes, group, (uint8_t)value);

        if (!scene)
            continue;

        (void)DC_TEXT_SET(scene->name, DcStr_Make(name, nameLength));
        length = Sql_ColumnText(statement, 3, text, sizeof(text));
        value = U_strtou64(text, length, 10, &end, &err);

        if (length > 0 && length < sizeof(text) && err == 0 && end == text + length && value <= 0xffff)
            scene->tt = (uint16_t)value;

        length = Sql_ColumnText(statement, 4, lights, sizeof(lights));

        if (length >= sizeof(lights) || (length > 0 && !modelKeepSceneLights(scene, lights, length)))
        {
            Dc_memset(scene, 0, sizeof(*scene));
            kept->unreadable++;
        }
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

uint32_t ModelKeep_SceneLights(const ModelScene *scene, char *out, uint32_t cap)
{
    const ModelSceneLight *light;
    JsonWrite json;
    DcStr text;
    char lid[8];
    U_SStream ss;
    uint32_t i;
    int isColor;

    JsonWrite_Init(&json, out, cap);
    JsonWrite_ArrayBegin(&json);

    /* legacy's QVariantMap: its keys in order */
    for (i = 0; i < scene->lightCount; i++)
    {
        light = &scene->lights[i];
        isColor = !Dc_streq(light->colormode, "none");
        U_sstream_init(&ss, lid, sizeof(lid));
        U_sstream_put_ulonglong(&ss, light->lightId);
        JsonWrite_ObjectBegin(&json);
        JsonWrite_Key(&json, DC_STR("bri"));
        JsonWrite_Int(&json, light->bri);

        if (isColor)
        {
            JsonWrite_Key(&json, DC_STR("cl"));
            JsonWrite_Bool(&json, light->isColorloop);
            JsonWrite_Key(&json, DC_STR("clTime"));
            JsonWrite_Int(&json, light->colorloopTime);
        }

        JsonWrite_Key(&json, DC_STR("cm"));
        JsonWrite_String(&json, DcStr_Bounded(light->colormode, sizeof(light->colormode)));

        if (Dc_streq(light->colormode, "ct"))
        {
            JsonWrite_Key(&json, DC_STR("ct"));
            JsonWrite_Int(&json, light->ct);
        }

        if (Dc_streq(light->colormode, "hs"))
        {
            JsonWrite_Key(&json, DC_STR("ehue"));
            JsonWrite_Int(&json, light->ehue);
        }

        JsonWrite_Key(&json, DC_STR("lid"));
        JsonWrite_String(&json, DcStr_Make(lid, U_sstream_pos(&ss)));
        JsonWrite_Key(&json, DC_STR("on"));
        JsonWrite_Bool(&json, light->on);

        if (Dc_streq(light->colormode, "hs"))
        {
            JsonWrite_Key(&json, DC_STR("sat"));
            JsonWrite_Int(&json, light->sat);
        }

        JsonWrite_Key(&json, DC_STR("tt"));
        JsonWrite_Int(&json, light->tt);

        if (isColor)
        {
            JsonWrite_Key(&json, DC_STR("x"));
            JsonWrite_Int(&json, light->x);
            JsonWrite_Key(&json, DC_STR("y"));
            JsonWrite_Int(&json, light->y);
        }

        JsonWrite_ObjectEnd(&json);
    }

    JsonWrite_ArrayEnd(&json);

    if (JsonWrite_Finish(&json, &text) != DC_OK)
        return 0;

    return text.length;
}

DcStatus ModelKeep_WriteScene(SqlDb *db, const ModelScene *scene)
{
    static char lights[MODEL_KEEP_SCENE_JSON_MAX];
    SqlStatement *statement;
    char gsid[9];
    char gid[7];
    char sid[5];
    char tt[6];
    U_SStream ss;

    /* legacy's "0x" and "%04X%02X", "0x%04X", "0x%02X" */
    U_sstream_init(&ss, gsid, sizeof(gsid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, scene->group, 4, 1);
    U_sstream_put_hex_u64(&ss, scene->id, 2, 1);
    U_sstream_init(&ss, gid, sizeof(gid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, scene->group, 4, 1);
    U_sstream_init(&ss, sid, sizeof(sid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, scene->id, 2, 1);
    U_sstream_init(&ss, tt, sizeof(tt));
    U_sstream_put_ulonglong(&ss, scene->tt);

    if (scene->isDeleted)
    {
        if (Sql_Prepare(db, "DELETE FROM scenes WHERE gsid = ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, gsid);
        return ModelKeepInner_StepDone(statement);
    }

    if (ModelKeep_SceneLights(scene, lights, sizeof(lights)) == 0 ||
        Sql_Prepare(db, "REPLACE INTO scenes (gsid, gid, sid, name, transitiontime, lights) VALUES (?1, ?2, ?3, ?4, ?5, ?6)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gsid);
    Sql_BindText(statement, 2, gid);
    Sql_BindText(statement, 3, sid);
    Sql_BindText(statement, 4, DC_TEXT_GET(scene->name).text);
    Sql_BindText(statement, 5, tt);
    Sql_BindText(statement, 6, lights);
    return ModelKeepInner_StepDone(statement);
}

DcStatus ModelKeep_WriteGroupRow(SqlDb *db, const ModelGroup *group)
{
    SqlStatement *statement;
    char gid[7];
    U_SStream ss;
    DcStr type = DC_TEXT_GET(group->type);
    DcStr className = DC_TEXT_GET(group->className);

    if (type.length == 0)
        type = DC_STR("LightGroup");

    if (className.length == 0)
        className = DC_STR("Other");

    /* legacy's "0x%04X" */
    U_sstream_init(&ss, gid, sizeof(gid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, group->address, 4, 1);

    if (Sql_Prepare(db,
                    "INSERT INTO groups (gid, name, state, mids, devicemembership, lightsequence, hidden, type, class, "
                    "uniqueid) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10) ON CONFLICT(gid) DO UPDATE SET "
                    "name = excluded.name, state = excluded.state, mids = excluded.mids, devicemembership = "
                    "excluded.devicemembership, lightsequence = excluded.lightsequence, hidden = excluded.hidden, "
                    "type = excluded.type, class = excluded.class, uniqueid = excluded.uniqueid",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->name).text);

    if (group->isDeleted)
        Sql_BindText(statement, 3, "deleted");
    else
        Sql_BindText(statement, 3, "normal");

    Sql_BindText(statement, 4, DC_TEXT_GET(group->multiDeviceIds).text);
    Sql_BindText(statement, 5, DC_TEXT_GET(group->deviceMembership).text);
    Sql_BindText(statement, 6, DC_TEXT_GET(group->lightSequence).text);

    if (group->isHidden)
        Sql_BindText(statement, 7, "true");
    else
        Sql_BindText(statement, 7, "false");

    Sql_BindText(statement, 8, type.text);
    Sql_BindText(statement, 9, className.text);
    Sql_BindText(statement, 10, DC_TEXT_GET(group->uniqueId).text);

    if (ModelKeepInner_StepDone(statement) != DC_OK)
        return DC_ERR_IO;

    /* a deleted group's scenes deleted with it, as legacy's saveDb deletes them */
    if (!group->isDeleted || !ModelKeepInner_HasTable(db, "scenes"))
        return DC_OK;

    if (Sql_Prepare(db, "DELETE FROM scenes WHERE gid = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    return ModelKeepInner_StepDone(statement);
}

DcStatus ModelKeepInner_WriteGroup(SqlDb *db, const ModelGroup *group)
{
    SqlStatement *statement;
    char gid[7];
    U_SStream ss;

    /* legacy's "0x%04X" */
    U_sstream_init(&ss, gid, sizeof(gid));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, group->address, 4, 1);

    if (Sql_Prepare(db,
                    "INSERT INTO groups (gid, name, state, mids, devicemembership, lightsequence, hidden, type, class, "
                    "uniqueid) SELECT ?1, ?2, 'normal', '', '', '', 'false', 'LightGroup', 'Other', ?3 "
                    "WHERE NOT EXISTS (SELECT 1 FROM groups WHERE gid = ?1)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->name).text);
    Sql_BindText(statement, 3, DC_TEXT_GET(group->uniqueId).text);

    if (ModelKeepInner_StepDone(statement) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db, "UPDATE groups SET state = 'normal', name = ?2 WHERE gid = ?1 AND state = 'deleted'",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->name).text);

    if (ModelKeepInner_StepDone(statement) != DC_OK)
        return DC_ERR_IO;

    if (Sql_Prepare(db, "UPDATE groups SET uniqueid = ?2 WHERE gid = ?1 AND uniqueid IS NOT ?2", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, gid);
    Sql_BindText(statement, 2, DC_TEXT_GET(group->uniqueId).text);
    return ModelKeepInner_StepDone(statement);
}
