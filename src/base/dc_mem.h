/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_MEM_H
#define DC_MEM_H

/* Byte and text primitives, so that no module above the platform layer needs a C
   library header. Counts are uint32_t. */

#include <stdint.h>

void Dc_memcpy(void *dst, const void *src, uint32_t n);
/* The same where the two may overlap. */
void Dc_memmove(void *dst, const void *src, uint32_t n);
void Dc_memset(void *dst, uint8_t value, uint32_t n);
int Dc_memcmp(const void *a, const void *b, uint32_t n);
int Dc_memeq_constant_time(const void *a, const void *b, uint32_t n);
/* The length of a zero-terminated string, at most max. */
uint32_t Dc_strnlen(const char *str, uint32_t max);
/* 1 when both zero-terminated strings are equal. */
int Dc_streq(const char *a, const char *b);

#endif /* DC_MEM_H */
