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

#define MODEL_KEEP_ALARM_CODE_ID "as_1_code0"   /* deCONZ v2's secret of system 1's code */

static DcStatus modelKeepReadAlarmItems(SqlDb *db, ModelKeptAlarm *alarm)
{
    ModelKeptAlarmItem *item;
    SqlStatement *statement;
    uint32_t length;
    SqlStep step;

    if (Sql_Prepare(db, "SELECT suffix, value FROM alarm_systems_ritems WHERE as_id = 1", &statement) != DC_OK)
        return DC_ERR_IO;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        if (alarm->itemCount == MODEL_KEEP_ALARM_ITEMS_MAX)
        {
            alarm->dropped++;
            continue;
        }

        item = &alarm->items[alarm->itemCount];
        length = Sql_ColumnText(statement, 0, item->suffix, sizeof(item->suffix));
        item->valueLength = Sql_ColumnText(statement, 1, item->value, sizeof(item->value));

        if (length == 0 || length >= sizeof(item->suffix) || item->valueLength >= sizeof(item->value))
        {
            alarm->dropped++;
            continue;
        }

        alarm->itemCount++;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

static DcStatus modelKeepReadAlarmDevices(SqlDb *db, ModelKeptAlarm *alarm)
{
    ModelKeptAlarmDevice *device;
    SqlStatement *statement;
    uint32_t length;
    SqlStep step;

    if (Sql_Prepare(db, "SELECT uniqueid, flags FROM alarm_systems_devices WHERE as_id = 1", &statement) != DC_OK)
        return DC_ERR_IO;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        if (alarm->deviceCount == MODEL_KEEP_ALARM_DEVICES_MAX)
        {
            alarm->dropped++;
            continue;
        }

        device = &alarm->devices[alarm->deviceCount];
        length = Sql_ColumnText(statement, 0, device->uniqueId, sizeof(device->uniqueId));

        if (length == 0 || length >= sizeof(device->uniqueId))
        {
            alarm->dropped++;
            continue;
        }

        device->flags = (uint32_t)Sql_ColumnInt64(statement, 1);
        alarm->deviceCount++;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

/* the code's hash, read by its uniqueid to be checked and never shown */
static DcStatus modelKeepReadAlarmCode(SqlDb *db, ModelKeptAlarm *alarm)
{
    SqlStatement *statement;
    uint32_t length;
    SqlStep step;

    if (Sql_Prepare(db, "SELECT secret FROM secrets WHERE uniqueid = ?1", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindText(statement, 1, MODEL_KEEP_ALARM_CODE_ID);
    step = Sql_Step(statement);

    if (step == SQL_STEP_ROW)
    {
        length = Sql_ColumnText(statement, 0, alarm->code, sizeof(alarm->code));

        if (length < sizeof(alarm->code))
            alarm->codeLength = length;
        else
            alarm->dropped++;

        step = SQL_STEP_DONE;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeepInner_ReadAlarm(SqlDb *db, ModelKept *kept)
{
    ModelKeptAlarm *alarm = &kept->alarm;
    DcStatus status = DC_OK;

    if (ModelKeepInner_HasTable(db, "alarm_systems_ritems"))
        status = modelKeepReadAlarmItems(db, alarm);

    if (status == DC_OK && ModelKeepInner_HasTable(db, "alarm_systems_devices"))
        status = modelKeepReadAlarmDevices(db, alarm);

    if (status == DC_OK && ModelKeepInner_HasTable(db, "secrets"))
        status = modelKeepReadAlarmCode(db, alarm);

    return status;
}

/* a row's statement and its values bound: the suffix's or the uniqueid's first, then the value or the
   flags */
static DcStatus modelKeepAlarmStatement(SqlDb *db, const ModelKeepAlarmRow *row, SqlStatement **statement)
{
    static const char *const sql[] = {
        "",
        "REPLACE INTO alarm_systems (id, timestamp) VALUES (1, strftime('%s','now') * 1000)",
        "REPLACE INTO alarm_systems_ritems (suffix, as_id, value, timestamp) VALUES (?1, 1, ?2, "
        "strftime('%s','now') * 1000)",
        "REPLACE INTO secrets (uniqueid, secret, state) VALUES (?1, ?2, 1)",
        "REPLACE INTO alarm_systems_devices (uniqueid, as_id, flags, timestamp) VALUES (?1, 1, ?2, "
        "strftime('%s','now') * 1000)",
        "DELETE FROM alarm_systems_devices WHERE uniqueid = ?1",
    };

    if (row->kind < MODEL_KEEP_ALARM_SYSTEM || row->kind > MODEL_KEEP_ALARM_DEVICE_DELETED)
        return DC_ERR_INVALID;

    if (Sql_Prepare(db, sql[row->kind], statement) != DC_OK)
        return DC_ERR_IO;

    switch (row->kind)
    {
    case MODEL_KEEP_ALARM_ITEM:
        Sql_BindText(*statement, 1, row->suffix);
        Sql_BindText(*statement, 2, row->value);
        break;

    case MODEL_KEEP_ALARM_CODE:
        Sql_BindText(*statement, 1, MODEL_KEEP_ALARM_CODE_ID);
        Sql_BindText(*statement, 2, row->value);
        break;

    case MODEL_KEEP_ALARM_DEVICE:
        Sql_BindText(*statement, 1, row->uniqueId);
        Sql_BindInt64(*statement, 2, row->flags);
        break;

    case MODEL_KEEP_ALARM_DEVICE_DELETED:
        Sql_BindText(*statement, 1, row->uniqueId);
        break;

    default:
        break;
    }

    return DC_OK;
}

DcStatus ModelKeep_WriteAlarm(SqlDb *db, const ModelKeepAlarmRow *row)
{
    SqlStatement *statement;
    DcStatus status = modelKeepAlarmStatement(db, row, &statement);

    if (status != DC_OK)
        return status;

    return ModelKeepInner_StepDone(statement);
}
