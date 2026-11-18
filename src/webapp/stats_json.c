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

static void statsJsonKey(JsonOut *out, const char *key)
{
    JsonOut_Key(out, DcStr_Bounded(key, 32));
}

static void statsJsonText(JsonOut *out, const char *key, DcStr value)
{
    statsJsonKey(out, key);
    JsonOut_String(out, value);
}

static void statsJsonNumber(JsonOut *out, const char *key, uint64_t value)
{
    statsJsonKey(out, key);
    JsonOut_UInt(out, value);
}

/* "0x00158d00010ffd66" or "0x9ce6": digits hex digits, lower case */
static void statsJsonHex(JsonOut *out, const char *key, uint64_t value, unsigned digits)
{
    char text[24];
    U_SStream ss;

    U_sstream_init(&ss, text, sizeof(text));
    U_sstream_put_str(&ss, "0x");
    U_sstream_put_hex_u64(&ss, value, digits, 0);
    statsJsonText(out, key, DcStr_Make(text, U_sstream_pos(&ss)));
}

static void statsJsonRegion(JsonOut *out, const StatsRegion *region)
{
    JsonOut_ObjectBegin(out);

    if (region->kind == STATS_REGION_FIXED)
    {
        statsJsonKey(out, "fixed");
        JsonOut_Bool(out, 1);
        statsJsonText(out, "name", DcStr_Bounded(region->name, STATS_NAME_MAX));
        statsJsonNumber(out, "size", region->size);
        statsJsonText(out, "unit", DC_STR("bytes"));
        JsonOut_ObjectEnd(out);
        return;
    }

    /* an allocator's: the page draws its amount, and does not say where it lies */
    if (region->kind == STATS_REGION_HEAP)
    {
        statsJsonKey(out, "heap");
        JsonOut_Bool(out, 1);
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
    JsonOut_ObjectEnd(out);
}

static void statsJsonSource(JsonOut *out, const StatsSource *source)
{
    const StatsReport *report = &source->report;
    uint32_t i;

    JsonOut_ObjectBegin(out);
    statsJsonKey(out, "answered");
    JsonOut_Bool(out, source->isAnswered);
    statsJsonKey(out, "counters");
    JsonOut_ArrayBegin(out);

    for (i = 0; i < report->counterCount; i++)
    {
        JsonOut_ObjectBegin(out);
        statsJsonText(out, "name", DcStr_Bounded(report->counters[i].name, STATS_NAME_MAX));
        statsJsonNumber(out, "value", report->counters[i].value);
        JsonOut_ObjectEnd(out);
    }

    JsonOut_ArrayEnd(out);
    statsJsonKey(out, "regions");
    JsonOut_ArrayBegin(out);

    for (i = 0; i < report->regionCount; i++)
        statsJsonRegion(out, &report->regions[i]);

    JsonOut_ArrayEnd(out);
    statsJsonText(out, "source", DcStr_Bounded(report->source, STATS_NAME_MAX));
    statsJsonText(out, "thread", DcStr_Bounded(report->thread, STATS_NAME_MAX));
    JsonOut_ObjectEnd(out);
}

DcStr StatsJson_DeviceState(const ModelDevice *device)
{
    static const char *const names[] = {"not started", "node descriptor", "active endpoints", "simple descriptor",
                                        "basic", "done", "failed"};
    uint32_t state = (uint32_t)device->interview.state;

    /* one kept from an earlier run was interviewed then, and is not again */
    if (device->isKept && device->interview.state == INTERVIEW_IDLE)
        return DC_STR("kept");

    if (state >= sizeof(names) / sizeof(names[0]))
        return DC_STR("unknown");

    return DcStr_Bounded(names[state], 32);
}

/* A DDF's file name, without its directory: what the page names it by. */
static DcStr statsJsonDdfName(const ModelDevice *device)
{
    DcStr path;
    uint32_t i;

    if (!device->ddfDevice || !device->ddfDevice->path)
        return DC_STR("");

    path = DcStr_Bounded(device->ddfDevice->path, 1024);

    for (i = path.length; i > 0; i--)
    {
        if (path.text[i - 1] == '/' || path.text[i - 1] == '\\')
            return DcStr_Make(path.text + i, path.length - i);
    }

    return path;
}

static void statsJsonDevice(JsonOut *out, const Model *model, const ModelDevice *device, uint32_t startMs)
{
    uint32_t items = 0;
    uint32_t i;

    for (i = 0; i < device->resourceCount && device->firstResource + i < MODEL_RESOURCE_MAX; i++)
        items += model->resources[device->firstResource + i].itemCount;

    JsonOut_ObjectBegin(out);
    statsJsonText(out, "ddf", statsJsonDdfName(device));
    statsJsonHex(out, "ieee", device->ieee, 16);
    statsJsonNumber(out, "items", items);
    statsJsonKey(out, "lastheard");

    if (device->isHeard)
        JsonOut_UInt(out, (uint32_t)(device->heardMs - startMs));
    else
        JsonOut_Null(out);

    statsJsonText(out, "manufacturer", DcAtoms_Text(model->atoms, device->manufacturer));
    statsJsonText(out, "model", DcAtoms_Text(model->atoms, device->model));
    statsJsonHex(out, "nwk", device->networkAddress, 4);
    statsJsonNumber(out, "rx", device->framesIn);
    statsJsonText(out, "state", StatsJson_DeviceState(device));
    statsJsonNumber(out, "tx", device->framesOut);
    statsJsonNumber(out, "txFailed", device->framesFailed);
    JsonOut_ObjectEnd(out);
}

static void statsJsonStatus(JsonOut *out, const StatsSnapshot *snapshot)
{
    static const char *const states[] = {"idle", "starting", "up", "lost", "stopping", "stopped", "failed", "scanning"};
    const NetInfo *network = 0;
    uint32_t state;

    if (snapshot->model && snapshot->hasNetwork)
        network = &snapshot->model->network;

    JsonOut_ObjectBegin(out);
    statsJsonKey(out, "network");
    JsonOut_ObjectBegin(out);

    if (network && network->state == NET_STATE_UP)
    {
        statsJsonNumber(out, "channel", network->channel);
        statsJsonHex(out, "pan", network->panId, 4);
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

    JsonOut_ObjectEnd(out);
    statsJsonKey(out, "process");
    JsonOut_ObjectBegin(out);

    if (snapshot->hasProcess)
    {
        statsJsonNumber(out, "resident", snapshot->resident);
        statsJsonNumber(out, "residentPeak", snapshot->residentPeak);
    }

    JsonOut_ObjectEnd(out);
    statsJsonText(out, "version", snapshot->version);
    JsonOut_ObjectEnd(out);
}

void StatsJson_Write(JsonOut *out, const StatsSnapshot *snapshot)
{
    const Model *model = snapshot->model;
    uint32_t i;

    JsonOut_ObjectBegin(out);
    statsJsonKey(out, "devices");
    JsonOut_ArrayBegin(out);

    for (i = 0; model && i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed)
            statsJsonDevice(out, model, &model->devices[i], snapshot->startMs);
    }

    JsonOut_ArrayEnd(out);
    statsJsonText(out, "kind", DC_STR("snapshot"));
    statsJsonKey(out, "sources");
    JsonOut_ArrayBegin(out);

    for (i = 0; i < snapshot->sourceCount; i++)
    {
        if (snapshot->sources[i].hasReport)
            statsJsonSource(out, &snapshot->sources[i]);
    }

    JsonOut_ArrayEnd(out);
    statsJsonKey(out, "status");
    statsJsonStatus(out, snapshot);
    statsJsonNumber(out, "t", snapshot->t);
    JsonOut_ObjectEnd(out);
}
