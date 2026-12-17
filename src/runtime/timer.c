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
#include "u_threads.h"
#include "dc_log.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer_table.h"
#include "timer.h"

typedef struct Timer
{
    struct am_actor actor;
    struct am_message_queue *queue;
    TimerTable table;
} Timer;

static Timer s_timer;

static void timerRespond(am_actor_id dst, uint16_t tag, uint8_t status, uint32_t timerId)
{
    struct am_api_functions *am = Rt_Api();
    struct am_message *rsp;

    rsp = Rt_NewMessage(RT_ACTOR_TIMER, dst, TIMER_M_START_RSP);

    if (!rsp)
        return;

    am->msg_put_u16(rsp, tag);
    am->msg_put_u8(rsp, status);
    am->msg_put_u32(rsp, timerId);
    Rt_Send(rsp);
}

static int timerOnStart(struct am_message *msg)
{
    struct am_api_functions *am = Rt_Api();
    uint16_t tag;
    uint32_t timerId;
    uint32_t timeoutMs;
    DcStatus status;

    tag = am->msg_get_u16(msg);
    timerId = am->msg_get_u32(msg);
    timeoutMs = am->msg_get_u32(msg);

    if (msg->status != AM_MSG_STATUS_OK)
        return AM_CB_STATUS_INVALID;

    status = TimerTable_Start(&s_timer.table, msg->src, timerId, Pl_MonotonicMs(), timeoutMs);

    if (status == DC_OK)
    {
        timerRespond(msg->src, tag, AM_RESPONSE_STATUS_OK, timerId);
    }
    else
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_TIMER, "timer table full, a start is refused");
        timerRespond(msg->src, tag, AM_RESPONSE_STATUS_FAIL, timerId);
    }

    return AM_CB_STATUS_OK;
}

static int timerOnStop(struct am_message *msg)
{
    uint32_t timerId;

    timerId = Rt_Api()->msg_get_u32(msg);

    if (msg->status != AM_MSG_STATUS_OK)
        return AM_CB_STATUS_INVALID;

    TimerTable_Stop(&s_timer.table, msg->src, timerId);
    return AM_CB_STATUS_OK;
}

static int timerOnMessage(struct am_message *msg)
{
    if (msg->id == TIMER_M_START)
        return timerOnStart(msg);

    if (msg->id == TIMER_M_STOP)
        return timerOnStop(msg);

    return AM_CB_STATUS_UNSUPPORTED;
}

static void timerSendExpired(uint32_t owner, uint32_t timerId)
{
    struct am_message *msg;

    msg = Rt_NewMessage(RT_ACTOR_TIMER, owner, TIMER_M_EXPIRED);

    if (!msg)
        return;

    Rt_Api()->msg_put_u32(msg, timerId);
    Rt_Send(msg);
}

static void timerMain(void *arg)
{
    uint32_t owner;
    uint32_t timerId;

    (void)arg;

    while (Rt_IsRunning())
    {
        if (AM_Tick(s_timer.queue) == 0)
            break;

        while (TimerTable_TakeExpired(&s_timer.table, Pl_MonotonicMs(), &owner, &timerId))
            timerSendExpired(owner, timerId);

        U_thread_msleep(TIMER_TICK_MS);
    }
}

DcStatus Timer_Init(void)
{
    DcStatus status;

    TimerTable_Init(&s_timer.table);
    s_timer.queue = Rt_CreateQueue(RT_QUEUE_TIMER, TIMER_QUEUE_CAPACITY);

    if (!s_timer.queue)
        return DC_ERR_NO_SPACE;

    AM_INIT_ACTOR(&s_timer.actor, RT_ACTOR_TIMER, timerOnMessage);
    status = Rt_RegisterActor(&s_timer.actor, RT_QUEUE_TIMER);

    if (status != DC_OK)
        return status;

    return Rt_StartThread("timer", timerMain, 0);
}

DcStatus Timer_Start(am_actor_id owner, uint32_t timerId, uint32_t timeoutMs)
{
    struct am_api_functions *am = Rt_Api();
    struct am_message *msg;

    msg = Rt_NewMessage(owner, RT_ACTOR_TIMER, TIMER_M_START);

    if (!msg)
        return DC_ERR_NO_SPACE;

    am->msg_put_u16(msg, (uint16_t)timerId);
    am->msg_put_u32(msg, timerId);
    am->msg_put_u32(msg, timeoutMs);
    return Rt_Send(msg);
}

DcStatus Timer_Stop(am_actor_id owner, uint32_t timerId)
{
    struct am_message *msg;

    msg = Rt_NewMessage(owner, RT_ACTOR_TIMER, TIMER_M_STOP);

    if (!msg)
        return DC_ERR_NO_SPACE;

    Rt_Api()->msg_put_u32(msg, timerId);
    return Rt_Send(msg);
}

int Timer_IsExpired(struct am_message *msg, uint32_t *timerId)
{
    if (msg->src != RT_ACTOR_TIMER || msg->id != TIMER_M_EXPIRED)
        return 0;

    *timerId = Rt_Api()->msg_get_u32(msg);
    return msg->status == AM_MSG_STATUS_OK;
}

int Timer_IsStartRefused(struct am_message *msg, uint32_t *timerId)
{
    uint8_t status;

    if (msg->src != RT_ACTOR_TIMER || msg->id != TIMER_M_START_RSP)
        return 0;

    (void)Rt_Api()->msg_get_u16(msg);
    status = Rt_Api()->msg_get_u8(msg);
    *timerId = Rt_Api()->msg_get_u32(msg);

    if (msg->status != AM_MSG_STATUS_OK)
        return 0;

    return status != AM_RESPONSE_STATUS_OK;
}
