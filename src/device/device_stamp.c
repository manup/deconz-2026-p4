/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "device_inner.h"

/* A time item that stamp names, stamped with the wall clock: a heard one at most once its
   interval, as legacy's lastseen at most once gwLightLastSeenInterval. Set from the device
   for the per-item lastupdated REST writes; no event yet, so not logged. Due to be kept as
   legacy's setter marks an item, but a heard one, which legacy keeps only with its
   resource's other items (Model_StoreItems). */
static void deviceStamp(Devices *devices, ModelItem *item, ModelItemStamp stamp, uint32_t nowMs)
{
    int64_t wallMs = (int64_t)devices->model->wallMs;
    ModelItemResult result;

    /* a reference has no value of its own: its device's item is stamped */
    if (item->def->stamp != stamp || wallMs <= 0 || item->isReference)
        return;

    if (stamp == MODEL_STAMP_HEARD && item->isSet && wallMs - item->number >= 0 &&
        wallMs - item->number < (int64_t)item->def->stampIntervalS * 1000)
        return;

    result = ModelItem_SetTime(item, wallMs);

    if (result == MODEL_ITEM_REFUSED)
        return;

    item->isHeard = 1;
    item->isRestored = 0;
    item->heardAtMs = nowMs;

    if (result == MODEL_ITEM_CHANGED || item->changedAtS == 0)
        item->changedAtS = wallMs / 1000;

    if (result == MODEL_ITEM_CHANGED)
        item->isChangedSinceKept = 1;

    if (stamp != MODEL_STAMP_HEARD)
        item->isStoreDue = 1;
}

void DeviceStamp_Resource(Devices *devices, ModelResource *resource, ModelItemStamp stamp, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; i < resource->itemCount; i++)
        deviceStamp(devices, &devices->model->items[resource->firstItem + i], stamp, nowMs);
}

void DeviceStamp_Device(Devices *devices, ModelDevice *device, ModelItemStamp stamp, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelItem *own = &model->deviceItems[Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX];
    uint32_t r;
    uint32_t i;

    for (i = 0; i < model->deviceItemCount; i++)
    {
        if (own[i].def)
            deviceStamp(devices, &own[i], stamp, nowMs);
    }

    for (r = 0; r < device->resourceCount; r++)
        DeviceStamp_Resource(devices, &model->resources[device->firstResource + r], stamp, nowMs);
}
