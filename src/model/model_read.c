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
#include "model_read.h"

void ModelRead_Init(ModelRead *read, int isRxOn)
{
    Dc_memset(read, 0, sizeof(*read));
    read->state = MODEL_READ_IDLE;
    read->isRxOn = isRxOn;
}

int ModelRead_IsDue(const ModelItem *item, uint32_t nowMs)
{
    const DdfFunction *fn;
    uint32_t intervalMs;

    if (!item->ddf || item->isUnsupported)
        return 0;

    fn = &item->ddf->read;

    if (fn->fn != DDF_FN_ZCL_ATTR || !fn->hasCluster || fn->atCount == 0)
        return 0;

    /* none, or 0: legacy's 30 s (device_ddf_init.cpp) */
    intervalMs = MODEL_READ_INTERVAL_DEFAULT_S * 1000u;

    if (item->ddf->refreshInterval > 0)
        intervalMs = (uint32_t)item->ddf->refreshInterval * 1000u;

    if (item->isAnswered && nowMs - item->answeredAtMs < intervalMs)
        return 0;

    return !item->isHeard || nowMs - item->heardAtMs >= intervalMs;
}

uint32_t ModelRead_RestMs(uint32_t quiet)
{
    uint32_t ms = MODEL_READ_REST_MS;
    uint32_t i;

    for (i = 1; i < quiet && ms < MODEL_READ_REST_MAX_MS; i++)
        ms *= 2;

    if (ms > MODEL_READ_REST_MAX_MS)
        ms = MODEL_READ_REST_MAX_MS;

    return ms;
}

void ModelRead_Heard(ModelRead *read)
{
    read->quiet = 0;
}

static void modelReadWait(ModelRead *read, uint32_t deadlineMs, ModelReadAction *action)
{
    read->deadlineMs = deadlineMs;
    action->type = MODEL_READ_ACT_WAIT;
    action->step = read->step;
    action->deadlineMs = deadlineMs;
}

/* The entry at head sent, or the visit done when none is left. */
static void modelReadNext(ModelRead *read, uint32_t nowMs, ModelReadAction *action)
{
    if (read->head >= read->count)
    {
        read->state = MODEL_READ_IDLE;
        read->head = 0;
        read->count = 0;
        action->notes.isVisitDone = 1;

        if (read->isVisitAnswered)
        {
            read->quiet = 0;
            return;
        }

        if (read->quiet < 0xffffffffu)
            read->quiet++;

        read->restUntilMs = nowMs + ModelRead_RestMs(read->quiet);
        action->notes.isQuiet = 1;
        return;
    }

    read->step++;
    read->state = MODEL_READ_SENT;
    read->deadlineMs = nowMs + MODEL_READ_CONFIRM_WITHIN_MS;
    action->type = MODEL_READ_ACT_SEND;
    action->item = read->queue[read->head].item;
    action->step = read->step;
    action->deadlineMs = read->deadlineMs;
}

/* The read at head failed: tried again, or given up after its last attempt; then the next. */
static void modelReadFailed(ModelRead *read, uint32_t nowMs, ModelReadAction *action)
{
    ModelReadEntry *entry = &read->queue[read->head];

    entry->attempts++;

    if (entry->attempts >= MODEL_READ_ATTEMPTS)
    {
        action->notes.isGivenUp = 1;
        action->notes.item = entry->item;
        read->head++;

        /* nothing answered in this visit: the device is not answering, the rest waits */
        if (!read->isVisitAnswered)
            read->head = read->count;
    }

    modelReadNext(read, nowMs, action);
}

