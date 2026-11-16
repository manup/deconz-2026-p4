/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/service.h"
#include "u_threads_ex.h"
#include "arena.h"
#include "dc_log.h"
#include "rt.h"

typedef struct RtThread
{
    U_Thread thread;
    const char *name;
    void (*main)(void *);
    void *arg;
} RtThread;

typedef struct Rt
{
    int isRunning;
    U_Mutex lock;               /* the arena, the counters and isRunning */
    Arena memory;
    uint32_t messagesRefused;
    uint32_t sendsFailed;
    uint32_t threadCount;
    RtThread threads[RT_THREAD_MAX];
    struct am_api_functions *api;
} Rt;

ARENA_STORAGE(s_memory, RT_MEMORY_BYTES);
static Rt s_rt;

/* The service's allocator (vendor/actor_model/actor/service.h). It allocates its
   queues at creation and grows its message pool to the most messages in flight at
   once, then recycles them; nothing is returned before AM_Destroy. */
void *AM_Alloc(unsigned long size)
{
    void *p;

    if (size > RT_MEMORY_BYTES)
        return 0;

    U_thread_mutex_lock(&s_rt.lock);
    p = Arena_Alloc(&s_rt.memory, (uint32_t)size, ARENA_ALIGN_MAX);
    U_thread_mutex_unlock(&s_rt.lock);
    return p;
}

/* The arena is released at once by Rt_Shutdown. */
void AM_Free(void *p)
{
    (void)p;
}

static void rtCount(uint32_t *counter)
{
    U_thread_mutex_lock(&s_rt.lock);
    (*counter)++;
    U_thread_mutex_unlock(&s_rt.lock);
}

static void rtThreadMain(void *arg)
{
    RtThread *t = (RtThread *)arg;

    U_thread_set_name_self(t->name);
    t->main(t->arg);
}

static void rtServeQueue(void *arg)
{
    struct am_message_queue *queue = (struct am_message_queue *)arg;

    for (;;)
    {
        AM_WaitMessageQueue(queue);

        if (AM_Tick(queue) == 0)
            break;
    }
}

DcStatus Rt_Init(void)
{
    if (s_rt.isRunning)
        return DC_ERR_STATE;

    if (U_thread_mutex_init(&s_rt.lock) != 1)
        return DC_ERR_IO;

    Arena_Init(&s_rt.memory, s_memory, RT_MEMORY_BYTES);
    s_rt.messagesRefused = 0;
    s_rt.sendsFailed = 0;
    s_rt.threadCount = 0;
    AM_Init();
    s_rt.api = AM_ApiFunctions();
    s_rt.isRunning = 1;
    return DC_OK;
}

void Rt_Shutdown(void)
{
    uint32_t i;

    if (!Rt_IsRunning())
        return;

    U_thread_mutex_lock(&s_rt.lock);
    s_rt.isRunning = 0;
    U_thread_mutex_unlock(&s_rt.lock);

    /* wakes every queue's thread, whose AM_Tick then returns 0 */
    AM_Shutdown();

    for (i = 0; i < s_rt.threadCount; i++)
        U_thread_join(&s_rt.threads[i].thread);

    s_rt.threadCount = 0;
    AM_Destroy();
    Arena_Reset(&s_rt.memory);
    U_thread_mutex_destroy(&s_rt.lock);
}

int Rt_IsRunning(void)
{
    int isRunning;

    U_thread_mutex_lock(&s_rt.lock);
    isRunning = s_rt.isRunning;
    U_thread_mutex_unlock(&s_rt.lock);
    return isRunning;
}

struct am_message_queue *Rt_CreateQueue(uint16_t queueId, uint32_t capacity)
{
    struct am_message_queue *queue;

    queue = AM_CreateMessageQueue(queueId, capacity);

    if (!queue)
        DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_RT, "a message queue does not fit the runtime's memory");

    return queue;
}

DcStatus Rt_RegisterActor(struct am_actor *actor, uint16_t queueId)
{
    if (s_rt.api->register_actor(actor) != 1)
        return DC_ERR_NO_SPACE;

    if (s_rt.api->use_message_queue(actor, queueId) != 1)
        return DC_ERR_NOT_FOUND;

    return DC_OK;
}

DcStatus Rt_StartThread(const char *name, void (*main)(void *), void *arg)
{
    RtThread *t;

    if (s_rt.threadCount == RT_THREAD_MAX)
        return DC_ERR_NO_SPACE;

    t = &s_rt.threads[s_rt.threadCount];
    t->name = name;
    t->main = main;
    t->arg = arg;

    if (U_thread_create(&t->thread, rtThreadMain, t) != 1)
        return DC_ERR_IO;

    s_rt.threadCount++;
    return DC_OK;
}

DcStatus Rt_StartQueueThread(const char *name, struct am_message_queue *queue)
{
    return Rt_StartThread(name, rtServeQueue, queue);
}

struct am_message *Rt_NewMessage(am_actor_id src, am_actor_id dst, am_msg_id id)
{
    struct am_message *msg;

    msg = s_rt.api->msg_alloc();

    if (!msg)
    {
        rtCount(&s_rt.messagesRefused);
        return 0;
    }

    msg->src = src;
    msg->dst = dst;
    msg->id = id;
    return msg;
}

DcStatus Rt_Send(struct am_message *msg)
{
    if (s_rt.api->send_message(msg) == 1)
        return DC_OK;

    rtCount(&s_rt.sendsFailed);
    return DC_ERR_NO_SPACE;
}

struct am_api_functions *Rt_Api(void)
{
    return s_rt.api;
}

void Rt_GetStats(RtStats *stats)
{
    U_thread_mutex_lock(&s_rt.lock);
    stats->memoryUsed = s_rt.memory.used;
    stats->memoryPeak = s_rt.memory.peak;
    stats->memoryRefused = s_rt.memory.refused;
    stats->messagesRefused = s_rt.messagesRefused;
    stats->sendsFailed = s_rt.sendsFailed;
    U_thread_mutex_unlock(&s_rt.lock);
}
