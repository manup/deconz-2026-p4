/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEV_LEDVANCE_PLUG_H
#define DEV_LEDVANCE_PLUG_H

/* The LEDVANCE PLUG EU EM T, a metering smart plug and a router, as a simulated device
   (dev_device.h). Its DDF is legacy deCONZ's devices/ledvance/ledvance_plug_eu_em_t.json;
   its descriptors are the bench's own plug's, as legacy deCONZ kept them. */

#include "dev_device.h"

#define DEV_PLUG_ENDPOINT 0x01
#define DEV_PLUG_MANUFACTURER_CODE 0x1189
#define DEV_PLUG_MANUFACTURER "LEDVANCE"
#define DEV_PLUG_MODEL "PLUG EU EM T"
#define DEV_PLUG_SW_BUILD "03483712"

#define DEV_CLUSTER_BASIC 0x0000
#define DEV_CLUSTER_IDENTIFY 0x0003
#define DEV_CLUSTER_GROUPS 0x0004
#define DEV_CLUSTER_SCENES 0x0005
#define DEV_CLUSTER_ON_OFF 0x0006
#define DEV_CLUSTER_METERING 0x0702
#define DEV_CLUSTER_ELECTRICAL 0x0b04
#define DEV_CLUSTER_DIAGNOSTICS 0x0b05

#define DEV_ATTR_ON_OFF 0x0000
#define DEV_ATTR_RMS_VOLTAGE 0x0505
#define DEV_ATTR_RMS_CURRENT 0x0508
#define DEV_ATTR_ACTIVE_POWER 0x050b
#define DEV_ATTR_POWER_DIVISOR 0x0605

/* The plug, switched on. */
void Dev_LedvancePlug(DevProfile *profile);

#endif /* DEV_LEDVANCE_PLUG_H */
