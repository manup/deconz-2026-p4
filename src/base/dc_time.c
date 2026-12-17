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
#define DC_TIME_DAY_S 86400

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
    uint32_t days = (uint32_t)(seconds / DC_TIME_DAY_S);
    uint32_t rest = (uint32_t)(seconds % DC_TIME_DAY_S);
    uint32_t era;
    uint32_t dayOfEra;
    uint32_t yearOfEra;
    uint32_t dayOfYear;
    uint32_t mp;
    uint32_t year;
    uint32_t month;
    uint32_t day;

    if (seconds / DC_TIME_DAY_S > DC_TIME_DAYS_MAX)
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

/* the digits of text at *at, exactly count of them */
static int dcTimeNumber(const char *text, uint32_t length, uint32_t *at, uint32_t count, uint32_t *out)
{
    uint32_t i;

    *out = 0;

    if (length - *at < count)
        return 0;

    for (i = 0; i < count; i++)
    {
        if (text[*at + i] < '0' || text[*at + i] > '9')
            return 0;

        *out = *out * 10 + (uint32_t)(text[*at + i] - '0');
    }

    *at += count;
    return 1;
}

static int dcTimeIs(const char *text, uint32_t length, uint32_t at, char c)
{
    return at < length && text[at] == c;
}

/* 1 and *at past c when c is at *at */
static int dcTimeSkip(const char *text, uint32_t length, uint32_t *at, char c)
{
    if (!dcTimeIs(text, length, *at, c))
        return 0;

    (*at)++;
    return 1;
}

static uint32_t dcTimeDaysIn(uint32_t year, uint32_t month)
{
    static const uint8_t days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

    if (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0))
        return 29;

    return days[month - 1];
}

/* a civil date to days since 1970: Howard Hinnant's algorithm, as DcTime_UtcText's inverse */
static int64_t dcTimeDays(uint32_t year, uint32_t month, uint32_t day)
{
    uint32_t era;
    uint32_t yearOfEra;
    uint32_t dayOfYear;
    uint32_t dayOfEra;
    uint32_t mp = month - 3;        /* months from March */

    if (month <= 2)
    {
        year--;
        mp = month + 9;
    }

    era = year / 400;
    yearOfEra = year - era * 400;
    dayOfYear = (153 * mp + 2) / 5 + day - 1;
    dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return (int64_t)era * 146097 + (int64_t)dayOfEra - 719468;
}

void DcTime_UtcTextZ(uint64_t epochMs, char *out)
{
    DcTime_UtcText(epochMs, out);
    out[DC_TIME_TEXT_LENGTH] = 'Z';
    out[DC_TIME_TEXT_Z_LENGTH] = '\0';
}

