/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {apply, apsTraffic, cellBytes, counterGroups, deviceRows, deviceSummary, freshness, initial, memoryMap, regionRows, STALE_MS, TRAFFIC_WINDOW_MS,
        withLink} from '../js/state.js';

/* What p4 writes, as unit.stats_json holds it octet for octet: the two sides agree. */
const fixture = JSON.parse(readFileSync(new URL('../../test/fixtures/webapp/snapshot.json', import.meta.url), 'utf8'));

const stats = {
    kind: 'stats',
    t: 5000,
    status: {version: '0.1.0'},
    sources: [
        {source: 'runtime', thread: 'any', answered: true,
         regions: [{name: 'messages', unit: 'bytes', size: 1000, used: 400, peak: 950, refused: 0}],
         counters: [{name: 'sendsFailed', value: 0}]},
        {source: 'net', thread: 'net0', answered: false,
         regions: [{name: 'stack layers', fixed: true, size: 74480, unit: 'bytes'},
                   {name: 'requests', unit: 'entries', size: 32, used: 40, peak: 2, refused: 3}],
         counters: []},
    ],
};

test('a frame is folded in without changing the state it came to', () => {
    const before = initial();
    const after = apply(before, stats, 100);

    assert.equal(before.status, null);
    assert.equal(after.status.version, '0.1.0');
    assert.equal(after.t, 5000);
    assert.equal(after.frameAt, 100);
    assert.equal(after.devices, null, 'a stats frame leaves the devices');
});

test('a frame of no known kind, or none, changes nothing', () => {
    const state = apply(initial(), stats, 100);

    assert.equal(apply(state, {kind: 'other', t: 1}, 200), state);
    assert.equal(apply(state, null, 200), state);
    assert.equal(apply(state, 'text', 200), state);
});

test('devices and a snapshot replace what they carry', () => {
    let state = apply(initial(), stats, 100);
    state = apply(state, {kind: 'devices', t: 6000, devices: [{ieee: '0x02'}, {ieee: '0x01', lastheard: 4000}]}, 200);

    assert.equal(state.sources.length, 2, 'a devices frame leaves the sources');
    assert.deepEqual(deviceRows(state).map((row) => [row.ieee, row.heardAgo]), [['0x01', 2000], ['0x02', null]]);

    state = apply(state, {kind: 'snapshot', t: 7000, status: {}, sources: [], devices: []}, 300);
    assert.equal(state.sources.length, 0);
    assert.deepEqual(deviceRows(state), []);
});

test('freshness: waiting, live, then stale', () => {
    const state = apply(initial(), stats, 1000);

    assert.equal(freshness(initial(), 5000), 'waiting');
    assert.equal(freshness(state, 1000 + STALE_MS), 'live');
    assert.equal(freshness(state, 1001 + STALE_MS), 'stale');
});

test('the link is kept as live.js says, the same state when it does not change', () => {
    const state = initial();

    assert.equal(withLink(state, 'connecting'), state);
    assert.equal(withLink(state, 'polling').link, 'polling');
});

test('region rows: shares, the peak near its size, refusals, a fixed region, no answer', () => {
    const rows = regionRows(apply(initial(), stats, 0));
    const [messages, layers, requests] = rows;

    assert.deepEqual(rows.map((row) => row.key), ['runtime/messages', 'net/stack layers', 'net/requests']);
    assert.equal(messages.usedShare, 0.4);
    assert.equal(messages.peakShare, 0.95);
    assert.equal(messages.attention, true, 'a peak at 95 % of the size');

    assert.equal(layers.fixed, true);
    assert.equal(layers.used, null);
    assert.equal(layers.usedShare, null);
    assert.equal(layers.attention, false, 'a fixed region is all used by design');
    assert.equal(layers.answered, false);

    assert.equal(requests.unit, 'entries');
    assert.equal(requests.usedShare, 1, 'a share is never past the whole');
    assert.equal(requests.attention, true, 'refusals');
});

test('counter groups only for sources with counters', () => {
    const groups = counterGroups(apply(initial(), stats, 0));

    assert.deepEqual(groups.map((group) => group.source), ['runtime']);
});

test('p4\'s own snapshot, as the fixture holds it', () => {
    const state = apply(initial(), fixture, 0);
    const rows = regionRows(state);
    const devices = deviceRows(state);

    assert.equal(state.status.version, '0.1.0');
    assert.equal(state.status.network.state, 'up');
    assert.deepEqual(rows.map((row) => row.key),
                     ['runtime/messages', 'net/network 0', 'net/requests', 'store/sqlite heap']);
    assert.equal(rows[3].heap, true, 'an allocator\'s region');
    assert.equal(rows[0].attention, true, 'a peak past 90 % of the runtime\'s memory');
    assert.equal(rows[1].fixed, true);
    assert.equal(rows[1].answered, false, 'the network has not answered');
    assert.equal(rows[2].unit, 'entries');
    assert.equal(rows[2].attention, true, 'a request refused');
    assert.deepEqual(devices.map((row) => [row.ieee, row.state, row.heardAgo]),
                     [['0x00158d00010ffd66', 'done', 2000], ['0x10bda3fffeb21360', 'kept', null]]);
    assert.equal(devices[0].ddf, 'xiaomi_weather.json');
    assert.deepEqual([devices[0].rx, devices[0].tx, devices[0].txFailed], [12, 5, 1], 'its frames in, out and failed');
    assert.deepEqual(apsTraffic(state), {received: 1204, sent: 2310, failed: 7, windowMs: 0, receivedInWindow: 0,
                                         sentInWindow: 0, bars: []}, 'the network\'s APS counters');
});

