/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_DAYLIGHT_H
#define CORE_DAYLIGHT_H

/* The gateway's Daylight sensor as deCONZ v2 keeps it: its state reckoned every
   CORE_DAYLIGHT_EVERY_MS from the sun's times at config/lat and config/long. */

#include <stdint.h>
#include "model.h"

#define CORE_DAYLIGHT_EVERY_MS 10000u
#define CORE_DAYLIGHT_TIMES 14

/* deCONZ v2's phases of the day, state/status */
#define CORE_DAYLIGHT_NADIR 100
#define CORE_DAYLIGHT_NIGHT_END 110
#define CORE_DAYLIGHT_NAUTICAL_DAWN 120
#define CORE_DAYLIGHT_DAWN 130
#define CORE_DAYLIGHT_SUNRISE_START 140
#define CORE_DAYLIGHT_SUNRISE_END 150
#define CORE_DAYLIGHT_GOLDEN_HOUR1 160
#define CORE_DAYLIGHT_SOLAR_NOON 170
#define CORE_DAYLIGHT_GOLDEN_HOUR2 180
#define CORE_DAYLIGHT_SUNSET_START 190
#define CORE_DAYLIGHT_SUNSET_END 200
#define CORE_DAYLIGHT_DUSK 210
#define CORE_DAYLIGHT_NAUTICAL_DUSK 220
#define CORE_DAYLIGHT_NIGHT_START 230

/* A time of the day: its phase and when, in milliseconds since 1970. */
typedef struct CoreDaylightTime
{
    int phase;
    int64_t atMs;
} CoreDaylightTime;

/* The sun's times of the day of atMs at lat and lng, in degrees, in time order, as suncalc's
   getTimes gives them; CORE_DAYLIGHT_TIMES of them. */
void CoreDaylight_Times(int64_t atMs, double lat, double lng, CoreDaylightTime out[CORE_DAYLIGHT_TIMES]);

/* The Daylight sensor made when the model has none and knows its coordinator, then its state
   reckoned at wallMs, each item set when it changed. */
void CoreDaylight_Turn(Model *model, uint64_t wallMs);

#endif /* CORE_DAYLIGHT_H */
