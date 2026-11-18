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

export function initial() {
    return {
        link: 'connecting',            /* connecting, open, polling, closed: live.js says */
        frameAt: null,                 /* the page's clock when the last frame came */
        t: null,                       /* p4's clock in it */
        status: null,
        sources: [],
        devices: null,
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
    }

    if (frame.kind === 'devices' || frame.kind === 'snapshot')
        next.devices = Array.isArray(frame.devices) ? frame.devices : [];

    if (frame.kind !== 'stats' && frame.kind !== 'devices' && frame.kind !== 'snapshot')
        return state;

    return next;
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

            rows.push({
                key: source.source + '/' + region.name,
                source: source.source,
                thread: source.thread || '',
                answered: source.answered !== false,
                name: region.name,
                unit: region.unit === 'entries' ? 'entries' : 'bytes',
                fixed,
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