test('cells: a power of two each, more of them the larger the region, never past the bounds', () => {
    const MiB = 1024 * 1024;

    assert.deepEqual([32 * MiB, 8 * MiB, 2 * MiB, MiB, 64 * 1024].map((size) => [size / cellBytes(size), cellBytes(size)]),
                     [[256, 128 * 1024], [128, 64 * 1024], [64, 32 * 1024], [64, 16 * 1024], [16, 4 * 1024]]);
    assert.equal(cellBytes(2 ** 40), 2 ** 32, 'no more than 256 cells');
    assert.equal(cellBytes(100), 8, 'no fewer than 16 cells');
    assert.equal(cellBytes(1), 1, 'a cell is a byte at least');
});

test('the memory block: bytes only, an arena filled from its start, the peak behind it', () => {
    const map = memoryMap(apply(initial(), {
        kind: 'stats', t: 1, sources: [
            {source: 'runtime', thread: 'any', regions: [
                {name: 'messages', unit: 'bytes', size: 2097152, used: 1084136, peak: 1150000, refused: 0}]},
            {source: 'net', thread: 'net0', answered: false, regions: [
                {name: 'network 0', fixed: true, size: 106608, unit: 'bytes'},
                {name: 'requests', unit: 'entries', size: 32, used: 2, peak: 2, refused: 0}]},
            {source: 'store', thread: 'store', regions: [
                {name: 'sqlite heap', heap: true, unit: 'bytes', size: 8388608, used: 0, peak: 65536, refused: 0},
                {name: 'nothing', unit: 'bytes', size: 0, used: 0, peak: 0, refused: 0}]},
        ]}, 0));
    const [messages, network, heap] = map.bands;

    assert.deepEqual(map.bands.map((band) => [band.key, band.layout]),
                     [['runtime/messages', 'arena'], ['net/network 0', 'fixed'], ['store/sqlite heap', 'heap']],
                     'no table of entries, nor a region of no size');
    assert.equal(map.reserved, 2097152 + 106608 + 8388608);
    assert.equal(map.used, 1084136 + 106608);

    /* 1084136 bytes in cells of 32 KiB: 33 full, the 34th 8.5 % */
    assert.equal(messages.chunk, 32768);
    assert.equal(messages.cells.length, 64);
    assert.equal(messages.cells.filter((cell) => cell.used === 1).length, 33);
    assert.equal(messages.cells[33].used.toFixed(4), ((1084136 - 33 * 32768) / 32768).toFixed(4));
    assert.equal(messages.cells[34].used, 0);
    assert.equal(messages.cells[34].peak, 1, 'free now, used at the peak');
    assert.equal(messages.cells[35].peak.toFixed(4), ((1150000 - 35 * 32768) / 32768).toFixed(4));
    assert.equal(messages.cells[36].peak, 0);

    /* 106608 bytes in cells of 8 KiB: 13 whole and one of what is left */
    assert.equal(network.chunk, 8192);
    assert.deepEqual(network.cells.map((cell) => cell.room).slice(-2), [8192, 106608 - 13 * 8192]);
    assert.ok(network.cells.every((cell) => cell.used === 1));
    assert.equal(network.answered, false);

    assert.equal(heap.cells.length, 128);
    assert.equal(heap.cells[0].used, 0);
    assert.equal(heap.cells[0].peak, 1);
});

/* A stats frame at t of the network's APS counters. */
function traffic(t, received, sent, failed = 0) {
    return {kind: 'stats', t, status: {}, sources: [
        {source: 'net', thread: 'net0', regions: [], counters: [
            {name: 'apsReceived', value: received}, {name: 'apsSent', value: sent}, {name: 'apsFailed', value: failed}]}]};
}

test('APS traffic: totals, the last minute, a bar a frame', () => {
    let state = initial();

    assert.equal(apsTraffic(state), null, 'none before a frame');
    state = apply(state, traffic(1000, 10, 4), 0);
    state = apply(state, traffic(2000, 13, 5), 0);
    state = apply(state, traffic(3000, 13, 7, 1), 0);
    state = apply(state, traffic(3000, 99, 99), 0);

    const seen = apsTraffic(state);
    assert.deepEqual([seen.received, seen.sent, seen.failed], [13, 7, 1], 'the latest totals; a frame of no later time adds nothing');
    assert.deepEqual([seen.windowMs, seen.receivedInWindow, seen.sentInWindow], [2000, 3, 3], 'what the window saw');
    assert.deepEqual(seen.bars.map((bar) => [bar.received, bar.sent]), [[3, 1], [0, 2]], 'a bar a frame');

    state = apply(state, traffic(3000 + TRAFFIC_WINDOW_MS, 20, 9), 0);
    assert.equal(apsTraffic(state).windowMs, TRAFFIC_WINDOW_MS, 'a minute kept, the older gone');

    state = apply(state, traffic(70000, 2, 1), 0);
    assert.deepEqual([apsTraffic(state).windowMs, apsTraffic(state).bars.length], [0, 0], 'counters gone down: p4 anew, the window too');

    state = apply(state, {kind: 'stats', t: 71000, status: {}, sources: []}, 0);
    assert.equal(apsTraffic(state), null, 'no network: none');
});

test('the devices counted, those with failed frames apart', () => {
    assert.equal(deviceSummary(initial()), null);

    const state = apply(initial(), {kind: 'devices', t: 1, devices: [{ieee: '0x1', txFailed: 0}, {ieee: '0x2', txFailed: 3}, {ieee: '0x3'}]}, 0);
    assert.deepEqual(deviceSummary(state), {count: 3, failing: 1});
    assert.deepEqual(deviceSummary(apply(initial(), {kind: 'devices', t: 1, devices: []}, 0)), {count: 0, failing: 0});
});
