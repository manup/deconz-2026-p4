/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The store and network 0 as the supervisor's components, on their threads, across
   runs of the process on one database file (the second argument):

     first    no network is kept: one is formed, written once it is up and again
              before the stop
     second   the kept network comes back, the same PAN and extended PAN, and its
              outgoing frame counter is kept moved forward by the start's jump and
              the stack's bank
     spent    a kept network whose frame counter has no room left for the start's
              jump and the stack's bank fails the start, and nothing is written
              over it
     damaged  a kept network that cannot be read fails the start, and nothing is
              formed over it

   Only fields that are not keys are read back. */

#include <stdio.h>
#include <string.h>
#include "u_threads.h"
#include "harness.h"
#include "pl.h"
#include "dc_log.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "supervisor.h"
#include "store.h"
#include "zigbee_actor.h"
#include "zigbee_msg.h"
#include "zigbee_save.h"
#include "sim.h"

#define TEST_CLIENT RT_ACTOR_TEST_FIRST
#define TEST_CLIENT_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_DAMAGED_PAN 70000

typedef struct TestKept
{
    int isKept;
    int64_t panId;
    int64_t extendedPanId;
    int64_t counter;            /* the network key's outgoing frame counter */
} TestKept;

typedef struct Test
{
    struct am_actor client;
    SimNode radio;
    U_Semaphore upOrDone;
    U_Semaphore done;
    int hasFailed;
    int isUp;
    ZigbeeInfo up;
} Test;

static Test s_test;

static const SupervisorComponent s_components[2] = {
    { "store", RT_ACTOR_STORE, 2000, 2000 },
    { "network 0", RT_ACTOR_ZIGBEE0, 3000, 3000 }
};

static int64_t testScalar(SqlDb *db, const char *sql)
{
    SqlStatement *statement;
    int64_t value = -1;

    if (Sql_Prepare(db, sql, &statement) != DC_OK)
        return -1;

    if (Sql_Step(statement) == SQL_STEP_ROW)
        value = Sql_ColumnInt64(statement, 0);

    Sql_Finalize(statement);
    return value;
}

/* What the file keeps of network 0, read with the suite's own connection. */
static TestKept testReadKept(const char *path)
{
    TestKept kept;
    SqlDb *db;

    memset(&kept, 0, sizeof(kept));
    Sql_Init();

    if (Sql_Open(path, &db) != DC_OK)
        return kept;

    kept.panId = testScalar(db, "SELECT value FROM net_network WHERE net = 0 AND name = 'pan'");
    kept.extendedPanId = testScalar(db, "SELECT value FROM net_network WHERE net = 0 AND name = 'ext_pan'");
    kept.counter = testScalar(db, "SELECT counter FROM net_key WHERE net = 0 ORDER BY idx LIMIT 1");
    kept.isKept = kept.panId >= 0;
    Sql_Close(db);
    return kept;
}

static int testOnMessage(struct am_message *msg)
{
    ZigbeeInfo info;

    if (msg->src != RT_ACTOR_ZIGBEE0 || msg->id != ZIGBEE_M_STATE)
        return AM_CB_STATUS_OK;

    if (ZigbeeMsg_GetState(msg, &info) == DC_OK && info.state == ZIGBEE_STATE_UP)
    {
        s_test.up = info;
        s_test.isUp = 1;
        U_thread_semaphore_post(&s_test.upOrDone);
    }

    return AM_CB_STATUS_OK;
}

static void testOnDone(int hasFailed)
{
    s_test.hasFailed = hasFailed;
    U_thread_semaphore_post(&s_test.upOrDone);
    U_thread_semaphore_post(&s_test.done);
}

/* 1 when the suite's own connection ran sql on the file. */
static int testExec(const char *path, const char *sql)
{
    SqlDb *db;
    DcStatus status;

    Sql_Init();

    if (Sql_Open(path, &db) != DC_OK)
        return 0;

    status = Sql_Exec(db, sql);
    Sql_Close(db);
    return status == DC_OK;
}

