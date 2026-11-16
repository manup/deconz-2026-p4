/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/store/sql: statements, bindings and columns over a database in memory, the
   static heap, and what a malformed statement answers. */

#include "harness.h"
#include "sql.h"

static void testInit(void)
{
    SqlStats stats;

    CHECK(Sql_Init() == DC_OK, "SQLite starts on its static heap");
    CHECK(Sql_Init() == DC_OK, "a second start does nothing and is no error");
    Sql_GetStats(&stats);
    CHECK(stats.heapPeak <= SQL_HEAP_BYTES, "its use is counted against the heap");
}

static void testRoundTrip(void)
{
    static const uint8_t key[4] = { 0xA0, 0xA1, 0xA2, 0xA3 };
    SqlStatement *statement;
    uint8_t out[4] = { 0, 0, 0, 0 };
    SqlDb *db;

    CHECK(Sql_Open(":memory:", &db) == DC_OK, "a database in memory opens");
    CHECK(Sql_Exec(db, "CREATE TABLE t (name TEXT, value INTEGER, data BLOB)") == DC_OK, "a table is made");

    CHECK(Sql_Prepare(db, "INSERT INTO t (name, value, data) VALUES (?1, ?2, ?3)", &statement) == DC_OK,
          "an insert is prepared");
    Sql_BindText(statement, 1, "seed");
    Sql_BindInt64(statement, 2, -0x123456789A);
    Sql_BindBlob(statement, 3, key, sizeof(key));
    CHECK(Sql_Step(statement) == SQL_STEP_DONE, "and runs");
    Sql_Finalize(statement);

    CHECK(Sql_Prepare(db, "SELECT name, value, data FROM t", &statement) == DC_OK, "a select is prepared");
    CHECK(Sql_Step(statement) == SQL_STEP_ROW, "and finds the row");
    CHECK(Sql_ColumnIsText(statement, 0, "seed") && !Sql_ColumnIsText(statement, 0, "see"), "its text");
    CHECK(Sql_ColumnInt64(statement, 1) == -0x123456789A, "its 64-bit value, sign and all");
    CHECK(Sql_ColumnBlob(statement, 2, out, sizeof(out)) == sizeof(key) && out[0] == 0xA0 && out[3] == 0xA3, "its blob");
    CHECK(Sql_Step(statement) == SQL_STEP_DONE, "and no second row");
    Sql_Finalize(statement);
    Sql_Close(db);
}

static void testBlobTooLong(void)
{
    SqlStatement *statement;
    uint8_t out[2] = { 0x55, 0x55 };
    SqlDb *db;

    Sql_Open(":memory:", &db);
    Sql_Prepare(db, "SELECT x'010203'", &statement);
    Sql_Step(statement);
    CHECK(Sql_ColumnBlob(statement, 0, out, sizeof(out)) == 3, "a blob longer than the buffer says how long it is");
    CHECK(out[0] == 0x55 && out[1] == 0x55, "and copies nothing");
    Sql_Finalize(statement);
    Sql_Close(db);
}

static void testErrors(void)
{
    SqlStatement *statement;
    SqlDb *db;

    Sql_Open(":memory:", &db);
    CHECK(Sql_Exec(db, "NOT SQL") != DC_OK, "a malformed statement is refused");
    CHECK(Sql_Prepare(db, "SELECT * FROM missing", &statement) != DC_OK && !statement,
          "a statement on no table does not prepare");
    Sql_Prepare(db, "SELECT ?1", &statement);
    CHECK(Sql_BindInt64(statement, 2, 1) == DC_ERR_INVALID, "a parameter it does not have is refused");
    Sql_Finalize(statement);
    Sql_Exec(db, "CREATE TABLE u (a INTEGER UNIQUE)");
    Sql_Exec(db, "INSERT INTO u VALUES (1)");
    Sql_Prepare(db, "INSERT INTO u VALUES (1)", &statement);
    CHECK(Sql_Step(statement) == SQL_STEP_ERROR, "a broken constraint is an error step");
    Sql_Finalize(statement);
    Sql_Close(db);
    CHECK(Sql_Open("/nonexistent-directory/x.db", &db) != DC_OK && !db, "a file that cannot be made is refused");
}

int main(void)
{
    testInit();
    testRoundTrip();
    testBlobTooLong();
    testErrors();
    return Harness_Finish("sql");
}
