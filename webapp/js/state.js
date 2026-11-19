/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* What the page knows: the frames p4 sent, folded into one state, and what the views
   derive from it. Pure: a frame and the time in, a new state out; nothing is changed
   in place, so a view can compare what it was given last.

   Frames (docs/internals/webapp-plan.md §3):
     {kind: "stats", t, status, sources}       every second
     {kind: "devices", t, devices}             on a change, and on connecting
     {kind: "snapshot", t, status, sources, devices}   GET /stats
   t is milliseconds since p4 started. */

export const STALE_MS = 3000;          /* no frame for this long: the values are old */
export const NEAR_FULL = 0.9;          /* a region whose peak reached this share of its size */
export const TRAFFIC_WINDOW_MS = 60000; /* the network's counters kept this far back */

export function initial() {
    return {
        link: 'connecting',            /* connecting, open, polling, closed: live.js says */
        frameAt: null,                 /* the page's clock when the last frame came */
        t: null,                       /* p4's clock in it */
        status: null,
        sources: [],
        devices: null,
        traffic: [],                   /* {t, received, sent, failed}, oldest first, TRAFFIC_WINDOW_MS of them */
    };
}

export function withLink(state, link) {
    return state.link === link ? state : {...state, link};
}

export function apply(state, frame, now) {
    if (!frame || typeof frame !== 'object')
        return state;

    const next = {...state, frameAt: now, t: Number.isFinite(frame.t) ? frame.t : state.t};

    if (frame.kind === 'stats' || frame.kind === 'snapshot') {
        next.status = frame.status || null;
        next.sources = Array.isArray(frame.sources) ? frame.sources : [];
        next.traffic = withSample(state.traffic, apsSample(next.sources, next.t));
    }

    if (frame.kind === 'devices' || frame.kind === 'snapshot')
        next.devices = Array.isArray(frame.devices) ? frame.devices : [];

    if (frame.kind !== 'stats' && frame.kind !== 'devices' && frame.kind !== 'snapshot')
        return state;

    return next;
}

/* The network's APS counters in a frame's sources: null without a network. */
function apsSample(sources, t) {
    const net = sources.find((source) => source.source === 'net');
    const value = (name) => {
        const counter = (net && Array.isArray(net.counters) ? net.counters : []).find((c) => c.name === name);
        return counter && Number.isFinite(counter.value) ? counter.value : null;
    };
    const received = value('apsReceived');
    const sent = value('apsSent');

    if (received === null || sent === null || !Number.isFinite(t))
        return null;

    return {t, received, sent, failed: value('apsFailed') ?? 0};
}

/* A sample added to the window: a counter gone down is p4 started anew, and starts it
   again; one of no later time adds nothing. */
function withSample(traffic, sample) {
    if (!sample)
        return [];

    const last = traffic[traffic.length - 1];

    if (last && sample.t <= last.t)
        return traffic;

    if (last && (sample.received < last.received || sample.sent < last.sent))
        return [sample];

    return [...traffic, sample].filter((kept) => kept.t >= sample.t - TRAFFIC_WINDOW_MS);
}

/* The APS frames received and sent: their totals, how many in the window and over how
   long, and a bar a frame of the window for each; null without a network. */
export function apsTraffic(state) {
    const samples = state.traffic;

    if (samples.length === 0)
        return null;

    const first = samples[0];
    const last = samples[samples.length - 1];
    const bars = samples.slice(1).map((sample, i) => ({
        t: sample.t,
        received: sample.received - samples[i].received,
        sent: sample.sent - samples[i].sent,
    }));

    return {
        received: last.received,
        sent: last.sent,
        failed: last.failed,
        windowMs: last.t - first.t,
        receivedInWindow: last.received - first.received,
        sentInWindow: last.sent - first.sent,
        bars,
    };
}

/* live: frames arriving; stale: there were some, none lately; waiting: none yet. */
export function freshness(state, now) {
    if (state.frameAt === null)
        return 'waiting';

    return now - state.frameAt > STALE_MS ? 'stale' : 'live';
}

