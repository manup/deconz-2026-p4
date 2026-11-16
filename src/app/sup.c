/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "sup.h"

static SupAction supAction(SupActionKind kind, uint32_t component, uint32_t step)
{
    SupAction action;

    action.kind = kind;
    action.component = component;
    action.step = step;
    return action;
}

static SupAction supNone(Sup *sup)
{
    sup->eventsIgnored++;
    return supAction(SUP_ACTION_NONE, 0, 0);
}

static SupAction supCommand(Sup *sup, SupState state, SupActionKind kind, uint32_t component)
{
    sup->state = state;
    sup->current = component;
    sup->step++;
    return supAction(kind, component, sup->step);
}

static SupAction supDone(Sup *sup)
{
    sup->state = SUP_STATE_STOPPED;
    return supAction(SUP_ACTION_DONE, 0, 0);
}

/* Stops component and then every one below it. */
static SupAction supStopFrom(Sup *sup, uint32_t component)
{
    return supCommand(sup, SUP_STATE_STOPPING, SUP_ACTION_STOP, component);
}

/* Stops every component below component, which needs no stop. */
static SupAction supStopBelow(Sup *sup, uint32_t component)
{
    if (component == 0)
        return supDone(sup);

    return supStopFrom(sup, component - 1);
}

static int supIsCurrent(const Sup *sup, const SupEvent *event)
{
    if (event->kind == SUP_EVENT_DEADLINE)
        return event->step == sup->step;

    return event->component == sup->current && (uint16_t)event->step == (uint16_t)sup->step;
}

static SupAction supIdle(Sup *sup, const SupEvent *event)
{
    if (event->kind == SUP_EVENT_START)
    {
        if (sup->count == 0)
        {
            sup->state = SUP_STATE_RUNNING;
            return supAction(SUP_ACTION_NONE, 0, 0);
        }

        return supCommand(sup, SUP_STATE_STARTING, SUP_ACTION_START, 0);
    }

    if (event->kind == SUP_EVENT_STOP)
        return supDone(sup);

    return supNone(sup);
}

static SupAction supStarting(Sup *sup, const SupEvent *event)
{
    if (event->kind == SUP_EVENT_STOP)
    {
        sup->isStopRequested = 1;
        return supAction(SUP_ACTION_NONE, 0, 0);
    }

    if (!supIsCurrent(sup, event))
        return supNone(sup);

    switch (event->kind)
    {
    case SUP_EVENT_STARTED:
        if (sup->isStopRequested)
            return supStopFrom(sup, sup->current);

        if (sup->current + 1 == sup->count)
        {
            sup->state = SUP_STATE_RUNNING;
            return supAction(SUP_ACTION_NONE, 0, 0);
        }

        return supCommand(sup, SUP_STATE_STARTING, SUP_ACTION_START, sup->current + 1);

    case SUP_EVENT_FAILED:
        sup->hasFailed = 1;
        return supStopBelow(sup, sup->current);

    case SUP_EVENT_DEADLINE:
        sup->hasFailed = 1;
        return supStopFrom(sup, sup->current);

    default:
        return supNone(sup);
    }
}

static SupAction supRunning(Sup *sup, const SupEvent *event)
{
    if (event->kind == SUP_EVENT_FAILED && event->component < sup->count)
        sup->hasFailed = 1;
    else if (event->kind != SUP_EVENT_STOP)
        return supNone(sup);

    if (sup->count == 0)
        return supDone(sup);

    return supStopFrom(sup, sup->count - 1);
}

static SupAction supStopping(Sup *sup, const SupEvent *event)
{
    if (!supIsCurrent(sup, event))
        return supNone(sup);

    if (event->kind == SUP_EVENT_DEADLINE)
        sup->stopsGivenUp++;
    else if (event->kind != SUP_EVENT_STOPPED)
        return supNone(sup);

    return supStopBelow(sup, sup->current);
}

void Sup_Init(Sup *sup, uint32_t componentCount)
{
    sup->state = SUP_STATE_IDLE;
    sup->count = componentCount;
    sup->current = 0;
    sup->step = 0;
    sup->isStopRequested = 0;
    sup->hasFailed = 0;
    sup->stopsGivenUp = 0;
    sup->eventsIgnored = 0;
}

SupAction Sup_Handle(Sup *sup, const SupEvent *event)
{
    switch (sup->state)
    {
    case SUP_STATE_IDLE:
        return supIdle(sup, event);

    case SUP_STATE_STARTING:
        return supStarting(sup, event);

    case SUP_STATE_RUNNING:
        return supRunning(sup, event);

    case SUP_STATE_STOPPING:
        return supStopping(sup, event);

    default:
        return supNone(sup);
    }
}
