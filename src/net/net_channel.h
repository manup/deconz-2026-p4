/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_CHANNEL_H
#define NET_CHANNEL_H

/* A new network's channel, chosen from an energy-detection scan (docs/plan.md D22).

   Only the primary channels 11, 15, 20 and 25 are candidates. The quietest measured
   one wins; channels within NET_CHANNEL_TIE_DB of it count as just as quiet, and among
   those the order of NET_CHANNEL_PREFERRED decides: Zigbee 15, 20 and 25 lie in the
   gaps beside Wi-Fi channels 1, 6 and 11, while 11 lies inside Wi-Fi channel 1. A
   channel the scan could not measure is never taken for a quiet one. With no
   candidate measured, NET_CHANNEL_DEFAULT. */

#include <stdint.h>

#define NET_CHANNEL_DEFAULT 15
#define NET_CHANNEL_TIE_DB 3
#define NET_CHANNEL_PREFERRED { 15, 20, 25, 11 }
#define NET_CHANNEL_CANDIDATES 4
/* the candidates as a channel mask, bit n for channel n */
#define NET_CHANNEL_MASK ((1u << 11) | (1u << 15) | (1u << 20) | (1u << 25))

typedef struct NetChannelLevel
{
    uint8_t channel;
    int8_t dbm;
    int isMeasured;
} NetChannelLevel;

uint8_t NetChannel_Choose(const NetChannelLevel *levels, uint32_t count);

#endif /* NET_CHANNEL_H */
