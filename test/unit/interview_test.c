/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/device/interview: every transition, every bound and every late event. */

#include "harness.h"
#include "interview.h"
#include "dc_mem.h"

static Interview s_interview;
static InterviewAction s_action;
static uint32_t s_nowMs;

static void testEvent(InterviewEventType type, uint32_t step)
{
    InterviewEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = s_nowMs;
    event.step = step;
    Interview_Handle(&s_interview, &event, &s_action);
}

static void testAnswer(int isSuccess, uint32_t endpoints, int servesBasic)
{
    InterviewEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = INTERVIEW_EV_ANSWER;
    event.nowMs = s_nowMs;
    event.step = s_interview.step;
    event.isSuccess = isSuccess;
    event.endpointCount = endpoints;
    event.servesBasic = servesBasic;
    Interview_Handle(&s_interview, &event, &s_action);
}

static void testStart(void)
{
    Interview_Init(&s_interview);
    s_nowMs = 1000;
    testEvent(INTERVIEW_EV_START, 0);
}

/* The current step's request confirmed, then answered. */
static void testConfirmAndAnswer(int isSuccess, uint32_t endpoints, int servesBasic)
{
    testEvent(INTERVIEW_EV_CONFIRMED, s_interview.step);
    testAnswer(isSuccess, endpoints, servesBasic);
}

static void testFullInterview(void)
{
    uint32_t atMs = 0;

    testStart();
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_NODE_DESC && s_action.step == 1,
          "a start asks for the node descriptor first, as step 1");
    CHECK(s_action.deadlineMs == 1000 + INTERVIEW_CONFIRM_WITHIN_MS, "and waits past the network's own confirm");
    CHECK(Interview_Deadline(&s_interview, &atMs) && atMs == s_action.deadlineMs, "which is its deadline");

    testEvent(INTERVIEW_EV_CONFIRMED, 1);
    CHECK(s_action.type == INTERVIEW_ACT_WAIT && s_action.deadlineMs == 1000 + INTERVIEW_ANSWER_WITHIN_MS,
          "a confirm leaves it waiting for the answer");
    testAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_ACTIVE_EP && s_action.step == 2,
          "the node descriptor answered, it asks for the active endpoints");

    testConfirmAndAnswer(1, 2, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_SIMPLE_DESC &&
          s_action.endpointIndex == 0, "then the first endpoint's simple descriptor");
    testConfirmAndAnswer(1, 0, 1);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_SIMPLE_DESC &&
          s_action.endpointIndex == 1, "then the second's");
    testConfirmAndAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_BASIC,
          "one endpoint served Basic: it reads the manufacturer and model");
    testConfirmAndAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_DONE && s_interview.state == INTERVIEW_DONE, "and the interview is done");
    CHECK(!Interview_Deadline(&s_interview, &atMs), "with no deadline left");

    testEvent(INTERVIEW_EV_START, 0);
    CHECK(s_action.type == INTERVIEW_ACT_NONE, "a device answered in full is not asked again when it announces");
}

static void testWithoutBasic(void)
{
    testStart();
    testConfirmAndAnswer(1, 0, 0);
    testConfirmAndAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_DONE, "a device without endpoints is done after its node descriptor");

    testStart();
    testConfirmAndAnswer(1, 0, 0);
    testConfirmAndAnswer(1, 1, 0);
    testConfirmAndAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_DONE && !s_interview.hasBasic,
          "and one whose endpoints serve no Basic is done without reading it");
}

static void testAttemptsRunOut(void)
{
    uint32_t i;

    testStart();

    for (i = 1; i < INTERVIEW_ATTEMPTS; i++)
    {
        testEvent(INTERVIEW_EV_NOT_SENT, s_interview.step);
        CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_NODE_DESC &&
              s_action.step == i + 1, "a request that was not delivered is sent again, under a new step");
    }

    testEvent(INTERVIEW_EV_NOT_SENT, s_interview.step);
    CHECK(s_action.type == INTERVIEW_ACT_FAILED && s_interview.state == INTERVIEW_FAILED,
          "the last attempt failing fails the interview");

    testEvent(INTERVIEW_EV_START, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_NODE_DESC,
          "a failed device that announces again is asked again from the start");

    testEvent(INTERVIEW_EV_CONFIRMED, s_interview.step);
    s_nowMs += INTERVIEW_ANSWER_WITHIN_MS;
    testEvent(INTERVIEW_EV_DEADLINE, s_interview.step);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_interview.attempts == 2, "an answer that does not come costs an attempt");

    testConfirmAndAnswer(0, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_interview.attempts == 3, "and so does one that says it failed");
}

