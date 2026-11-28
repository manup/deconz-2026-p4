/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_gateway: PUT /config's unlock and its end, and a sensor search's rounds, a new
   one only when joining was closed, as legacy's searchNewSensors keeps what it found. */

#include "harness.h"
#include "dc_mem.h"
#include "core_gateway.h"

static CoreGateway s_gateway;

static void testUnlock(void)
{
    Dc_memset(&s_gateway, 0, sizeof(s_gateway));
    CHECK(!CoreGateway_IsUnlocked(&s_gateway, 0), "locked at the start");
    CoreGateway_Unlock(&s_gateway, 60, 0xfffff000u);
    CHECK(CoreGateway_IsUnlocked(&s_gateway, 0xfffff000u + 59999u) &&
              !CoreGateway_IsUnlocked(&s_gateway, 0xfffff000u + 60000u),
          "unlocked for its seconds, across the clock's wrap");
    CoreGateway_Unlock(&s_gateway, 0, 0xfffff000u);
    CHECK(!CoreGateway_IsUnlocked(&s_gateway, 0xfffff000u), "0 locks it");
}

static void testSearch(void)
{
    Dc_memset(&s_gateway, 0, sizeof(s_gateway));
    CoreGateway_Searched(&s_gateway, 1, 1000);
    CHECK(s_gateway.searchRound == 1 && s_gateway.searchStartMs == 1000,
          "the first search a round of its own, though joining was open for another reason");
    CoreGateway_Searched(&s_gateway, 1, 2000);
    CHECK(s_gateway.searchRound == 1 && s_gateway.searchStartMs == 1000,
          "a search asked again while joining is open: the same round, what it found kept");
    CoreGateway_Searched(&s_gateway, 0, 3000);
    CHECK(s_gateway.searchRound == 2 && s_gateway.searchStartMs == 3000,
          "joining closed since: a new round, the last one's found forgotten");
}

int main(void)
{
    testUnlock();
    testSearch();
    return Harness_Finish("unit.core_gateway");
}
