/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "u_sstream_ex.h"
#include "stats_json.h"

static void statsJsonKey(JsonWrite *out, const char *key)
{
    JsonWrite_Key(out, DcStr_Bounded(key, 32));
}

static void statsJsonText(JsonWrite *out, const char *key, DcStr value)
{
    statsJsonKey(out, key);
    JsonWrite_String(out, value);
}

static void statsJsonNumber(JsonWrite *out, const char *key, uint64_t value)
{
    statsJsonKey(out, key);
    JsonWrite_UInt(out, value);
}

/* "0x00158d00010ffd66" or "0x9ce6": digits hex digits, lower case */
static void statsJsonHex(JsonWrite *out, const char *key, uint64_t value, unsigned digits)
{
    char text[24];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, value, digits, 0);
    statsJsonText(out, key, DcStr_Make(text, U_sstream_pos(&ss)));
}

static void statsJsonRegion(JsonWrite *out, const StatsRegion *region)
{
    JsonWrite_ObjectBegin(out);

    if (region->kind == STATS_REGION_FIXED)
    {
        statsJsonKey(out, "fixed");
        JsonWrite_Bool(out, 1);
        statsJsonText(out, "name", DcStr_Bounded(region->name, STATS_NAME_MAX));
        statsJsonNumber(out, "size", region->size);
        statsJsonText(out, "unit", DC_STR("bytes"));
        JsonWrite_ObjectEnd(out);
        return;
    }

    /* an allocator's: the page draws its amount, and does not say where it lies */
    if (region->kind == STATS_REGION_HEAP)
    {
        statsJsonKey(out, "heap");
        JsonWrite_Bool(out, 1);
    }

    statsJsonText(out, "name", DcStr_Bounded(region->name, STATS_NAME_MAX));
    statsJsonNumber(out, "peak", region->peak);
    statsJsonNumber(out, "refused", region->refused);
    statsJsonNumber(out, "size", region->size);

    if (region->kind == STATS_REGION_ENTRIES)
        statsJsonText(out, "unit", DC_STR("entries"));
    else
        statsJsonText(out, "unit", DC_STR("bytes"));

    statsJsonNumber(out, "used", region->used);
    JsonWrite_ObjectEnd(out);
}

static void statsJsonSource(JsonWrite *out, const StatsSource *source)
{
    const StatsReport *report = &source->report;
    uint32_t i;

    JsonWrite_ObjectBegin(out);
    statsJsonKey(out, "answered");
    JsonWrite_Bool(out, source->isAnswered);
    statsJsonKey(out, "counters");
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < report->counterCount; i++)
    {
        JsonWrite_ObjectBegin(out);
        statsJsonText(out, "name", DcStr_Bounded(report->counters[i].name, STATS_NAME_MAX));
        statsJsonNumber(out, "value", report->counters[i].value);
        JsonWrite_ObjectEnd(out);
    }

    JsonWrite_ArrayEnd(out);
    statsJsonKey(out, "regions");
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < report->regionCount; i++)
        statsJsonRegion(out, &report->regions[i]);

    JsonWrite_ArrayEnd(out);
    statsJsonText(out, "source", DcStr_Bounded(report->source, STATS_NAME_MAX));
    statsJsonText(out, "thread", DcStr_Bounded(report->thread, STATS_NAME_MAX));
    JsonWrite_ObjectEnd(out);
}

DcStr StatsJson_DeviceState(const Devices *devices, const ModelDevice *device)
{
    static const char *const names[] = {"not started", "node descriptor", "active endpoints", "simple descriptor",
                                        "basic", "done", "failed"};
    const Interview *interview = &Device_StateOfConst(devices, device)->interview;
    uint32_t state = (uint32_t)interview->state;

    /* one kept from an earlier run was interviewed then, and is not again */
    if (device->isKept && interview->state == INTERVIEW_IDLE)
        return DC_STR("kept");

    if (state >= sizeof(names) / sizeof(names[0]))
        return DC_STR("unknown");

    return DcStr_Bounded(names[state], 32);
}

/* The items the device table shows: what a user would look at, not how the device is
   run (no attr/, no reachable, no colour mode, no x and y). The page says how each is
   shown (webapp/js/values.js). Light level is left for lux, which says the same. */
static const char *const s_shown[] = {
    "config/battery", "config/heatsetpoint",
    "state/airqualityppb", "state/alarm", "state/bri", "state/buttonevent", "state/carbonmonoxide",
    "state/consumption", "state/ct", "state/current", "state/fire", "state/heating", "state/humidity",
    "state/lift", "state/lowbattery", "state/lux", "state/moisture", "state/on", "state/open", "state/pm2_5",
    "state/power", "state/presence", "state/pressure", "state/tampered", "state/temperature", "state/tilt",
    "state/valve", "state/vibration", "state/voltage", "state/water",
};

int StatsJson_IsShown(DcStr name)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_shown) / sizeof(s_shown[0]); i++)
    {
        if (DcStr_Equal(name, DcStr_Bounded(s_shown[i], 32)))
            return 1;
    }

    return 0;
}

/* A shown item's value as the device gave it in this run; 0 for one not shown, not
   heard, or of a type the table has no use for. */
/* item the value of slot, its device's when slot is a reference (item-definitions.md §7) */
static int statsJsonIsValue(const Model *model, const ModelItem *slot, const ModelItem *item)
{
    if (!item->isHeard || !item->def || (item->type != MODEL_ITEM_BOOL && item->type != MODEL_ITEM_INTEGER &&
                                         item->type != MODEL_ITEM_INTEGER64))
        return 0;

    return StatsJson_IsShown(DcAtoms_Text(model->atoms, slot->def->name));
}

