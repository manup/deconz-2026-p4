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
import {apply, counterGroups, deviceRows, freshness, initial, regionRows, STALE_MS, withLink} from '../js/state.js';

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
    assert.deepEqual(rows.map((row) => row.key), ['runtime/messages', 'net/network 0', 'net/requests']);
    assert.equal(rows[0].attention, true, 'a peak past 90 % of the runtime\'s memory');
    assert.equal(rows[1].fixed, true);
    assert.equal(rows[1].answered, false, 'the network has not answered');
    assert.equal(rows[2].unit, 'entries');
    assert.equal(rows[2].attention, true, 'a request refused');
    assert.deepEqual(devices.map((row) => [row.ieee, row.state, row.heardAgo]),
                     [['0x00158d00010ffd66', 'done', 2000], ['0x10bda3fffeb21360', 'kept', null]]);
    assert.equal(devices[0].ddf, 'xiaomi_weather.json');
});
