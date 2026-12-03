/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The interview over any sequence of events, of the current step or of older ones.

   Held: one request out at a time (a send always comes with a new step, one past the
   last); no state spends more than INTERVIEW_ATTEMPTS attempts; a read before the match
   is one of those Basic's answer named; an event of another
   step changes nothing but the stale count; a finished interview moves only on a
   start; and the interview ends: from any point, deadlines alone fail it within a
   bounded number of steps. */

#include "dc_mem.h"
#include "fuzz.h"
#include "interview.h"

#define FUZZ_INTERVIEW_EVENTS 256
#define FUZZ_INTERVIEW_ENDS_WITHIN 64   /* deadlines that must fail it: attempts and busy waits */
#define FUZZ_INTERVIEW_ENDPOINTS 8
#define FUZZ_INTERVIEW_READS 4          /* DEVICE_MATCH_READ_MAX */

static int fuzzIsFinished(const Interview *interview)
{
    return interview->state == INTERVIEW_IDLE || interview->state == INTERVIEW_DONE ||
           interview->state == INTERVIEW_FAILED;
}

static void fuzzCheck(const Interview *before, const Interview *after, const InterviewEvent *event,
                      const InterviewAction *action)
{
    FUZZ_REQUIRE(after->attempts <= INTERVIEW_ATTEMPTS);

    if (action->type == INTERVIEW_ACT_SEND)
        FUZZ_REQUIRE(after->step == before->step + 1 && action->step == after->step);
    else
        FUZZ_REQUIRE(after->step == before->step);

    if (event->type != INTERVIEW_EV_START && (fuzzIsFinished(before) || event->step != before->step))
    {
        FUZZ_REQUIRE(action->type == INTERVIEW_ACT_NONE && after->state == before->state);
        FUZZ_REQUIRE(after->stale == before->stale + 1);
    }

    if (action->type == INTERVIEW_ACT_SEND && action->request == INTERVIEW_REQ_SIMPLE_DESC)
        FUZZ_REQUIRE(action->endpointIndex < after->endpointCount);

    if (action->type == INTERVIEW_ACT_SEND && action->request == INTERVIEW_REQ_READ)
        FUZZ_REQUIRE(action->readIndex < after->readCount);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    Interview interview;
    Interview before;
    InterviewEvent event;
    InterviewAction action;
    FuzzInput in;
    uint32_t nowMs = 0;
    uint32_t i;
    uint8_t byte;

    Fuzz_Begin(&in, data, size);
    Interview_Init(&interview);

    for (i = 0; i < FUZZ_INTERVIEW_EVENTS && !Fuzz_AtEnd(&in); i++)
    {
        Dc_memset(&event, 0, sizeof(event));
        byte = Fuzz_Byte(&in);
        event.type = (InterviewEventType)(1 + byte % 6);
        nowMs += Fuzz_Byte(&in) * 100u;
        event.nowMs = nowMs;
        event.step = interview.step;

        /* now and then one of another step */
        if ((byte & 0x80) != 0)
            event.step = interview.step - 1 + (uint32_t)((byte >> 3) & 0x03);

        event.isSuccess = (byte & 0x40) != 0;
        event.endpointCount = Fuzz_Byte(&in) % (FUZZ_INTERVIEW_ENDPOINTS + 1);
        event.servesBasic = (byte & 0x20) != 0;
        event.readCount = (byte >> 1) % (FUZZ_INTERVIEW_READS + 1);
        before = interview;
        Interview_Handle(&interview, &event, &action);
        fuzzCheck(&before, &interview, &event, &action);
    }

    for (i = 0; i < FUZZ_INTERVIEW_ENDS_WITHIN && !fuzzIsFinished(&interview); i++)
    {
        Dc_memset(&event, 0, sizeof(event));
        event.type = INTERVIEW_EV_DEADLINE;
        nowMs += INTERVIEW_CONFIRM_WITHIN_MS;
        event.nowMs = nowMs;
        event.step = interview.step;
        Interview_Handle(&interview, &event, &action);
    }

    FUZZ_REQUIRE(fuzzIsFinished(&interview));
    return 0;
}
