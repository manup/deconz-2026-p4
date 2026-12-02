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
     held     while every save of network 0 fails (a trigger of the suite's
              refuses it, and a read is not refused), the kept network comes
              back: a request is held, unsent, and goes out once the trigger is
              dropped and a save is written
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
#include "dc_log.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "supervisor.h"
#include "store.h"
#include "stats.h"
#include "net_actor.h"
#include "net_msg.h"
#include "net_save.h"
#include "sim.h"

#define TEST_CLIENT RT_ACTOR_TEST_FIRST
#define TEST_CLIENT_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_DAMAGED_PAN 70000
#define TEST_ASK_TIMER 1
#define TEST_ASK_MS 50              /* how often the held scenario asks network 0 for its counters */
#define TEST_ASKS_MAX 100           /* asks the held scenario waits through, 5 s, before it fails a check instead */
#define TEST_TAG_HELD 7
/* refuses the first statement of a save, leaving the reads of a load alone */
#define TEST_REFUSE_SAVES "CREATE TRIGGER test_refuse_saves BEFORE DELETE ON net_network BEGIN SELECT RAISE(ABORT, 'refused'); END"

/* What the held scenario waits for, in its order. */
typedef enum TestPhase
{
    TEST_PHASE_IDLE = 0,
    TEST_PHASE_SAVE_FAILED = 1,     /* asking until a save failed, then sending */
    TEST_PHASE_HELD = 2,            /* asking until the request is held */
    TEST_PHASE_RELEASED = 3         /* saves taken again: waiting for the confirm */
} TestPhase;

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
    U_Semaphore held;
    U_Semaphore confirmed;
    int hasFailed;
    int isUp;
    NetInfo up;
    TestPhase phase;
    int isConfirmedWhenHeld;
    int isTakenAgain;
    int isSent;
    uint32_t asks;
    uint64_t holdsWhenHeld;
    NetDataConfirm confirm;
    uint32_t confirms;
} Test;

static Test s_test;

