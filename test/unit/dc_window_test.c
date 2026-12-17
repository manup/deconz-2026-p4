/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/base/dc_window: a window open for some seconds across the millisecond clock's wrap, closed
   at its end so it stays closed. */

#include "harness.h"
#include "dc_window.h"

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
    DcWindow_Open(&window, 60, 1000);
    DcWindow_CloseWhenEnded(&window, 1000u + 59999u);
    CHECK(window.isOpen, "not closed before its end");
    DcWindow_CloseWhenEnded(&window, 1000u + 60000u);
    CHECK(!window.isOpen && DcWindow_SecondsLeft(&window, 1000u + 60000u + 0x80000000u) == 0,
          "closed at its end, so it stays closed half the clock's range later, where its end would read as ahead");
}

int main(void)
{
    testWindow();
    return Harness_Finish("unit.dc_window");
}