/* One run of the process: up, or failed, then stopped. */
static int testRun(const char *path)
{
    ZigbeeActorConfig config;
    struct am_message_queue *core;
    struct am_message_queue *client;

    memset(&config, 0, sizeof(config));
    Sim_InitNode(&s_test.radio, 0x00212EFFFF445566u);
    config.client = TEST_CLIENT;
    config.hasStore = 1;
    config.net.radio = LoopbackRadio_Seam(&s_test.radio.radio);
    config.net.channel = 25;
    config.net.entropy = ZigbeeActor_Entropy;

    U_thread_semaphore_init(&s_test.upOrDone, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    client = Rt_CreateQueue(TEST_CLIENT_QUEUE, 32);

    if (!core || !client || Timer_Init() != DC_OK || Store_Init(path) != DC_OK || ZigbeeActor_Init(&config) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.client, TEST_CLIENT, testOnMessage);
    Rt_RegisterActor(&s_test.client, TEST_CLIENT_QUEUE);

    if (Supervisor_Init(s_components, 2, testOnDone) != DC_OK || Rt_StartQueueThread("core", core) != DC_OK ||
        Rt_StartQueueThread("client", client) != DC_OK)
        return 0;

    Supervisor_RequestStart();
    U_thread_semaphore_wait(&s_test.upOrDone);
    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_Shutdown();
    DcLog_Shutdown();
    return 1;
}

static void testFirst(const char *path)
{
    TestKept kept;

    (void)Pl_FileRemove(path);
    CHECK(!testReadKept(path).isKept, "the file starts empty");
    CHECK(testRun(path), "the process runs");
    CHECK(s_test.isUp && !s_test.hasFailed, "a new network is formed and comes up");
    kept = testReadKept(path);
    CHECK(kept.isKept && kept.panId == s_test.up.panId && (uint64_t)kept.extendedPanId == s_test.up.extendedPanId,
          "and is kept, its PAN and extended PAN as it came up");
    CHECK(kept.counter >= 0 && kept.counter < ZIGBEE_START_COUNTER_JUMP, "its frame counter from nothing, not jumped");
}

static void testSecond(const char *path)
{
    TestKept before;
    TestKept after;

    before = testReadKept(path);
    CHECK(before.isKept, "the first run left a network");
    CHECK(testRun(path), "the process runs");
    CHECK(s_test.isUp && !s_test.hasFailed, "the kept network comes up");
    CHECK(s_test.up.panId == before.panId && s_test.up.extendedPanId == (uint64_t)before.extendedPanId,
          "as the same network, not a new one");
    after = testReadKept(path);
    CHECK(after.counter >= (int64_t)ZigbeeSave_RestartPoint((uint32_t)before.counter),
          "it ran from at least the jump and the bank past what was saved, and was saved again from there");
    CHECK(after.counter < before.counter + 2 * ZIGBEE_START_COUNTER_JUMP, "moved on by one jump, not more");
}

static void testSpent(const char *path)
{
    const uint32_t spent = SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK - ZIGBEE_START_COUNTER_JUMP + 1;
    char sql[96];
    TestKept before;
    TestKept kept;

    before = testReadKept(path);
    snprintf(sql, sizeof(sql), "UPDATE net_key SET counter = %u WHERE net = 0", (unsigned)spent);
    CHECK(before.isKept && testExec(path, sql), "the kept network's counter set one past the last with room for the jump");
    CHECK(testRun(path), "the process runs");
    CHECK(!s_test.isUp && s_test.hasFailed, "a kept network whose counter cannot move on by the jump fails the start");
    kept = testReadKept(path);
    CHECK(kept.counter == spent && kept.panId == before.panId, "and nothing is formed or written over it");
}

static void testDamaged(const char *path)
{
    SqlDb *db;
    TestKept kept;

    Sql_Init();
    Sql_Open(path, &db);
    Sql_Exec(db, "UPDATE net_network SET value = 70000 WHERE net = 0 AND name = 'pan'");
    Sql_Close(db);

    CHECK(testRun(path), "the process runs");
    CHECK(!s_test.isUp && s_test.hasFailed, "a kept network that cannot be read fails the start");
    kept = testReadKept(path);
    CHECK(kept.panId == TEST_DAMAGED_PAN, "and nothing is formed or written over it");
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;

    if (strcmp(argv[1], "first") == 0)
        testFirst(argv[2]);
    else if (strcmp(argv[1], "second") == 0)
        testSecond(argv[2]);
    else if (strcmp(argv[1], "spent") == 0)
        testSpent(argv[2]);
    else if (strcmp(argv[1], "damaged") == 0)
        testDamaged(argv[2]);
    else
        return 2;

    return Harness_Finish(argv[1]);
}
