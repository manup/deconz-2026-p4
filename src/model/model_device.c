/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include <stdint.h>
#include "dc_mem.h"
#include "dc_str.h"
#include "model_inner.h"
#include "model_uid.h"
#include "zcl_spec.h"


/* The sources a device's resource file may name, by ModelDeviceSource. */
static const char *const s_sources[] = {
    0, "reachable", "sleeper", "ieee", "nwk", "uniqueid", "manufacturer", "model", "otaversion", "zonetype"
};

int Model_SourceOf(DcStr name)
{
    uint32_t i;

    for (i = 1; i < sizeof(s_sources) / sizeof(s_sources[0]); i++)
    {
        if (DcStr_Equal(name, DcStr_Bounded(s_sources[i], 16)))
            return (int)i;
    }

    return -1;
}

DcStatus Model_DefineDevice(Model *model, const ModelItemSpec *specs, const uint8_t *sources, uint32_t count)
{
    uint32_t i;

    if (count > MODEL_DEVICE_ITEM_MAX)
        return DC_ERR_INVALID;

    for (i = 0; i < count; i++)
    {
        model->deviceSpecs[i] = specs[i];
        model->deviceSources[i] = sources[i];
    }

    model->deviceItemCount = count;
    return DC_OK;
}

static ModelItem *modelDeviceItems(Model *model, const ModelDevice *device)
{
    return &model->deviceItems[Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX];
}

void ModelInner_MakeDeviceItems(Model *model, ModelDevice *device)
{
    ModelItem *items = modelDeviceItems(model, device);
    uint32_t i;

    for (i = 0; i < model->deviceItemCount; i++)
    {
        ModelItem_Init(&items[i], model->deviceSpecs[i].def);
        items[i].isPublic = model->deviceSpecs[i].isPublic;

        if (model->deviceSources[i] == MODEL_SOURCE_NONE)
            ModelInner_SetDefault(&items[i], &model->deviceSpecs[i].defaultValue);
    }

    Model_SyncDevice(model, device);
}

ModelItem *Model_DeviceItem(Model *model, const ModelDevice *device, DcAtom name, uint8_t *source)
{
    ModelItem *items = modelDeviceItems(model, device);
    uint32_t i;

    for (i = 0; name != 0 && i < model->deviceItemCount; i++)
    {
        if (items[i].def && items[i].def->name == name)
        {
            if (source)
                *source = model->deviceSources[i];

            return &items[i];
        }
    }

    return 0;
}

const ModelItem *Model_DeviceItemOf(const Model *model, const ModelDevice *device, const char *name)
{
    const ModelItem *items = &model->deviceItems[Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX];
    DcAtom atom;
    uint32_t i;

    if (!name || DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK)
        return 0;

    for (i = 0; i < model->deviceItemCount; i++)
    {
        if (items[i].def && items[i].def->name == atom)
            return &items[i];
    }

    return 0;
}

int Model_ServesAt(const ModelDevice *device, uint32_t endpoint, uint16_t cluster)
{
    uint32_t i;
    uint32_t j;

    for (i = 0; i < device->simpleCount; i++)
    {
        for (j = 0; device->simple[i].endpoint == endpoint && j < device->simple[i].inputCount; j++)
        {
            if (device->simple[i].inputClusters[j] == cluster)
                return 1;
        }
    }

    return 0;
}

static int modelServes(const ModelDevice *device, uint16_t cluster)
{
    uint32_t i;
    uint32_t j;

    for (i = 0; i < device->simpleCount; i++)
    {
        for (j = 0; j < device->simple[i].inputCount; j++)
        {
            if (device->simple[i].inputClusters[j] == cluster)
                return 1;
        }
    }

    return 0;
}

/* item = the text of an atom of the model's, "" for none */
static void modelSetAtom(Model *model, ModelItem *item, DcAtom atom)
{
    ModelValue value;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = DcAtoms_Text(model->atoms, atom);
    (void)ModelItem_Set(item, &value);
}