/* Each sub-device's values, an array of [name, value] pairs, in the DDF's order: a
   sub-device apart from the next, so the second of two switches is not taken for the
   first. At most STATS_JSON_VALUES_MAX for the device, the rest left out. */
static void statsJsonValues(JsonWrite *out, const Model *model, const ModelDevice *device)
{
    const ModelResource *resource;
    const ModelItem *slot;
    const ModelItem *item;
    uint32_t written = 0;
    uint32_t r;
    uint32_t i;

    statsJsonKey(out, "values");
    JsonWrite_ArrayBegin(out);

    for (r = 0; r < device->resourceCount && device->firstResource + r < MODEL_RESOURCE_MAX; r++)
    {
        resource = &model->resources[device->firstResource + r];
        JsonWrite_ArrayBegin(out);

        for (i = 0; i < resource->itemCount && resource->firstItem + i < MODEL_ITEM_MAX; i++)
        {
            slot = &model->items[resource->firstItem + i];
            item = Model_Value(model, slot);

            if (written == STATS_JSON_VALUES_MAX || !statsJsonIsValue(model, slot, item))
                continue;

            JsonWrite_ArrayBegin(out);
            JsonWrite_String(out, DcAtoms_Text(model->atoms, slot->def->name));

            if (item->type == MODEL_ITEM_BOOL)
                JsonWrite_Bool(out, item->number != 0);
            else
                JsonWrite_Int(out, item->number);

            JsonWrite_ArrayEnd(out);
            written++;
        }

        JsonWrite_ArrayEnd(out);
    }

    JsonWrite_ArrayEnd(out);
}

static void statsJsonDevice(JsonWrite *out, const StatsSnapshot *snapshot, const ModelDevice *device)
{
    const Model *model = snapshot->model;
    uint32_t startMs = snapshot->startMs;
    uint32_t items = 0;
    uint32_t i;

    for (i = 0; i < device->resourceCount && device->firstResource + i < MODEL_RESOURCE_MAX; i++)
        items += model->resources[device->firstResource + i].itemCount;

    JsonWrite_ObjectBegin(out);
    statsJsonHex(out, "ieee", device->ieee, 16);
    statsJsonNumber(out, "items", items);
    statsJsonKey(out, "lastheard");

    if (device->isHeard)
        JsonWrite_UInt(out, (uint32_t)(device->heardMs - startMs));
    else
        JsonWrite_Null(out);

    statsJsonText(out, "manufacturer", DcAtoms_Text(model->atoms, device->manufacturer));
    statsJsonText(out, "model", DcAtoms_Text(model->atoms, device->model));
    statsJsonHex(out, "nwk", device->networkAddress, 4);
    statsJsonNumber(out, "rx", device->framesIn);
    statsJsonText(out, "state", StatsJson_DeviceState(snapshot->devices, device));
    statsJsonNumber(out, "tx", device->framesOut);
    statsJsonNumber(out, "txFailed", device->framesFailed);
    statsJsonValues(out, model, device);
    JsonWrite_ObjectEnd(out);
}

static void statsJsonStatus(JsonWrite *out, const StatsSnapshot *snapshot)
{
    static const char *const states[] = {"idle", "starting", "up", "lost", "stopping", "stopped", "failed", "scanning"};
    const NetInfo *network = 0;
    uint32_t state;

    if (snapshot->devices && snapshot->hasNetwork)
        network = &snapshot->devices->network;

    JsonWrite_ObjectBegin(out);
    statsJsonKey(out, "network");
    JsonWrite_ObjectBegin(out);

    if (network && network->state == NET_STATE_UP)
    {
        statsJsonNumber(out, "channel", network->channel);
        statsJsonHex(out, "extpan", network->extendedPanId, 16);
        statsJsonHex(out, "pan", network->panId, 4);
        statsJsonNumber(out, "permitjoin", snapshot->permitJoinS);
    }

    state = 0;

    if (network)
        state = (uint32_t)network->state;

    if (!network)
        statsJsonText(out, "state", DC_STR("none"));
    else if (state < sizeof(states) / sizeof(states[0]))
        statsJsonText(out, "state", DcStr_Bounded(states[state], 16));
    else
        statsJsonText(out, "state", DC_STR("unknown"));

    JsonWrite_ObjectEnd(out);
    statsJsonKey(out, "process");
    JsonWrite_ObjectBegin(out);

    if (snapshot->hasProcess)
    {
        statsJsonNumber(out, "resident", snapshot->resident);
        statsJsonNumber(out, "residentPeak", snapshot->residentPeak);
    }

    JsonWrite_ObjectEnd(out);
    statsJsonText(out, "version", snapshot->version);
    JsonWrite_ObjectEnd(out);
}

void StatsJson_Write(JsonWrite *out, const StatsSnapshot *snapshot)
{
    const Model *model = snapshot->model;
    uint32_t i;

    JsonWrite_ObjectBegin(out);
    statsJsonKey(out, "devices");
    JsonWrite_ArrayBegin(out);

    for (i = 0; model && i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed)
            statsJsonDevice(out, snapshot, &model->devices[i]);
    }

    JsonWrite_ArrayEnd(out);
    statsJsonText(out, "kind", DC_STR("snapshot"));
    statsJsonKey(out, "sources");
    JsonWrite_ArrayBegin(out);

    for (i = 0; i < snapshot->sourceCount; i++)
    {
        if (snapshot->sources[i].hasReport)
            statsJsonSource(out, &snapshot->sources[i]);
    }

    JsonWrite_ArrayEnd(out);
    statsJsonKey(out, "status");
    statsJsonStatus(out, snapshot);
    statsJsonNumber(out, "t", snapshot->t);
    JsonWrite_ObjectEnd(out);
}
