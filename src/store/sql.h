/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef SQL_H
#define SQL_H

/* The database seam: SQLite (vendor/sqlite3) behind this tree's own types, so it is
   reached from one file only and stays replaceable (docs/plan.md G10).

   SQLite allocates only from a static heap of SQL_HEAP_BYTES (G11), given to it once
   by Sql_Init. A connection is used by one thread at a time; in the application that
   is the store actor's. Indices of bound parameters start at 1, of columns at 0, as
   SQLite counts them. */

#include <stdint.h>
#include "dc_status.h"

#define SQL_HEAP_BYTES (8 * 1024 * 1024)

typedef struct SqlDb SqlDb;
typedef struct SqlStatement SqlStatement;

typedef enum SqlStep
{
    SQL_STEP_ROW = 0,
    SQL_STEP_DONE = 1,
    SQL_STEP_BUSY = 2,          /* another connection holds the file */
    SQL_STEP_ERROR = 3
} SqlStep;

typedef struct SqlStats
{
    uint32_t heapUsed;
    uint32_t heapPeak;
} SqlStats;

/* Gives SQLite its heap and starts it; once per process, a second call does nothing. */
DcStatus Sql_Init(void);

/* Opens or creates the database at path (":memory:" for one in memory). */
DcStatus Sql_Open(const char *path, SqlDb **db);
void Sql_Close(SqlDb *db);
/* Runs one or more statements that return no rows. */
DcStatus Sql_Exec(SqlDb *db, const char *sql);

DcStatus Sql_Prepare(SqlDb *db, const char *sql, SqlStatement **statement);
void Sql_Finalize(SqlStatement *statement);
/* Back to before the first step, its bindings cleared. */
void Sql_Reset(SqlStatement *statement);
SqlStep Sql_Step(SqlStatement *statement);

DcStatus Sql_BindInt64(SqlStatement *statement, uint32_t index, int64_t value);
DcStatus Sql_BindBlob(SqlStatement *statement, uint32_t index, const void *data, uint32_t len);
DcStatus Sql_BindText(SqlStatement *statement, uint32_t index, const char *text);

int64_t Sql_ColumnInt64(SqlStatement *statement, uint32_t column);
/* The blob's length; its bytes are copied into out only when it fits max. */
uint32_t Sql_ColumnBlob(SqlStatement *statement, uint32_t column, void *out, uint32_t max);
/* The text's length in octets; it is copied into out with its terminator only when it
   fits max, else out holds "". A NULL is "". */
uint32_t Sql_ColumnText(SqlStatement *statement, uint32_t column, char *out, uint32_t max);
/* 1 when column holds text equal to text. */
int Sql_ColumnIsText(SqlStatement *statement, uint32_t column, const char *text);

void Sql_GetStats(SqlStats *stats);

#endif /* SQL_H */
