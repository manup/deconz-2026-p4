/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_ACTOR_H
#define CORE_ACTOR_H

#include "dc_status.h"
#include "core.h"

/* Registers the actor on the core queue, which main.c creates and serves. */
DcStatus CoreActor_Init(const CoreSetup *setup);

/* Around another core queue actor's work with the core: before it the clocks read; after it the
   timer armed for the earliest deadline and the next row due submitted. */
void CoreActor_BeginCall(void);
void CoreActor_EndCall(void);

const ApiState *CoreActor_State(void);
const ApiWriteInputs *CoreActor_ApiWriteInputs(void);
const CoreClock *CoreActor_Clock(void);
const CoreDbSyncStats *CoreActor_DbSyncStats(void);

/* The last search's round, 0 before any, and when it began (*startWallMs unless it is 0). */
uint32_t CoreActor_SearchRound(uint64_t *startWallMs);
int CoreActor_IsUnlocked(void);
uint32_t CoreActor_JoiningSecondsLeft(void);

/* Called on the core queue as the events happen; 0 for none. An event's pointers are valid only
   during the call. */
typedef struct CoreActorWatchers
{
    void (*device)(void *context, const DeviceEvent *event);
    void (*model)(void *context, const ModelEvent *event);
    void (*apsDataRequest)(void *context, const NetDataRequest *request);
    void (*apsDataConfirm)(void *context, const NetDataConfirm *confirm);
    void (*apsDataIndication)(void *context, const NetDataIndication *indication);
    void (*alarm)(void *context, uint8_t alarmParts);
    void *context;
} CoreActorWatchers;

/* Before the runtime runs. */
void CoreActor_Watch(const CoreActorWatchers *watchers);

#endif /* CORE_ACTOR_H */