static void modelSetNumber(ModelItem *item, double number)
{
    ModelValue value;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_NUMBER;
    value.number = number;
    (void)ModelItem_Set(item, &value);
}

static void modelSetBool(ModelItem *item, int isTrue)
{
    ModelValue value;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_BOOL;
    value.number = isTrue != 0;
    (void)ModelItem_Set(item, &value);
}

/* A sub-device's item of a cascaded name with a source of its own: its value the device's
   too, so that its other sub-devices read it; not over one the
   device fills from a field of its own. */
static void modelWriteThrough(Model *model, ModelDevice *device)
{
    const ModelResource *resource;
    const ModelItem *from;
    ModelItem *to;
    uint32_t base = Model_IndexOf(model, device) * MODEL_DEVICE_ITEM_MAX;
    uint32_t r;
    uint32_t i;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount; i++)
        {
            from = &model->items[resource->firstItem + i];

            if (from->cascadeFrom == 0 || from->isReference || !from->isSet ||
                model->deviceSources[from->cascadeFrom - 1 - base] != MODEL_SOURCE_NONE)
                continue;

            to = &model->deviceItems[from->cascadeFrom - 1];

            if (to->isSet && to->number == from->number && to->real == from->real &&
                Dc_memcmp(to->text, from->text, sizeof(to->text)) == 0)
                continue;

            to->number = from->number;
            to->real = from->real;
            Dc_memcpy(to->text, from->text, sizeof(to->text));
            to->isSet = 1;
            to->isHeard = from->isHeard;
            to->heardAtMs = from->heardAtMs;
            to->isRestored = from->isRestored;
            to->changedAtS = from->changedAtS;
            to->isStoreDue = 1;
            to->isChangedSinceKept = 1;
        }
    }
}

void Model_SyncDevice(Model *model, ModelDevice *device)
{
    ModelItem *items = modelDeviceItems(model, device);
    ModelValue value;
    char mac[MODEL_UID_MAC_MAX];
    ModelItem *item;
    uint32_t i;

    for (i = 0; i < model->deviceItemCount; i++)
    {
        item = &items[i];

        switch (model->deviceSources[i])
        {
        case MODEL_SOURCE_REACHABLE:
            modelSetBool(item, !device->isUnreachable);
            break;

        case MODEL_SOURCE_SLEEPER:
            modelSetBool(item, (device->capability & MODEL_CAPABILITY_RX_ON) == 0);
            break;

        /* all 64 bits, the half above INT64_MAX too, as legacy's UInt64 holds them signed */
        case MODEL_SOURCE_IEEE:
            item->number = (int64_t)device->ieee;
            item->isSet = 1;
            break;

        case MODEL_SOURCE_NWK:
            modelSetNumber(item, device->networkAddress);
            break;

        case MODEL_SOURCE_UNIQUEID:
            ModelUid_Mac(device->ieee, mac);
            Dc_memset(&value, 0, sizeof(value));
            value.kind = MODEL_VALUE_STRING;
            value.text = DcStr_Bounded(mac, sizeof(mac));
            (void)ModelItem_Set(item, &value);
            break;

        case MODEL_SOURCE_MANUFACTURER:
            modelSetAtom(model, item, device->manufacturer);
            break;

        case MODEL_SOURCE_MODEL:
            modelSetAtom(model, item, device->model);
            break;

        case MODEL_SOURCE_OTA_VERSION:
            modelSetNumber(item, device->otaVersion);
            break;

        case MODEL_SOURCE_ZONE_TYPE:
            item->isSet = 0;

            if (device->hasZoneType || modelServes(device, ZCL_CLUSTER_IAS_ZONE))
                modelSetNumber(item, device->zoneType);

            break;

        default:
            break;
        }
    }

    modelWriteThrough(model, device);
}
