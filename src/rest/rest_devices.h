/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_DEVICES_H
#define REST_DEVICES_H

/* /devices' answers as legacy's rest_devices.cpp writes them, from the model; each row
   against legacy's in docs/internals/http-parity.md. Pure: the model and the clocks are
   the caller's, on the thread that owns the model. */

#include <stdint.h>
#include "json_out.h"
#include "model.h"

/* GET /devices: every device's uniqueid. */
void RestDevices_List(const Model *model, JsonOut *out);

/* GET /devices/<uniqueid> as legacy's getDevice: the device's names at the top, then each
   sub-device's public items of two parts: an attr/ one by its name, any other under its
   prefix as {"lastupdated", "value"}; lastupdated when it was last heard, by the wall
   clock, nowMs the model's clock now and wallMs the wall's. 0 for no such device. */
int RestDevices_Device(const Model *model, const ModelDevice *device, uint32_t nowMs, uint64_t wallMs, JsonOut *out);

/* The device of a uniqueid's text, a mac; 0 for none. */
const ModelDevice *RestDevices_Find(const Model *model, DcStr uniqueId);

#endif /* REST_DEVICES_H */
