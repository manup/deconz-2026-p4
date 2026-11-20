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
#include "dc_time.h"
#include "model_uid.h"
#include "rest_devices.h"

#define REST_DEVICES_ENTRY_MAX 128      /* a sub-device's items: the corpus's most is 57 */

/* A sub-device's member: an attr/ item by its name, or a prefix's group of items. */
typedef struct RestEntry
{
    DcStr key;
    DcStr name;                     /* the item's name after its prefix */
    const ModelItem *item;
    int isAttr;
} RestEntry;

/* the attr/ items legacy lifts to the device's top, from its first sub-device that has them */
static const char *const s_top[] = { "lastannounced", "lastseen", "manufacturername", "modelid", "name", "swversion" };

static int restIsTop(DcStr name)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_top) / sizeof(s_top[0]); i++)
    {
        if (DcStr_Equal(name, DcStr_Bounded(s_top[i], 32)))
            return 1;
    }

    return 0;
}

void RestDevices_List(const Model *model, JsonOut *out)
{
    char mac[MODEL_UID_MAC_MAX];
    uint32_t i;

    JsonOut_ArrayBegin(out);

    for (i = 0; model && i < MODEL_DEVICE_MAX; i++)
    {
        if (!model->devices[i].isUsed)
            continue;

        ModelUid_Mac(model->devices[i].ieee, mac);
        JsonOut_String(out, DcStr_Bounded(mac, sizeof(mac)));
    }

    JsonOut_ArrayEnd(out);
}

const ModelDevice *RestDevices_Find(const Model *model, DcStr uniqueId)
{
    char text[MODEL_UID_MAC_MAX];
    uint64_t ieee;

    if (!model || uniqueId.length >= sizeof(text))
        return 0;

    Dc_memcpy(text, uniqueId.text, uniqueId.length);
    text[uniqueId.length] = '\0';

    if (ModelUid_ParseMac(text, &ieee) != DC_OK)
        return 0;

    return Model_DeviceOf(model, ieee);
}

/* An item's value as its QVariant is written: null while it was never set. */
static void restValue(const ModelItem *item, JsonOut *out)
{
    if (!item->isSet)
        JsonOut_Null(out);
    else if (item->type == MODEL_ITEM_BOOL)
        JsonOut_Bool(out, item->number != 0);
    else if (item->type == MODEL_ITEM_INTEGER || item->type == MODEL_ITEM_INTEGER64)
        JsonOut_Int(out, item->number);
    else if (item->type == MODEL_ITEM_REAL)
        JsonOut_Double(out, item->real);
    else if (item->type == MODEL_ITEM_STRING)
        JsonOut_String(out, DC_TEXT_GET(item->text));
    else
        JsonOut_Null(out);
}

/* lastupdated: when it was last heard, as the wall clock had it, "" when never */
static void restLastUpdated(const ModelItem *item, uint32_t nowMs, uint64_t wallMs, JsonOut *out)
{
    char text[DC_TIME_TEXT_LENGTH + 2];
    uint32_t ago = nowMs - item->heardAtMs;

    if (!item->isHeard || wallMs == 0 || ago > wallMs)
    {
        JsonOut_String(out, DC_STR(""));
        return;
    }

    DcTime_UtcText(wallMs - ago, text);
    text[DC_TIME_TEXT_LENGTH] = 'Z';
    JsonOut_String(out, DcStr_Make(text, DC_TIME_TEXT_LENGTH + 1));
}

static void restSort(RestEntry *entries, uint32_t count, int byName)
{
    RestEntry entry;
    uint32_t i;
    uint32_t j;

    for (i = 1; i < count; i++)
    {
        entry = entries[i];

        for (j = i; j > 0; j--)
        {
            DcStr a = entries[j - 1].key;
            DcStr b = entry.key;

            if (byName)
            {
                a = entries[j - 1].name;
                b = entry.name;
            }

            if (JsonOut_KeyCompare(a, b) <= 0)
                break;

            entries[j] = entries[j - 1];
        }

        entries[j] = entry;
    }
}

/* One sub-device's map: its attr/ items by name, the model's uniqueid and type for
   theirs; every other prefix an object of its items. */
