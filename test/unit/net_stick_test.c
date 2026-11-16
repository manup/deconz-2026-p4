/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/net/net_stick: which USB serial device is which ConBee, by legacy deCONZ's rule,
   and the baud each takes. No device is enumerated here. */

#include "harness.h"
#include "net_stick.h"

int main(void)
{
    CHECK(NetStick_Classify(0x1CF1, 0x0030, "ConBee II", "DE1997691") == NET_STICK_CONBEE_II, "1cf1:0030 is a ConBee II");
    CHECK(NetStick_Classify(0x0403, 0x6015, "ConBee III", "DM01ABCD") == NET_STICK_CONBEE_III,
          "a product named ConBee III is one, whatever its serial");
    CHECK(NetStick_Classify(0x0403, 0x6015, "FT230X Basic UART", "DE2200001") == NET_STICK_CONBEE_III,
          "an FTDI bridge with a DE serial is a ConBee III");
    CHECK(NetStick_Classify(0x0403, 0x6015, "FT230X Basic UART", "DM01H1FS") == NET_STICK_CONBEE_I,
          "and with another serial a ConBee I, as the bench's DM01H1FS is");
    CHECK(NetStick_Classify(0x0403, 0x6001, "FT232R USB UART", "A1B2") == NET_STICK_NONE, "another FTDI chip is no stick");
    CHECK(NetStick_Classify(0x303A, 0x1001, "USB JTAG/serial debug unit", "10:BD") == NET_STICK_NONE,
          "nor is any other USB serial device");
    CHECK(NetStick_Classify(0x0403, 0x6015, "", "D") == NET_STICK_CONBEE_I, "a one-letter serial is read safely");
    CHECK(NetStick_Baud(NET_STICK_CONBEE_I) == 57600, "a ConBee I runs at 57 600");
    CHECK(NetStick_Baud(NET_STICK_CONBEE_II) == 115200 && NetStick_Baud(NET_STICK_CONBEE_III) == 115200,
          "the others at 115 200");
    return Harness_Finish("net_stick");
}