static void testBusyCostsNothing(void)
{
    uint32_t i;

    testStart();

    for (i = 0; i < 2 * INTERVIEW_ATTEMPTS; i++)
    {
        testEvent(INTERVIEW_EV_BUSY, s_interview.step);
        CHECK(s_action.type == INTERVIEW_ACT_WAIT && s_action.deadlineMs == s_nowMs + INTERVIEW_BUSY_RETRY_MS,
              "a full network makes it wait a moment");
        s_nowMs += INTERVIEW_BUSY_RETRY_MS;
        testEvent(INTERVIEW_EV_DEADLINE, s_interview.step);
        CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_NODE_DESC,
              "then send the same request again");
    }

    CHECK(s_interview.attempts == 1 && s_interview.state == INTERVIEW_NODE_DESC,
          "however often: a request that never left costs no attempt");
}

static void testLateEvents(void)
{
    uint32_t step;

    testStart();
    step = s_interview.step;
    testEvent(INTERVIEW_EV_NOT_SENT, step);
    testEvent(INTERVIEW_EV_CONFIRMED, step);
    CHECK(s_action.type == INTERVIEW_ACT_NONE && s_interview.stale == 1 && !s_interview.isConfirmed,
          "a confirm of a step already given up is ignored and counted");
    testEvent(INTERVIEW_EV_DEADLINE, step);
    CHECK(s_action.type == INTERVIEW_ACT_NONE && s_interview.stale == 2 && s_interview.attempts == 2,
          "and so is its deadline: it costs nothing");

    testAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_ACTIVE_EP,
          "an answer may come before its confirm, and moves on");
    testEvent(INTERVIEW_EV_CONFIRMED, s_action.step - 1);
    CHECK(s_action.type == INTERVIEW_ACT_NONE && s_interview.stale == 3, "the late confirm then is stale");

    testStart();
    testConfirmAndAnswer(1, 0, 0);
    testConfirmAndAnswer(1, 0, 0);
    testEvent(INTERVIEW_EV_ANSWER, s_interview.step);
    CHECK(s_action.type == INTERVIEW_ACT_NONE && s_interview.state == INTERVIEW_DONE,
          "nothing moves a finished interview");
}

/* Through Basic, whose answer names reads items to read before the match. */
static void testToBasic(uint32_t reads)
{
    InterviewEvent event;

    testStart();
    testConfirmAndAnswer(1, 0, 0);
    testConfirmAndAnswer(1, 1, 0);
    testConfirmAndAnswer(1, 0, 1);
    testEvent(INTERVIEW_EV_CONFIRMED, s_interview.step);
    Dc_memset(&event, 0, sizeof(event));
    event.type = INTERVIEW_EV_ANSWER;
    event.nowMs = s_nowMs;
    event.step = s_interview.step;
    event.isSuccess = 1;
    event.readCount = reads;
    Interview_Handle(&s_interview, &event, &s_action);
}

/* What a DDF's matchexpr reads, a step each after Basic (docs/internals/interview-parity.md). */
static void testReads(void)
{
    uint32_t step;

    testToBasic(0);
    CHECK(s_action.type == INTERVIEW_ACT_DONE && s_interview.state == INTERVIEW_DONE,
          "nothing to read: Basic's answer ends the interview, as before");

    testToBasic(2);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_READ && s_action.readIndex == 0 &&
          s_interview.state == INTERVIEW_READ, "two to read: the first is asked after Basic");
    step = s_action.step;
    testConfirmAndAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_READ && s_action.readIndex == 1 &&
          s_action.step == step + 1, "then the second, as a step of its own");
    testEvent(INTERVIEW_EV_CONFIRMED, step);
    CHECK(s_action.type == INTERVIEW_ACT_NONE && s_interview.stale == 1, "an event of the first read's step is stale");
    testConfirmAndAnswer(1, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_DONE && s_interview.state == INTERVIEW_DONE, "and its answer ends the interview");

    testToBasic(1);
    testConfirmAndAnswer(0, 0, 0);
    CHECK(s_action.type == INTERVIEW_ACT_SEND && s_action.request == INTERVIEW_REQ_READ && s_action.readIndex == 0 &&
          s_interview.attempts == 2, "an answer that failed costs an attempt, and the read is asked again");
    s_nowMs += INTERVIEW_CONFIRM_WITHIN_MS;
    testEvent(INTERVIEW_EV_DEADLINE, s_interview.step);
    s_nowMs += INTERVIEW_CONFIRM_WITHIN_MS;
    testEvent(INTERVIEW_EV_DEADLINE, s_interview.step);
    CHECK(s_action.type == INTERVIEW_ACT_FAILED && s_interview.state == INTERVIEW_FAILED,
          "no answer through its attempts fails the interview, as any step's");

    testEvent(INTERVIEW_EV_START, 0);
    CHECK(s_action.request == INTERVIEW_REQ_NODE_DESC && s_interview.readCount == 0 && s_interview.readIndex == 0,
          "started again, it begins at the node descriptor, nothing left to read");
}

int main(void)
{
    testFullInterview();
    testWithoutBasic();
    testAttemptsRunOut();
    testBusyCostsNothing();
    testLateEvents();
    testReads();
    return Harness_Finish("unit.interview");
}
