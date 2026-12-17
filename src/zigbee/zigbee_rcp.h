/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZIGBEE_RCP_H
#define ZIGBEE_RCP_H

/* Finding an RCP when none is named, among the USB serial devices phoscon_zbstack's
   locator lists, by deCONZ v2's rule; a RaspBee sits on a UART and is never found this
   way. The RCP is named by its serial number (usb-serial:<serial>), which the stack finds
   again wherever the system puts it next. And phoscon_rcp's version, read from the text
   its firmware answers. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "zigbee_types.h"

#define ZIGBEE_RCP_PATH_MAX 96

typedef enum ZigbeeRcpKind
{
    ZIGBEE_RCP_NONE = 0,
    ZIGBEE_RCP_CONBEE_I = 1,
    ZIGBEE_RCP_CONBEE_II = 2,
    ZIGBEE_RCP_CONBEE_III = 3
} ZigbeeRcpKind;

typedef struct ZigbeeRcp
{
    char path[ZIGBEE_RCP_PATH_MAX];
    ZigbeeRcpKind kind;
    uint32_t baud;              /* by its kind: ZigbeeRcp_Baud */
    uint32_t found;             /* RCPs found in all; the first is the one taken */
} ZigbeeRcp;

/* DC_ERR_NOT_FOUND when no ConBee is attached. */
DcStatus ZigbeeRcp_Find(ZigbeeRcp *rcp);
/* The attached ConBee that path names, as a device node or usb-serial:<serial>;
   DC_ERR_NOT_FOUND when it is none of them, as a RaspBee's UART is not; DC_ERR_INVALID
   for a path longer than ZIGBEE_RCP_PATH_MAX - 1. */
DcStatus ZigbeeRcp_Describe(const char *path, ZigbeeRcp *rcp);

ZigbeeRcpKind ZigbeeRcp_Classify(uint16_t vendorId, uint16_t productId, const char *product, const char *serial);
uint32_t ZigbeeRcp_Baud(ZigbeeRcpKind kind);
const char *ZigbeeRcp_Name(ZigbeeRcpKind kind);

/* phoscon_rcp's version in the NCP_VERSION text its firmware answers, after "phoscon-rcp ":
   "DSPINEL/1.0; AT86RF233; phoscon-rcp 0.3.1", what follows its patch ignored.
   DC_ERR_NOT_FOUND when the text names none, or a part of it is past 255. */
DcStatus ZigbeeRcp_Version(DcStr text, ZigbeeVersion *version);

#endif /* ZIGBEE_RCP_H */
