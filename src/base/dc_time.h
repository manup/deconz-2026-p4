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

/* A UTC time as deCONZ v2 writes one with QDateTime::toString("yyyy-MM-ddTHH:mm:ss"):
   the date of the proleptic Gregorian calendar, from milliseconds since 1970; and an ISO
   8601 time read back. Pure. */

#include <stdint.h>
#include "dc_status.h"

#define DC_TIME_TEXT_LENGTH 19          /* "2026-11-20T12:34:56" */
#define DC_TIME_DAY_S 86400

/* Terminated into out, which holds at least DC_TIME_TEXT_LENGTH + 1; years past 9999 are 9999's. */
void DcTime_UtcText(uint64_t epochMs, char *out);

#define DC_TIME_TEXT_Z_LENGTH (DC_TIME_TEXT_LENGTH + 1)     /* "2026-11-20T12:34:56Z" */
/* DcTime_UtcText with a Z, terminated into out, which holds at least DC_TIME_TEXT_Z_LENGTH + 1. */
void DcTime_UtcTextZ(uint64_t epochMs, char *out);

/* The milliseconds since 1970 of an ISO 8601 time in the extended format, all of text:
   YYYY-MM-DD, then optionally Thh, :mm, :ss and a fraction after '.' or ',', its first three
   digits read as milliseconds, the rest dropped; a second 60 read as 59, as deCONZ v2's
   U_TimeFromISO8601 reads it; then optionally Z or an offset, +hh, +hhmm or +hh:mm (or -).
   A year 1970 to 9999, a day of its month. *hasZone 0 when it gives none, the time read as
   UTC then. DC_ERR_INVALID for anything else. */
DcStatus DcTime_Parse(const char *text, uint32_t length, int64_t *epochMs, int *hasZone);

/* The start of epochMs's year, January 1 00:00 UTC, in milliseconds since 1970. */
uint64_t DcTime_YearStartMs(uint64_t epochMs);

/* The seconds of "hh:mm:ss", all of text, each part any two digits, as deCONZ v2 reads a
   time of day and a duration; -1 for anything else. */
int32_t DcTime_ClockSeconds(const char *text, uint32_t length);

/* The weekday of the day days after 1970-01-01, a Thursday: Monday 1 to Sunday 7, as ISO 8601
   numbers them. */
uint32_t DcTime_Weekday(int64_t days);

/* A time zone: how far local time is ahead of UTC at utcS, in seconds, DST included. */
typedef DcStatus (*DcTimeUtcOffset)(void *context, int64_t utcS, int32_t *offsetS);

/* The zone's offset at utcS, 0 when there is no zone or it tells none. */
int32_t DcTime_OffsetAt(DcTimeUtcOffset offset, void *context, int64_t utcS);
/* The zone's first change of offset after fromS and up to a year on, to the second; 0 for
   none. */
int64_t DcTime_NextOffsetChange(DcTimeUtcOffset offset, void *context, int64_t fromS);

#endif /* DC_TIME_H */
