/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "sqlite3.h"
#include "arena.h"
#include "dc_mem.h"
#include "sql.h"
#include "dc_str.h"

#define SQL_TEXT_COMPARE_MAX 1024        /* the longest text a column is compared with */

/* memsys5's smallest block; SQLite's own advice for a general workload */
#define SQL_HEAP_MIN_ALLOC 64
/* a connection's own settings, which leave the file as other programs open it: a page
   cache of 1 MiB (negative counts KiB in SQLite), and 2 s of waiting for another
   program's lock */
#define SQL_CONNECTION_PRAGMAS "PRAGMA cache_size = -1024; PRAGMA busy_timeout = 2000"

ARENA_STORAGE(s_heap, SQL_HEAP_BYTES);
static int s_isReady;

static sqlite3 *sqlDb(SqlDb *db)
{
    return (sqlite3 *)db;
}

static sqlite3_stmt *sqlStatement(SqlStatement *statement)
{
    return (sqlite3_stmt *)statement;
}

static DcStatus sqlStatus(int rc)
{
    if (rc == SQLITE_OK)
        return DC_OK;

    if (rc == SQLITE_NOMEM || rc == SQLITE_FULL)
        return DC_ERR_NO_SPACE;

    if (rc == SQLITE_RANGE || rc == SQLITE_MISUSE)
        return DC_ERR_INVALID;

    return DC_ERR_IO;
}

DcStatus Sql_Init(void)
{
    if (s_isReady)
        return DC_OK;

    if (sqlite3_config(SQLITE_CONFIG_HEAP, s_heap, (int)sizeof(s_heap), SQL_HEAP_MIN_ALLOC) != SQLITE_OK)
        return DC_ERR_STATE;

    if (sqlite3_initialize() != SQLITE_OK)
        return DC_ERR_IO;

    s_isReady = 1;
    return DC_OK;
}

DcStatus Sql_Open(const char *path, SqlDb **db)
{
    sqlite3 *handle = 0;
    int rc;

    *db = 0;
    rc = sqlite3_open_v2(path, &handle, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, 0);

    if (rc != SQLITE_OK)
    {
        sqlite3_close(handle);
        return sqlStatus(rc);
    }

    *db = (SqlDb *)handle;

    if (Sql_Exec(*db, SQL_CONNECTION_PRAGMAS) != DC_OK)
    {
        Sql_Close(*db);
        *db = 0;
        return DC_ERR_IO;
    }

    return DC_OK;
}

void Sql_Close(SqlDb *db)
{
    if (db)
        sqlite3_close(sqlDb(db));
}

DcStatus Sql_Exec(SqlDb *db, const char *sql)
{
    return sqlStatus(sqlite3_exec(sqlDb(db), sql, 0, 0, 0));
}

DcStatus Sql_Prepare(SqlDb *db, const char *sql, SqlStatement **statement)
{
    sqlite3_stmt *handle = 0;
    int rc;

    rc = sqlite3_prepare_v2(sqlDb(db), sql, -1, &handle, 0);
    *statement = (SqlStatement *)handle;
    return sqlStatus(rc);
}

void Sql_Finalize(SqlStatement *statement)
{
    if (statement)
        sqlite3_finalize(sqlStatement(statement));
}

void Sql_Reset(SqlStatement *statement)
{
    sqlite3_reset(sqlStatement(statement));
    sqlite3_clear_bindings(sqlStatement(statement));
}

SqlStep Sql_Step(SqlStatement *statement)
{
    int rc;

    rc = sqlite3_step(sqlStatement(statement));

    if (rc == SQLITE_ROW)
        return SQL_STEP_ROW;

    if (rc == SQLITE_DONE)
        return SQL_STEP_DONE;

    if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED)
        return SQL_STEP_BUSY;

    return SQL_STEP_ERROR;
}

DcStatus Sql_BindInt64(SqlStatement *statement, uint32_t index, int64_t value)
{
    return sqlStatus(sqlite3_bind_int64(sqlStatement(statement), (int)index, value));
}

DcStatus Sql_BindBlob(SqlStatement *statement, uint32_t index, const void *data, uint32_t len)
{
    return sqlStatus(sqlite3_bind_blob(sqlStatement(statement), (int)index, data, (int)len, SQLITE_TRANSIENT));
}

DcStatus Sql_BindText(SqlStatement *statement, uint32_t index, const char *text)
{
    return sqlStatus(sqlite3_bind_text(sqlStatement(statement), (int)index, text, -1, SQLITE_TRANSIENT));
}

int64_t Sql_ColumnInt64(SqlStatement *statement, uint32_t column)
{
    return sqlite3_column_int64(sqlStatement(statement), (int)column);
}

uint32_t Sql_ColumnBlob(SqlStatement *statement, uint32_t column, void *out, uint32_t max)
{
    const void *data;
    int len;

    data = sqlite3_column_blob(sqlStatement(statement), (int)column);
    len = sqlite3_column_bytes(sqlStatement(statement), (int)column);

    if (len <= 0 || !data)
        return 0;

    if ((uint32_t)len <= max)
        Dc_memcpy(out, data, (uint32_t)len);

    return (uint32_t)len;
}

int Sql_ColumnIsText(SqlStatement *statement, uint32_t column, const char *text)
{
    const unsigned char *value;

    value = sqlite3_column_text(sqlStatement(statement), (int)column);

    if (!value)
        return 0;

    /* the column's own length: a text's octets may hold a NUL */
    return DcStr_Equal(DcStr_Make((const char *)value, (uint32_t)sqlite3_column_bytes(sqlStatement(statement), (int)column)),
                       DcStr_Bounded(text, SQL_TEXT_COMPARE_MAX));
}

uint32_t Sql_ColumnText(SqlStatement *statement, uint32_t column, char *out, uint32_t max)
{
    const unsigned char *value;
    int len;

    value = sqlite3_column_text(sqlStatement(statement), (int)column);
    len = sqlite3_column_bytes(sqlStatement(statement), (int)column);

    if (max > 0)
        out[0] = '\0';

    if (!value || len < 0)
        return 0;

    if ((uint32_t)len < max)
    {
        Dc_memcpy(out, value, (uint32_t)len);
        out[len] = '\0';
    }

    return (uint32_t)len;
}

void Sql_GetStats(SqlStats *stats)
{
    sqlite3_int64 used = 0;
    sqlite3_int64 peak = 0;

    sqlite3_status64(SQLITE_STATUS_MEMORY_USED, &used, &peak, 0);
    stats->heapUsed = (uint32_t)used;
    stats->heapPeak = (uint32_t)peak;
}
