/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZIGBEE_CHANNEL_H
#define ZIGBEE_CHANNEL_H

/* A new network's channel, chosen from the stack's energy-detection scan.

   Only the primary channels 11, 15, 20 and 25 are candidates. The quietest measured
   one wins; channels within ZIGBEE_CHANNEL_TIE_DB of it count as just as quiet, and among
   those the order of ZIGBEE_CHANNEL_PREFERRED decides: Zigbee 15, 20 and 25 lie in the
   gaps beside Wi-Fi channels 1, 6 and 11, while 11 lies inside Wi-Fi channel 1. A
   channel the scan could not measure is never taken for a quiet one. With no
   candidate measured, ZIGBEE_CHANNEL_DEFAULT. */

#include <stdint.h>

#define ZIGBEE_CHANNEL_DEFAULT 15
#define ZIGBEE_CHANNEL_TIE_DB 3
#define ZIGBEE_CHANNEL_PREFERRED { 15, 20, 25, 11 }
#define ZIGBEE_CHANNEL_CANDIDATES 4
#define ZIGBEE_CHANNEL_MASK ((1u << 11) | (1u << 15) | (1u << 20) | (1u << 25))

typedef struct ZigbeeChannelLevel
{
    uint8_t channel;
    int8_t dbm;
    int isMeasured;
} ZigbeeChannelLevel;

uint8_t ZigbeeChannel_Choose(const ZigbeeChannelLevel *levels, uint32_t count);

#endif /* ZIGBEE_CHANNEL_H */
