/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A state change over any sequence of events, at any time, with sends or without.

   Held: a send names a send of the change, a write or a read a target of it, a write
   never a target its sends set, and each leaves it sending; a change that ended
   sends nothing and stays ended; an open change always has a deadline, never later than
   its own end; and a change ends: from any point, deadlines alone end it by its
   timeout. */

#include <string.h>
#include "fuzz.h"
#include "model_change.h"

#define FUZZ_CHANGE_EVENTS 256

static void fuzzCheck(const ModelChange *change, const ModelChangeAction *action, ModelChangeResult before)
{
    uint32_t atMs;

    FUZZ_REQUIRE(change->targetCount <= MODEL_CHANGE_TARGET_MAX);
    FUZZ_REQUIRE(!ModelChange_IsOpen(change) || ModelChange_Deadline(change, &atMs));
    FUZZ_REQUIRE(!ModelChange_IsOpen(change) || (int32_t)(atMs - change->endMs) <= 0);

    if (before != MODEL_CHANGE_OPEN)
        FUZZ_REQUIRE(change->result == before && action->type == MODEL_CHANGE_ACT_NONE && !action->isDone);

    if (action->type == MODEL_CHANGE_ACT_SEND)
        FUZZ_REQUIRE(action->target < change->sendCount && ModelChange_IsSending(change));
    else if (action->type != MODEL_CHANGE_ACT_NONE)
        FUZZ_REQUIRE(action->target < change->targetCount && ModelChange_IsSending(change));

    /* a target the sends set is read back, never written */
    if (action->type == MODEL_CHANGE_ACT_WRITE)
        FUZZ_REQUIRE(!change->targets[action->target].isBySend);

    FUZZ_REQUIRE(action->isDone == (before == MODEL_CHANGE_OPEN && change->result != MODEL_CHANGE_OPEN));
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ModelChangeSpec spec;
    ModelChange change;
    ModelChangeAction action;
    ModelChangeEvent event;
    ModelChangeResult before;
    FuzzInput in;
    uint32_t nowMs;
    uint32_t count;
    uint32_t steps;
    uint32_t i;
    uint8_t choice;

    Fuzz_Begin(&in, data, size);
    memset(&spec, 0, sizeof(spec));
    nowMs = (uint32_t)Fuzz_Byte(&in) << 24;
    count = 1 + Fuzz_Byte(&in) % MODEL_CHANGE_TARGET_MAX;
    spec.targetCount = count;
    choice = Fuzz_Byte(&in);

    for (i = 0; i < MODEL_CHANGE_TARGET_MAX; i++)
        spec.isReadable[i] = (choice >> i) & 1;

    choice = Fuzz_Byte(&in);

    for (i = 0; i < MODEL_CHANGE_TARGET_MAX; i++)
        spec.isBySend[i] = (choice >> i) & 1;

    spec.sendCount = Fuzz_Byte(&in) % (MODEL_CHANGE_SEND_MAX + 2);
    spec.isVerifyFirst = Fuzz_Byte(&in) & 1;
    spec.stateMs = (uint32_t)Fuzz_Byte(&in) * 100u;
    spec.changeMs = (uint32_t)Fuzz_Byte(&in) * 1000u;
    ModelChange_Start(&change, &spec, nowMs);

    for (steps = 0; steps < FUZZ_CHANGE_EVENTS && !Fuzz_AtEnd(&in); steps++)
    {
        choice = Fuzz_Byte(&in);
        nowMs += (uint32_t)Fuzz_Byte(&in) * 100u;
        memset(&event, 0, sizeof(event));
        event.type = (ModelChangeEventType)(1 + choice % 8);
        event.nowMs = nowMs;
        event.target = (choice >> 3) % (MODEL_CHANGE_TARGET_MAX + 1);
        event.isSynced = (choice >> 7) & 1;
        event.status = (uint8_t)(((choice >> 6) & 1) * 0x87);
        event.result = (ModelChangeResult)((choice >> 4) % 7);
        before = change.result;
        ModelChange_Handle(&change, &event, &action);
        fuzzCheck(&change, &action, before);
    }

    /* deadlines alone end it, and by its timeout */
    for (i = 0; ModelChange_IsOpen(&change) && i < 4; i++)
    {
        uint32_t atMs;

        FUZZ_REQUIRE(ModelChange_Deadline(&change, &atMs));
        memset(&event, 0, sizeof(event));
        event.type = MODEL_CHANGE_EV_DEADLINE;
        event.nowMs = change.endMs;
        before = change.result;
        ModelChange_Handle(&change, &event, &action);
        fuzzCheck(&change, &action, before);
    }

    FUZZ_REQUIRE(!ModelChange_IsOpen(&change));
    return 0;
}
