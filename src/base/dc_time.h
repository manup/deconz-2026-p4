/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_TIME_H
#define DC_TIME_H

/* A UTC time as legacy deCONZ writes one with QDateTime::toString("yyyy-MM-ddTHH:mm:ss"):
   the date of the proleptic Gregorian calendar, from milliseconds since 1970. Pure. */

#include <stdint.h>

#define DC_TIME_TEXT_LENGTH 19          /* "2026-11-20T12:34:56" */

/* Terminated into out, which holds at least DC_TIME_TEXT_LENGTH + 1; years past 9999 are 9999's. */
void DcTime_UtcText(uint64_t epochMs, char *out);

#endif /* DC_TIME_H */
