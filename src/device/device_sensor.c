/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "device_inner.h"

/* The resource's item of name; 0 for none. */
static ModelItem *deviceSensorItem(const Devices *devices, const ModelResource *resource, DcAtom name)
{
    ModelItem *item;
    uint32_t i;

    for (i = 0; i < resource->itemCount; i++)
    {
        item = &devices->model->items[resource->firstItem + i];

        if (item->def->name == name)
            return item;
    }

    return 0;
}

/* 1 for an item deCONZ v2 sets back to false after config/duration, while it is true. */
static int deviceSensorIsTimed(const Devices *devices, const ModelItem *item)
{
    return (item->def->name == devices->sensorNames.presence || item->def->name == devices->sensorNames.vibration) &&
           item->type == MODEL_ITEM_BOOL && item->number != 0;
}

/* item due back to false its sub-device's config/duration seconds after setAtMs, as deCONZ v2's
   durationDue of lastSet: a duration of 0, or none, arms nothing and leaves an earlier one as it is */
static void deviceSensorArm(Devices *devices, const ModelResource *resource, const ModelItem *item,
                            uint32_t setAtMs)
{
    const ModelItem *duration = deviceSensorItem(devices, resource, devices->sensorNames.duration);
    DeviceItem *own = Device_ItemOf(devices, item);

    own->isSetTrueToArm = 0;

    if (!duration || duration->type != MODEL_ITEM_INTEGER || duration->number <= 0)
        return;

    own->hasDurationDue = 1;
    own->durationDueMs = setAtMs + (uint32_t)duration->number * 1000u;
}

void DeviceSensor_HeardTrue(Devices *devices, const ModelItem *item)
{
    if (deviceSensorIsTimed(devices, item))
        Device_ItemOf(devices, item)->isSetTrueToArm = 1;
}

void DeviceSensor_Arm(Devices *devices, ModelDevice *device)
{
    const ModelResource *resource;
    const ModelItem *item;
    uint32_t r;
    uint32_t i;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &devices->model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount; i++)
        {
            item = &devices->model->items[resource->firstItem + i];

            if (Device_ItemOf(devices, item)->isSetTrueToArm)
                deviceSensorArm(devices, resource, item, item->heardAtMs);
        }
    }
}

void DeviceSensor_Restored(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    const ModelResource *resource;
    const ModelItem *item;
    uint32_t r;
    uint32_t i;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &devices->model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount; i++)
        {
            item = &devices->model->items[resource->firstItem + i];

            if (item->isRestored && deviceSensorIsTimed(devices, item))
                deviceSensorArm(devices, resource, item, nowMs);
        }
    }
}

void DeviceSensor_Turn(Devices *devices, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device;
    ModelResource *resource;
    ModelItem *item;
    DeviceItem *own;
    ModelValue value;
    uint32_t d;
    uint32_t r;
    uint32_t i;

    for (d = 0; d < MODEL_DEVICE_MAX; d++)
    {
        device = &model->devices[d];

        for (r = 0; device->isUsed && r < device->resourceCount; r++)
        {
            resource = &model->resources[device->firstResource + r];

            for (i = 0; i < resource->itemCount; i++)
            {
                item = &model->items[resource->firstItem + i];
                own = Device_ItemOf(devices, item);

                if (!own->hasDurationDue || !Device_IsDue(own->durationDueMs, nowMs))
                    continue;

                own->hasDurationDue = 0;

                if (!deviceSensorIsTimed(devices, item))
                    continue;

                Dc_memset(&value, 0, sizeof(value));
                value.kind = MODEL_VALUE_BOOL;

                if (Device_SetHeard(devices, device, resource, item, &value, nowMs) != MODEL_ITEM_REFUSED)
                    DeviceStamp_Resource(devices, resource, MODEL_STAMP_STATE, nowMs);
            }
        }
    }
}

int DeviceSensor_Deadline(const Devices *devices, uint32_t nowMs, uint32_t *atMs)
{
    const DeviceItem *own;
    int hasOne = 0;
    uint32_t i;

    for (i = 0; i < devices->model->itemCount; i++)
    {
        own = &devices->items[i];

        if (!own->hasDurationDue)
            continue;

        if (!hasOne || (int32_t)(own->durationDueMs - nowMs) < (int32_t)(*atMs - nowMs))
            *atMs = own->durationDueMs;

        hasOne = 1;
    }

    return hasOne;
}

/* The resource's integer item of name moved by delta through the client's setter, as deCONZ v2
   moves it, isClamped holding it within its range where deCONZ v2 clamps it; one the setter does
   not take left as it was, and told; one never set not moved. */
static void deviceSensorMove(Devices *devices, ModelDevice *device, ModelResource *resource, DcAtom name,
                             int64_t delta, int isClamped)
{
    ModelItem *item = deviceSensorItem(devices, resource, name);
    DeviceEvent event;
    ModelValue value;
    int64_t moved;
    int64_t min;
    int64_t max;

    if (!item || !item->isSet || item->isReference || item->type != MODEL_ITEM_INTEGER)
        return;

    moved = item->number + delta;

    /* the item holds its DDF's range alone: its item file's is its definition's */
    min = item->def->rangeMin;
    max = item->def->rangeMax;

    if (item->hasRange)
    {
        min = item->rangeMin;
        max = item->rangeMax;
    }

    if (isClamped && (item->hasRange || item->def->hasRange) && moved < min)
        moved = min;

    if (isClamped && (item->hasRange || item->def->hasRange) && moved > max)
        moved = max;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_NUMBER;
    value.number = (double)moved;

    if (Device_SetItem(devices, device, resource, item, &value) != MODEL_ITEM_REFUSED)
        return;

    Dc_memset(&event, 0, sizeof(event));
    event.type = DEVICE_EVENT_MOVE_REFUSED;
    event.device = device;
    event.ieee = device->ieee;
    event.resource = resource;
    event.item = item;

    if (devices->sink.event)
        devices->sink.event(devices->sink.context, &event);
}

void DeviceSensor_ClientSet(Devices *devices, ModelDevice *device, ModelResource *resource, const ModelItem *item,
                            int64_t previous)
{
    /* a thermostat's offset is deCONZ v2's to write to it, whether its DDF writes it or not */
    if (item->def->name != devices->sensorNames.offset || item->type != MODEL_ITEM_INTEGER ||
        item->number == previous || resource->type == devices->sensorNames.thermostat)
        return;

    deviceSensorMove(devices, device, resource, devices->sensorNames.temperature, item->number - previous, 0);
    deviceSensorMove(devices, device, resource, devices->sensorNames.humidity, item->number - previous, 1);
}
