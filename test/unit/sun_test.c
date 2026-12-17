/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/sun: the sun's times as suncalc's own test gives them (the day of 2013-03-05 at 50.5 N,
   30.5 E), to the second; at 70 N at midsummer no sunrise, the sun above all day, and at midwinter
   none either, the sun below, though it still reaches 6 degrees below the horizon. */

#include "harness.h"
#include "sun.h"

#define TEST_DAY_MS 1362441600000ll         /* 2013-03-05T00:00:00Z */
#define TEST_MIDSUMMER_MS 1782000000000ll   /* 2026-06-21T00:00:00Z */
#define TEST_MIDWINTER_MS 1797811200000ll   /* 2026-12-21T00:00:00Z */

/* suncalc's test times by SunEvent, to the second */
static const int64_t s_expected[SUN_EVENT_COUNT] = {
    1362435057000ll, /* nadir, 2013-03-04T22:10:57Z */
    1362451577000ll, /* night end, 02:46:17 */
    1362453871000ll, /* nautical dawn, 03:24:31 */
    1362456137000ll, /* dawn, 04:02:17 */
    1362458096000ll, /* sunrise, 04:34:56 */
    1362458299000ll, /* sunrise end, 04:38:19 */
    1362460741000ll, /* golden hour end, 05:19:01 */
    1362478257000ll, /* solar noon, 10:10:57 */
    1362495772000ll, /* golden hour, 15:02:52 */
    1362498214000ll, /* sunset start, 15:43:34 */
    1362498417000ll, /* sunset, 15:46:57 */
    1362500376000ll, /* dusk, 16:19:36 */
    1362502642000ll, /* nautical dusk, 16:57:22 */
    1362504936000ll, /* night, 17:35:36 */
};

static void testSuncalc(void)
{
    SunTimes times;
    int isEach = 1;
    int64_t delta;
    uint32_t i;

    Sun_Times(TEST_DAY_MS, 50.5, 30.5, &times);

    for (i = 0; i < SUN_EVENT_COUNT; i++)
    {
        delta = times.epochMs[i] - s_expected[i];

        if (!times.isReached[i] || delta <= -1000 || delta >= 1000)
            isEach = 0;
    }

    CHECK(isEach, "each of the day's times within a second of suncalc's own test");
}

static void testPolar(void)
{
    SunTimes times;

    Sun_Times(TEST_MIDSUMMER_MS, 70.0, 20.0, &times);
    CHECK(!times.isReached[SUN_SUNRISE] && !times.isReached[SUN_SUNSET] && times.isAbove[SUN_SUNRISE] && times.isReached[SUN_SOLAR_NOON],
          "70 N at midsummer: no sunrise or sunset, the sun above the horizon all day");

    Sun_Times(TEST_MIDWINTER_MS, 70.0, 20.0, &times);
    CHECK(!times.isReached[SUN_SUNRISE] && !times.isAbove[SUN_SUNRISE] && times.isReached[SUN_DAWN] && times.isReached[SUN_DUSK],
          "70 N at midwinter: no sunrise, the sun below all day, yet a dawn and a dusk");
}

int main(void)
{
    testSuncalc();
    testPolar();
    return Harness_Finish("unit.sun");
}
