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
#include "item_read.h"

void ItemRead_Init(ItemRead *read, int isRxOn)
{
    Dc_memset(read, 0, sizeof(*read));
    read->state = ITEM_READ_IDLE;
    read->isRxOn = isRxOn;
}

int ItemRead_IsDue(const ModelItem *item, const DeviceItem *beside, uint32_t nowMs)
{
    const DdfFunction *fn;
    uint32_t intervalMs;

    if (!beside->ddf || beside->isUnsupported)
        return 0;

    fn = &beside->ddf->read;

    /* legacy's getZclParam: a zcl:attr read names its attributes; a zcl:cmd read its cluster alone; a
       scripted function's read is its file's, which the device layer asks for */
    if (fn->fn != DDF_FN_SCRIPTED &&
        (!fn->hasCluster || (fn->fn != DDF_FN_ZCL_CMD && (fn->fn != DDF_FN_ZCL_ATTR || fn->atCount == 0))))
        return 0;

    /* none, or 0: legacy's 30 s (device_ddf_init.cpp) */
    intervalMs = ITEM_READ_INTERVAL_DEFAULT_S * 1000u;

    if (beside->ddf->refreshInterval > 0)
        intervalMs = (uint32_t)beside->ddf->refreshInterval * 1000u;

    if (beside->isReadForced)
        return 1;

    if (beside->isAnswered && nowMs - beside->answeredAtMs < intervalMs)
        return 0;

    return !item->isHeard || nowMs - item->heardAtMs >= intervalMs;
}

uint32_t ItemRead_RestMs(uint32_t quiet)
{
    uint32_t ms = ITEM_READ_REST_MS;
    uint32_t i;

    for (i = 1; i < quiet && ms < ITEM_READ_REST_MAX_MS; i++)
        ms *= 2;

    if (ms > ITEM_READ_REST_MAX_MS)
        ms = ITEM_READ_REST_MAX_MS;

    return ms;
}

void ItemRead_Heard(ItemRead *read)
{
    read->quiet = 0;
}

static void itemReadWait(ItemRead *read, uint32_t deadlineMs, ItemReadAction *action)
{
    read->deadlineMs = deadlineMs;
    action->type = ITEM_READ_ACT_WAIT;
    action->step = read->step;
    action->deadlineMs = deadlineMs;
}

/* The entry at head sent, or the visit done when none is left. */
static void itemReadNext(ItemRead *read, uint32_t nowMs, ItemReadAction *action)
{
    if (read->head >= read->count)
    {
        read->state = ITEM_READ_IDLE;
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

        read->restUntilMs = nowMs + ItemRead_RestMs(read->quiet);
        action->notes.isQuiet = 1;
        return;
    }

    read->step++;
    read->state = ITEM_READ_SENT;
    read->deadlineMs = nowMs + ITEM_READ_CONFIRM_WITHIN_MS;
    action->type = ITEM_READ_ACT_SEND;
    action->item = read->queue[read->head].item;
    action->step = read->step;
    action->deadlineMs = read->deadlineMs;
}

/* The read at head failed: tried again, or given up after its last attempt; then the next. */
static void itemReadFailed(ItemRead *read, uint32_t nowMs, ItemReadAction *action)
{
    ItemReadEntry *entry = &read->queue[read->head];

    entry->attempts++;

    if (entry->attempts >= ITEM_READ_ATTEMPTS)
    {
        action->notes.isGivenUp = 1;
        action->notes.item = entry->item;
        read->head++;

        /* nothing answered in this visit: the device is not answering, the rest waits */
        if (!read->isVisitAnswered)
            read->head = read->count;
    }

    itemReadNext(read, nowMs, action);
}

