/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef INTERVIEW_H
#define INTERVIEW_H

/* What a new device is asked, in order: its node descriptor, its active endpoints,
   each endpoint's simple descriptor, then the Basic cluster's manufacturer name and
   model on the first endpoint that serves Basic, then each item its DDFs' matchexprs
   read, as many as the Basic answer's event says.
   A pure state machine, one per
   device, the caller's struct; the model sends what it asks for and hands back what
   came of it.

   Each step has one request out at a time. It waits for the request's confirm, which
   the network gives within NET_REQUEST_TIMEOUT_MS, then for the answer; an answer may
   come before its confirm. A failed confirm, a missing answer or an answer that says
   it failed costs an attempt; a full network does not, the step is tried again
   later. Every event names the step it belongs to, and one of an older step is
   ignored and counted. */

#include <stdint.h>

#define INTERVIEW_ATTEMPTS 3
#define INTERVIEW_CONFIRM_WITHIN_MS 31000   /* past NET_REQUEST_TIMEOUT_MS, so the network's own confirm comes first */
#define INTERVIEW_ANSWER_WITHIN_MS 10000
#define INTERVIEW_BUSY_RETRY_MS 1000

typedef enum InterviewState
{
    INTERVIEW_IDLE = 0,
    INTERVIEW_NODE_DESC = 1,
    INTERVIEW_ACTIVE_EP = 2,
    INTERVIEW_SIMPLE_DESC = 3,
    INTERVIEW_BASIC = 4,
    INTERVIEW_DONE = 5,
    INTERVIEW_FAILED = 6,
    INTERVIEW_READ = 7              /* an item a matchexpr reads, before the match */
} InterviewState;

typedef enum InterviewEventType
{
    INTERVIEW_EV_START = 1,         /* the device announced itself or was heard, or a kept one is asked again */
    INTERVIEW_EV_CONFIRMED = 2,     /* the step's request was delivered */
    INTERVIEW_EV_NOT_SENT = 3,      /* it was not: failed, refused, expired */
    INTERVIEW_EV_BUSY = 4,          /* the network was full: try again later */
    INTERVIEW_EV_ANSWER = 5,
    INTERVIEW_EV_DEADLINE = 6
} InterviewEventType;

typedef struct InterviewEvent
{
    InterviewEventType type;
    uint32_t nowMs;
    uint32_t step;                  /* the step it belongs to; START names none */
    int isSuccess;                  /* an answer: its status said success, and it could be read */
    uint32_t endpointCount;         /* an Active_EP answer: how many */
    int servesBasic;                /* a Simple_Desc answer: its endpoint serves Basic */
    uint32_t readCount;             /* a Basic answer: the items to read before the match */
} InterviewEvent;

typedef enum InterviewActionType
{
    INTERVIEW_ACT_NONE = 0,
    INTERVIEW_ACT_SEND = 1,         /* send `request` for `step`, and call again at `deadlineMs` */
    INTERVIEW_ACT_WAIT = 2,         /* nothing to send; call again at `deadlineMs` */
    INTERVIEW_ACT_DONE = 3,
    INTERVIEW_ACT_FAILED = 4
} InterviewActionType;

typedef enum InterviewRequest
{
    INTERVIEW_REQ_NODE_DESC = 1,
    INTERVIEW_REQ_ACTIVE_EP = 2,
    INTERVIEW_REQ_SIMPLE_DESC = 3,  /* of the endpoint at `endpointIndex` */
    INTERVIEW_REQ_BASIC = 4,        /* on the first endpoint that serves Basic */
    INTERVIEW_REQ_READ = 5          /* the item at `readIndex` */
} InterviewRequest;

typedef struct InterviewAction
{
    InterviewActionType type;
    InterviewRequest request;
    uint32_t endpointIndex;
    uint32_t readIndex;
    uint32_t step;
    uint32_t deadlineMs;
} InterviewAction;

typedef struct Interview
{
    InterviewState state;
    uint32_t step;                  /* counts every request sent; 0 before the first */
    uint32_t attempts;              /* spent on the current state */
    int isConfirmed;
    int isAnswered;
    int isWaitingToSend;            /* the network was full; send again at the deadline */
    uint32_t deadlineMs;
    uint32_t endpointIndex;
    uint32_t endpointCount;
    int hasBasic;                   /* some endpoint serves Basic */
    uint32_t readIndex;
    uint32_t readCount;
    uint32_t stale;                 /* events of an older step, ignored */
} Interview;

void Interview_Init(Interview *interview);
/* Done without a request: the device's answers were kept from an earlier run. */
void Interview_Restore(Interview *interview);
/* What to do after event; *action is always written. */
void Interview_Handle(Interview *interview, const InterviewEvent *event, InterviewAction *action);
/* 1 while a deadline is armed, with it in *atMs. */
int Interview_Deadline(const Interview *interview, uint32_t *atMs);

#endif /* INTERVIEW_H */
