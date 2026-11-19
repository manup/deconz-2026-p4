/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "model_change.h"

static int modelChangeIsDue(uint32_t deadlineMs, uint32_t nowMs)
{
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

void ModelChange_Start(ModelChange *change, const ModelChangeSpec *spec, uint32_t nowMs)
{
    uint32_t count = spec->targetCount;
    uint32_t stateMs = spec->stateMs;
    uint32_t changeMs = spec->changeMs;
    uint32_t i;

    Dc_memset(change, 0, sizeof(*change));

    if (count > MODEL_CHANGE_TARGET_MAX)
        count = MODEL_CHANGE_TARGET_MAX;

    change->sendCount = spec->sendCount;

    if (change->sendCount > MODEL_CHANGE_SEND_MAX)
        change->sendCount = MODEL_CHANGE_SEND_MAX;

    if (stateMs == 0)
        stateMs = MODEL_CHANGE_STATE_MS;

    if (changeMs == 0)
        changeMs = MODEL_CHANGE_TIMEOUT_MS;

    change->targetCount = count;
    change->stateMs = stateMs;
    change->endMs = nowMs + changeMs;
    change->result = MODEL_CHANGE_OPEN;

    for (i = 0; i < count; i++)
    {
        change->targets[i].isReadable = spec->isReadable[i] != 0;
        change->targets[i].isBySend = spec->isBySend[i] != 0;
    }

    change->state = MODEL_CHANGE_CALL;

    if (spec->isVerifyFirst)
    {
        change->state = MODEL_CHANGE_SYNC;
        change->deadlineMs = nowMs + stateMs;
    }
}

static void modelChangeEnd(ModelChange *change, ModelChangeResult result, ModelChangeAction *action)
{
    change->state = MODEL_CHANGE_IDLE;
    change->result = result;
    action->isDone = 1;
}

/* The first target from `from` on not at its value and not written since the last call,
   one the sends set never; targetCount when none. */
static uint32_t modelChangeNextWrite(const ModelChange *change, uint32_t from)
{
    uint32_t i;

    for (i = from; i < change->targetCount; i++)
    {
        if (change->targets[i].verified != MODEL_CHANGE_SYNCED && !change->targets[i].isWritten &&
            !change->targets[i].isBySend)
            return i;
    }

    return change->targetCount;
}

/* The first send not sent since the last call; sendCount when none. */
static uint32_t modelChangeNextSend(const ModelChange *change)
{
    uint32_t i;

    for (i = 0; i < change->sendCount && change->sends[i].isSent; i++)
    {
    }

    return i;
}

static uint32_t modelChangeNextRead(const ModelChange *change)
{
    uint32_t i;

    for (i = 0; i < change->targetCount; i++)
    {
        if (change->targets[i].verified == MODEL_CHANGE_UNKNOWN && change->targets[i].isReadable)
            return i;
    }

    return change->targetCount;
}

static int modelChangeIsSynced(const ModelChange *change)
{
    uint32_t i;

    for (i = 0; i < change->targetCount; i++)
    {
        if (change->targets[i].verified != MODEL_CHANGE_SYNCED)
            return 0;
    }

    return 1;
}

static void modelChangeSync(ModelChange *change, uint32_t nowMs)
{
    change->state = MODEL_CHANGE_SYNC;
    change->deadlineMs = nowMs + change->stateMs;
}

/* The values' wait is over: a target heard not at its value, or written and neither heard
   nor answered, is written again, as legacy calls its function again; one the sends set,
   heard not at its value, has them all sent again, and one not heard is only read. */
static void modelChangeAfterSync(ModelChange *change, uint32_t nowMs)
{
    int isWriteDue = 0;
    int isSendDue = 0;
    uint32_t i;

    for (i = 0; i < change->targetCount; i++)
    {
        ModelChangeTarget *target = &change->targets[i];

        /* a report heard not at its value may be stale: read back first */
        if (target->isBySend && target->verified == MODEL_CHANGE_NOT_SYNCED && target->isReadable &&
            !target->isReadBack)
        {
            target->verified = MODEL_CHANGE_UNKNOWN;
        }
        else if (target->isBySend && target->verified == MODEL_CHANGE_NOT_SYNCED)
        {
            target->verified = MODEL_CHANGE_UNKNOWN;
            isSendDue = 1;
        }
        else if (!target->isBySend && (target->verified == MODEL_CHANGE_NOT_SYNCED ||
                                       (target->verified == MODEL_CHANGE_UNKNOWN && !target->isReadable)))
        {
            target->verified = MODEL_CHANGE_UNKNOWN;
            target->isWritten = 0;
            isWriteDue = 1;
        }
    }

    for (i = 0; isSendDue && i < change->sendCount; i++)
        change->sends[i].isSent = 0;

    if (isWriteDue || isSendDue)
    {
        change->state = MODEL_CHANGE_CALL;
        return;
    }

    if (modelChangeNextRead(change) < change->targetCount)
    {
        change->state = MODEL_CHANGE_READ;
        return;
    }

    modelChangeSync(change, nowMs);
}

static void modelChangeTurn(ModelChange *change, uint32_t nowMs, ModelChangeAction *action)
{
    uint32_t next;

    if (change->state == MODEL_CHANGE_CALL && modelChangeNextSend(change) < change->sendCount)
    {
        next = modelChangeNextSend(change);
        change->head = next;
        change->state = MODEL_CHANGE_SENDING;
        change->deadlineMs = nowMs + MODEL_CHANGE_CONFIRM_WITHIN_MS;
        change->sent++;
        action->type = MODEL_CHANGE_ACT_SEND;
        action->target = next;
        return;
    }

    if (change->state == MODEL_CHANGE_CALL)
    {
        next = modelChangeNextWrite(change, 0);

        if (next == change->targetCount)
        {
            modelChangeSync(change, nowMs);
            return;
        }

        change->head = next;
        change->state = MODEL_CHANGE_WRITING;
        change->deadlineMs = nowMs + MODEL_CHANGE_CONFIRM_WITHIN_MS;
        change->writes++;
        action->type = MODEL_CHANGE_ACT_WRITE;
        action->target = next;
        return;
    }

    if (change->state == MODEL_CHANGE_READ)
    {
        next = modelChangeNextRead(change);

        if (next == change->targetCount)
        {
            modelChangeSync(change, nowMs);
            return;
        }

        change->head = next;
        change->state = MODEL_CHANGE_READING;
        change->deadlineMs = nowMs + MODEL_CHANGE_CONFIRM_WITHIN_MS;
        change->reads++;
        action->type = MODEL_CHANGE_ACT_READ;
        action->target = next;
    }
}

static void modelChangeConfirmed(ModelChange *change, uint32_t nowMs)
{
    ModelChangeTarget *target = &change->targets[change->head];
    uint32_t i;

    if (change->state == MODEL_CHANGE_READING)
    {
        target->isReadBack = 1;
        modelChangeSync(change, nowMs);
        return;
    }

    if (change->state == MODEL_CHANGE_SENDING)
    {
        change->sends[change->head].isSent = 1;

        /* what was heard or read before the send is no verdict on it */
        for (i = 0; i < change->targetCount; i++)
        {
            if (!change->targets[i].isBySend)
                continue;

            change->targets[i].isReadBack = 0;

            if (change->targets[i].verified == MODEL_CHANGE_NOT_SYNCED)
                change->targets[i].verified = MODEL_CHANGE_UNKNOWN;
        }

        if (modelChangeNextSend(change) < change->sendCount ||
            modelChangeNextWrite(change, 0) < change->targetCount)
        {
            change->state = MODEL_CHANGE_CALL;
            return;
        }

        modelChangeSync(change, nowMs);
        return;
    }

    if (change->state != MODEL_CHANGE_WRITING)
        return;

    /* what was heard before this write is no verdict on it: heard again, or read */
    target->isWritten = 1;

    if (target->verified == MODEL_CHANGE_NOT_SYNCED)
        target->verified = MODEL_CHANGE_UNKNOWN;

    if (modelChangeNextWrite(change, change->head + 1) < change->targetCount)
    {
        change->state = MODEL_CHANGE_CALL;
        return;
    }

    modelChangeSync(change, nowMs);
}

static void modelChangeNotSent(ModelChange *change)
{
    if (change->state == MODEL_CHANGE_WRITING || change->state == MODEL_CHANGE_SENDING)
        change->state = MODEL_CHANGE_CALL;
    else if (change->state == MODEL_CHANGE_READING)
        change->state = MODEL_CHANGE_READ;
}

static void modelChangeDeadline(ModelChange *change, uint32_t nowMs, ModelChangeAction *action)
{
    if (modelChangeIsDue(change->endMs, nowMs))
    {
        modelChangeEnd(change, MODEL_CHANGE_FAILED, action);
        return;
    }

    if ((change->state == MODEL_CHANGE_WRITING || change->state == MODEL_CHANGE_READING ||
         change->state == MODEL_CHANGE_SENDING) &&
        modelChangeIsDue(change->deadlineMs, nowMs))
    {
        modelChangeNotSent(change);
        return;
    }

    if (change->state == MODEL_CHANGE_SYNC && modelChangeIsDue(change->deadlineMs, nowMs))
        modelChangeAfterSync(change, nowMs);
}

void ModelChange_Handle(ModelChange *change, const ModelChangeEvent *event, ModelChangeAction *action)
{
    ModelChangeTarget *target;

    Dc_memset(action, 0, sizeof(*action));
    action->type = MODEL_CHANGE_ACT_NONE;

    if (change->result != MODEL_CHANGE_OPEN)
        return;

    switch (event->type)
    {
    case MODEL_CHANGE_EV_TURN:
        modelChangeTurn(change, event->nowMs, action);
        break;

    case MODEL_CHANGE_EV_DEADLINE:
        modelChangeDeadline(change, event->nowMs, action);
        break;

    case MODEL_CHANGE_EV_CONFIRMED:
        modelChangeConfirmed(change, event->nowMs);
        break;

    case MODEL_CHANGE_EV_NOT_SENT:
        modelChangeNotSent(change);
        break;

    case MODEL_CHANGE_EV_HEARD:
        if (event->target >= change->targetCount)
            break;

        change->targets[event->target].verified = MODEL_CHANGE_NOT_SYNCED;

        if (event->isSynced)
            change->targets[event->target].verified = MODEL_CHANGE_SYNCED;

        if (modelChangeIsSynced(change))
            modelChangeEnd(change, MODEL_CHANGE_FINISHED, action);

        break;

    case MODEL_CHANGE_EV_WRITTEN:
        if (event->target >= change->targetCount)
            break;

        target = &change->targets[event->target];
        target->status = event->status;

        if (event->status != 0)
        {
            modelChangeEnd(change, MODEL_CHANGE_REFUSED, action);
            break;
        }

        /* nothing to read it back with: the device's SUCCESS is the verdict */
        if (!target->isReadable)
            target->verified = MODEL_CHANGE_SYNCED;

        if (modelChangeIsSynced(change))
            modelChangeEnd(change, MODEL_CHANGE_FINISHED, action);

        break;

    case MODEL_CHANGE_EV_SEND_STATUS:
        if (event->target >= change->sendCount)
            break;

        change->sends[event->target].status = event->status;

        if (event->status != 0)
            modelChangeEnd(change, MODEL_CHANGE_REFUSED, action);

        break;

    case MODEL_CHANGE_EV_END:
        if (event->result != MODEL_CHANGE_OPEN)
            modelChangeEnd(change, event->result, action);

        break;

    default:
        break;
    }
}

int ModelChange_IsOpen(const ModelChange *change)
{
    return change->result == MODEL_CHANGE_OPEN && change->targetCount > 0;
}

int ModelChange_WantsTurn(const ModelChange *change)
{
    return ModelChange_IsOpen(change) &&
           (change->state == MODEL_CHANGE_CALL || change->state == MODEL_CHANGE_READ);
}

int ModelChange_IsSending(const ModelChange *change)
{
    return ModelChange_IsOpen(change) && (change->state == MODEL_CHANGE_WRITING ||
                                          change->state == MODEL_CHANGE_READING ||
                                          change->state == MODEL_CHANGE_SENDING);
}

int ModelChange_Deadline(const ModelChange *change, uint32_t *atMs)
{
    if (!ModelChange_IsOpen(change))
        return 0;

    *atMs = change->endMs;

    if (change->state != MODEL_CHANGE_CALL && change->state != MODEL_CHANGE_READ &&
        (int32_t)(change->deadlineMs - change->endMs) < 0)
        *atMs = change->deadlineMs;

    return 1;
}
