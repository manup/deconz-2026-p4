/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A device's reads over any sequence of visits and events, of the current step or of
   older ones, at any time.

   Held: a send always comes with a new step, one past the last, and names an item of
   the visit; the item read now stays within the visit; a running visit always has a
   deadline; an event of another step changes nothing but the stale count; and a visit
   ends: from any point, deadlines alone bring it to its end within three for each of
   its items. */

#include "dc_mem.h"
#include "fuzz.h"
#include "item_read.h"

#define FUZZ_READ_EVENTS 256

static uint32_t s_items[ITEM_READ_QUEUE_MAX + 4];

static void fuzzCheck(const ItemRead *read, const ItemReadAction *action, uint32_t stepBefore, uint32_t count)
{
    uint32_t atMs;

    FUZZ_REQUIRE(read->head <= read->count && read->count <= ITEM_READ_QUEUE_MAX);
    FUZZ_REQUIRE(!ItemRead_IsRunning(read) || ItemRead_Deadline(read, &atMs));

    if (action->type == ITEM_READ_ACT_SEND)
    {
        FUZZ_REQUIRE(action->step == stepBefore + 1 && read->step == action->step);
        FUZZ_REQUIRE(action->item >= 100 && action->item < 100 + count);
    }
    else
    {
        FUZZ_REQUIRE(read->step == stepBefore);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ItemRead read;
    ItemReadAction action;
    ItemReadEvent event;
    FuzzInput in;
    uint32_t nowMs = 0;
    uint32_t count = 1;
    uint32_t steps;
    uint32_t stepBefore;
    uint32_t staleBefore;
    uint32_t i;
    uint8_t choice;

    for (i = 0; i < ITEM_READ_QUEUE_MAX + 4; i++)
        s_items[i] = 100 + i;

    Fuzz_Begin(&in, data, size);
    ItemRead_Init(&read, Fuzz_Byte(&in) & 1);

    for (steps = 0; steps < FUZZ_READ_EVENTS && !Fuzz_AtEnd(&in); steps++)
    {
        choice = Fuzz_Byte(&in);
        nowMs += (uint32_t)Fuzz_Byte(&in) * 200u;
        stepBefore = read.step;

        if ((choice & 7) == 7)
        {
            /* a visit while one runs is refused, and the running one's items stand */
            if (!ItemRead_IsRunning(&read))
                count = 1 + Fuzz_Byte(&in) % (ITEM_READ_QUEUE_MAX + 4);

            ItemRead_Visit(&read, s_items, count, nowMs, &action);
            fuzzCheck(&read, &action, stepBefore, count);
            continue;
        }

        Dc_memset(&event, 0, sizeof(event));
        event.type = (ItemReadEventType)(1 + (choice & 7) % 5);
        event.nowMs = nowMs;
        event.step = read.step - ((choice >> 3) & 1);
        event.isUnsupported = (choice >> 4) & 1;
        staleBefore = read.stale;
        ItemRead_Handle(&read, &event, &action);
        fuzzCheck(&read, &action, stepBefore, count);

        if (event.type != ITEM_READ_EV_DEADLINE && event.step != stepBefore)
            FUZZ_REQUIRE(read.stale == staleBefore + 1 && action.type == ITEM_READ_ACT_NONE);
    }

    /* deadlines alone end the visit */
    for (i = 0; ItemRead_IsRunning(&read) && i < 3 * ITEM_READ_QUEUE_MAX + 1; i++)
    {
        Dc_memset(&event, 0, sizeof(event));
        event.type = ITEM_READ_EV_DEADLINE;
        nowMs += ITEM_READ_CONFIRM_WITHIN_MS;
        event.nowMs = nowMs;
        stepBefore = read.step;
        ItemRead_Handle(&read, &event, &action);
        fuzzCheck(&read, &action, stepBefore, count);
    }

    FUZZ_REQUIRE(!ItemRead_IsRunning(&read));
    return 0;
}
