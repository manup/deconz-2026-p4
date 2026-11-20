/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_time.h"

#define DC_TIME_DAYS_MAX 2932896u       /* 9999-12-31 */

static void dcTimeDigits(char *out, uint32_t value, uint32_t count)
{
    while (count > 0)
    {
        count--;
        out[count] = (char)('0' + value % 10);
        value /= 10;
    }
}

void DcTime_UtcText(uint64_t epochMs, char *out)
{
    uint64_t seconds = epochMs / 1000;
    uint32_t days = (uint32_t)(seconds / 86400);
    uint32_t rest = (uint32_t)(seconds % 86400);
    uint32_t era;
    uint32_t dayOfEra;
    uint32_t yearOfEra;
    uint32_t dayOfYear;
    uint32_t mp;
    uint32_t year;
    uint32_t month;
    uint32_t day;

    if (seconds / 86400 > DC_TIME_DAYS_MAX)
    {
        days = DC_TIME_DAYS_MAX;
        rest = 86399;
    }

    /* days to a civil date: Howard Hinnant's algorithm, from 0000-03-01 */
    days += 719468;
    era = days / 146097;
    dayOfEra = days - era * 146097;
    yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    mp = (5 * dayOfYear + 2) / 153;
    day = dayOfYear - (153 * mp + 2) / 5 + 1;
    month = mp + 3;

    if (mp >= 10)
        month = mp - 9;

    year = yearOfEra + era * 400;

    if (month <= 2)
        year++;

    dcTimeDigits(out, year, 4);
    out[4] = '-';
    dcTimeDigits(out + 5, month, 2);
    out[7] = '-';
    dcTimeDigits(out + 8, day, 2);
    out[10] = 'T';
    dcTimeDigits(out + 11, rest / 3600, 2);
    out[13] = ':';
    dcTimeDigits(out + 14, rest / 60 % 60, 2);
    out[16] = ':';
    dcTimeDigits(out + 17, rest % 60, 2);
    out[DC_TIME_TEXT_LENGTH] = '\0';
}
