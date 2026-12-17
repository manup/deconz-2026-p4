/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The channel choice over any scan report: any channels, levels, flags and counts.

   Held: the choice is a primary channel; it was measured, or nothing primary was and
   it is the default; and no primary channel measured is more than ZIGBEE_CHANNEL_TIE_DB
   quieter than it. */

#include "fuzz.h"
#include "zigbee_channel.h"

#define FUZZ_LEVELS_MAX 32

static int fuzzIsPrimary(uint8_t channel)
{
    return channel == 11 || channel == 15 || channel == 20 || channel == 25;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    ZigbeeChannelLevel levels[FUZZ_LEVELS_MAX];
    FuzzInput in;
    uint32_t count = 0;
    uint32_t i;
    uint8_t chosen;
    int32_t chosenDbm = 0;
    int isChosenMeasured = 0;
    int isAnyMeasured = 0;

    Fuzz_Begin(&in, data, size);

    while (!Fuzz_AtEnd(&in) && count < FUZZ_LEVELS_MAX)
    {
        levels[count].channel = (uint8_t)(10 + Fuzz_Byte(&in) % 18);
        levels[count].dbm = (int8_t)Fuzz_Byte(&in);
        levels[count].isMeasured = Fuzz_Byte(&in) % 5 != 0;
        count++;
    }

    chosen = ZigbeeChannel_Choose(levels, count);
    FUZZ_REQUIRE(fuzzIsPrimary(chosen));

    for (i = 0; i < count; i++)
    {
        if (!levels[i].isMeasured || !fuzzIsPrimary(levels[i].channel))
            continue;

        isAnyMeasured = 1;

        if (levels[i].channel == chosen && (!isChosenMeasured || levels[i].dbm < chosenDbm))
        {
            chosenDbm = levels[i].dbm;
            isChosenMeasured = 1;
        }
    }

    if (!isAnyMeasured)
    {
        FUZZ_REQUIRE(chosen == ZIGBEE_CHANNEL_DEFAULT);
        return 0;
    }

    FUZZ_REQUIRE(isChosenMeasured);

    for (i = 0; i < count; i++)
    {
        if (levels[i].isMeasured && fuzzIsPrimary(levels[i].channel))
            FUZZ_REQUIRE(chosenDbm - levels[i].dbm <= ZIGBEE_CHANNEL_TIE_DB);
    }

    return 0;
}
