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
#include "u_sstream_ex.h"

/* a text column into the rules' pool; 0 when it has no room */
static int modelKeepRuleText(ModelKeptRules *rules, SqlStatement *statement, uint32_t column, uint32_t *at,
                             uint32_t *length)
{
    uint32_t room = MODEL_KEEP_RULES_POOL - rules->poolUsed;

    *length = Sql_ColumnText(statement, column, rules->pool + rules->poolUsed, room);

    if (*length >= room)
        return 0;

    *at = rules->poolUsed;
    rules->poolUsed += *length;
    return 1;
}

DcStatus ModelKeepInner_ReadRules(SqlDb *db, ModelKept *kept)
{
    ModelKeptRules *rules = &kept->rules;
    char text[MODEL_KEEP_TEXT_MAX];
    SqlStatement *statement;
    ModelKeptRule *row;
    unsigned long long value;
    const char *end;
    uint32_t length;
    SqlStep step;
    int err;

    if (!ModelKeepInner_HasTable(db, "rules"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT rid, name, created, status, periodic, timestriggered, conditions, actions FROM rules",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        value = U_strtou64(text, length, 10, &end, &err);

        if (length == 0 || length >= sizeof(text) || err != 0 || end != text + length || value == 0 ||
            value > 0xffff)
        {
            rules->dropped++;
            continue;
        }

        rules->held[value / 8u] |= (uint8_t)(1u << (value % 8u));

        if (rules->count == MODEL_KEEP_RULES_MAX)
        {
            rules->dropped++;
            continue;
        }

        row = &rules->rows[rules->count];
        Dc_memset(row, 0, sizeof(*row));
        row->id = (uint16_t)value;

        if (Sql_ColumnText(statement, 1, row->name, sizeof(row->name)) >= sizeof(row->name) ||
            Sql_ColumnText(statement, 2, row->created, sizeof(row->created)) >= sizeof(row->created) ||
            Sql_ColumnText(statement, 3, row->status, sizeof(row->status)) >= sizeof(row->status) ||
            !modelKeepRuleText(rules, statement, 6, &row->conditionsAt, &row->conditionsLength) ||
            !modelKeepRuleText(rules, statement, 7, &row->actionsAt, &row->actionsLength))
        {
            rules->dropped++;
            continue;
        }

        length = Sql_ColumnText(statement, 4, text, sizeof(text));

        if (length > 0 && length < sizeof(text) && text[0] == '-')
            value = 0;
        else
            value = U_strtou64(text, length, 10, &end, &err);

        row->periodicMs = (int32_t)value;
        length = Sql_ColumnText(statement, 5, text, sizeof(text));
        value = U_strtou64(text, length, 10, &end, &err);
        row->timesTriggered = (uint32_t)value;
        rules->count++;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeep_WriteRule(SqlDb *db, const ModelKeepRuleRow *row)
{
    SqlStatement *statement;
    char rid[8];
    char periodic[16];
    char times[12];
    U_SStream ss;

    U_sstream_init(&ss, rid, sizeof(rid));
    U_sstream_put_ulonglong(&ss, row->id);

    if (row->isDeleted)
    {
        if (Sql_Prepare(db, "DELETE FROM rules WHERE rid = ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, rid);
        return ModelKeepInner_StepDone(statement);
    }

    U_sstream_init(&ss, periodic, sizeof(periodic));

    if (row->periodicMs < 0)
    {
        U_sstream_put_str(&ss, "-");
        U_sstream_put_ulonglong(&ss, (unsigned long long)(-(int64_t)row->periodicMs));
    }
    else
    {
        U_sstream_put_ulonglong(&ss, (unsigned long long)row->periodicMs);
    }

    U_sstream_init(&ss, times, sizeof(times));
    U_sstream_put_ulonglong(&ss, row->timesTriggered);

    /* a new row with its owner; a kept one's owner left as it is */
    if (row->isNew &&
        Sql_Prepare(db, "INSERT INTO rules (rid, name, created, etag, lasttriggered, owner, status, timestriggered, actions, "
                        "conditions, periodic) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11) ON CONFLICT(rid) DO "
                        "UPDATE SET name = excluded.name, created = excluded.created, etag = excluded.etag, lasttriggered = "
                        "excluded.lasttriggered, owner = excluded.owner, status = excluded.status, timestriggered = "
                        "excluded.timestriggered, actions = excluded.actions, conditions = excluded.conditions, periodic = "
                        "excluded.periodic",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    if (!row->isNew &&
        Sql_Prepare(db, "UPDATE rules SET name = ?2, created = ?3, etag = ?4, lasttriggered = ?5, status = ?7, "
                        "timestriggered = ?8, actions = ?9, conditions = ?10, periodic = ?11 WHERE rid = ?1",
                    &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, rid);
    Sql_BindText(statement, 2, row->name);
    Sql_BindText(statement, 3, row->created);
    Sql_BindText(statement, 4, row->etag);
    Sql_BindText(statement, 5, row->lastTriggered);

    if (row->isNew)
        Sql_BindText(statement, 6, row->owner);

    Sql_BindText(statement, 7, row->status);
    Sql_BindText(statement, 8, times);
    Sql_BindText(statement, 9, row->actions);
    Sql_BindText(statement, 10, row->conditions);
    Sql_BindText(statement, 11, periodic);
    return ModelKeepInner_StepDone(statement);
}

DcStatus ModelKeepInner_ReadSchedules(SqlDb *db, ModelKept *kept)
{
    ModelKeptSchedules *schedules = &kept->schedules;
    char text[MODEL_KEEP_TEXT_MAX];
    SqlStatement *statement;
    unsigned long long id;
    const char *end;
    uint32_t length;
    uint32_t room;
    SqlStep step;
    int err;

    if (!ModelKeepInner_HasTable(db, "schedules"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT id, json FROM schedules", &statement) != DC_OK)
        return DC_ERR_IO;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        id = U_strtou64(text, length, 10, &end, &err);
        room = MODEL_KEEP_SCHEDULES_POOL - schedules->poolUsed;

        if (length == 0 || length >= sizeof(text) || err != 0 || end != text + length || id == 0 || id > 0xffff)
        {
            schedules->dropped++;
            continue;
        }

        schedules->held[id / 8u] |= (uint8_t)(1u << (id % 8u));

        if (schedules->count == MODEL_KEEP_SCHEDULES_MAX)
        {
            schedules->dropped++;
            continue;
        }

        length = Sql_ColumnText(statement, 1, schedules->pool + schedules->poolUsed, room);

        if (length == 0 || length >= room)
        {
            schedules->dropped++;
            continue;
        }

        schedules->ids[schedules->count] = (uint16_t)id;
        schedules->at[schedules->count] = schedules->poolUsed;
        schedules->length[schedules->count] = length;
        schedules->count++;
        schedules->poolUsed += length;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeep_WriteSchedule(SqlDb *db, uint16_t id, const char *json, uint32_t length, int isDeleted)
{
    static char text[MODEL_KEEP_SCHEDULE_TEXT_MAX + 1];
    SqlStatement *statement;
    char key[8];
    U_SStream ss;

    U_sstream_init(&ss, key, sizeof(key));
    U_sstream_put_ulonglong(&ss, id);

    if (isDeleted)
    {
        if (Sql_Prepare(db, "DELETE FROM schedules WHERE id = ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, key);
        return ModelKeepInner_StepDone(statement);
    }

    if (length >= sizeof(text) ||
        Sql_Prepare(db, "REPLACE INTO schedules (id, json) VALUES (?1, ?2)", &statement) != DC_OK)
        return DC_ERR_IO;

    Dc_memcpy(text, json, length);
    text[length] = '\0';
    Sql_BindText(statement, 1, key);
    Sql_BindText(statement, 2, text);
    return ModelKeepInner_StepDone(statement);
}

DcStatus ModelKeepInner_ReadRuleSensors(SqlDb *db, ModelKept *kept)
{
    char text[MODEL_KEEP_RULE_TEXT_MAX];
    char address[MODEL_KEEP_RULE_ADDRESS_MAX];
    cj_token tokens[MODEL_KEEP_RULE_TOKENS];
    SqlStatement *statement;
    cj_token_ref conditions;
    cj_token_ref ref;
    ModelRestAddress named;
    JsonParse json;
    uint32_t length;
    uint32_t i;
    SqlStep step;

    if (Sql_Prepare(db, "SELECT conditions FROM rules", &statement) != DC_OK)
        return DC_OK;

    step = Sql_Step(statement);

    while (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));
        step = Sql_Step(statement);

        if (length >= sizeof(text) ||
            JsonParse_Document(&json, text, length, tokens, MODEL_KEEP_RULE_TOKENS) != DC_OK ||
            !JsonParse_IsArray(&json, 0))
        {
            kept->rulesUnreadable++;
            continue;
        }

        conditions = 0;

        for (i = 0; i < JsonParse_Count(&json, conditions); i++)
        {
            ref = JsonParse_Member(&json, JsonParse_Element(&json, conditions, i), "address");

            if (ref == JSON_PARSE_NONE || !JsonParse_String(&json, ref, address, sizeof(address)))
                continue;

            if (ModelRestId_ParseAddress(DcStr_Bounded(address, sizeof(address)), &named) &&
                named.kind == MODEL_REST_KIND_SENSORS && named.id != 0)
                ModelRestIds_Use(&kept->sensors, named.id);
        }
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}
