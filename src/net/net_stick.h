/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_STICK_H
#define NET_STICK_H

/* Finding a stick when none is named, among the USB serial devices phoscon_zbstack's
   locator lists, by legacy deCONZ's rule (its device_enumerator.cpp): 1cf1:0030 is a
   ConBee II; product "ConBee III" a ConBee III; an FTDI 0403:6015 a ConBee III when
   its serial starts with "DE", else a ConBee I, whose bridge reports only its own
   product name. A RaspBee sits on a UART and is never found this way; it is named
   with --dev. The stick is named by its serial number (usb-serial:<serial>), which
   the stack finds again wherever the system puts it next. */

#include <stdint.h>
#include "dc_status.h"

#define NET_STICK_PATH_MAX 96

typedef enum NetStickKind
{
    NET_STICK_NONE = 0,
    NET_STICK_CONBEE_I = 1,
    NET_STICK_CONBEE_II = 2,
    NET_STICK_CONBEE_III = 3
} NetStickKind;

typedef struct NetStick
{
    char path[NET_STICK_PATH_MAX];
    NetStickKind kind;
    uint32_t baud;              /* 57 600 for a ConBee I, 115 200 for the others */
    uint32_t found;             /* sticks found in all; the first is the one taken */
} NetStick;

/* DC_ERR_NOT_FOUND when no ConBee is attached. */
DcStatus NetStick_Find(NetStick *stick);
/* The attached ConBee that path names, as a device node or usb-serial:<serial>;
   DC_ERR_NOT_FOUND when it is none of them, as a RaspBee's UART is not. */
DcStatus NetStick_Describe(const char *path, NetStick *stick);

/* What a USB serial device is, by legacy deCONZ's rule above. */
NetStickKind NetStick_Classify(uint16_t vendorId, uint16_t productId, const char *product, const char *serial);
uint32_t NetStick_Baud(NetStickKind kind);
const char *NetStick_Name(NetStickKind kind);

#endif /* NET_STICK_H */
