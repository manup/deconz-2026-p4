/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef DEVICE_ITEM_H
#define DEVICE_ITEM_H

/* What the device layer keeps beside a model's item, by the item's index: the DDF item it
   was made from, whose parse, read and write functions produce its value, and what they
   met in this run. The model keeps the item's data; this, its producer's state. */

#include <stdint.h>
#include "ddf_compile.h"

typedef struct DeviceItem
{
    const DdfItem *ddf;
    uint8_t isParseReady;           /* its parse function took a first frame: legacy's setParseFunction */
    uint8_t isScriptErrorTold;      /* a run of its script failed, told once in the run */
    uint8_t isUnsupported;          /* its read answered UNSUPPORTED_ATTRIBUTE: not read again in the run */
    uint8_t isAnswered;             /* its read was answered in this run, its value set or not */
    uint8_t isReadForced;           /* read at the next visit, its interval passed or not (Device_ReadNow) */
    uint32_t answeredAtMs;          /* when, while isAnswered */
    uint8_t isDurationSet;          /* set true by the frame at hand: armed once its items are all set */
    uint8_t hasDurationDue;         /* to be set back to false at durationDueMs, as deCONZ v2's durationDue */
    uint32_t durationDueMs;
} DeviceItem;

#endif /* DEVICE_ITEM_H */
