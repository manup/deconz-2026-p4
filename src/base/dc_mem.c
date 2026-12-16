/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"

void Dc_memcpy(void *dst, const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    uint32_t i;

    for (i = 0; i < n; i++)
        d[i] = s[i];
}

void Dc_memmove(void *dst, const void *src, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    uint32_t i;

    if (d <= s)
    {
        for (i = 0; i < n; i++)
            d[i] = s[i];

        return;
    }

    for (i = n; i > 0; i--)
        d[i - 1u] = s[i - 1u];
}

void Dc_memset(void *dst, uint8_t value, uint32_t n)
{
    uint8_t *d = (uint8_t *)dst;
    uint32_t i;

    for (i = 0; i < n; i++)
        d[i] = value;
}

int Dc_memcmp(const void *a, const void *b, uint32_t n)
{
    const uint8_t *x = (const uint8_t *)a;
    const uint8_t *y = (const uint8_t *)b;
    uint32_t i;

    for (i = 0; i < n; i++)
    {
        if (x[i] < y[i])
            return -1;

        if (x[i] > y[i])
            return 1;
    }

    return 0;
}

uint32_t Dc_strnlen(const char *str, uint32_t max)
{
    uint32_t n = 0;

    while (n < max && str[n] != '\0')
        n++;

    return n;
}

int Dc_streq(const char *a, const char *b)
{
    uint32_t i = 0;

    while (a[i] != '\0' && a[i] == b[i])
        i++;

    return a[i] == b[i];
}

int Dc_memeq_constant_time(const void *a, const void *b, uint32_t n)
{
    const volatile uint8_t *x = (const volatile uint8_t *)a;
    const volatile uint8_t *y = (const volatile uint8_t *)b;
    uint8_t difference = 0;
    uint32_t i;

    for (i = 0; i < n; i++)
        difference |= (uint8_t)(x[i] ^ y[i]);

    return difference == 0;
}
