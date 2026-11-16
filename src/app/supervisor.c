/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_log.h"
#include "rt.h"
#include "rt_ids.h"
#include "timer.h"
#include "lifecycle.h"
#include "sup.h"
#include "supervisor.h"

typedef struct Supervisor
{
    struct am_actor actor;
    Sup sup;
    const SupervisorComponent *components;
    SupervisorDone onDone;
    int hasDeadline;
    uint32_t deadlineStep;
} Supervisor;

static Supervisor s_supervisor;

static void supervisorLog(DcLogLevel level, const char *before, const char *name, const char *after)
{
    DcLogLine line;

    if (!DcLog_Enabled(level))
        return;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_APP);
    U_sstream_put_str(&line.ss, before);
    U_sstream_put_str(&line.ss, name);
    U_sstream_put_str(&line.ss, after);
    DcLog_LineEnd(&line);
}

static void supervisorSend(am_msg_id id, const SupervisorComponent *component, uint32_t step)
{
    struct am_message *msg;
    DcStatus status = DC_ERR_NO_SPACE;

    msg = Rt_NewMessage(RT_ACTOR_SUPERVISOR, component->actor, id);

    if (msg)
    {
        Rt_Api()->msg_put_u16(msg, (uint16_t)step);
        status = Rt_Send(msg);
    }

    /* the deadline covers a command that could not be sent */
    if (status != DC_OK)
        supervisorLog(DC_LOG_LEVEL_WARN, "a lifecycle command to ", component->name, " could not be sent");
}

static void supervisorArmDeadline(uint32_t step, uint32_t timeoutMs)
{
    if (s_supervisor.hasDeadline)
        Timer_Stop(RT_ACTOR_SUPERVISOR, s_supervisor.deadlineStep);

    s_supervisor.hasDeadline = Timer_Start(RT_ACTOR_SUPERVISOR, step, timeoutMs) == DC_OK;
    s_supervisor.deadlineStep = step;
}

static void supervisorApply(const SupAction *action, SupState before)
{
    const SupervisorComponent *component;

    switch (action->kind)
    {
    case SUP_ACTION_START:
        component = &s_supervisor.components[action->component];
        supervisorLog(DC_LOG_LEVEL_INFO, "starting ", component->name, "");
        supervisorSend(LIFECYCLE_M_START, component, action->step);
        supervisorArmDeadline(action->step, component->startDeadlineMs);
        break;

    case SUP_ACTION_STOP:
        component = &s_supervisor.components[action->component];
        supervisorLog(DC_LOG_LEVEL_INFO, "stopping ", component->name, "");
        supervisorSend(LIFECYCLE_M_STOP, component, action->step);
        supervisorArmDeadline(action->step, component->stopDeadlineMs);
        break;

    case SUP_ACTION_DONE:
        if (s_supervisor.hasDeadline)
            Timer_Stop(RT_ACTOR_SUPERVISOR, s_supervisor.deadlineStep);

        s_supervisor.hasDeadline = 0;

        if (s_supervisor.sup.hasFailed)
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_APP, "stopped after a failure");
        else
            DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "stopped");

        s_supervisor.onDone(s_supervisor.sup.hasFailed);
        break;

    default:
        if (before != SUP_STATE_RUNNING && s_supervisor.sup.state == SUP_STATE_RUNNING)
            DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "running");
        break;
    }
}

static int supervisorComponentIndex(am_actor_id actor, uint32_t *index)
{
    uint32_t i;

    for (i = 0; i < s_supervisor.sup.count; i++)
    {
        if (s_supervisor.components[i].actor == actor)
        {
            *index = i;
            return 1;
        }
    }

    return 0;
}

/* LIFECYCLE_M_STATE as an event; 0 when it is not a component's or malformed */
static int supervisorStateEvent(struct am_message *msg, SupEvent *event)
{
    const char *name;
    uint8_t state;

    if (!supervisorComponentIndex(msg->src, &event->component))
        return 0;

    event->step = Rt_Api()->msg_get_u16(msg);
    state = Rt_Api()->msg_get_u8(msg);

    if (msg->status != AM_MSG_STATUS_OK)
        return 0;

    name = s_supervisor.components[event->component].name;

    if (state == LIFECYCLE_STARTED)
    {
        supervisorLog(DC_LOG_LEVEL_INFO, "", name, " started");
        event->kind = SUP_EVENT_STARTED;
    }
    else if (state == LIFECYCLE_FAILED)
    {
        supervisorLog(DC_LOG_LEVEL_ERROR, "", name, " failed");
        event->kind = SUP_EVENT_FAILED;
    }
    else if (state == LIFECYCLE_STOPPED)
    {
        supervisorLog(DC_LOG_LEVEL_INFO, "", name, " stopped");
        event->kind = SUP_EVENT_STOPPED;
    }
    else
    {
        return 0;
    }

    return 1;
}

