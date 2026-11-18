/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef RT_H
#define RT_H

/* The actor runtime: the actor service (vendor/actor_model) on static memory, and
   the threads that host its message queues (docs/internals/architecture.md §2).

   The service keeps its tables in globals, so there is one runtime per process:
   Rt_Init, then queues, actors and threads, then Rt_Shutdown, which stops the
   service, joins every thread started here and releases all memory at once. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"

/* What AM_Alloc hands out: the queues' rings and the message pool. */
#define RT_MEMORY_BYTES (2 * 1024 * 1024)   /* five queues of 256 messages in all take 1 MiB; main.c checks they fit */
#define RT_THREAD_MAX 8

typedef struct RtStats
{
    uint32_t memoryUsed;
    uint32_t memoryPeak;
    uint32_t memoryRefused;     /* AM_Alloc calls that did not fit */
    uint32_t messagesRefused;   /* Rt_NewMessage calls the service could not serve */
    uint32_t sendsFailed;       /* messages not queued for their destination */
} RtStats;

DcStatus Rt_Init(void);
void Rt_Shutdown(void);
/* 1 between Rt_Init and Rt_Shutdown: a thread started with Rt_StartThread loops while it is. */
int Rt_IsRunning(void);

struct am_message_queue *Rt_CreateQueue(uint16_t queueId, uint32_t capacity);
/* Registers actor and puts it on the queue queueId, which must exist. */
DcStatus Rt_RegisterActor(struct am_actor *actor, uint16_t queueId);

/* A thread named name that serves queue until the runtime shuts down. */
DcStatus Rt_StartQueueThread(const char *name, struct am_message_queue *queue);
/* A thread named name running main(arg); main returns once Rt_IsRunning() is 0. name
   must outlive the thread, as a string literal does. */
DcStatus Rt_StartThread(const char *name, void (*main)(void *), void *arg);

/* A message from src to dst with id, to be filled with the api's msg_put_* and sent
   with Rt_Send. 0 when the service has none to give. */
struct am_message *Rt_NewMessage(am_actor_id src, am_actor_id dst, am_msg_id id);
/* Hands msg to the service, which owns it from then on, sent or not. */
DcStatus Rt_Send(struct am_message *msg);
struct am_api_functions *Rt_Api(void);

void Rt_GetStats(RtStats *stats);

#endif /* RT_H */
