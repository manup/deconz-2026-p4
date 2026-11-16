/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef SUP_H
#define SUP_H

/* The supervisor's state machine (docs/plan.md A9), without messages or clock.

   Components start one at a time in their order, and stop one at a time in the
   reverse order. Every command comes with a deadline named by a step number; a
   deadline whose step is not the current one is stale and ignored. A component
   that does not start in time counts as failed and is told to stop, since it may
   hold something; one that reports FAILED has released everything itself. A
   component that does not stop in time is given up on, so a stop always ends.
   A failure while running stops everything. */

#include <stdint.h>

typedef enum SupState
{
    SUP_STATE_IDLE = 0,
    SUP_STATE_STARTING = 1,
    SUP_STATE_RUNNING = 2,
    SUP_STATE_STOPPING = 3,
    SUP_STATE_STOPPED = 4
} SupState;

typedef enum SupEventKind
{
    SUP_EVENT_START = 0,
    SUP_EVENT_STOP = 1,
    SUP_EVENT_STARTED = 2,     /* component */
    SUP_EVENT_FAILED = 3,      /* component */
    SUP_EVENT_STOPPED = 4,     /* component */
    SUP_EVENT_DEADLINE = 5     /* step */
} SupEventKind;

/* step is the step a deadline was armed for, and for a component's report the tag
   of the command it answers: the step's low 16 bits (lifecycle.h). */
typedef struct SupEvent
{
    SupEventKind kind;
    uint32_t component;
    uint32_t step;
} SupEvent;

typedef enum SupActionKind
{
    SUP_ACTION_NONE = 0,
    SUP_ACTION_START = 1,      /* tell component to start, deadline step */
    SUP_ACTION_STOP = 2,       /* tell component to stop, deadline step */
    SUP_ACTION_DONE = 3        /* every component stopped or was given up on */
} SupActionKind;

typedef struct SupAction
{
    SupActionKind kind;
    uint32_t component;
    uint32_t step;
} SupAction;

typedef struct Sup
{
    SupState state;
    uint32_t count;
    uint32_t current;           /* the component the last command went to */
    uint32_t step;
    int isStopRequested;        /* a stop that came while a component was starting */
    int hasFailed;
    uint32_t stopsGivenUp;
    uint32_t eventsIgnored;     /* stale or out of place */
} Sup;

void Sup_Init(Sup *sup, uint32_t componentCount);
SupAction Sup_Handle(Sup *sup, const SupEvent *event);

#endif /* SUP_H */
