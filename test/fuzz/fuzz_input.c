/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "fuzz.h"

void Fuzz_Begin(FuzzInput *in, const uint8_t *data, size_t size)
{
    in->data = data;
    in->size = size;
    in->pos = 0;
}

uint8_t Fuzz_Byte(FuzzInput *in)
{
    if (in->pos >= in->size)
        return 0;

    in->pos++;
    return in->data[in->pos - 1];
}

int Fuzz_AtEnd(const FuzzInput *in)
{
    return in->pos >= in->size;
}
