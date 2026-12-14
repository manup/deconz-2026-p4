/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_id_set.h"

int DcIdSet_Has(const DcIdSet *set, uint16_t id)
{
    return (set->bits[id / 8u] >> (id % 8u)) & 1u;
}

void DcIdSet_Add(DcIdSet *set, uint16_t id)
{
    set->bits[id / 8u] |= (uint8_t)(1u << (id % 8u));
}

void DcIdSet_AddAll(DcIdSet *set, const DcIdSet *ids)
{
    uint32_t i;

    for (i = 0; i < sizeof(set->bits); i++)
        set->bits[i] |= ids->bits[i];
}

uint16_t DcIdSet_FirstFree(const DcIdSet *set)
{
    uint32_t id;

    for (id = 1; id < DC_ID_SET_IDS; id++)
    {
        if (!DcIdSet_Has(set, (uint16_t)id))
            return (uint16_t)id;
    }

    return 0;
}
