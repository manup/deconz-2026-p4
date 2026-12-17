/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef SUN_H
#define SUN_H

#include <stdint.h>

/* suncalc's names of the sun's times of a day */
typedef enum SunEvent
{
    SUN_NADIR = 0,
    SUN_NIGHT_END,
    SUN_NAUTICAL_DAWN,
    SUN_DAWN,
    SUN_SUNRISE,
    SUN_SUNRISE_END,
    SUN_GOLDEN_HOUR_END,
    SUN_SOLAR_NOON,
    SUN_GOLDEN_HOUR,
    SUN_SUNSET_START,
    SUN_SUNSET,
    SUN_DUSK,
    SUN_NAUTICAL_DUSK,
    SUN_NIGHT,
    SUN_EVENT_COUNT
} SunEvent;

typedef struct SunTimes
{
    uint8_t has[SUN_EVENT_COUNT];           /* 0: the sun does not reach the event's altitude that day */
    uint8_t isAbove[SUN_EVENT_COUNT];       /* without the event: the sun above its altitude all day */
    int64_t atMs[SUN_EVENT_COUNT];          /* milliseconds since 1970 */
} SunTimes;

/* suncalc's getTimes of the day of atMs at latDeg, lngDeg. */
void Sun_Times(int64_t atMs, double latDeg, double lngDeg, SunTimes *out);

#endif /* SUN_H */
