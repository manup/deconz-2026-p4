/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_RCP_H
#define NET_RCP_H

/* Finding an RCP when none is named, among the USB serial devices phoscon_zbstack's
   locator lists, by legacy deCONZ's rule (its device_enumerator.cpp): 1cf1:0030 is a
   ConBee II; product "ConBee III" a ConBee III; an FTDI 0403:6015 a ConBee III when
   its serial starts with "DE", else a ConBee I, whose bridge reports only its own
   product name. A RaspBee sits on a UART and is never found this way; it is named
   with --dev. The RCP is named by its serial number (usb-serial:<serial>), which
   the stack finds again wherever the system puts it next. And phoscon_rcp's version,
   read from the text its firmware answers. */

#include <stdint.h>
#include "dc_status.h"
#include "dc_str.h"
#include "net_types.h"

#define NET_RCP_PATH_MAX 96

typedef enum NetRcpKind
{
    NET_RCP_NONE = 0,
    NET_RCP_CONBEE_I = 1,
    NET_RCP_CONBEE_II = 2,
    NET_RCP_CONBEE_III = 3
} NetRcpKind;

typedef struct NetRcp
{
    char path[NET_RCP_PATH_MAX];
    NetRcpKind kind;
    uint32_t baud;              /* by its kind: NetRcp_Baud */
    uint32_t found;             /* RCPs found in all; the first is the one taken */
} NetRcp;

/* DC_ERR_NOT_FOUND when no ConBee is attached. */
DcStatus NetRcp_Find(NetRcp *rcp);
/* The attached ConBee that path names, as a device node or usb-serial:<serial>;
   DC_ERR_NOT_FOUND when it is none of them, as a RaspBee's UART is not; DC_ERR_INVALID
   for a path longer than NET_RCP_PATH_MAX - 1. */
DcStatus NetRcp_Describe(const char *path, NetRcp *rcp);

/* What a USB serial device is, by legacy deCONZ's rule above. */
NetRcpKind NetRcp_Classify(uint16_t vendorId, uint16_t productId, const char *product, const char *serial);
uint32_t NetRcp_Baud(NetRcpKind kind);
const char *NetRcp_Name(NetRcpKind kind);

/* phoscon_rcp's version in the NCP_VERSION text its firmware answers, after "phoscon-rcp ":
   "DSPINEL/1.0; AT86RF233; phoscon-rcp 0.3.1", what follows its patch ignored.
   DC_ERR_NOT_FOUND when the text names none, or a part of it is past 255. */
DcStatus NetRcp_Version(DcStr text, NetVersion *version);

#endif /* NET_RCP_H */
