/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/zigbee_channel: the quietest primary channel, the preference among those as
   quiet, and what is never taken for quiet. */

#include "harness.h"
#include "zigbee_channel.h"

static ZigbeeChannelLevel testLevel(uint8_t channel, int8_t dbm)
{
    ZigbeeChannelLevel level;

    level.channel = channel;
    level.dbm = dbm;
    level.isMeasured = 1;
    return level;
}

int main(void)
{
    ZigbeeChannelLevel levels[6] = { { 0 } };

    CHECK(ZigbeeChannel_Choose(levels, 0) == ZIGBEE_CHANNEL_DEFAULT, "nothing measured: the default, 15");

    levels[0] = testLevel(11, -95);
    levels[1] = testLevel(15, -70);
    levels[2] = testLevel(20, -60);
    levels[3] = testLevel(25, -80);
    CHECK(ZigbeeChannel_Choose(levels, 4) == 11, "the clearly quietest wins, even 11");

    levels[0] = testLevel(11, -90);
    levels[3] = testLevel(25, -88);
    CHECK(ZigbeeChannel_Choose(levels, 4) == 25, "within 3 dB of the quietest, 25 is preferred to 11");

    levels[1] = testLevel(15, -87);
    CHECK(ZigbeeChannel_Choose(levels, 4) == 15, "and 15 to both");

    levels[1] = testLevel(15, -86);
    CHECK(ZigbeeChannel_Choose(levels, 4) == 25, "4 dB louder is no longer as quiet");

    levels[0] = testLevel(12, -110);
    levels[1] = testLevel(26, -110);
    levels[2] = testLevel(20, -80);
    levels[3] = testLevel(25, -70);
    CHECK(ZigbeeChannel_Choose(levels, 4) == 20, "channels that are no candidates are never taken");

    levels[0] = testLevel(15, -100);
    levels[0].isMeasured = 0;
    CHECK(ZigbeeChannel_Choose(levels, 4) == 20, "nor one the scan could not measure");

    levels[0] = testLevel(20, -100);
    levels[1] = testLevel(20, -70);
    CHECK(ZigbeeChannel_Choose(levels, 4) == 20, "a channel reported twice counts at its quietest");
    return Harness_Finish("zigbee_channel");
}
