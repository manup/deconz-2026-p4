/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The store actor on its thread, as the supervisor's first component, with a
   requester as its second: a job before the store is open is refused; jobs sent
   together each get their own answer, and a failing one takes back only its own
   writes; what was answered DC_OK is in the file after the stop. The database is
   the file the first argument names, made anew. */

#include "u_threads.h"
#include "harness.h"
#include "pl.h"
#include "dc_log.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "lifecycle.h"
#include "supervisor.h"
#include "store.h"

#define TEST_REQUESTER RT_ACTOR_TEST_FIRST
#define TEST_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_JOBS 4
#define TEST_TAG_EARLY 100

typedef struct TestInsert
{
    int64_t value;
    int isFailing;              /* inserts, then reports a failure */
} TestInsert;

typedef struct Test
{
    struct am_actor requester;
    U_Semaphore allAnswered;
    U_Semaphore done;
    int hasFailed;
    uint16_t startTag;
    StoreJob early;
    StoreJob jobs[TEST_JOBS];
    TestInsert inserts[TEST_JOBS];
    DcStatus earlyStatus;
    DcStatus statuses[TEST_JOBS];
    uint32_t answered;
} Test;

static Test s_test;

static const SupervisorComponent s_components[2] = {
    { "store", RT_ACTOR_STORE, 2000, 2000 },
    { "requester", TEST_REQUESTER, 2000, 2000 }
};

static DcStatus testCreate(SqlDb *db, void *context)
{
    (void)context;
    return Sql_Exec(db, "CREATE TABLE IF NOT EXISTS kv (v INTEGER)");
}

static DcStatus testInsert(SqlDb *db, void *context)
{
    const TestInsert *insert = (const TestInsert *)context;
    SqlStatement *statement;
    SqlStep step;

    if (Sql_Prepare(db, "INSERT INTO kv (v) VALUES (?1)", &statement) != DC_OK)
        return DC_ERR_IO;

    Sql_BindInt64(statement, 1, insert->value);
    step = Sql_Step(statement);
    Sql_Finalize(statement);

    if (step != SQL_STEP_DONE)
        return DC_ERR_IO;

    if (insert->isFailing)
        return DC_ERR_INVALID;

    return DC_OK;
}

/* Told to start, the store is open: every job goes at once, and the start is
   reported once all are answered. */
static void testSubmitAll(void)
{
    uint32_t i;

    s_test.jobs[0].run = testCreate;
    s_test.jobs[0].context = 0;

    for (i = 1; i < TEST_JOBS; i++)
    {
        s_test.inserts[i].value = (int64_t)i;
        s_test.inserts[i].isFailing = i == 2;
        s_test.jobs[i].run = testInsert;
        s_test.jobs[i].context = &s_test.inserts[i];
    }

    for (i = 0; i < TEST_JOBS; i++)
        Store_Submit(TEST_REQUESTER, (uint16_t)i, &s_test.jobs[i]);
}

static void testOnDone(uint16_t tag, DcStatus status)
{
    if (tag == TEST_TAG_EARLY)
    {
        s_test.earlyStatus = status;
        return;
    }

    if (tag < TEST_JOBS)
        s_test.statuses[tag] = status;

    s_test.answered++;

    if (s_test.answered == TEST_JOBS)
    {
        Lifecycle_Report(TEST_REQUESTER, s_test.startTag, LIFECYCLE_STARTED);
        U_thread_semaphore_post(&s_test.allAnswered);
    }
}

static int testOnMessage(struct am_message *msg)
{
    DcStatus status;
    uint16_t tag;

    if (Store_IsJobDone(msg, &tag, &status))
    {
        testOnDone(tag, status);
        return AM_CB_STATUS_OK;
    }

    if (msg->src != RT_ACTOR_SUPERVISOR || Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_UNSUPPORTED;

    if (msg->id == LIFECYCLE_M_START)
    {
        s_test.startTag = tag;
        testSubmitAll();
    }
    else
    {
        Lifecycle_Report(TEST_REQUESTER, tag, LIFECYCLE_STOPPED);
    }

    return AM_CB_STATUS_OK;
}

static void testOnSupervisorDone(int hasFailed)
{
    s_test.hasFailed = hasFailed;
    U_thread_semaphore_post(&s_test.done);
}

static int testStart(const char *path)
{
    struct am_message_queue *core;
    struct am_message_queue *queue;

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    queue = Rt_CreateQueue(TEST_QUEUE, 32);

    if (!core || !queue || Timer_Init() != DC_OK || Store_Init(path) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.requester, TEST_REQUESTER, testOnMessage);

    if (Rt_RegisterActor(&s_test.requester, TEST_QUEUE) != DC_OK)
        return 0;

    if (Supervisor_Init(s_components, 2, testOnSupervisorDone) != DC_OK)
        return 0;

    return Rt_StartQueueThread("core", core) == DC_OK && Rt_StartQueueThread("requester", queue) == DC_OK;
}

/* What the file holds after the stop, read with a connection of the suite's own. */
static void testCheckFile(const char *path)
{
    SqlStatement *statement;
    SqlDb *db;
    int64_t sum = 0;
    uint32_t rows = 0;

    CHECK(Sql_Open(path, &db) == DC_OK, "the file opens again after the stop");
    Sql_Prepare(db, "SELECT v FROM kv ORDER BY v", &statement);

    while (Sql_Step(statement) == SQL_STEP_ROW)
    {
        sum += Sql_ColumnInt64(statement, 0);
        rows++;
    }

    Sql_Finalize(statement);
    Sql_Close(db);
    CHECK(rows == 2 && sum == 1 + 3, "it holds what the answered jobs wrote, and nothing of the failed one");
}

int main(int argc, char **argv)
{
    StoreStats stats;

    if (argc != 2)
        return 2;

    (void)Pl_FileRemove(argv[1]);
    U_thread_semaphore_init(&s_test.allAnswered, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();
    s_test.earlyStatus = DC_OK;

    CHECK(testStart(argv[1]), "the runtime, the store and the requester start");
    s_test.early.run = testCreate;
    Store_Submit(TEST_REQUESTER, TEST_TAG_EARLY, &s_test.early);
    Supervisor_RequestStart();

    U_thread_semaphore_wait(&s_test.allAnswered);
    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_Shutdown();
    Store_GetStats(&stats);
    DcLog_Shutdown();

    CHECK(s_test.earlyStatus == DC_ERR_STATE, "a job before the store is open is refused");
    CHECK(s_test.statuses[0] == DC_OK && s_test.statuses[1] == DC_OK && s_test.statuses[3] == DC_OK,
          "the jobs that succeed are answered DC_OK");
    CHECK(s_test.statuses[2] == DC_ERR_INVALID, "the failing one gets its own failure");
    CHECK(!s_test.hasFailed, "the supervisor ends without a failure");
    CHECK(stats.jobsRun == TEST_JOBS && stats.jobsFailed == 2 && stats.commitsFailed == 0,
          "the store counts every job, the early and the failing one as failed");
    testCheckFile(argv[1]);
    return Harness_Finish("store");
}
