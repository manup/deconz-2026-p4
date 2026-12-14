/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DC_ID_SET_H
#define DC_ID_SET_H

/* A set of ids of 16 bits in the caller's memory, a bit for each: empty when zeroed. */

#include <stdint.h>

#define DC_ID_SET_IDS 65536u

typedef struct DcIdSet
{
    uint8_t bits[DC_ID_SET_IDS / 8u];
} DcIdSet;

int DcIdSet_Has(const DcIdSet *set, uint16_t id);
void DcIdSet_Add(DcIdSet *set, uint16_t id);
void DcIdSet_AddAll(DcIdSet *set, const DcIdSet *ids);
/* The lowest id from 1 the set lacks; 0 for none. */
uint16_t DcIdSet_FirstFree(const DcIdSet *set);

#endif /* DC_ID_SET_H */
