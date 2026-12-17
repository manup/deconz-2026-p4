/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zigbee/zigbee_rcp: which USB serial device is which ConBee, by deCONZ v2's rule,
   the baud each takes, and phoscon_rcp's version in its firmware's text. No device is
   enumerated here. */

#include "harness.h"
#include "dc_mem.h"
#include "zigbee_rcp.h"

static int testVersion(const char *text, int major, int minor, int patch)
{
    ZigbeeVersion version;

    return ZigbeeRcp_Version(DcStr_Make(text, Dc_strnlen(text, 64)), &version) == DC_OK && version.major == major &&
           version.minor == minor && version.patch == patch;
}

static int testNoVersion(const char *text)
{
    ZigbeeVersion version;

    return ZigbeeRcp_Version(DcStr_Make(text, Dc_strnlen(text, 64)), &version) == DC_ERR_NOT_FOUND && version.major == 0 &&
           version.minor == 0 && version.patch == 0;
}

static void testVersions(void)
{
    CHECK(testVersion("DSPINEL/1.0; AT86RF233; phoscon-rcp 0.3.1", 0, 3, 1) &&
              testVersion("DSPINEL/1.0; EFR32MG21; phoscon-rcp 1.12.0", 1, 12, 0) &&
              testVersion("DSPINEL/1.0; ATmega256RFR2; phoscon-rcp 0.3.1", 0, 3, 1) &&
              testVersion("DSPINEL/1.0; ESP32-C6; phoscon-rcp 255.0.7", 255, 0, 7),
          "each board's text: its version after phoscon-rcp");
    CHECK(testVersion("DSPINEL/1.0; AT86RF233; phoscon-rcp 0.3.0+gd736f90b.dirty", 0, 3, 0),
          "a build's suffix ignored");
    CHECK(testNoVersion("DSPINEL/1.0; AT86RF233") && testNoVersion("") && testNoVersion("phoscon-rcp ") &&
              testNoVersion("phoscon-rcp 0.3") && testNoVersion("phoscon-rcp 0.256.1") &&
              testNoVersion("phoscon-rcp 0.3.x") && testNoVersion("phoscon-rcp v0.3.1"),
          "no version: none named, cut short, a part past 255 or not a number; 0.0.0");
}

int main(void)
{
    CHECK(ZigbeeRcp_Classify(0x1CF1, 0x0030, "ConBee II", "DE1997691") == ZIGBEE_RCP_CONBEE_II, "1cf1:0030 is a ConBee II");
    CHECK(ZigbeeRcp_Classify(0x0403, 0x6015, "ConBee III", "DM01ABCD") == ZIGBEE_RCP_CONBEE_III,
          "a product named ConBee III is one, whatever its serial");
    CHECK(ZigbeeRcp_Classify(0x0403, 0x6015, "FT230X Basic UART", "DE2200001") == ZIGBEE_RCP_CONBEE_III,
          "an FTDI bridge with a DE serial is a ConBee III");
    CHECK(ZigbeeRcp_Classify(0x0403, 0x6015, "FT230X Basic UART", "DM01H1FS") == ZIGBEE_RCP_CONBEE_I,
          "and with another serial a ConBee I, as the bench's DM01H1FS is");
    CHECK(ZigbeeRcp_Classify(0x0403, 0x6001, "FT232R USB UART", "A1B2") == ZIGBEE_RCP_NONE, "another FTDI chip is no RCP");
    CHECK(ZigbeeRcp_Classify(0x303A, 0x1001, "USB JTAG/serial debug unit", "10:BD") == ZIGBEE_RCP_NONE,
          "nor is any other USB serial device");
    CHECK(ZigbeeRcp_Classify(0x0403, 0x6015, "", "D") == ZIGBEE_RCP_CONBEE_I, "a one-letter serial is read safely");
    CHECK(ZigbeeRcp_Baud(ZIGBEE_RCP_CONBEE_I) == 57600, "a ConBee I runs at 57 600");
    CHECK(ZigbeeRcp_Baud(ZIGBEE_RCP_CONBEE_II) == 115200 && ZigbeeRcp_Baud(ZIGBEE_RCP_CONBEE_III) == 115200,
          "the others at 115 200");
    testVersions();
    return Harness_Finish("zigbee_rcp");
}
