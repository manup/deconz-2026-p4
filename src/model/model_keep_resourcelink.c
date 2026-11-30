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
#include "u_sstream_ex.h"

DcStatus ModelKeepInner_ReadResourceLinks(SqlDb *db, ModelKept *kept)
{
    ModelKeptResourceLinks *links = &kept->resourceLinks;
    char text[8];
    SqlStatement *statement;
    uint32_t length;
    uint32_t room;
    uint16_t id;
    SqlStep step;

    if (!ModelKeepInner_HasTable(db, "resourcelinks"))
        return DC_OK;

    if (Sql_Prepare(db, "SELECT id, json FROM resourcelinks ORDER BY CAST(id AS INTEGER)", &statement) != DC_OK)
        return DC_ERR_IO;

    for (step = Sql_Step(statement); step == SQL_STEP_ROW; step = Sql_Step(statement))
    {
        length = Sql_ColumnText(statement, 0, text, sizeof(text));

        if (length >= sizeof(text) || !ModelRestId_Parse(DcStr_Make(text, length), &id) || id == 0)
        {
            links->unreadable++;
            continue;
        }

        links->held[id / 8u] |= (uint8_t)(1u << (id % 8u));

        if (links->count == MODEL_RESOURCELINKS_MAX)
        {
            links->dropped++;
            continue;
        }

        room = MODEL_RESOURCELINK_POOL_BYTES - links->poolUsed;

        if (room > MODEL_RESOURCELINK_TEXT_MAX + 1)
            room = MODEL_RESOURCELINK_TEXT_MAX + 1;

        length = Sql_ColumnText(statement, 1, links->pool + links->poolUsed, room);

        if (length == 0)
        {
            links->unreadable++;
            continue;
        }

        if (length >= room)
        {
            links->dropped++;
            continue;
        }

        links->ids[links->count] = id;
        links->at[links->count] = links->poolUsed;
        links->length[links->count] = length;
        links->count++;
        links->poolUsed += length;
    }

    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    return DC_OK;
}

DcStatus ModelKeep_WriteResourceLink(SqlDb *db, uint16_t id, DcStr json, int isDeleted)
{
    static char text[MODEL_RESOURCELINK_TEXT_MAX + 1];
    SqlStatement *statement;
    char key[8];
    U_SStream ss;

    U_sstream_init(&ss, key, sizeof(key));
    U_sstream_put_ulonglong(&ss, id);

    if (isDeleted)
    {
        if (Sql_Prepare(db, "DELETE FROM resourcelinks WHERE id = ?1", &statement) != DC_OK)
            return DC_ERR_IO;

        Sql_BindText(statement, 1, key);
        return ModelKeepInner_StepDone(statement);
    }

    if (json.length >= sizeof(text) ||
        Sql_Prepare(db, "REPLACE INTO resourcelinks (id, json) VALUES (?1, ?2)", &statement) != DC_OK)
        return DC_ERR_IO;

    Dc_memcpy(text, json.text, json.length);
    text[json.length] = '\0';
    Sql_BindText(statement, 1, key);
    Sql_BindText(statement, 2, text);
    return ModelKeepInner_StepDone(statement);
}
