/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_deadline.h"
#include "dc_mem.h"
#include "state_change.h"

void StateChange_Start(StateChange *change, const StateChangeSpec *spec, uint32_t nowMs)
{
    uint32_t count = spec->targetCount;
    uint32_t stateTimeoutMs = spec->stateTimeoutMs;
    uint32_t changeMs = spec->changeMs;
    uint32_t i;

    Dc_memset(change, 0, sizeof(*change));

    if (count > STATE_CHANGE_TARGET_MAX)
        count = STATE_CHANGE_TARGET_MAX;

    change->sendCount = spec->sendCount;

    if (change->sendCount > STATE_CHANGE_SEND_MAX)
        change->sendCount = STATE_CHANGE_SEND_MAX;

    if (stateTimeoutMs == 0)
        stateTimeoutMs = STATE_CHANGE_STATE_MS;

    if (changeMs == 0)
        changeMs = STATE_CHANGE_TIMEOUT_MS;

    change->targetCount = count;
    change->stateTimeoutMs = stateTimeoutMs;
    change->moveMs = spec->moveMs;
    change->endMs = nowMs + changeMs;
    change->result = STATE_CHANGE_OPEN;

    for (i = 0; i < count; i++)
    {
        change->targets[i].isReadable = spec->isReadable[i] != 0;
        change->targets[i].isBySend = spec->isBySend[i] != 0;
    }

    change->state = STATE_CHANGE_CALL;

    /* sends alone have nothing to verify first */
    if (spec->isVerifyFirst && count > 0)
    {
        change->state = STATE_CHANGE_SYNC;
        change->deadlineMs = nowMs + stateTimeoutMs;
    }
}

static void stateChangeEnd(StateChange *change, StateChangeResult result, StateChangeAction *action)
{
    change->state = STATE_CHANGE_IDLE;
    change->result = result;
    action->isDone = 1;
}

/* The first target from `from` on not at its value and not written since the last call,
   one the sends set never; targetCount when none. */
static uint32_t stateChangeNextWrite(const StateChange *change, uint32_t from)
{
    uint32_t i;

    for (i = from; i < change->targetCount; i++)
    {
        if (change->targets[i].verified != STATE_CHANGE_SYNCED && !change->targets[i].isWritten &&
            !change->targets[i].isBySend)
            return i;
    }

    return change->targetCount;
}

/* The first send not sent since the last call; sendCount when none. */
static uint32_t stateChangeNextSend(const StateChange *change)
{
    uint32_t i;

    for (i = 0; i < change->sendCount && change->sends[i].isSent; i++)
    {
    }

    return i;
}

static uint32_t stateChangeNextRead(const StateChange *change)
{
    uint32_t i;

    for (i = 0; i < change->targetCount; i++)
    {
        if (change->targets[i].verified == STATE_CHANGE_UNKNOWN && change->targets[i].isReadable)
            return i;
    }

    return change->targetCount;
}

static int stateChangeIsSynced(const StateChange *change)
{
    uint32_t i;

    for (i = 0; i < change->targetCount; i++)
    {
        if (change->targets[i].verified != STATE_CHANGE_SYNCED)
            return 0;
    }

    return 1;
}

/* The values waited for: after the sends as long as their move takes, else the state's time. */
static void stateChangeSync(StateChange *change, uint32_t nowMs)
{
    uint32_t waitMs = change->stateTimeoutMs;

    if (change->isMoving && change->moveMs > waitMs)
        waitMs = change->moveMs;

    change->isMoving = 0;
    change->state = STATE_CHANGE_SYNC;
    change->deadlineMs = nowMs + waitMs;
}

/* The values' wait is over: a target heard not at its value, or written and neither heard
   nor answered, is written again; one the sends set, heard not at its value, has them all
   sent again, and one not heard is only read. */
static void stateChangeAfterSync(StateChange *change, uint32_t nowMs)
{
    StateChangeTarget *target;
    int isWriteDue = 0;
    int isSendDue = 0;
    uint32_t i;

    for (i = 0; i < change->targetCount; i++)
    {
        target = &change->targets[i];

        /* a report heard not at its value may be stale: read back first */
        if (target->isBySend && target->verified == STATE_CHANGE_NOT_SYNCED && target->isReadable &&
            !target->isReadBack)
        {
            target->verified = STATE_CHANGE_UNKNOWN;
        }
        else if (target->isBySend && target->verified == STATE_CHANGE_NOT_SYNCED)
        {
            target->verified = STATE_CHANGE_UNKNOWN;
            isSendDue = 1;
        }
        else if (!target->isBySend && (target->verified == STATE_CHANGE_NOT_SYNCED ||
                                       (target->verified == STATE_CHANGE_UNKNOWN && !target->isReadable)))
        {
            target->verified = STATE_CHANGE_UNKNOWN;
            target->isWritten = 0;
            isWriteDue = 1;
        }
    }

    for (i = 0; isSendDue && i < change->sendCount; i++)
        change->sends[i].isSent = 0;

    if (isWriteDue || isSendDue)
    {
        change->state = STATE_CHANGE_CALL;
        return;
    }

    if (stateChangeNextRead(change) < change->targetCount)
    {
        change->state = STATE_CHANGE_READ;
        return;
    }

    stateChangeSync(change, nowMs);
}