void ModelRead_Visit(ModelRead *read, const uint32_t *items, uint32_t count, uint32_t nowMs, ModelReadAction *action)
{
    uint32_t i;

    Dc_memset(action, 0, sizeof(*action));
    action->type = MODEL_READ_ACT_NONE;

    if (read->state != MODEL_READ_IDLE || count == 0 ||
        (read->quiet > 0 && (int32_t)(nowMs - read->restUntilMs) < 0))
        return;

    read->head = 0;
    read->count = 0;
    read->isVisitAnswered = 0;

    for (i = 0; i < count; i++)
    {
        if (read->count == MODEL_READ_QUEUE_MAX)
        {
            read->dropped += count - i;
            break;
        }

        read->queue[read->count].item = items[i];
        read->queue[read->count].attempts = 0;
        read->count++;
    }

    modelReadNext(read, nowMs, action);
}

void ModelRead_Handle(ModelRead *read, const ModelReadEvent *event, ModelReadAction *action)
{
    uint32_t answerMs = MODEL_READ_ANSWER_RX_OFF_MS;

    Dc_memset(action, 0, sizeof(*action));
    action->type = MODEL_READ_ACT_NONE;

    if (read->isRxOn)
        answerMs = MODEL_READ_ANSWER_RX_ON_MS;

    if (read->state == MODEL_READ_IDLE || (event->type != MODEL_READ_EV_DEADLINE && event->step != read->step))
    {
        read->stale++;
        return;
    }

    switch (event->type)
    {
    case MODEL_READ_EV_DEADLINE:
        if ((int32_t)(event->nowMs - read->deadlineMs) < 0)
            break;

        if (read->state == MODEL_READ_WAIT)
            modelReadNext(read, event->nowMs, action);
        else
            modelReadFailed(read, event->nowMs, action);

        break;

    case MODEL_READ_EV_CONFIRMED:
        if (read->state != MODEL_READ_SENT)
        {
            read->stale++;
            break;
        }

        read->state = MODEL_READ_ANSWER;
        modelReadWait(read, event->nowMs + answerMs, action);
        break;

    case MODEL_READ_EV_NOT_SENT:
        if (read->state != MODEL_READ_SENT && read->state != MODEL_READ_ANSWER)
        {
            read->stale++;
            break;
        }

        modelReadFailed(read, event->nowMs, action);
        break;

    case MODEL_READ_EV_BUSY:
        if (read->state != MODEL_READ_SENT)
        {
            read->stale++;
            break;
        }

        /* legacy counts a request not enqueued as an attempt, and waits the answer's time */
        read->queue[read->head].attempts++;

        if (read->queue[read->head].attempts >= MODEL_READ_ATTEMPTS)
        {
            action->notes.isGivenUp = 1;
            action->notes.item = read->queue[read->head].item;
            read->head++;
        }

        read->state = MODEL_READ_WAIT;
        modelReadWait(read, event->nowMs + answerMs, action);
        break;

    case MODEL_READ_EV_ANSWERED:
        /* an answer ahead of its confirm is taken, as legacy's busy state takes it */
        if (read->state != MODEL_READ_SENT && read->state != MODEL_READ_ANSWER)
        {
            read->stale++;
            break;
        }

        read->isVisitAnswered = 1;
        action->notes.isAnswered = 1;
        action->notes.isUnsupported = event->isUnsupported;
        action->notes.item = read->queue[read->head].item;
        read->head++;
        modelReadNext(read, event->nowMs, action);
        break;

    default:
        read->stale++;
        break;
    }
}

void ModelRead_Moved(ModelRead *read, uint32_t first, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < read->count; i++)
    {
        if (read->queue[i].item >= first + count)
            read->queue[i].item -= count;
    }
}

int ModelRead_IsRunning(const ModelRead *read)
{
    return read->state != MODEL_READ_IDLE;
}

int ModelRead_Deadline(const ModelRead *read, uint32_t *atMs)
{
    if (read->state == MODEL_READ_IDLE)
        return 0;

    *atMs = read->deadlineMs;
    return 1;
}

int ModelRead_IsWaiting(const ModelRead *read)
{
    return read->state == MODEL_READ_SENT || read->state == MODEL_READ_ANSWER;
}
