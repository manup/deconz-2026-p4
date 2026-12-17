/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "interview.h"
#include "dc_mem.h"

static int interviewIsRunning(const Interview *interview)
{
    return interview->state != INTERVIEW_IDLE && interview->state != INTERVIEW_DONE &&
           interview->state != INTERVIEW_FAILED;
}

static InterviewRequest interviewRequestOf(InterviewState state)
{
    switch (state)
    {
    case INTERVIEW_ACTIVE_EP:
        return INTERVIEW_REQ_ACTIVE_EP;

    case INTERVIEW_SIMPLE_DESC:
        return INTERVIEW_REQ_SIMPLE_DESC;

    case INTERVIEW_BASIC:
        return INTERVIEW_REQ_BASIC;

    case INTERVIEW_READ:
        return INTERVIEW_REQ_READ;

    default:
        return INTERVIEW_REQ_NODE_DESC;
    }
}

/* The current state's request again under a new step; isAttempt 0 when the last one never left. */
static void interviewSend(Interview *interview, uint32_t nowMs, int isAttempt, InterviewAction *action)
{
    interview->step++;
    interview->isConfirmed = 0;
    interview->isAnswered = 0;
    interview->isWaitingToSend = 0;
    interview->deadlineMs = nowMs + INTERVIEW_CONFIRM_WITHIN_MS;

    if (isAttempt)
        interview->attempts++;

    action->type = INTERVIEW_ACT_SEND;
    action->request = interviewRequestOf(interview->state);
    action->endpointIndex = interview->endpointIndex;
    action->readIndex = interview->readIndex;
    action->step = interview->step;
    action->deadlineMs = interview->deadlineMs;
}

static void interviewEnter(Interview *interview, InterviewState state, uint32_t nowMs, InterviewAction *action)
{
    interview->state = state;
    interview->attempts = 0;

    if (state == INTERVIEW_DONE)
    {
        action->type = INTERVIEW_ACT_DONE;
        return;
    }

    interviewSend(interview, nowMs, 1, action);
}

static void interviewFailedAttempt(Interview *interview, uint32_t nowMs, InterviewAction *action)
{
    if (interview->attempts >= INTERVIEW_ATTEMPTS)
    {
        interview->state = INTERVIEW_FAILED;
        action->type = INTERVIEW_ACT_FAILED;
        return;
    }

    interviewSend(interview, nowMs, 1, action);
}

static void interviewWait(Interview *interview, uint32_t deadlineMs, InterviewAction *action)
{
    interview->deadlineMs = deadlineMs;
    action->type = INTERVIEW_ACT_WAIT;
    action->step = interview->step;
    action->deadlineMs = deadlineMs;
}

/* A successful answer moves to the next state. */
static void interviewAnswered(Interview *interview, const InterviewEvent *event, InterviewAction *action)
{
    interview->isAnswered = 1;

    switch (interview->state)
    {
    case INTERVIEW_NODE_DESC:
        interviewEnter(interview, INTERVIEW_ACTIVE_EP, event->nowMs, action);
        break;

    case INTERVIEW_ACTIVE_EP:
        interview->endpointCount = event->endpointCount;
        interview->endpointIndex = 0;

        if (interview->endpointCount == 0)
            interviewEnter(interview, INTERVIEW_DONE, event->nowMs, action);
        else
            interviewEnter(interview, INTERVIEW_SIMPLE_DESC, event->nowMs, action);

        break;

    case INTERVIEW_SIMPLE_DESC:
        if (event->servesBasic)
            interview->hasBasic = 1;

        interview->endpointIndex++;

        if (interview->endpointIndex < interview->endpointCount)
            interviewEnter(interview, INTERVIEW_SIMPLE_DESC, event->nowMs, action);
        else if (interview->hasBasic)
            interviewEnter(interview, INTERVIEW_BASIC, event->nowMs, action);
        else
            interviewEnter(interview, INTERVIEW_DONE, event->nowMs, action);

        break;

    case INTERVIEW_BASIC:
        interview->readCount = event->readCount;
        interview->readIndex = 0;

        if (interview->readCount > 0)
            interviewEnter(interview, INTERVIEW_READ, event->nowMs, action);
        else
            interviewEnter(interview, INTERVIEW_DONE, event->nowMs, action);

        break;

    case INTERVIEW_READ:
        interview->readIndex++;

        if (interview->readIndex < interview->readCount)
            interviewEnter(interview, INTERVIEW_READ, event->nowMs, action);
        else
            interviewEnter(interview, INTERVIEW_DONE, event->nowMs, action);

        break;

    default:
        interviewEnter(interview, INTERVIEW_DONE, event->nowMs, action);
        break;
    }
}

void Interview_Init(Interview *interview)
{
    Dc_memset(interview, 0, sizeof(*interview));
    interview->state = INTERVIEW_IDLE;
}

void Interview_Restore(Interview *interview)
{
    Interview_Init(interview);
    interview->state = INTERVIEW_DONE;
}

void Interview_Handle(Interview *interview, const InterviewEvent *event, InterviewAction *action)
{
    Dc_memset(action, 0, sizeof(*action));
    action->type = INTERVIEW_ACT_NONE;

    if (event->type == INTERVIEW_EV_START)
    {
        /* a device that announces again is asked again only when it was not answered in full */
        if (interview->state == INTERVIEW_IDLE || interview->state == INTERVIEW_FAILED)
        {
            interview->endpointIndex = 0;
            interview->endpointCount = 0;
            interview->hasBasic = 0;
            interview->readIndex = 0;
            interview->readCount = 0;
            interviewEnter(interview, INTERVIEW_NODE_DESC, event->nowMs, action);
        }

        return;
    }

    if (!interviewIsRunning(interview) || event->step != interview->step)
    {
        interview->stale++;
        return;
    }

    switch (event->type)
    {
    case INTERVIEW_EV_CONFIRMED:
        interview->isConfirmed = 1;
        interviewWait(interview, event->nowMs + INTERVIEW_ANSWER_WITHIN_MS, action);
        break;

    case INTERVIEW_EV_BUSY:
        interview->isWaitingToSend = 1;
        interviewWait(interview, event->nowMs + INTERVIEW_BUSY_RETRY_MS, action);
        break;

    case INTERVIEW_EV_NOT_CONFIRMED:
        interviewFailedAttempt(interview, event->nowMs, action);
        break;

    case INTERVIEW_EV_ANSWER:
        if (event->isSuccess)
            interviewAnswered(interview, event, action);
        else
            interviewFailedAttempt(interview, event->nowMs, action);

        break;

    case INTERVIEW_EV_DEADLINE:
        if (interview->isWaitingToSend)
            interviewSend(interview, event->nowMs, 0, action);
        else
            interviewFailedAttempt(interview, event->nowMs, action);

        break;

    default:
        interview->stale++;
        break;
    }
}

int Interview_Deadline(const Interview *interview, uint32_t *atMs)
{
    if (!interviewIsRunning(interview))
        return 0;

    *atMs = interview->deadlineMs;
    return 1;
}
