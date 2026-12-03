/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* pl.h's numbers: the C library's, the same on every platform. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pl.h"

#define PL_DIGITS_MAX 17                /* the significant digits a double needs, at most */
#define PL_DECIMAL_MAX 400              /* the longest decimal number read */

double Pl_Pow(double x, double y)
{
    return pow(x, y);
}

double Pl_Log10(double x)
{
    return log10(x);
}

double Pl_Atan(double x)
{
    return atan(x);
}

double Pl_Atan2(double y, double x)
{
    return atan2(y, x);
}

double Pl_Cbrt(double x)
{
    return cbrt(x);
}

double Pl_Log(double x)
{
    return log(x);
}

double Pl_Hypot(double x, double y)
{
    return hypot(x, y);
}

double Pl_Sqrt(double x)
{
    return sqrt(x);
}

double Pl_Sin(double x)
{
    return sin(x);
}

double Pl_Cos(double x)
{
    return cos(x);
}

double Pl_Asin(double x)
{
    return asin(x);
}

double Pl_Acos(double x)
{
    return acos(x);
}

double Pl_Floor(double x)
{
    return floor(x);
}

double Pl_Ceil(double x)
{
    return ceil(x);
}

double Pl_Fmod(double x, double y)
{
    return fmod(x, y);
}

double Pl_Infinity(void)
{
    return HUGE_VAL;
}

DcStatus Pl_ShortestDigits(double value, char *out, uint32_t cap, uint32_t *count, int32_t *exponent)
{
    char text[PL_DIGITS_MAX + 16];
    char *mark;
    int precision;
    uint32_t k;
    uint32_t i;

    if (!(value > 0.0) || isinf(value))
        return DC_ERR_INVALID;

    /* the fewest digits of %e that read back exactly */
    for (precision = 1; precision <= PL_DIGITS_MAX; precision++)
    {
        snprintf(text, sizeof(text), "%.*e", precision - 1, value);

        if (strtod(text, 0) == value)
            break;
    }

    mark = strchr(text, 'e');

    if (!mark)
        return DC_ERR_INVALID;

    k = 0;

    for (i = 0; text + i < mark; i++)
    {
        if (text[i] >= '0' && text[i] <= '9')
        {
            if (k == cap)
                return DC_ERR_NO_SPACE;

            out[k] = text[i];
            k++;
        }
    }

    /* %e may keep a trailing zero the value does not need */
    while (k > 1 && out[k - 1] == '0')
        k--;

    *count = k;
    *exponent = (int32_t)strtol(mark + 1, 0, 10) + 1;
    return DC_OK;
}

DcStatus Pl_ParseDecimal(const char *text, uint32_t length, double *out, uint32_t *used)
{
    char copy[PL_DECIMAL_MAX + 1];
    char *end;
    uint32_t i = 0;

    if (length > PL_DECIMAL_MAX)
        length = PL_DECIMAL_MAX;

    memcpy(copy, text, length);
    copy[length] = '\0';

    /* strtod would take hex, infinity and leading space too: only a decimal is wanted here */
    if (i < length && (copy[i] == '+' || copy[i] == '-'))
        i++;

    if (i == length || !((copy[i] >= '0' && copy[i] <= '9') || copy[i] == '.'))
        return DC_ERR_INVALID;

    if (copy[i] == '0' && i + 1 < length && (copy[i + 1] == 'x' || copy[i + 1] == 'X'))
        return DC_ERR_INVALID;

    *out = strtod(copy, &end);

    if (end == copy)
        return DC_ERR_INVALID;

    *used = (uint32_t)(end - copy);
    return DC_OK;
}
