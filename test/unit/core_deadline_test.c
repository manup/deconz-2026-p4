/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_deadline: the earliest of several deadlines across the wrap of the millisecond
   clock, and a wall-clock second turned into a monotonic time, clamped to a day. */

#include "harness.h"
#include "core_deadline.h"

static void testTake(void)
{
    CoreDeadline deadline = { 0, 0 };

    CoreDeadline_KeepEarlier(&deadline, 0xfffff000u);
    CHECK(deadline.isSet && deadline.atMs == 0xfffff000u, "the first deadline is taken");
    CoreDeadline_KeepEarlier(&deadline, 0x00000100u);
    CHECK(deadline.atMs == 0xfffff000u, "one after the wrap of the clock is later: not taken");
    CoreDeadline_KeepEarlier(&deadline, 0xffffe000u);
    CHECK(deadline.atMs == 0xffffe000u, "an earlier one is taken");
    CoreDeadline_KeepEarlier(&deadline, 0xffffe000u);
    CHECK(deadline.atMs == 0xffffe000u, "the same one again changes nothing");
}

static void testFromWall(void)
{
    CHECK(CoreDeadline_FromWall(100, 100, 5000) == 5000 && CoreDeadline_FromWall(90, 100, 5000) == 5000,
          "a wall-clock time now or past: now");
    CHECK(CoreDeadline_FromWall(130, 100, 5000) == 35000, "30 s from now: 30000 ms from now");
    CHECK(CoreDeadline_FromWall(100 + 2 * CORE_DEADLINE_WALL_MAX_S, 100, 5000) ==
              5000u + CORE_DEADLINE_WALL_MAX_S * 1000u,
          "two days out: clamped to one day from now");
    CHECK(CoreDeadline_FromWall(110, 100, 0xffffe000u) == 0xffffe000u + 10000u,
          "10 s from now across the wrap of the millisecond clock: 10000 ms on, wrapped");
}

int main(void)
{
    testTake();
    testFromWall();
    return Harness_Finish("unit.core_deadline");
}