DcStatus DcTime_Parse(const char *text, uint32_t length, int64_t *epochMs, int *hasZone)
{
    uint32_t at = 0;
    uint32_t year;
    uint32_t month;
    uint32_t day;
    uint32_t hour = 0;
    uint32_t minute = 0;
    uint32_t second = 0;
    uint32_t ms = 0;
    uint32_t scale = 100;           /* a fraction's digit's milliseconds; past three, none */
    uint32_t offsetHours;
    uint32_t offsetMinutes = 0;
    int64_t offsetMs = 0;
    int isNegative;

    *hasZone = 0;

    if (!text || !dcTimeNumber(text, length, &at, 4, &year) || !dcTimeSkip(text, length, &at, '-') ||
        !dcTimeNumber(text, length, &at, 2, &month) || !dcTimeSkip(text, length, &at, '-') ||
        !dcTimeNumber(text, length, &at, 2, &day))
        return DC_ERR_INVALID;

    if (year < 1970 || month < 1 || month > 12 || day < 1 || day > dcTimeDaysIn(year, month))
        return DC_ERR_INVALID;

    if (dcTimeIs(text, length, at, 'T'))
    {
        at++;

        if (!dcTimeNumber(text, length, &at, 2, &hour) || hour > 23)
            return DC_ERR_INVALID;

        if (dcTimeIs(text, length, at, ':'))
        {
            at++;

            if (!dcTimeNumber(text, length, &at, 2, &minute) || minute > 59)
                return DC_ERR_INVALID;

            if (dcTimeIs(text, length, at, ':'))
            {
                at++;

                if (!dcTimeNumber(text, length, &at, 2, &second) || second > 60)
                    return DC_ERR_INVALID;

                if (second == 60)
                    second = 59;

                if (dcTimeIs(text, length, at, '.') || dcTimeIs(text, length, at, ','))
                {
                    at++;

                    if (at >= length || text[at] < '0' || text[at] > '9')
                        return DC_ERR_INVALID;

                    for (; at < length && text[at] >= '0' && text[at] <= '9'; at++)
                    {
                        ms += (uint32_t)(text[at] - '0') * scale;
                        scale /= 10;
                    }
                }
            }
        }
    }

    if (dcTimeIs(text, length, at, 'Z'))
    {
        at++;
        *hasZone = 1;
    }
    else if (dcTimeIs(text, length, at, '+') || dcTimeIs(text, length, at, '-'))
    {
        isNegative = text[at] == '-';
        at++;

        if (!dcTimeNumber(text, length, &at, 2, &offsetHours) || offsetHours > 23)
            return DC_ERR_INVALID;

        if (dcTimeIs(text, length, at, ':'))
        {
            at++;

            if (!dcTimeNumber(text, length, &at, 2, &offsetMinutes))
                return DC_ERR_INVALID;
        }
        else if (at < length && !dcTimeNumber(text, length, &at, 2, &offsetMinutes))
        {
            return DC_ERR_INVALID;
        }

        if (offsetMinutes > 59)
            return DC_ERR_INVALID;

        offsetMs = ((int64_t)offsetHours * 3600 + (int64_t)offsetMinutes * 60) * 1000;

        if (isNegative)
            offsetMs = -offsetMs;

        *hasZone = 1;
    }

    if (at != length)
        return DC_ERR_INVALID;

    *epochMs = ((dcTimeDays(year, month, day) * DC_TIME_DAY_S + (int64_t)hour * 3600 + (int64_t)minute * 60 + second) * 1000) +
               ms - offsetMs;
    return DC_OK;
}

uint64_t DcTime_YearStartMs(uint64_t epochMs)
{
    char text[DC_TIME_TEXT_LENGTH + 1];
    uint32_t year = 0;
    uint32_t i;

    DcTime_UtcText(epochMs, text);

    for (i = 0; i < 4; i++)
        year = year * 10 + (uint32_t)(text[i] - '0');

    return (uint64_t)dcTimeDays(year, 1, 1) * 86400000u;
}

int32_t DcTime_ClockSeconds(const char *text, uint32_t length)
{
    uint32_t at = 0;
    uint32_t hours;
    uint32_t minutes;
    uint32_t seconds;

    if (length != 8 || !dcTimeNumber(text, length, &at, 2, &hours) || !dcTimeSkip(text, length, &at, ':') ||
        !dcTimeNumber(text, length, &at, 2, &minutes) || !dcTimeSkip(text, length, &at, ':') ||
        !dcTimeNumber(text, length, &at, 2, &seconds))
        return -1;

    return (int32_t)(hours * 3600 + minutes * 60 + seconds);
}

uint32_t DcTime_Weekday(int64_t days)
{
    return (uint32_t)((days + 3) % 7) + 1;
}

int32_t DcTime_OffsetAt(DcTimeUtcOffset offset, void *context, int64_t utcS)
{
    int32_t out = 0;

    if (!offset || offset(context, utcS, &out) != DC_OK)
        return 0;

    return out;
}

int64_t DcTime_NextOffsetChange(DcTimeUtcOffset offset, void *context, int64_t fromS)
{
    int32_t before = DcTime_OffsetAt(offset, context, fromS);
    int64_t low = fromS;
    int64_t high = 0;
    int64_t mid;
    int day;

    for (day = 1; day <= 367 && high == 0; day++)
    {
        if (DcTime_OffsetAt(offset, context, fromS + (int64_t)day * DC_TIME_DAY_S) != before)
            high = fromS + (int64_t)day * DC_TIME_DAY_S;
        else
            low = fromS + (int64_t)day * DC_TIME_DAY_S;
    }

    if (high == 0)
        return 0;

    /* the offset is low's until high's: the change is the first second of high's */
    while (high - low > 1)
    {
        mid = low + (high - low) / 2;

        if (DcTime_OffsetAt(offset, context, mid) == before)
            low = mid;
        else
            high = mid;
    }

    return high;
}
