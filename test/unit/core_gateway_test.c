/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_gateway: the joining window network 0 reports and the seconds it has left, PUT
   /config's unlock and its end, and a sensor search's rounds, a new one only when joining was
   closed, as deCONZ v2's searchNewSensors keeps what it found. */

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

static void testPermit(void)
{
    Dc_memset(&s_gateway, 0, sizeof(s_gateway));
    CHECK(CoreGateway_PermitLeft(&s_gateway, 0) == 0, "closed at the start");
    CoreGateway_Permitted(&s_gateway, 60, 0xfffff000u);
    CHECK(CoreGateway_PermitLeft(&s_gateway, 0xfffff000u) == 60 &&
              CoreGateway_PermitLeft(&s_gateway, 0xfffff001u) == 60,
          "open 60 s, a part of a second rounded up");
    CHECK(CoreGateway_PermitLeft(&s_gateway, 0xfffff000u + 59000u) == 1,
          "one second left after the millisecond clock wrapped");
    CHECK(CoreGateway_PermitLeft(&s_gateway, 0xfffff000u + 60000u) == 0, "0 at its end");
    CHECK(CoreGateway_PermitLeft(&s_gateway, 0xfffff000u + 120000u) == 0, "0 a minute after its end");
    CoreGateway_Permitted(&s_gateway, 30, 1000);
    CHECK(CoreGateway_PermitLeft(&s_gateway, 1000) == 30, "a new window replaces the one before");
    CoreGateway_Permitted(&s_gateway, 0, 1000);
    CHECK(CoreGateway_PermitLeft(&s_gateway, 1000) == 0 && CoreGateway_PermitLeft(&s_gateway, 1000u + 0x80000000u) == 0,
          "0 seconds closes it, also half the clock's range later, where only the closed flag says so");
}

static void testSearch(void)
{
    uint64_t startMs = 0;

    Dc_memset(&s_gateway, 0, sizeof(s_gateway));
    CoreGateway_Searched(&s_gateway, 1, 1000);
    CHECK(CoreGateway_Round(&s_gateway, &startMs) == 1 && startMs == 1000,
          "the first search a round of its own, though joining was open for another reason");
    CoreGateway_Searched(&s_gateway, 1, 2000);
    CHECK(CoreGateway_Round(&s_gateway, &startMs) == 1 && startMs == 1000,
          "a search asked again while joining is open: the same round, what it found kept");
    CoreGateway_Searched(&s_gateway, 0, 3000);
    CHECK(CoreGateway_Round(&s_gateway, &startMs) == 2 && startMs == 3000 && CoreGateway_Round(&s_gateway, 0) == 2,
          "joining closed since: a new round, the last one's found forgotten");
}

int main(void)
{
    testUnlock();
    testPermit();
    testSearch();
    return Harness_Finish("unit.core_gateway");
}
