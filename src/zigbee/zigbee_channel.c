/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "zigbee_channel.h"

static const uint8_t s_preferred[ZIGBEE_CHANNEL_CANDIDATES] = ZIGBEE_CHANNEL_PREFERRED;

/* The level measured on channel, the quietest of several reports; 0 when there is none. */
static int zigbeeChannelLevel(const ZigbeeChannelLevel *levels, uint32_t count, uint8_t channel, int32_t *dbm)
{
    uint32_t i;
    int isFound = 0;

    for (i = 0; i < count; i++)
    {
        if (levels[i].channel != channel || !levels[i].isMeasured)
            continue;

        if (!isFound || levels[i].dbm < *dbm)
            *dbm = levels[i].dbm;

        isFound = 1;
    }

    return isFound;
}

uint8_t ZigbeeChannel_Choose(const ZigbeeChannelLevel *levels, uint32_t count)
{
    int32_t quietest = 0;
    int32_t dbm = 0;
    int hasQuietest = 0;
    uint32_t i;

    for (i = 0; i < ZIGBEE_CHANNEL_CANDIDATES; i++)
    {
        if (zigbeeChannelLevel(levels, count, s_preferred[i], &dbm) && (!hasQuietest || dbm < quietest))
        {
            quietest = dbm;
            hasQuietest = 1;
        }
    }

    if (!hasQuietest)
        return ZIGBEE_CHANNEL_DEFAULT;

    for (i = 0; i < ZIGBEE_CHANNEL_CANDIDATES; i++)
    {
        if (zigbeeChannelLevel(levels, count, s_preferred[i], &dbm) && dbm - quietest <= ZIGBEE_CHANNEL_TIE_DB)
            return s_preferred[i];
    }

    return ZIGBEE_CHANNEL_DEFAULT;
}