static void supervisorLogDeadline(void)
{
    const SupervisorComponent *component;

    if (s_supervisor.sup.state != SUP_STATE_STARTING && s_supervisor.sup.state != SUP_STATE_STOPPING)
        return;

    component = &s_supervisor.components[s_supervisor.sup.current];

    if (s_supervisor.sup.state == SUP_STATE_STARTING)
        supervisorLog(DC_LOG_LEVEL_ERROR, "", component->name, " did not start in time");
    else
        supervisorLog(DC_LOG_LEVEL_ERROR, "", component->name, " did not stop in time");
}

/* A timer message as an event; 0 when there is nothing to do */
static int supervisorTimerEvent(struct am_message *msg, SupEvent *event)
{
    uint16_t tag;
    uint8_t status;

    event->kind = SUP_EVENT_DEADLINE;

    if (Timer_IsExpired(msg, &event->step))
    {
        if (event->step == s_supervisor.sup.step)
            supervisorLogDeadline();

        return 1;
    }

    if (msg->id != TIMER_M_START_RSP)
        return 0;

    tag = Rt_Api()->msg_get_u16(msg);
    status = Rt_Api()->msg_get_u8(msg);

    if (msg->status != AM_MSG_STATUS_OK || status == AM_RESPONSE_STATUS_OK || tag != (uint16_t)s_supervisor.sup.step)
        return 0;

    /* without a deadline the step could wait forever: it fails now instead */
    DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_APP, "no timer for a lifecycle deadline");
    supervisorLogDeadline();
    event->step = s_supervisor.sup.step;
    return 1;
}

static int supervisorOnMessage(struct am_message *msg)
{
    SupEvent event;
    SupAction action;
    SupState before;
    int isEvent;

    event.component = 0;
    event.step = 0;

    if (msg->id == SUPERVISOR_M_START)
    {
        event.kind = SUP_EVENT_START;
        isEvent = 1;
    }
    else if (msg->id == SUPERVISOR_M_STOP)
    {
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_APP, "stop requested");
        event.kind = SUP_EVENT_STOP;
        isEvent = 1;
    }
    else if (msg->id == LIFECYCLE_M_STATE)
    {
        isEvent = supervisorStateEvent(msg, &event);
    }
    else if (msg->src == RT_ACTOR_TIMER)
    {
        isEvent = supervisorTimerEvent(msg, &event);
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    if (!isEvent)
        return AM_CB_STATUS_OK;

    before = s_supervisor.sup.state;
    action = Sup_Handle(&s_supervisor.sup, &event);
    supervisorApply(&action, before);
    return AM_CB_STATUS_OK;
}

DcStatus Supervisor_Init(const SupervisorComponent *components, uint32_t count, SupervisorDone onDone)
{
    if (count > SUPERVISOR_COMPONENT_MAX || (count != 0 && !components) || !onDone)
        return DC_ERR_INVALID;

    Sup_Init(&s_supervisor.sup, count);
    s_supervisor.components = components;
    s_supervisor.onDone = onDone;
    s_supervisor.hasDeadline = 0;
    AM_INIT_ACTOR(&s_supervisor.actor, RT_ACTOR_SUPERVISOR, supervisorOnMessage);
    return Rt_RegisterActor(&s_supervisor.actor, RT_QUEUE_CORE);
}

static DcStatus supervisorRequest(am_msg_id id)
{
    struct am_message *msg;

    msg = Rt_NewMessage(RT_ACTOR_PROCESS, RT_ACTOR_SUPERVISOR, id);

    if (!msg)
        return DC_ERR_NO_SPACE;

    Rt_Api()->msg_put_u16(msg, 0);
    return Rt_Send(msg);
}

DcStatus Supervisor_RequestStart(void)
{
    return supervisorRequest(SUPERVISOR_M_START);
}

DcStatus Supervisor_RequestStop(void)
{
    return supervisorRequest(SUPERVISOR_M_STOP);
}