void ItemRead_Visit(ItemRead *read, const uint32_t *items, uint32_t count, uint32_t nowMs, ItemReadAction *action)
{
    uint32_t i;

    Dc_memset(action, 0, sizeof(*action));
    action->type = ITEM_READ_ACT_NONE;

    if (read->state != ITEM_READ_IDLE || count == 0 ||
        (read->quiet > 0 && (int32_t)(nowMs - read->restUntilMs) < 0))
        return;

    read->head = 0;
    read->count = 0;
    read->isVisitAnswered = 0;

    for (i = 0; i < count; i++)
    {
        if (read->count == ITEM_READ_QUEUE_MAX)
        {
            read->dropped += count - i;
            break;
        }

        read->queue[read->count].item = items[i];
        read->queue[read->count].attempts = 0;
        read->count++;
    }

    itemReadNext(read, nowMs, action);
}

void ItemRead_Handle(ItemRead *read, const ItemReadEvent *event, ItemReadAction *action)
{
    uint32_t answerMs = ITEM_READ_ANSWER_RX_OFF_MS;

    Dc_memset(action, 0, sizeof(*action));
    action->type = ITEM_READ_ACT_NONE;

    if (read->isRxOn)
        answerMs = ITEM_READ_ANSWER_RX_ON_MS;

    if (read->state == ITEM_READ_IDLE || (event->type != ITEM_READ_EV_DEADLINE && event->step != read->step))
    {
        read->stale++;
        return;
    }

    switch (event->type)
    {
    case ITEM_READ_EV_DEADLINE:
        if ((int32_t)(event->nowMs - read->deadlineMs) < 0)
            break;

        if (read->state == ITEM_READ_WAIT)
            itemReadNext(read, event->nowMs, action);
        else
            itemReadFailed(read, event->nowMs, action);

        break;

    case ITEM_READ_EV_CONFIRMED:
        if (read->state != ITEM_READ_SENT)
        {
            read->stale++;
            break;
        }

        read->state = ITEM_READ_ANSWER;
        itemReadWait(read, event->nowMs + answerMs, action);
        break;

    case ITEM_READ_EV_NOT_SENT:
        if (read->state != ITEM_READ_SENT && read->state != ITEM_READ_ANSWER)
        {
            read->stale++;
            break;
        }

        itemReadFailed(read, event->nowMs, action);
        break;

    case ITEM_READ_EV_BUSY:
        if (read->state != ITEM_READ_SENT)
        {
            read->stale++;
            break;
        }

        /* legacy counts a request not enqueued as an attempt, and waits the answer's time */
        read->queue[read->head].attempts++;

        if (read->queue[read->head].attempts >= ITEM_READ_ATTEMPTS)
        {
            action->notes.isGivenUp = 1;
            action->notes.item = read->queue[read->head].item;
            read->head++;
        }

        read->state = ITEM_READ_WAIT;
        itemReadWait(read, event->nowMs + answerMs, action);
        break;

    case ITEM_READ_EV_HELD:
        if (read->state != ITEM_READ_SENT)
        {
            read->stale++;
            break;
        }

        read->state = ITEM_READ_WAIT;
        itemReadWait(read, event->nowMs + answerMs, action);
        break;

    case ITEM_READ_EV_ANSWERED:
        /* an answer ahead of its confirm is taken, as legacy's busy state takes it */
        if (read->state != ITEM_READ_SENT && read->state != ITEM_READ_ANSWER)
        {
            read->stale++;
            break;
        }

        read->isVisitAnswered = 1;
        action->notes.isAnswered = 1;
        action->notes.isUnsupported = event->isUnsupported;
        action->notes.item = read->queue[read->head].item;
        read->head++;
        itemReadNext(read, event->nowMs, action);
        break;

    default:
        read->stale++;
        break;
    }
}

void ItemRead_Moved(ItemRead *read, uint32_t first, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < read->count; i++)
    {
        if (read->queue[i].item >= first + count)
            read->queue[i].item -= count;
    }
}

int ItemRead_IsRunning(const ItemRead *read)
{
    return read->state != ITEM_READ_IDLE;
}

int ItemRead_Deadline(const ItemRead *read, uint32_t *atMs)
{
    if (read->state == ITEM_READ_IDLE)
        return 0;

    *atMs = read->deadlineMs;
    return 1;
}

int ItemRead_IsWaiting(const ItemRead *read)
{
    return read->state == ITEM_READ_SENT || read->state == ITEM_READ_ANSWER;
}
