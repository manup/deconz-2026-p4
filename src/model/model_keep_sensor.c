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

#define MODEL_KEEP_MERGE_MAX 32             /* a virtual sensor's row's state or config keys */
#define MODEL_KEEP_MERGE_TOKENS 160         /* their JSON: 32 members and their values */

int ModelKeepInner_HasSensorColumns(SqlDb *db, int write)
{
    SqlStatement *statement;
    const char *sql = "SELECT sid, name, uniqueid, deletedState FROM sensors LIMIT 0";

    if (write)
        sql = "SELECT sid, name, type, modelid, manufacturername, uniqueid, swversion, state, config, fingerprint, "
              "deletedState, mode, lastseen, lastannounced FROM sensors LIMIT 0";

    if (Sql_Prepare(db, sql, &statement) != DC_OK)
        return 0;

    Sql_Finalize(statement);
    return 1;
}

/* 1 for a virtual sensor's type: legacy's CLIP sensors and its Daylight sensor */
static int modelKeepIsVirtualType(const char *type)
{
    return DcStr_StartsWith(DcStr_Bounded(type, MODEL_KEEP_TYPE_MAX), DC_STR("CLIP")) || Dc_streq(type, "Daylight");
}

/* A text column into a DcText field; 0 when it does not fit, the row then left out. */
static int modelKeepTextColumn(SqlStatement *statement, uint32_t column, uint8_t *field, uint32_t size)
{
    char text[MODEL_KEEP_TEXT_MAX + 1];
    uint32_t length = Sql_ColumnText(statement, column, text, sizeof(text));

    return length < sizeof(text) && DcText_Set(field, size, DcStr_Make(text, length)) == DC_OK;
}

