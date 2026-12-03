/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A state change over any sequence of events, at any time, with sends or without, its
   targets given up before its sends are out as a later request takes them over.

   Held: a send names a send of the change, a write or a read a target of it, a write
   never a target its sends set, and each leaves it sending; a change that ended
   sends nothing and stays ended; an open change always has a deadline, never later than
   its own end; and a change ends: from any point, deadlines alone end it by its
   timeout. */

#include "dc_mem.h"
#include "fuzz.h"
#include "state_change.h"

#define FUZZ_CHANGE_EVENTS 256

static void fuzzCheck(const StateChange *change, const StateChangeAction *action, StateChangeResult before,
                      StateChangeEventType type)
{
    uint32_t atMs;
    uint32_t i;

    FUZZ_REQUIRE(change->targetCount <= STATE_CHANGE_TARGET_MAX);
    FUZZ_REQUIRE(!StateChange_IsOpen(change) || StateChange_Deadline(change, &atMs));
    FUZZ_REQUIRE(!StateChange_IsOpen(change) || (int32_t)(atMs - change->endMs) <= 0);

    if (before != STATE_CHANGE_OPEN)
        FUZZ_REQUIRE(change->result == before && action->type == STATE_CHANGE_ACT_NONE && !action->isDone);

    if (action->type == STATE_CHANGE_ACT_SEND)
        FUZZ_REQUIRE(action->target < change->sendCount && StateChange_IsSending(change));
    else if (action->type != STATE_CHANGE_ACT_NONE)
        FUZZ_REQUIRE(action->target < change->targetCount && StateChange_IsSending(change));

    /* a target the sends set is read back, never written */
    if (action->type == STATE_CHANGE_ACT_WRITE)
        FUZZ_REQUIRE(!change->targets[action->target].isBySend);

    FUZZ_REQUIRE(action->isDone == (before == STATE_CHANGE_OPEN && change->result != STATE_CHANGE_OPEN));

    /* sends alone are done only once each is confirmed, or told they are */
    if (change->targetCount == 0 && action->isDone && change->result == STATE_CHANGE_FINISHED &&
        type != STATE_CHANGE_EV_END)
    {
        for (i = 0; i < change->sendCount && i < STATE_CHANGE_SEND_MAX; i++)
            FUZZ_REQUIRE(change->sends[i].isSent);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    StateChangeSpec spec;
    StateChange change;
    StateChangeAction action;
    StateChangeEvent event;
    StateChangeResult before;
    FuzzInput in;
    uint32_t nowMs;
    uint32_t count;
    uint32_t steps;
    uint32_t i;
    uint8_t choice;

    Fuzz_Begin(&in, data, size);
    Dc_memset(&spec, 0, sizeof(spec));
    nowMs = (uint32_t)Fuzz_Byte(&in) << 24;
    count = Fuzz_Byte(&in) % (STATE_CHANGE_TARGET_MAX + 1);
    spec.targetCount = count;
    choice = Fuzz_Byte(&in);

    for (i = 0; i < STATE_CHANGE_TARGET_MAX; i++)
        spec.isReadable[i] = (choice >> i) & 1;

    choice = Fuzz_Byte(&in);

    for (i = 0; i < STATE_CHANGE_TARGET_MAX; i++)
        spec.isBySend[i] = (choice >> i) & 1;

    spec.sendCount = Fuzz_Byte(&in) % (STATE_CHANGE_SEND_MAX + 2);

    /* a change of no target is one of sends alone */
    if (count == 0 && spec.sendCount == 0)
        spec.sendCount = 1;
    spec.isVerifyFirst = Fuzz_Byte(&in) & 1;
    spec.stateTimeoutMs = (uint32_t)Fuzz_Byte(&in) * 100u;
    spec.moveMs = (uint32_t)Fuzz_Byte(&in) * 1000u;
    spec.changeMs = (uint32_t)Fuzz_Byte(&in) * 1000u;
    StateChange_Start(&change, &spec, nowMs);

    for (steps = 0; steps < FUZZ_CHANGE_EVENTS && !Fuzz_AtEnd(&in); steps++)
    {
        choice = Fuzz_Byte(&in);
        nowMs += (uint32_t)Fuzz_Byte(&in) * 100u;
        before = change.result;

        if (choice % 9 == 8)
        {
            if (!StateChange_IsSentOnce(&change))
                StateChange_DropTargets(&change);

            Dc_memset(&action, 0, sizeof(action));
            fuzzCheck(&change, &action, before, STATE_CHANGE_EV_TURN);
            continue;
        }

        Dc_memset(&event, 0, sizeof(event));
        event.type = (StateChangeEventType)(1 + choice % 8);
        event.nowMs = nowMs;
        event.target = (choice >> 3) % (STATE_CHANGE_TARGET_MAX + 1);
        event.isSynced = (choice >> 7) & 1;
        event.status = (uint8_t)(((choice >> 6) & 1) * 0x87);
        event.result = (StateChangeResult)((choice >> 4) % 7);
        before = change.result;
        StateChange_Handle(&change, &event, &action);
        fuzzCheck(&change, &action, before, event.type);
    }

    /* deadlines alone end it, and by its timeout */
    for (i = 0; StateChange_IsOpen(&change) && i < 4; i++)
    {
        uint32_t atMs;

        FUZZ_REQUIRE(StateChange_Deadline(&change, &atMs));
        Dc_memset(&event, 0, sizeof(event));
        event.type = STATE_CHANGE_EV_DEADLINE;
        event.nowMs = change.endMs;
        before = change.result;
        StateChange_Handle(&change, &event, &action);
        fuzzCheck(&change, &action, before, event.type);
    }

    FUZZ_REQUIRE(!StateChange_IsOpen(&change));
    return 0;
}