static void restSubDevice(const Model *model, const ModelDevice *device, const ModelResource *resource,
                          uint32_t nowMs, uint64_t wallMs, JsonOut *out)
{
    RestEntry entries[REST_DEVICES_ENTRY_MAX];
    RestEntry group[REST_DEVICES_ENTRY_MAX];
    char uniqueId[MODEL_UID_MAX];
    const ModelItem *item;
    DcStr name;
    uint32_t count = 0;
    uint32_t groupCount;
    uint32_t slash;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < resource->itemCount && count < REST_DEVICES_ENTRY_MAX; i++)
    {
        item = &model->items[resource->firstItem + i];
        name = DcAtoms_Text(model->atoms, item->ddf->name);

        if (item->ddf->hasPublic && !item->ddf->isPublic)
            continue;

        for (slash = 0, j = 0; j < name.length; j++)
        {
            if (name.text[j] == '/' && slash == 0)
                slash = j;
            else if (name.text[j] == '/')
                slash = name.length;
        }

        /* two parts alone, as legacy splits the suffix */
        if (slash == 0 || slash >= name.length - 1)
            continue;

        entries[count].key = DcStr_Make(name.text, slash);
        entries[count].name = DcStr_Make(name.text + slash + 1, name.length - slash - 1);
        entries[count].item = item;
        entries[count].isAttr = DcStr_Equal(entries[count].key, DC_STR("attr"));

        if (entries[count].isAttr)
            entries[count].key = entries[count].name;

        if (DcStr_Equal(name, DC_STR("attr/id")) || DcStr_Equal(name, DC_STR("state/lastupdated")) ||
            (entries[count].isAttr && restIsTop(entries[count].name)))
            continue;

        count++;
    }

    restSort(entries, count, 0);
    ModelUid_SubDevice(device->ieee, resource->endpoint, resource->ddf->hasCluster, resource->ddf->cluster, uniqueId);
    JsonOut_ObjectBegin(out);

    for (i = 0; i < count; i = j)
    {
        JsonOut_Key(out, entries[i].key);

        if (entries[i].isAttr)
        {
            if (DcStr_Equal(entries[i].name, DC_STR("uniqueid")))
                JsonOut_String(out, DcStr_Bounded(uniqueId, sizeof(uniqueId)));
            else if (DcStr_Equal(entries[i].name, DC_STR("type")))
                JsonOut_String(out, DcAtoms_Text(model->atoms, resource->ddf->type));
            else
                restValue(entries[i].item, out);

            j = i + 1;
            continue;
        }

        /* the prefix's items, by name */
        for (j = i, groupCount = 0; j < count && !entries[j].isAttr && DcStr_Equal(entries[j].key, entries[i].key); j++)
            group[groupCount++] = entries[j];

        restSort(group, groupCount, 1);
        JsonOut_ObjectBegin(out);

        for (slash = 0; slash < groupCount; slash++)
        {
            JsonOut_Key(out, group[slash].name);
            JsonOut_ObjectBegin(out);
            JsonOut_Key(out, DC_STR("lastupdated"));
            restLastUpdated(group[slash].item, nowMs, wallMs, out);
            JsonOut_Key(out, DC_STR("value"));
            restValue(group[slash].item, out);
            JsonOut_ObjectEnd(out);
        }

        JsonOut_ObjectEnd(out);
    }

    JsonOut_ObjectEnd(out);
}

/* the top's attr/ item of name: the first sub-device's that has it */
static const ModelItem *restTopItem(const Model *model, const ModelDevice *device, const char *name)
{
    const ModelItem *item = 0;
    uint32_t r;

    for (r = 0; !item && r < device->resourceCount; r++)
        item = Model_ItemOf(model, device, r, name);

    return item;
}

int RestDevices_Device(const Model *model, const ModelDevice *device, uint32_t nowMs, uint64_t wallMs, JsonOut *out)
{
    static const char *const items[] = { "attr/lastannounced", "attr/lastseen", 0, 0, "attr/name", 0, "attr/swversion" };
    static const char *const keys[] = { "lastannounced", "lastseen", "manufacturername", "modelid", "name", "subdevices",
                                        "swversion" };
    char mac[MODEL_UID_MAC_MAX];
    const ModelItem *item;
    uint32_t i;
    uint32_t r;

    if (!device)
        return 0;

    ModelUid_Mac(device->ieee, mac);
    JsonOut_ObjectBegin(out);

    for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
    {
        if (i == 2 && device->manufacturer != 0)
        {
            JsonOut_Key(out, DC_STR("manufacturername"));
            JsonOut_String(out, DcAtoms_Text(model->atoms, device->manufacturer));
        }
        else if (i == 3 && device->model != 0)
        {
            JsonOut_Key(out, DC_STR("modelid"));
            JsonOut_String(out, DcAtoms_Text(model->atoms, device->model));
        }
        else if (i == 5)
        {
            JsonOut_Key(out, DC_STR("subdevices"));
            JsonOut_ArrayBegin(out);

            for (r = 0; r < device->resourceCount; r++)
                restSubDevice(model, device, &model->resources[device->firstResource + r], nowMs, wallMs, out);

            JsonOut_ArrayEnd(out);
        }
        else if (items[i] && (item = restTopItem(model, device, items[i])) != 0 &&
                 !(item->ddf->hasPublic && !item->ddf->isPublic))
        {
            /* as legacy's toString of the item */
            JsonOut_Key(out, DcStr_Bounded(keys[i], 32));

            if (item->isSet && item->type == MODEL_ITEM_STRING)
                JsonOut_String(out, DC_TEXT_GET(item->text));
            else
                JsonOut_String(out, DC_STR(""));
        }
    }

    JsonOut_Key(out, DC_STR("uniqueid"));
    JsonOut_String(out, DcStr_Bounded(mac, sizeof(mac)));
    JsonOut_ObjectEnd(out);
    return 1;
}