DcStatus ModelKeepInner_ReadVirtuals(SqlDb *db, ModelKept *kept)
{
    ModelKeptVirtual *virtual;
    SqlStatement *statement;
    char text[MODEL_KEEP_TEXT_MAX];
    unsigned long long id;
    const char *end;
    uint32_t length;
    SqlStep step;
    int err;

    if (!ModelKeepInner_HasSensorColumns(db, 1))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT sid, type, name, modelid, manufacturername, swversion, uniqueid, state, config FROM "
                        "sensors WHERE deletedState = 'normal' AND (type LIKE 'CLIP%' OR type = 'Daylight')",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        id = U_strtou64(text, length, 10, &end, &err);

        if (kept->virtualCount == MODEL_VIRTUAL_MAX || length == 0 || err != 0 || end != text + length || id == 0 ||
            id > 0xffff)
        {
            kept->virtualsDropped++;
            step = Sql_Step(statement);
            continue;
        }

        virtual = &kept->virtuals[kept->virtualCount];
        Dc_memset(virtual, 0, sizeof(*virtual));
        virtual->id = (uint16_t)id;

        if (!modelKeepTextColumn(statement, 1, virtual->type, sizeof(virtual->type)) ||
            !modelKeepTextColumn(statement, 2, virtual->name, sizeof(virtual->name)) ||
            !modelKeepTextColumn(statement, 3, virtual->modelId, sizeof(virtual->modelId)) ||
            !modelKeepTextColumn(statement, 4, virtual->manufacturer, sizeof(virtual->manufacturer)) ||
            !modelKeepTextColumn(statement, 5, virtual->swVersion, sizeof(virtual->swVersion)) ||
            !modelKeepTextColumn(statement, 6, virtual->uniqueId, sizeof(virtual->uniqueId)) ||
            Sql_ColumnText(statement, 7, virtual->state, sizeof(virtual->state)) >= sizeof(virtual->state) ||
            Sql_ColumnText(statement, 8, virtual->config, sizeof(virtual->config)) >= sizeof(virtual->config))
        {
            kept->virtualsDropped++;
            step = Sql_Step(statement);
            continue;
        }

        kept->virtualCount++;
        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeepInner_ReadSensors(SqlDb *db, ModelKept *kept)
{
    char type[MODEL_KEEP_TYPE_MAX + 1];
    char uniqueId[MODEL_KEEP_TEXT_MAX];
    char text[MODEL_KEEP_TEXT_MAX];
    char name[MODEL_REST_NAME_MAX + 2];
    SqlStatement *statement;
    unsigned long long id;
    const char *end;
    uint64_t ieee;
    uint8_t endpoint;
    uint16_t cluster;
    int hasCluster;
    uint32_t length;
    SqlStep step;
    int err;

    if (!ModelKeepInner_HasSensorColumns(db, 0))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT sid, uniqueid, deletedState, name, type FROM sensors", &statement) != DC_OK)
        return DC_ERR_IO;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        id = U_strtou64(text, length, 10, &end, &err);

        if (length == 0 || err != 0 || end != text + length || id == 0 || id > 0xffff)
        {
            step = Sql_Step(statement);
            continue;
        }

        ModelRestIds_Use(&kept->sensors, (uint32_t)id);
        (void)Sql_ColumnText(statement, 1, uniqueId, sizeof(uniqueId));
        (void)Sql_ColumnText(statement, 2, text, sizeof(text));
        length = Sql_ColumnText(statement, 3, name, sizeof(name));
        (void)Sql_ColumnText(statement, 4, type, sizeof(type));

        /* a name too long for a sensor's is left out: its type and id then name it */
        if (length > MODEL_REST_NAME_MAX)
            length = 0;

        /* a virtual sensor's is no sub-device's, whatever its uniqueid looks like (the Daylight
           sensor's is the gateway's mac and -01) */
        if (Dc_streq(text, "normal") && !modelKeepIsVirtualType(type) &&
            ModelUid_ParseSubDevice(uniqueId, &ieee, &endpoint, &hasCluster, &cluster) == DC_OK)
            (void)ModelRestIds_Keep(&kept->sensors, ieee, endpoint, hasCluster, cluster, (uint16_t)id,
                                    DcStr_Make(name, length));

        step = Sql_Step(statement);
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeepInner_WriteSensor(SqlDb *db, const ModelKeptDevice *device, const ModelKeptRestId *sensor)
{
    char uniqueId[MODEL_UID_MAX];
    char id[8];
    char name[MODEL_REST_NAME_MAX + 1];
    SqlStatement *statement;
    U_SStream ss;
    DcStr text = DC_TEXT_GET(sensor->entry.name);

    ModelUid_SubDevice(device->ieee, sensor->entry.endpoint, sensor->entry.hasCluster, sensor->entry.cluster,
                       uniqueId);
    U_sstream_init(&ss, id, sizeof(id));
    U_sstream_put_ulonglong(&ss, sensor->entry.id);
    Dc_memcpy(name, text.text, text.length);
    name[text.length] = '\0';

    if (Sql_Prepare(db,
                    "INSERT INTO sensors (sid, name, type, modelid, manufacturername, uniqueid, swversion, state, "
                    "config, fingerprint, deletedState, mode, lastseen, lastannounced) SELECT ?1, ?2, ?3, ?4, ?5, ?6, "
                    "'', '{}', '{}', '', 'normal', '1', '', '' WHERE NOT EXISTS (SELECT 1 FROM sensors WHERE "
                    "uniqueid = ?6 AND deletedState = 'normal') AND NOT EXISTS (SELECT 1 FROM sensors WHERE sid = ?1)",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, id);
    Sql_BindText(statement, 2, name);
    Sql_BindText(statement, 3, DC_TEXT_GET(sensor->type).text);
    Sql_BindText(statement, 4, DC_TEXT_GET(device->model).text);
    Sql_BindText(statement, 5, DC_TEXT_GET(device->manufacturer).text);
    Sql_BindText(statement, 6, uniqueId);

    if (ModelKeepInner_StepDone(statement) != DC_OK)
        return DC_ERR_IO;

    /* its name, a client's rename, as legacy's saveDb writes it, which legacy reads back */
    if (name[0] == '\0')
        return DC_OK;

    if (Sql_Prepare(db, "UPDATE sensors SET name = ?2 WHERE uniqueid = ?1 AND deletedState = 'normal' AND name IS NOT ?2",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, uniqueId);
    Sql_BindText(statement, 2, name);
    return ModelKeepInner_StepDone(statement);
}

/* A row's JSON object, merged: each member it has kept as written but where an item of the
   write takes its key, the write's items of isConfig added, all in a QMap's order of their
   keys, as legacy's Json::serialize writes a QVariantMap. 0 when it does not fit out. */
static int modelKeepMergeJson(const char *json, const ModelKeptVirtualWrite *virtual, int isConfig, char *out,
                              uint32_t cap)
{
    JsonParseToken tokens[MODEL_KEEP_MERGE_TOKENS];
    DcStr keys[MODEL_KEEP_MERGE_MAX];
    DcStr values[MODEL_KEEP_MERGE_MAX];
    JsonParseRef key = JSON_PARSE_NONE;
    JsonParseRef value;
    JsonParse parse;
    JsonWrite write;
    DcStr text;
    DcStr swap;
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;

    if (json[0] != '\0' && JsonParse_Document(&parse, json, Dc_strnlen(json, MODEL_KEEP_VIRTUAL_JSON_MAX), tokens,
                                              MODEL_KEEP_MERGE_TOKENS) == DC_OK &&
        JsonParse_IsObject(&parse, 0))
    {
        while ((key = JsonParse_NextMember(&parse, 0, key, &value)) != JSON_PARSE_NONE && count < MODEL_KEEP_MERGE_MAX)
        {
            keys[count] = JsonParse_Raw(&parse, key);
            values[count] = JsonParse_Extent(&parse, value);
            count++;
        }
    }

    for (i = 0; i < virtual->count; i++)
    {
        if (virtual->items[i].isConfig != (uint8_t)(isConfig != 0))
            continue;

        text = DcStr_Bounded(virtual->items[i].key, MODEL_KEEP_VIRTUAL_KEY_MAX);

        for (j = 0; j < count && !DcStr_Equal(keys[j], text); j++)
        {
        }

        if (j == MODEL_KEEP_MERGE_MAX)
            return 0;

        keys[j] = text;
        values[j] = DcStr_Bounded(virtual->items[i].json, MODEL_KEEP_VIRTUAL_VALUE_MAX);

        if (j == count)
            count++;
    }

    for (i = 1; i < count; i++)
    {
        for (j = i; j > 0 && JsonWrite_KeyCompare(keys[j - 1], keys[j]) > 0; j--)
        {
            swap = keys[j];
            keys[j] = keys[j - 1];
            keys[j - 1] = swap;
            swap = values[j];
            values[j] = values[j - 1];
            values[j - 1] = swap;
        }
    }

    JsonWrite_Init(&write, out, cap);
    JsonWrite_ObjectBegin(&write);

    for (i = 0; i < count; i++)
    {
        JsonWrite_Key(&write, keys[i]);
        JsonWrite_Raw(&write, values[i]);
    }

    JsonWrite_ObjectEnd(&write);
    return JsonWrite_Finish(&write, &text) == DC_OK;
}

DcStatus ModelKeep_WriteVirtual(SqlDb *db, const ModelKeptVirtualWrite *virtual)
{
    char before[2][MODEL_KEEP_VIRTUAL_JSON_MAX];
    char after[2][MODEL_KEEP_VIRTUAL_JSON_MAX];
    char id[8];
    SqlStatement *statement;
    U_SStream ss;
    SqlStep step;
    int isRow;

    if (!ModelKeepInner_HasSensorColumns(db, 1))
        return DC_OK;

    U_sstream_init(&ss, id, sizeof(id));
    U_sstream_put_ulonglong(&ss, virtual->id);
    before[0][0] = '\0';
    before[1][0] = '\0';

    if (Sql_Prepare(db, "SELECT state, config FROM sensors WHERE sid = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, id);
    step = Sql_Step(statement);
    isRow = step == SQL_STEP_ROW;

    /* JSON longer than a row's room: left as it is rather than cut */
    if (isRow && (Sql_ColumnText(statement, 0, before[0], sizeof(before[0])) >= sizeof(before[0]) ||
                  Sql_ColumnText(statement, 1, before[1], sizeof(before[1])) >= sizeof(before[1])))
    {
        Sql_Finalize(statement);
        return DC_ERR_NO_SPACE;
    }

    Sql_Finalize(statement);

    if (!modelKeepMergeJson(before[0], virtual, 0, after[0], sizeof(after[0])) ||
        !modelKeepMergeJson(before[1], virtual, 1, after[1], sizeof(after[1])))
        return DC_ERR_NO_SPACE;

    if (isRow)
    {
        if (Sql_Prepare(db, "UPDATE sensors SET name = ?2, state = ?3, config = ?4 WHERE sid = ?1", &statement) !=
            DC_OK)
            return DC_ERR_IO;
    }
    else if (Sql_Prepare(db,
                         "INSERT INTO sensors (sid, name, state, config, type, modelid, manufacturername, uniqueid, "
                         "swversion, fingerprint, deletedState, mode, lastseen, lastannounced) VALUES (?1, ?2, ?3, ?4, "
                         "?5, ?6, ?7, ?8, ?9, '', 'normal', '1', '', '')",
                         &statement) != DC_OK)
    {
        return DC_ERR_IO;
    }

    Sql_BindText(statement, 1, id);
    Sql_BindText(statement, 2, DC_TEXT_GET(virtual->name).text);
    Sql_BindText(statement, 3, after[0]);
    Sql_BindText(statement, 4, after[1]);

    if (!isRow)
    {
        Sql_BindText(statement, 5, DC_TEXT_GET(virtual->type).text);
        Sql_BindText(statement, 6, DC_TEXT_GET(virtual->modelId).text);
        Sql_BindText(statement, 7, DC_TEXT_GET(virtual->manufacturer).text);
        Sql_BindText(statement, 8, DC_TEXT_GET(virtual->uniqueId).text);
        Sql_BindText(statement, 9, DC_TEXT_GET(virtual->swVersion).text);
    }

    return ModelKeepInner_StepDone(statement);
}

DcStatus ModelKeep_DeleteSensor(SqlDb *db, uint16_t id)
{
    char text[8];
    SqlStatement *statement;
    U_SStream ss;

    if (!ModelKeepInner_HasSensorColumns(db, 0))
        return DC_OK;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_ulonglong(&ss, id);

    if (Sql_Prepare(db, "DELETE FROM sensors WHERE sid = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, text);
    return ModelKeepInner_StepDone(statement);
}