static const SupervisorComponent s_components[2] = {
    { "store", RT_ACTOR_STORE, 2000, 2000 },
    { "network 0", RT_ACTOR_NET0, 3000, 3000 }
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

static uint64_t testCounter(const StatsReport *report, const char *name)
{
    uint32_t i;

    for (i = 0; i < report->counterCount; i++)
    {
        if (strcmp(report->counters[i].name, name) == 0)
            return report->counters[i].value;
    }

    return 0;
}

/* A broadcast, which the network key secures. */
static void testSendRequest(void)
{
    struct am_message *msg;
    NetDataRequest request;

    memset(&request, 0, sizeof(request));
    request.tag = TEST_TAG_HELD;
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = 0xFFFC;
    request.dstEndpoint = 0xFF;
    request.srcEndpoint = 0x01;
    request.profileId = 0x0104;
    request.clusterId = 0x0006;
    request.asduLength = 3;
    request.asdu[0] = 0x01;
    request.asdu[1] = 0x20;
    request.asdu[2] = 0x02;
    msg = Rt_NewMessage(TEST_CLIENT, RT_ACTOR_NET0, NET_M_DATA_REQUEST);

    if (msg)
    {
        NetMsg_PutDataRequest(msg, &request);
        Rt_Send(msg);
    }
}

/* Network 0's counters: a request sent once a save failed, the main thread told once
   the hold is told, or once the asks ran out, which the checks then find. */
static void testOnReport(struct am_message *msg)
{
    StatsReport report;
    uint16_t tag;

    if (Stats_GetReport(msg, &tag, &report) != DC_OK)
        return;

    s_test.asks++;

    if (s_test.phase == TEST_PHASE_SAVE_FAILED && testCounter(&report, "savesFailed") > 0)
    {
        s_test.phase = TEST_PHASE_HELD;
        s_test.isSent = 1;
        testSendRequest();
    }
    else if (s_test.phase == TEST_PHASE_HELD && testCounter(&report, "holding") == 1 &&
             testCounter(&report, "holds") > 0)
    {
        s_test.phase = TEST_PHASE_RELEASED;
        s_test.isConfirmedWhenHeld = s_test.confirms > 0;
        s_test.holdsWhenHeld = testCounter(&report, "holds");
        U_thread_semaphore_post(&s_test.held);
        return;
    }

    if (s_test.asks == TEST_ASKS_MAX)
    {
        U_thread_semaphore_post(&s_test.held);
        return;
    }

    (void)Timer_Start(TEST_CLIENT, TEST_ASK_TIMER, TEST_ASK_MS);
}

static int testOnMessage(struct am_message *msg)
{
    NetInfo info;
    uint32_t timerId;

    if (Timer_IsExpired(msg, &timerId))
    {
        (void)Stats_Ask(TEST_CLIENT, RT_ACTOR_NET0, 1);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_NET0 && msg->id == STATS_M_REPORT)
    {
        testOnReport(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_NET0 && msg->id == NET_M_DATA_CONFIRM)
    {
        if (NetMsg_GetDataConfirm(msg, &s_test.confirm) == DC_OK)
            s_test.confirms++;

        U_thread_semaphore_post(&s_test.confirmed);
        return AM_CB_STATUS_OK;
    }

    if (msg->src != RT_ACTOR_NET0 || msg->id != NET_M_STATE)
        return AM_CB_STATUS_OK;

    if (NetMsg_GetState(msg, &info) == DC_OK && info.state == NET_STATE_UP)
    {
        s_test.up = info;
        s_test.isUp = 1;

        if (s_test.phase == TEST_PHASE_SAVE_FAILED)
            (void)Timer_Start(TEST_CLIENT, TEST_ASK_TIMER, TEST_ASK_MS);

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

/* The request held: saves are taken again, and its confirm is waited for. */
static void testTakeSaves(const char *path)
{
    U_thread_semaphore_wait(&s_test.held);
    s_test.isTakenAgain = testExec(path, "DROP TRIGGER test_refuse_saves");

    /* sent, it is confirmed: sent on, or as held at its held deadline */
    if (s_test.isSent)
        U_thread_semaphore_wait(&s_test.confirmed);
}

/* One run of the process: up, or failed, then stopped; with isHeld, the held
   scenario's request between up and the stop. */
static int testRun(const char *path, int isHeld)
{
    NetActorConfig config;
    struct am_message_queue *core;
    struct am_message_queue *client;

    memset(&config, 0, sizeof(config));
    Sim_InitNode(&s_test.radio, 0x00212EFFFF445566u);
    config.client = TEST_CLIENT;
    config.hasStore = 1;
    config.net.radio = LoopbackRadio_Seam(&s_test.radio.radio);
    config.net.channel = 25;
    config.net.entropy = NetActor_Entropy;
    config.net.endpointCount = 1;
    config.net.endpoints[0].endpoint = 0x01;
    config.net.endpoints[0].profileId = 0x0104;
    config.net.endpoints[0].deviceId = 0x0005;

    U_thread_semaphore_init(&s_test.upOrDone, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    U_thread_semaphore_init(&s_test.held, 0);
    U_thread_semaphore_init(&s_test.confirmed, 0);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    client = Rt_CreateQueue(TEST_CLIENT_QUEUE, 32);

    if (!core || !client || Timer_Init() != DC_OK || Store_Init(path) != DC_OK || NetActor_Init(&config) != DC_OK)
        return 0;

    AM_INIT_ACTOR(&s_test.client, TEST_CLIENT, testOnMessage);
    Rt_RegisterActor(&s_test.client, TEST_CLIENT_QUEUE);

    if (Supervisor_Init(s_components, 2, testOnDone) != DC_OK || Rt_StartQueueThread("core", core) != DC_OK ||
        Rt_StartQueueThread("client", client) != DC_OK)
        return 0;

    if (isHeld)
        s_test.phase = TEST_PHASE_SAVE_FAILED;

    Supervisor_RequestStart();
    U_thread_semaphore_wait(&s_test.upOrDone);

    if (isHeld && s_test.isUp)
        testTakeSaves(path);

    Supervisor_RequestStop();
    U_thread_semaphore_wait(&s_test.done);
    Rt_Shutdown();
    DcLog_Shutdown();
    return 1;
}

static void testFirst(const char *path)
{
    TestKept kept;

    remove(path);
    CHECK(!testReadKept(path).isKept, "the file starts empty");
    CHECK(testRun(path, 0), "the process runs");
    CHECK(s_test.isUp && !s_test.hasFailed, "a new network is formed and comes up");
    kept = testReadKept(path);
    CHECK(kept.isKept && kept.panId == s_test.up.panId && (uint64_t)kept.extendedPanId == s_test.up.extendedPanId,
          "and is kept, its PAN and extended PAN as it came up");
    CHECK(kept.counter >= 0 && kept.counter < NET_START_COUNTER_JUMP, "its frame counter from nothing, not jumped");
}

static void testSecond(const char *path)
{
    TestKept before;
    TestKept after;

    before = testReadKept(path);
    CHECK(before.isKept, "the first run left a network");
    CHECK(testRun(path, 0), "the process runs");
    CHECK(s_test.isUp && !s_test.hasFailed, "the kept network comes up");
    CHECK(s_test.up.panId == before.panId && s_test.up.extendedPanId == (uint64_t)before.extendedPanId,
          "as the same network, not a new one");
    after = testReadKept(path);
    CHECK(after.counter >= (int64_t)NetSave_RestartPoint((uint32_t)before.counter),
          "it ran from at least the jump and the bank past what was saved, and was saved again from there");
    CHECK(after.counter < before.counter + 2 * NET_START_COUNTER_JUMP, "moved on by one jump, not more");
}

static void testHeld(const char *path)
{
    TestKept before;
    TestKept after;

    before = testReadKept(path);
    CHECK(before.isKept, "the earlier runs left a network");
    CHECK(testExec(path, TEST_REFUSE_SAVES), "every save of it is refused from now");
    CHECK(testRun(path, 1), "the process runs");
    CHECK(s_test.isUp && !s_test.hasFailed, "the kept network comes up: it can be read");
    CHECK(s_test.phase == TEST_PHASE_RELEASED && !s_test.isConfirmedWhenHeld,
          "once a save failed, a request is held and not confirmed: what was loaded lies the jump and a bank behind");
    CHECK(s_test.holdsWhenHeld == 1, "the hold is told and counted once");
    CHECK(s_test.isTakenAgain, "saves are taken again");
    CHECK(s_test.confirms == 1 && s_test.confirm.tag == TEST_TAG_HELD && s_test.confirm.status == NET_CONFIRM_SUCCESS,
          "a save is written and the request goes out, confirmed once");
    after = testReadKept(path);
    CHECK(after.counter >= (int64_t)NetSave_RestartPoint((uint32_t)before.counter),
          "and the counter kept is the one the run went on from, the jump and the bank past what was loaded");
}

static void testSpent(const char *path)
{
    const uint32_t spent = SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK - NET_START_COUNTER_JUMP + 1;
    char sql[96];
    TestKept before;
    TestKept kept;

    before = testReadKept(path);
    snprintf(sql, sizeof(sql), "UPDATE net_key SET counter = %u WHERE net = 0", (unsigned)spent);
    CHECK(before.isKept && testExec(path, sql), "the kept network's counter set one past the last with room for the jump");
    CHECK(testRun(path, 0), "the process runs");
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

    CHECK(testRun(path, 0), "the process runs");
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
    else if (strcmp(argv[1], "held") == 0)
        testHeld(argv[2]);
    else if (strcmp(argv[1], "spent") == 0)
        testSpent(argv[2]);
    else if (strcmp(argv[1], "damaged") == 0)
        testDamaged(argv[2]);
    else
        return 2;

    return Harness_Finish(argv[1]);
}
