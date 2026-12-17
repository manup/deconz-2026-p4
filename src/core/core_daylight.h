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

#include <stdint.h>
#include "model.h"

#define CORE_DAYLIGHT_TURN_INTERVAL_MS 10000u

/* deCONZ v2's phases of the day, the Daylight sensor's state/status */
typedef enum CoreDaylightStatus
{
    CORE_DAYLIGHT_NADIR = 100,
    CORE_DAYLIGHT_NIGHT_END = 110,
    CORE_DAYLIGHT_NAUTICAL_DAWN = 120,
    CORE_DAYLIGHT_DAWN = 130,
    CORE_DAYLIGHT_SUNRISE_START = 140,
    CORE_DAYLIGHT_SUNRISE_END = 150,
    CORE_DAYLIGHT_GOLDEN_HOUR1 = 160,
    CORE_DAYLIGHT_SOLAR_NOON = 170,
    CORE_DAYLIGHT_GOLDEN_HOUR2 = 180,
    CORE_DAYLIGHT_SUNSET_START = 190,
    CORE_DAYLIGHT_SUNSET_END = 200,
    CORE_DAYLIGHT_DUSK = 210,
    CORE_DAYLIGHT_NAUTICAL_DUSK = 220,
    CORE_DAYLIGHT_NIGHT_START = 230
} CoreDaylightStatus;

typedef struct CoreDaylight
{
    uint32_t turnAtMs;
} CoreDaylight;

/* The Daylight sensor made when the model has none and knows its coordinator. */
void CoreDaylight_Make(Model *model);

void CoreDaylight_Start(CoreDaylight *daylight, uint32_t nowMs);
/* 0 while the model has no Daylight sensor. */
int CoreDaylight_NextDeadline(const CoreDaylight *daylight, const Model *model, uint32_t *atMs);

/* Its state reckoned once turnAtMs is reached, from the sun's times at its config/lat and
   config/long, each item set when it holds another value. */
void CoreDaylight_Turn(CoreDaylight *daylight, Model *model, uint32_t nowMs, uint64_t wallMs);

#endif /* CORE_DAYLIGHT_H */