/* One row per region, in the order the sources and their regions came. */
export function regionRows(state) {
    const rows = [];

    for (const source of state.sources) {
        for (const region of source.regions || []) {
            const size = region.size > 0 ? region.size : 0;
            const used = Number.isFinite(region.used) ? region.used : null;
            const peak = Number.isFinite(region.peak) ? region.peak : null;
            const refused = Number.isFinite(region.refused) ? region.refused : 0;

            /* A region of a fixed size, used whole from the start: its size alone. */
            const fixed = region.fixed === true;
            /* An allocator's: how much of it is taken, not where. */
            const heap = !fixed && region.heap === true;

            rows.push({
                key: source.source + '/' + region.name,
                source: source.source,
                thread: source.thread || '',
                answered: source.answered !== false,
                name: region.name,
                unit: region.unit === 'entries' ? 'entries' : 'bytes',
                fixed,
                heap,
                size,
                used: fixed ? null : used,
                peak: fixed ? null : peak,
                refused,
                usedShare: !fixed && size > 0 && used !== null ? Math.min(used / size, 1) : null,
                peakShare: !fixed && size > 0 && peak !== null ? Math.min(peak / size, 1) : null,
                attention: refused > 0 || (!fixed && size > 0 && peak !== null && peak / size >= NEAR_FULL),
            });
        }
    }

    return rows;
}

/* The counters of each source that has any. */
export function counterGroups(state) {
    return state.sources
        .filter((source) => Array.isArray(source.counters) && source.counters.length > 0)
        .map((source) => ({
            key: source.source,
            source: source.source,
            thread: source.thread || '',
            answered: source.answered !== false,
            counters: source.counters,
        }));
}

/* The devices by IEEE address, each with how long ago it was last heard, in p4's clock. */
export function deviceRows(state) {
    if (!state.devices)
        return null;

    return state.devices
        .map((device) => ({
            ...device,
            key: device.ieee,
            heardAgo: Number.isFinite(device.lastheard) && state.t !== null ? Math.max(state.t - device.lastheard, 0) : null,
        }))
        .sort((a, b) => (a.ieee < b.ieee ? -1 : a.ieee > b.ieee ? 1 : 0));
}

/* How many devices, and how many of them have frames the network confirmed failed:
   null before the devices came. */
export function deviceSummary(state) {
    if (!state.devices)
        return null;

    return {count: state.devices.length, failing: state.devices.filter((device) => device.txFailed > 0).length};
}

/* The memory block: a band for each region measured in bytes, cut into cells of a power
   of two. The cells grow in number with the square root of the size, so a region 16
   times another has 4 times its cells, and the largest does not hide the smallest. */
export const MAP_CELLS_MIN = 16;
export const MAP_CELLS_MAX = 256;

export function cellBytes(size) {
    const target = Math.min(Math.max(2 ** Math.round((Math.log2(size) - 9) / 2), MAP_CELLS_MIN), MAP_CELLS_MAX);
    return Math.max(2 ** Math.ceil(Math.log2(size / target)), 1);
}

const fillOf = (amount, start, room) => Math.min(Math.max((amount - start) / room, 0), 1);

/* An arena's cells are filled from its start, as it hands out its room; an allocator's
   are drawn the same, as an amount, for it does not say where. A cell that is free now
   but was used since the start says so by its peak. */
function bandCells(row, chunk) {
    const cells = [];

    for (let start = 0; start < row.size; start += chunk) {
        const room = Math.min(chunk, row.size - start);

        if (row.fixed)
            cells.push({start, room, used: 1, peak: 1});
        else
            cells.push({start, room, used: fillOf(row.used ?? 0, start, room), peak: fillOf(row.peak ?? 0, start, room)});
    }

    return cells;
}

export function memoryMap(state) {
    const bands = [];
    let reserved = 0;
    let used = 0;

    for (const row of regionRows(state)) {
        if (row.unit !== 'bytes' || !(row.size > 0))
            continue;

        const chunk = cellBytes(row.size);
        bands.push({...row, layout: row.fixed ? 'fixed' : row.heap ? 'heap' : 'arena', chunk, cells: bandCells(row, chunk)});
        reserved += row.size;
        used += row.fixed ? row.size : Math.min(row.used ?? 0, row.size);
    }

    return {bands, reserved, used};
}
