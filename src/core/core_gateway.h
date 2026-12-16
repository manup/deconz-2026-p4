/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_GATEWAY_H
#define CORE_GATEWAY_H

/* The gateway's windows: joining open as network 0 last reported it (NET_M_JOINING), the unlock
   of PUT /config, which lets any host make a key until it ends, and the rounds of a sensor search,
   which GET /sensors/new reports. Pure: the caller's state and clocks. */

#include <stdint.h>

typedef struct CoreGateway
{
    uint8_t isPermitting;
    uint32_t permitUntilMs;                 /* by the monotonic clock */
    uint8_t isUnlocked;
    uint32_t unlockedUntilMs;               /* by the monotonic clock */
    uint32_t searchRound;                   /* 0 before any search */
    uint64_t searchStartMs;                 /* by the wall clock, the round's start */
} CoreGateway;

/* Network 0 reported joining open for seconds from nowMs; 0: closed. */
void CoreGateway_Permitted(CoreGateway *gateway, uint32_t seconds, uint32_t nowMs);

/* The seconds joining stays open at nowMs, rounded up; 0 when closed or past its end. */
uint32_t CoreGateway_PermitLeft(const CoreGateway *gateway, uint32_t nowMs);

/* Unlocked for seconds from nowMs; 0 locks it. */
void CoreGateway_Unlock(CoreGateway *gateway, uint32_t seconds, uint32_t nowMs);

/* 1 while the unlock lasts at nowMs. */
int CoreGateway_IsUnlocked(const CoreGateway *gateway, uint32_t nowMs);

/* A search opened joining, wasOpen whether joining was open before it: a new round begun at
   wallMs, unless one is still open. */
void CoreGateway_Searched(CoreGateway *gateway, int wasOpen, uint64_t wallMs);

/* The last search's round, 0 before any, and its start (*startMs unless startMs is 0). */
uint32_t CoreGateway_Round(const CoreGateway *gateway, uint64_t *startMs);

#endif /* CORE_GATEWAY_H */
