/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/platform's Pl_UtcOffset on POSIX: the system's zone as TZ names it, UTC, and
   Central European time with its summer time; across a year's end. */

#define _POSIX_C_SOURCE 200809L

#include <stdlib.h>
#include "harness.h"
#include "pl.h"

#define TEST_2026 1767225600                 /* 2026-01-01T00:00:00Z */

static int32_t testOffset(int64_t utcS)
{
    int32_t offset = -1;

    if (Pl_UtcOffset(utcS, &offset) != DC_OK)
        return -1;

    return offset;
}

int main(void)
{
    CHECK(setenv("TZ", "UTC0", 1) == 0 && testOffset(TEST_2026) == 0, "UTC: none");
    CHECK(setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1) == 0, "Central European time, as Berlin's zone names it");
    CHECK(testOffset(TEST_2026 + 10 * 86400) == 3600, "in January: an hour ahead");
    CHECK(testOffset(TEST_2026 + 87 * 86400 + 3599) == 3600 && testOffset(TEST_2026 + 87 * 86400 + 3600) == 7200,
          "summer time from March 29 01:00 UTC to the second: two hours");
    CHECK(testOffset(TEST_2026 - 1) == 3600, "a second before the year's end in UTC, already the next day locally");
    CHECK(setenv("TZ", "<-03>3", 1) == 0 && testOffset(TEST_2026) == -10800,
          "west of Greenwich, at UTC's new year still the old year locally: behind");
    return Harness_Finish("unit.pl_time");
}
