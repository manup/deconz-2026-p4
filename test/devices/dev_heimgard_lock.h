/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEV_HEIMGARD_LOCK_H
#define DEV_HEIMGARD_LOCK_H

/* Heimgard's door lock SPL smart (HC-SLM-1), a Door Lock server, as a simulated device
   (dev_device.h). Its DDF is deCONZ v2's devices/wattle/hc-slm-1_doorlock.json; no real one is
   on the bench, so its descriptors are the DDF's and the stack's. Lock Door and Unlock Door
   turn its Lock State at once, where the real motor takes seconds; its Lock Door Response is
   not sent. The real one keeps its receiver on, as its DDF says; this one is a router. */

#include "dev_device.h"

#define DEV_LOCK_ENDPOINT 0x01
#define DEV_LOCK_MANUFACTURER "Home Control AS"
#define DEV_LOCK_MODEL "HC-SLM-1"

#define DEV_CLUSTER_DOOR_LOCK 0x0101
#define DEV_ATTR_LOCK_STATE 0x0000
#define DEV_LOCK_STATE_LOCKED 0x01
#define DEV_LOCK_STATE_UNLOCKED 0x02

/* The lock, unlocked and its door closed. */
void Dev_HeimgardLock(DevProfile *profile);

#endif /* DEV_HEIMGARD_LOCK_H */
