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
   was made from, whose parse, read and write functions produce its value. The model keeps
   the item's data; this, what its producer is. */

#include "ddf_compile.h"

typedef struct DeviceItem
{
    const DdfItem *ddf;
} DeviceItem;

#endif /* DEVICE_ITEM_H */