static void stateChangeTurn(StateChange *change, uint32_t nowMs, StateChangeAction *action)
{
    uint32_t next;

    if (change->state == STATE_CHANGE_CALL && stateChangeNextSend(change) < change->sendCount)
    {
        next = stateChangeNextSend(change);
        change->head = next;
        change->state = STATE_CHANGE_SENDING;
        change->deadlineMs = nowMs + STATE_CHANGE_CONFIRM_WITHIN_MS;
        change->sendsSent++;
        action->type = STATE_CHANGE_ACT_SEND;
        action->target = next;
        return;
    }

    if (change->state == STATE_CHANGE_CALL)
    {
        next = stateChangeNextWrite(change, 0);

        if (next == change->targetCount)
        {
            stateChangeSync(change, nowMs);
            return;
        }

        change->head = next;
        change->state = STATE_CHANGE_WRITING;
        change->deadlineMs = nowMs + STATE_CHANGE_CONFIRM_WITHIN_MS;
        change->writesSent++;
        action->type = STATE_CHANGE_ACT_WRITE;
        action->target = next;
        return;
    }

    if (change->state == STATE_CHANGE_READ)
    {
        next = stateChangeNextRead(change);

        if (next == change->targetCount)
        {
            stateChangeSync(change, nowMs);
            return;
        }

        change->head = next;
        change->state = STATE_CHANGE_READING;
        change->deadlineMs = nowMs + STATE_CHANGE_CONFIRM_WITHIN_MS;
        change->reads++;
        action->type = STATE_CHANGE_ACT_READ;
        action->target = next;
    }
}

static void stateChangeConfirmed(StateChange *change, uint32_t nowMs, StateChangeAction *action)
{
    StateChangeTarget *target = &change->targets[change->head];
    uint32_t i;

    if (change->state == STATE_CHANGE_READING)
    {
        target->isReadBack = 1;
        stateChangeSync(change, nowMs);
        return;
    }

    if (change->state == STATE_CHANGE_SENDING)
    {
        change->sends[change->head].isSent = 1;

        /* what was heard or read before the send is no verdict on it */
        for (i = 0; i < change->targetCount; i++)
        {
            if (!change->targets[i].isBySend)
                continue;

            change->targets[i].isReadBack = 0;

            if (change->targets[i].verified == STATE_CHANGE_NOT_SYNCED)
                change->targets[i].verified = STATE_CHANGE_UNKNOWN;
        }

        change->isMoving = 1;

        if (stateChangeNextSend(change) == change->sendCount)
            change->isSentOnce = 1;

        if (stateChangeNextSend(change) < change->sendCount ||
            stateChangeNextWrite(change, 0) < change->targetCount)
        {
            change->state = STATE_CHANGE_CALL;
            return;
        }

        /* sends alone, nothing to hear: done once confirmed */
        if (change->targetCount == 0)
        {
            stateChangeEnd(change, STATE_CHANGE_FINISHED, action);
            return;
        }

        stateChangeSync(change, nowMs);
        return;
    }

    if (change->state != STATE_CHANGE_WRITING)
        return;

    /* what was heard before this write is no verdict on it: heard again, or read */
    target->isWritten = 1;

    if (target->verified == STATE_CHANGE_NOT_SYNCED)
        target->verified = STATE_CHANGE_UNKNOWN;

    if (stateChangeNextWrite(change, change->head + 1) < change->targetCount)
    {
        change->state = STATE_CHANGE_CALL;
        return;
    }

    stateChangeSync(change, nowMs);
}

static void stateChangeNotSent(StateChange *change)
{
    if (change->state == STATE_CHANGE_WRITING || change->state == STATE_CHANGE_SENDING)
        change->state = STATE_CHANGE_CALL;
    else if (change->state == STATE_CHANGE_READING)
        change->state = STATE_CHANGE_READ;
}

static void stateChangeDeadline(StateChange *change, uint32_t nowMs, StateChangeAction *action)
{
    if (DcDeadline_IsReached(change->endMs, nowMs))
    {
        stateChangeEnd(change, STATE_CHANGE_FAILED, action);
        return;
    }

    if ((change->state == STATE_CHANGE_WRITING || change->state == STATE_CHANGE_READING ||
         change->state == STATE_CHANGE_SENDING) &&
        DcDeadline_IsReached(change->deadlineMs, nowMs))
    {
        stateChangeNotSent(change);
        return;
    }

    if (change->state == STATE_CHANGE_SYNC && DcDeadline_IsReached(change->deadlineMs, nowMs))
        stateChangeAfterSync(change, nowMs);
}

