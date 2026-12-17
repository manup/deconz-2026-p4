/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "harness.h"
#include "dc_deadline.h"

static void testIsReached(void)
{
    CHECK(DcDeadline_IsReached(5000, 5000) && DcDeadline_IsReached(5000, 5001), "at and after its time: reached");
    CHECK(!DcDeadline_IsReached(5000, 4999), "before its time: not reached");
    CHECK(DcDeadline_IsReached(0xfffff000u, 0x00000100u), "after the wrap of the clock: reached");
}

static void testKeepEarlier(void)
{
    DcDeadline deadline = { 0, 0 };

    DcDeadline_KeepEarlier(&deadline, 0xfffff000u);
    CHECK(deadline.isSet && deadline.atMs == 0xfffff000u, "the first deadline is kept");
    DcDeadline_KeepEarlier(&deadline, 0x00000100u);
    CHECK(deadline.atMs == 0xfffff000u, "one after the wrap of the clock is later: not kept");
    DcDeadline_KeepEarlier(&deadline, 0xffffe000u);
    CHECK(deadline.atMs == 0xffffe000u, "an earlier one is kept");
    DcDeadline_KeepEarlier(&deadline, 0xffffe000u);
    CHECK(deadline.atMs == 0xffffe000u, "the same one again changes nothing");
}

static void testMonotonicOfWallSecond(void)
{
    CHECK(DcDeadline_MonotonicOfWallSecond(100, 100000, 5000) == 5000, "a wall second now: now");
    CHECK(DcDeadline_MonotonicOfWallSecond(90, 100000, 5000) == 5000, "a wall second past: now");
    CHECK(DcDeadline_MonotonicOfWallSecond(130, 100000, 5000) == 35000, "30 s from now: 30000 ms from now");
    CHECK(DcDeadline_MonotonicOfWallSecond(101, 100900, 5000) == 5100,
          "the next wall second, 100 ms away: 100 ms from now, not a whole second");
    CHECK(DcDeadline_MonotonicOfWallSecond(100 + 2 * DC_DEADLINE_WALL_AHEAD_MAX_S, 100000, 5000) ==
              5000u + DC_DEADLINE_WALL_AHEAD_MAX_S * 1000u,
          "two days out: DC_DEADLINE_WALL_AHEAD_MAX_S from now");
    CHECK(DcDeadline_MonotonicOfWallSecond(110, 100000, 0xffffe000u) == 0xffffe000u + 10000u,
          "10 s from now across the wrap of the millisecond clock: 10000 ms on, wrapped");
}

static void testWindow(void)
{
    DcWindow window = { 0, 0 };

    CHECK(DcWindow_SecondsLeft(&window, 0) == 0, "closed at the start");
    DcWindow_Open(&window, 60, 0xfffff000u);
    CHECK(DcWindow_SecondsLeft(&window, 0xfffff000u) == 60 && DcWindow_SecondsLeft(&window, 0xfffff001u) == 60,
          "open 60 s, a part of a second rounded up");
    CHECK(DcWindow_SecondsLeft(&window, 0xfffff000u + 59000u) == 1,
          "one second left after the millisecond clock wrapped");
    CHECK(DcWindow_SecondsLeft(&window, 0xfffff000u + 60000u) == 0, "0 at its end");
    DcWindow_Open(&window, 30, 1000);
    CHECK(DcWindow_SecondsLeft(&window, 1000) == 30, "opened again: the new window replaces the one before");
    DcWindow_Open(&window, 0, 1000);
    CHECK(DcWindow_SecondsLeft(&window, 1000) == 0 && DcWindow_SecondsLeft(&window, 1000u + 0x80000000u) == 0,
          "0 seconds closes it, also half the clock's range later, where only isOpen says so");
    DcWindow_Open(&window, 0xffffffffu, 1000);
    CHECK(DcWindow_SecondsLeft(&window, 1000) == DC_WINDOW_SECONDS_MAX,
          "seconds past DC_WINDOW_SECONDS_MAX: DC_WINDOW_SECONDS_MAX, never past the clock's half range");
}

int main(void)
{
    testIsReached();
    testKeepEarlier();
    testMonotonicOfWallSecond();
    testWindow();
    return Harness_Finish("unit.dc_deadline");
}
