/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef STATS_JSON_H
#define STATS_JSON_H

/* The web app's snapshot as JSON (webapp-plan.md §3), the shape webapp/js/state.js reads
   and test/fixtures/webapp/snapshot.json holds: status, the sources' regions and
   counters, the model's devices. Pure: what to write in, JSON out, keys in the order
   the writer asks. No key, network key or link key is among any of it. */

#include <stdint.h>
#include "json_write.h"
#include "stats.h"
#include "device.h"

#define STATS_JSON_SOURCE_MAX 8
#define STATS_JSON_VALUES_MAX 16        /* a device's values at most, its sub-devices' together */

typedef struct StatsSource
{
    StatsReport report;
    int isAnswered;                 /* 0: its last report, or none, is shown as not answered */
    int hasReport;
} StatsSource;

typedef struct StatsSnapshot
{
    uint64_t t;                     /* milliseconds since the start, the clock heardMs counts from */
    uint32_t startMs;               /* the model's clock at the start */
    DcStr version;
    int hasNetwork;                 /* 0: no RCP, the network's state is "none" */
    int hasProcess;
    uint64_t resident;
    uint64_t residentPeak;
    uint32_t sourceCount;
    const StatsSource *sources;
    const Model *model;             /* 0: no devices */
    const Devices *devices;         /* the device layer's state beside it */
    uint32_t permitJoinS;           /* the seconds joining stays open; 0: closed */
} StatsSnapshot;

/* The snapshot as one object, kind "snapshot"; out's status says whether it fit. */
void StatsJson_Write(JsonWrite *out, const StatsSnapshot *snapshot);

/* What a device's interview is at, as the page shows it: "done", "kept", "node
   descriptor", ... */
DcStr StatsJson_DeviceState(const Devices *devices, const ModelDevice *device);

/* 1 when the item is one the device table shows, a value of a user's: on, brightness,
   a temperature, a battery, ... by its name. */
int StatsJson_IsShown(DcStr name);

#endif /* STATS_JSON_H */