void StateChange_Handle(StateChange *change, const StateChangeEvent *event, StateChangeAction *action)
{
    StateChangeTarget *target;

    Dc_memset(action, 0, sizeof(*action));
    action->type = STATE_CHANGE_ACT_NONE;

    if (change->result != STATE_CHANGE_OPEN)
        return;

    switch (event->type)
    {
    case STATE_CHANGE_EV_TURN:
        stateChangeTurn(change, event->nowMs, action);
        break;

    case STATE_CHANGE_EV_DEADLINE:
        stateChangeDeadline(change, event->nowMs, action);
        break;

    case STATE_CHANGE_EV_CONFIRMED:
        stateChangeConfirmed(change, event->nowMs, action);
        break;

    case STATE_CHANGE_EV_NOT_CONFIRMED:
        stateChangeNotSent(change);
        break;

    case STATE_CHANGE_EV_HEARD:
        if (event->target >= change->targetCount)
            break;

        change->targets[event->target].verified = STATE_CHANGE_NOT_SYNCED;

        if (event->isSynced)
            change->targets[event->target].verified = STATE_CHANGE_SYNCED;

        if (stateChangeIsSynced(change))
            stateChangeEnd(change, STATE_CHANGE_FINISHED, action);

        break;

    case STATE_CHANGE_EV_WRITTEN:
        if (event->target >= change->targetCount)
            break;

        target = &change->targets[event->target];
        target->status = event->status;

        if (event->status != 0)
        {
            stateChangeEnd(change, STATE_CHANGE_REFUSED, action);
            break;
        }

        /* nothing to read it back with: the device's SUCCESS is the verdict */
        if (!target->isReadable)
            target->verified = STATE_CHANGE_SYNCED;

        if (stateChangeIsSynced(change))
            stateChangeEnd(change, STATE_CHANGE_FINISHED, action);

        break;

    case STATE_CHANGE_EV_SEND_STATUS:
        if (event->target >= change->sendCount)
            break;

        change->sends[event->target].status = event->status;

        if (event->status != 0)
            stateChangeEnd(change, STATE_CHANGE_REFUSED, action);

        break;

    case STATE_CHANGE_EV_END:
        if (event->result != STATE_CHANGE_OPEN)
            stateChangeEnd(change, event->result, action);

        break;

    default:
        break;
    }
}

int StateChange_IsOpen(const StateChange *change)
{
    return change->result == STATE_CHANGE_OPEN && (change->targetCount > 0 || change->sendCount > 0);
}

int StateChange_WantsTurn(const StateChange *change)
{
    return StateChange_IsOpen(change) &&
           (change->state == STATE_CHANGE_CALL || change->state == STATE_CHANGE_READ);
}

int StateChange_IsSending(const StateChange *change)
{
    return StateChange_IsOpen(change) && (change->state == STATE_CHANGE_WRITING ||
                                          change->state == STATE_CHANGE_READING ||
                                          change->state == STATE_CHANGE_SENDING);
}

int StateChange_IsSentOnce(const StateChange *change)
{
    return change->isSentOnce;
}

void StateChange_DropTargets(StateChange *change)
{
    if (change->sendCount == 0)
        return;

    change->targetCount = 0;

    /* a read or a write in flight is no longer this change's: its sends are next */
    if (change->state != STATE_CHANGE_SENDING && change->state != STATE_CHANGE_IDLE)
        change->state = STATE_CHANGE_CALL;
}

int StateChange_Deadline(const StateChange *change, uint32_t *atMs)
{
    if (!StateChange_IsOpen(change))
        return 0;

    *atMs = change->endMs;

    if (change->state != STATE_CHANGE_CALL && change->state != STATE_CHANGE_READ &&
        !DcDeadline_IsReached(change->endMs, change->deadlineMs))
        *atMs = change->deadlineMs;

    return 1;
}

const char *StateChange_ResultName(StateChangeResult result)
{
    switch (result)
    {
    case STATE_CHANGE_OPEN:
        return "open";
    case STATE_CHANGE_FINISHED:
        return "finished";
    case STATE_CHANGE_FAILED:
        return "failed";
    case STATE_CHANGE_REFUSED:
        return "refused";
    case STATE_CHANGE_CANCELLED:
        return "cancelled";
    case STATE_CHANGE_REPLACED:
        return "replaced";
    case STATE_CHANGE_GONE:
        return "gone";
    }

    return "";
}
