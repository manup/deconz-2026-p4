/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A UTC time as legacy writes one, and an ISO 8601 time read (src/base/dc_time.h), against
   Python's datetime. */

#include <string.h>
#include "harness.h"
#include "dc_time.h"

static int testIs(uint64_t epochMs, const char *expected)
{
    char text[DC_TIME_TEXT_LENGTH + 1];

    DcTime_UtcText(epochMs, text);
    return strcmp(text, expected) == 0;
}

/* 1 when text reads as epochMs, with a zone or not */
static int testParses(const char *text, int64_t epochMs, int hasZone)
{
    int64_t ms = -1;
    int zone = -1;

    return DcTime_Parse(text, (uint32_t)strlen(text), &ms, &zone) == DC_OK && ms == epochMs && zone == hasZone;
}

static int testRefused(const char *text)
{
    int64_t ms = 0;
    int zone = 0;

    return DcTime_Parse(text, (uint32_t)strlen(text), &ms, &zone) == DC_ERR_INVALID;
}

/* a zone an hour ahead, two from s_changeS on */
static const int64_t s_changeS = 1774746000;

static DcStatus testZone(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    *offsetS = 3600;

    if (utcS >= s_changeS)
        *offsetS = 7200;

    return DC_OK;
}

static DcStatus testNoZone(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    (void)utcS;
    (void)offsetS;
    return DC_ERR_NOT_FOUND;
}

int main(void)
{
    CHECK(testIs(0, "1970-01-01T00:00:00"), "the epoch");
    CHECK(testIs(951782400000u, "2000-02-29T00:00:00"), "a leap day of a year divisible by 400");
    CHECK(testIs(1763640896123u, "2025-11-20T12:14:56"), "milliseconds dropped, not rounded");
    CHECK(testIs(4102444799999u, "2099-12-31T23:59:59"), "the last of a century");
    CHECK(testIs(253402300799000u, "9999-12-31T23:59:59") && testIs(0xffffffffffffffffu, "9999-12-31T23:59:59"),
          "the last a four-digit year holds, and nothing past it");
    CHECK(DcTime_YearStartMs(1782907200000u) == 1767225600000u && DcTime_YearStartMs(1767225600000u) == 1767225600000u &&
              DcTime_YearStartMs(1767225599999u) == 1735689600000u && DcTime_YearStartMs(951782400000u) == 946684800000u,
          "a year's start: mid-2026's, its own first millisecond, the last of 2025, a leap year's");

    CHECK(testParses("2026-11-24T12:28:37.123", 1795523317123, 0) &&
          testParses("2026-11-24T12:28:37.123Z", 1795523317123, 1), "milliseconds, as lastupdated is written");
    CHECK(testParses("2026-11-24T12:28Z", 1795523280000, 1), "minutes, as lastseen is written");
    CHECK(testParses("2026-11-24", 1795478400000, 0) && testParses("2026-11-24T12Z", 1795521600000, 1),
          "a date alone, an hour alone");
    CHECK(testParses("2026-11-24T12:28:37.1", 1795523317100, 0) &&
          testParses("2026-11-24T12:28:37,12345Z", 1795523317123, 1), "a fraction read as one, past three digits dropped");
    CHECK(testParses("2026-11-24T13:28:37+01", 1795523317000, 1) &&
          testParses("2026-11-24T13:28:37+01:00", 1795523317000, 1) &&
          testParses("2026-11-24T07:58:37-0430", 1795523317000, 1), "an offset of each form");
    CHECK(testParses("2024-02-29T00:00:00Z", 1709164800000, 1) && testRefused("2026-02-29T00:00:00Z") &&
          testRefused("2026-04-31"), "a day of its month only");
    CHECK(testParses("2026-11-24T12:28:60Z", 1795523339000, 1), "a leap second read as 59, as legacy reads it");
    CHECK(testParses("9999-12-31T23:59:59Z", 253402300799000, 1) && testRefused("1969-12-31T23:59:59Z"),
          "the years 1970 to 9999");
    CHECK(testRefused("") && testRefused("2026-11-24T") && testRefused("2026-11-24T24:00") &&
          testRefused("2026-11-24T12:60") && testRefused("2026-11-24 12:28") && testRefused("2026-11-24T12:28:37.") &&
          testRefused("2026-11-24T12:28:37Zx") && testRefused("2026-11-24T12:28+01:") &&
          testRefused("2026-11-24T12:28+24") && testRefused("26-11-24") && testRefused("2026-13-01"),
          "anything else refused");

    CHECK(DcTime_OffsetAt(testZone, 0, s_changeS - 1) == 3600 && DcTime_OffsetAt(testZone, 0, s_changeS) == 7200 &&
              DcTime_OffsetAt(testNoZone, 0, s_changeS) == 0 && DcTime_OffsetAt(0, 0, s_changeS) == 0,
          "a zone's offset, 0 where it tells none");
    CHECK(DcTime_NextOffsetChange(testZone, 0, 1767225600) == s_changeS &&
              DcTime_NextOffsetChange(testZone, 0, s_changeS) == 0 && DcTime_NextOffsetChange(testNoZone, 0, 1767225600) == 0,
          "its next change to the second, none within a year after it, none without a zone");
    CHECK(DcTime_ClockSeconds("07:30:15", 8) == 27015 && DcTime_ClockSeconds("99:59:59", 8) == 359999,
          "hh:mm:ss its seconds, an hour of any two digits as a duration's");
    CHECK(DcTime_ClockSeconds("7:30:15", 7) == -1 && DcTime_ClockSeconds("07:30:1x", 8) == -1 &&
              DcTime_ClockSeconds("07-30-15", 8) == -1 && DcTime_ClockSeconds("07:30:150", 9) == -1,
          "anything else -1");
    CHECK(DcTime_Weekday(0) == 4 && DcTime_Weekday(4) == 1 && DcTime_Weekday(20785) == 6,
          "1970-01-01 a Thursday, 01-05 a Monday, 2026-11-28 a Saturday");
    return Harness_Finish("unit.dc_time");
}
