/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The supervisor, the timer and the runtime together, on their real threads, with
   three scripted components on a queue of their own. One scenario per run, named
   by the first argument, since the runtime is one per process. */

#include <string.h>
#include "u_threads.h"
#include "harness.h"
#include "dc_log.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "lifecycle.h"
#include "supervisor.h"

#define TEST_COMPONENTS 3
#define TEST_TRACE_MAX 16
#define TEST_QUEUE RT_QUEUE_TEST_FIRST
#define TEST_START_DEADLINE_MS 200
#define TEST_STOP_DEADLINE_MS 200

typedef enum TestBehaviour
{
    TEST_ANSWER = 0,
    TEST_SILENT_START = 1,     /* never answers a start */
    TEST_FAIL_START = 2
} TestBehaviour;

/* What a component was told, in order: TEST_START(k) or TEST_STOP(k). */
#define TEST_START(k) (2 * (k))
#define TEST_STOP(k) (2 * (k) + 1)

typedef struct Test
{
    struct am_actor actors[TEST_COMPONENTS];
    TestBehaviour behaviour[TEST_COMPONENTS];
    U_Mutex lock;
    U_Semaphore allStarted;
    U_Semaphore done;
    int hasFailed;
    unsigned traceCount;
    unsigned trace[TEST_TRACE_MAX];
} Test;

static Test s_test;

static const SupervisorComponent s_components[TEST_COMPONENTS] = {
    { "first", RT_ACTOR_TEST_FIRST + 0, TEST_START_DEADLINE_MS, TEST_STOP_DEADLINE_MS },
    { "second", RT_ACTOR_TEST_FIRST + 1, TEST_START_DEADLINE_MS, TEST_STOP_DEADLINE_MS },
    { "third", RT_ACTOR_TEST_FIRST + 2, TEST_START_DEADLINE_MS, TEST_STOP_DEADLINE_MS }
};

static void testTrace(unsigned what)
{
    U_thread_mutex_lock(&s_test.lock);

    if (s_test.traceCount < TEST_TRACE_MAX)
    {
        s_test.trace[s_test.traceCount] = what;
        s_test.traceCount++;
    }

    U_thread_mutex_unlock(&s_test.lock);
}

static void testOnStart(unsigned k, am_actor_id self, uint16_t tag)
{
    testTrace(TEST_START(k));

    if (s_test.behaviour[k] == TEST_SILENT_START)
        return;

    if (s_test.behaviour[k] == TEST_FAIL_START)
    {
        Lifecycle_Report(self, tag, LIFECYCLE_FAILED);
        return;
    }

    Lifecycle_Report(self, tag, LIFECYCLE_STARTED);

    if (k == TEST_COMPONENTS - 1)
        U_thread_semaphore_post(&s_test.allStarted);
}

static int testOnMessage(struct am_message *msg)
{
    unsigned k = msg->dst - RT_ACTOR_TEST_FIRST;
    uint16_t tag;

    if (k >= TEST_COMPONENTS || msg->src != RT_ACTOR_SUPERVISOR)
        return AM_CB_STATUS_UNSUPPORTED;

    if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    if (msg->id == LIFECYCLE_M_START)
    {
        testOnStart(k, msg->dst, tag);
    }
    else if (msg->id == LIFECYCLE_M_STOP)
    {
        testTrace(TEST_STOP(k));
        Lifecycle_Report(msg->dst, tag, LIFECYCLE_STOPPED);
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    return AM_CB_STATUS_OK;
}

static void testOnDone(int hasFailed)
{
    s_test.hasFailed = hasFailed;
    U_thread_semaphore_post(&s_test.done);
}

static int testStart(void)
{
    struct am_message_queue *core;
    struct am_message_queue *components;
    unsigned k;

    U_thread_mutex_init(&s_test.lock);
    U_thread_semaphore_init(&s_test.allStarted, 0);
    U_thread_semaphore_init(&s_test.done, 0);
    DcLog_Init(DC_LOG_LEVEL_INFO);
    DcLog_StartWriter();

    if (Rt_Init() != DC_OK)
        return 0;

    core = Rt_CreateQueue(RT_QUEUE_CORE, 32);
    components = Rt_CreateQueue(TEST_QUEUE, 32);

    if (!core || !components || Timer_Init() != DC_OK)
        return 0;

    for (k = 0; k < TEST_COMPONENTS; k++)
    {
        AM_INIT_ACTOR(&s_test.actors[k], RT_ACTOR_TEST_FIRST + k, testOnMessage);

        if (Rt_RegisterActor(&s_test.actors[k], TEST_QUEUE) != DC_OK)
            return 0;
    }

    if (Supervisor_Init(s_components, TEST_COMPONENTS, testOnDone) != DC_OK)
        return 0;

    if (Rt_StartQueueThread("core", core) != DC_OK || Rt_StartQueueThread("components", components) != DC_OK)
        return 0;

    return Supervisor_RequestStart() == DC_OK;
}

static void testFinish(const unsigned *expected, unsigned count, int hasFailed)
{
    RtStats stats;
    unsigned i;
    int isSame;

    U_thread_semaphore_wait(&s_test.done);
    Rt_GetStats(&stats);
    Rt_Shutdown();
    DcLog_Shutdown();

    isSame = s_test.traceCount == count;

    for (i = 0; isSame && i < count; i++)
        isSame = s_test.trace[i] == expected[i];

    CHECK(isSame, "the components were told to start and stop in the expected order");
    CHECK(s_test.hasFailed == hasFailed, "the supervisor reports the expected outcome");
    CHECK(stats.memoryRefused == 0 && stats.messagesRefused == 0, "the runtime had memory for everything");
    CHECK(stats.sendsFailed == 0, "every message reached its queue");
}

/* All start; a stop then takes them down in reverse. */
static void testOrdered(void)
{
    static const unsigned expected[] = {
        TEST_START(0), TEST_START(1), TEST_START(2), TEST_STOP(2), TEST_STOP(1), TEST_STOP(0)
    };

    CHECK(testStart(), "the runtime starts");
    U_thread_semaphore_wait(&s_test.allStarted);
    Supervisor_RequestStop();
    testFinish(expected, sizeof(expected) / sizeof(expected[0]), 0);
}

/* The second never answers its start: after its deadline it and the first are stopped. */
static void testSilent(void)
{
    static const unsigned expected[] = { TEST_START(0), TEST_START(1), TEST_STOP(1), TEST_STOP(0) };

    s_test.behaviour[1] = TEST_SILENT_START;
    CHECK(testStart(), "the runtime starts");
    testFinish(expected, sizeof(expected) / sizeof(expected[0]), 1);
}

/* The second fails to start: only the first is stopped. */
static void testFailed(void)
{
    static const unsigned expected[] = { TEST_START(0), TEST_START(1), TEST_STOP(0) };

    s_test.behaviour[1] = TEST_FAIL_START;
    CHECK(testStart(), "the runtime starts");
    testFinish(expected, sizeof(expected) / sizeof(expected[0]), 1);
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;

    if (strcmp(argv[1], "ordered") == 0)
        testOrdered();
    else if (strcmp(argv[1], "silent") == 0)
        testSilent();
    else if (strcmp(argv[1], "failed") == 0)
        testFailed();
    else
        return 2;

    return Harness_Finish(argv[1]);
}
