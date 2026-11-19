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

void ModelChange_Start(ModelChange *change, const uint8_t *isReadable, uint32_t count, int isVerifyFirst,
                       uint32_t stateMs, uint32_t changeMs, uint32_t nowMs)
{
    uint32_t i;

    Dc_memset(change, 0, sizeof(*change));

    if (count > MODEL_CHANGE_TARGET_MAX)
        count = MODEL_CHANGE_TARGET_MAX;

    if (stateMs == 0)
        stateMs = MODEL_CHANGE_STATE_MS;

    if (changeMs == 0)
        changeMs = MODEL_CHANGE_TIMEOUT_MS;

    change->targetCount = count;
    change->stateMs = stateMs;
    change->endMs = nowMs + changeMs;
    change->result = MODEL_CHANGE_OPEN;

    for (i = 0; i < count; i++)
        change->targets[i].isReadable = isReadable[i] != 0;

    change->state = MODEL_CHANGE_CALL;

    if (isVerifyFirst)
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

/* The first target from `from` on not at its value and not written since the last call;
   targetCount when none. */
static uint32_t modelChangeNextWrite(const ModelChange *change, uint32_t from)
{
    uint32_t i;

    for (i = from; i < change->targetCount; i++)
    {
        if (change->targets[i].verified != MODEL_CHANGE_SYNCED && !change->targets[i].isWritten)
            return i;
    }

    return change->targetCount;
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
   nor answered, is written again, as legacy calls its function again; else one not heard
   is read. */
static void modelChangeAfterSync(ModelChange *change, uint32_t nowMs)
{
    int isWriteDue = 0;
    uint32_t i;

    for (i = 0; i < change->targetCount; i++)
    {
        ModelChangeTarget *target = &change->targets[i];

        if (target->verified == MODEL_CHANGE_NOT_SYNCED ||
            (target->verified == MODEL_CHANGE_UNKNOWN && !target->isReadable))
        {
            target->verified = MODEL_CHANGE_UNKNOWN;
            target->isWritten = 0;
            isWriteDue = 1;
        }
    }

    if (isWriteDue)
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

    if (change->state == MODEL_CHANGE_READING)
    {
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
    if (change->state == MODEL_CHANGE_WRITING)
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

    if ((change->state == MODEL_CHANGE_WRITING || change->state == MODEL_CHANGE_READING) &&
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
    return ModelChange_IsOpen(change) &&
           (change->state == MODEL_CHANGE_WRITING || change->state == MODEL_CHANGE_READING);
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
