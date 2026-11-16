/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEV_IKEA_RODRET_H
#define DEV_IKEA_RODRET_H

/* IKEA's RODRET wireless dimmer (E2201), a battery switch whose On/Off and Level commands
   go to a group, as a simulated device (dev_device.h). Its DDF is legacy deCONZ's
   devices/ikea/rodret_dimmer.json, whose fingerprint its endpoint follows; no real one is
   on the bench, so its other descriptors are the stack's. The real one sleeps; this one
   is an end device whose receiver stays on, as phoscon_zbstack's end device is, which is
   enough for its bindings. */

#include "dev_device.h"

#define DEV_RODRET_ENDPOINT 0x01
#define DEV_RODRET_MANUFACTURER_CODE 0x117c
#define DEV_RODRET_MANUFACTURER "IKEA of Sweden"
#define DEV_RODRET_MODEL "RODRET Dimmer"
#define DEV_RODRET_BATTERY 200          /* BatteryPercentageRemaining in half percent: full */

void Dev_IkeaRodret(DevProfile *profile);

#endif /* DEV_IKEA_RODRET_H */
