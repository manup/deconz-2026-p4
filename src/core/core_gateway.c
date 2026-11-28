/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_gateway.h"

void CoreGateway_Unlock(CoreGateway *gateway, uint32_t seconds, uint32_t nowMs)
{
    gateway->isUnlocked = seconds > 0;
    gateway->unlockedUntilMs = nowMs + seconds * 1000u;
}

int CoreGateway_IsUnlocked(const CoreGateway *gateway, uint32_t nowMs)
{
    return gateway->isUnlocked && (int32_t)(gateway->unlockedUntilMs - nowMs) > 0;
}

void CoreGateway_Searched(CoreGateway *gateway, int wasOpen, uint64_t wallMs)
{
    if (wasOpen && gateway->searchRound != 0)
        return;

    gateway->searchRound++;
    gateway->searchStartMs = wallMs;
}

uint32_t CoreGateway_Round(const CoreGateway *gateway, uint64_t *startMs)
{
    if (startMs)
        *startMs = gateway->searchStartMs;

    return gateway->searchRound;
}
