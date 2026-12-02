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
import {RING, SPACING, addressOf, buildNetwork, deviceName, keyOf, layoutNetwork, linkLqi, neighboursOf, tablesToRead}
    from '../js/network.js';

const C = '00212effff0a0b0c';
const device = (ieee, nwk, model = 'm') => ({ieee, nwk, model, lastheard: 1000});
const record = (uniqueid, nwk, type, relationship, lqi) => ({uniqueid, nwk, type, relationship, lqi, rxonwhenidle: true});

/* the coordinator beside two routers, which hear each other; an end device below the
   second; one device no table names */
function sample(more = {}) {
    const devices = [device('0x000b57fffe000001', '0x3c4d'), device('0x000b57fffe000002', '0x5e6f'),
                     device('0x00124b0000a1b2c3', '0x1a2b'), device('0x10bda3fffe000005', '0xb4c5')];
    const tables = new Map([
        [C, {lastread: 'x', neighbors: [record('00:0b:57:ff:fe:00:00:01', '0x3c4d', 'router', 'sibling', 214)]}],
        ['000b57fffe000001', {lastread: 'x', neighbors: [
            record('00:21:2e:ff:ff:0a:0b:0c', '0x0000', 'coordinator', 'sibling', 208),
            record('00:0b:57:ff:fe:00:00:02', '0x5e6f', 'router', 'sibling', 151)]}],
        ['000b57fffe000002', {lastread: 'x', neighbors: [
            record(null, '0x3c4d', 'router', 'sibling', 139),
            record('00:12:4b:00:00:a1:b2:c3', '0x1a2b', 'end device', 'child', 143),
            record('00:11:22:33:44:55:66:77', '0x7777', 'router', 'previous child', 30)]}],
    ]);
    return buildNetwork({devices, coordinator: C, tables, names: new Map([[C, 'Gateway']]), ...more});
}

test('addresses and keys read whichever way p4 writes them', () => {
    assert.equal(addressOf('0x1A2b'), 0x1a2b);
    assert.equal(addressOf('1a2b'), null);
    assert.equal(keyOf('0x000b57fffe000001'), '000b57fffe000001');
    assert.equal(keyOf('00:0B:57:FF:FE:00:00:01'), '000b57fffe000001');
    assert.equal(keyOf('00212EFFFF0A0B0C'), C);
    assert.equal(keyOf(null), null);
});

test('a link each pair, each side its own LQI; a record by its network address when its IEEE is not given', () => {
    const network = sample();
    const between = network.links.get('000b57fffe000001|000b57fffe000002');

    assert.equal(network.links.size, 3);
    assert.deepEqual(between.lqi, {'000b57fffe000001': 151, '000b57fffe000002': 139});
    assert.equal(linkLqi(between), 139, 'drawn as the weaker side');
    assert.equal(network.links.get('000b57fffe000001|' + C).lqi[C], 214);
});

test('kinds: a table makes a router, a record names the rest; a previous child and an unknown device are no link', () => {
    const network = sample();
    const kind = (key) => network.nodes.get(key).kind;

    assert.equal(kind(C), 'coordinator');
    assert.equal(kind('000b57fffe000002'), 'router');
    assert.equal(kind('00124b0000a1b2c3'), 'end');
    assert.equal(kind('10bda3fffe000005'), 'unknown');
    assert.equal(network.nodes.get(C).name, 'Gateway');
});

test('hops from the coordinator, the unlinked none; the tables to read, the nearest first', () => {
    const network = sample();
    const hop = (key) => network.nodes.get(key).hop;

    assert.equal(hop(C), 0);
    assert.equal(hop('000b57fffe000001'), 1);
    assert.equal(hop('000b57fffe000002'), 2);
    assert.equal(hop('00124b0000a1b2c3'), 3);
    assert.equal(hop('10bda3fffe000005'), null);
    assert.equal(network.nodes.get('00124b0000a1b2c3').parent, '000b57fffe000002');
    assert.deepEqual(tablesToRead(network), [C, '000b57fffe000001', '000b57fffe000002']);
});

test('without the coordinator nothing is linked, and every node is drawn apart', () => {
    const network = buildNetwork({devices: [device('0x01', '0x0001'), device('0x02', '0x0002')], coordinator: null,
                                  tables: new Map(), names: new Map()});
    const at = layoutNetwork(network);

    assert.equal(network.links.size, 0);
    assert.ok([...at.values()].every((p) => p.isApart));
});

test('the layout: the coordinator in the middle, no two nodes too close, the same network drawn the same', () => {
    const network = sample();
    const at = layoutNetwork(network);
    const points = [...at.entries()];

    assert.deepEqual(at.get(C), {x: 0, y: 0});

    for (let i = 0; i < points.length; i++) {
        for (let j = i + 1; j < points.length; j++) {
            const d = Math.hypot(points[i][1].x - points[j][1].x, points[i][1].y - points[j][1].y);
            assert.ok(d >= SPACING - 1, points[i][0] + ' and ' + points[j][0] + ' ' + d.toFixed(1) + ' apart');
        }
    }

    assert.deepEqual(layoutNetwork(sample()), at);
    assert.ok(at.get('10bda3fffe000005').isApart);
});

test('a node drawn before stays near where it was', () => {
    const before = layoutNetwork(sample());
    const moved = new Map([...before].map(([key, p]) => [key, {...p, x: p.x + (key === C ? 0 : 40)}]));
    const after = layoutNetwork(sample(), moved);
    const key = '000b57fffe000001';

    assert.ok(Math.hypot(after.get(key).x - moved.get(key).x, after.get(key).y - moved.get(key).y) < 40);
});

test('a pinned node stays where it was put, the others kept apart from it; one in no table pinned is not in the rows', () => {
    const pins = new Map([['000b57fffe000002', {x: 300, y: -200}], ['10bda3fffe000005', {x: -250, y: 90}]]);
    const at = layoutNetwork(sample(), null, pins);
    const points = [...at.entries()];

    assert.deepEqual(at.get('000b57fffe000002'), {x: 300, y: -200, isPinned: true});
    assert.deepEqual(at.get('10bda3fffe000005'), {x: -250, y: 90, isPinned: true});
    assert.deepEqual(at.get(C), {x: 0, y: 0});

    for (let i = 0; i < points.length; i++) {
        for (let j = i + 1; j < points.length; j++) {
            const d = Math.hypot(points[i][1].x - points[j][1].x, points[i][1].y - points[j][1].y);
            assert.ok(d >= SPACING - 1, points[i][0] + ' and ' + points[j][0] + ' ' + d.toFixed(1) + ' apart');
        }
    }

    const again = layoutNetwork(sample(), at, pins);
    assert.deepEqual(again.get('000b57fffe000002'), {x: 300, y: -200, isPinned: true}, 'and stays there laid out again');
    assert.ok(!layoutNetwork(sample(), at).get('000b57fffe000002').isPinned, 'let go, the layout places it');
});

test('a node pinned onto another pushes the other off the whole way', () => {
    const free = layoutNetwork(sample());
    const end = free.get('00124b0000a1b2c3');
    const at = layoutNetwork(sample(), free, new Map([['000b57fffe000002', {x: end.x, y: end.y}]]));
    const p = at.get('00124b0000a1b2c3');

    assert.ok(Math.hypot(p.x - end.x, p.y - end.y) >= SPACING - 1);
});

test('a parent is kept while it still is one, though another is heard better', () => {
    const first = sample();
    first.nodes.get('00124b0000a1b2c3').parent = 'elsewhere';
    const kept = sample({previous: first});

    assert.equal(kept.nodes.get('00124b0000a1b2c3').parent, '000b57fffe000002', 'one no longer a neighbour is let go');

    const again = sample({previous: kept});
    assert.equal(again.nodes.get('00124b0000a1b2c3').parent, '000b57fffe000002');
});

test("a node's neighbours: the relationship from its own table, else turned round from the other's", () => {
    const network = sample();
    const end = neighboursOf(network, '00124b0000a1b2c3');
    const router = neighboursOf(network, '000b57fffe000002');

    assert.deepEqual(end.map((n) => [n.key, n.relationship, n.heardHere, n.heardThere]),
                     [['000b57fffe000002', 'parent', null, 143]]);
    assert.deepEqual(router.map((n) => n.key), ['00124b0000a1b2c3', '000b57fffe000001']);
    assert.equal(router[1].heardHere, 139);
    assert.equal(router[1].heardThere, 151);
});

test('on a plan: the coordinator at the gateway, a node held at its mark and not pinned, a pin before a mark', () => {
    const origin = {x: 400, y: 300};
    const held = new Map([['000b57fffe000002', {x: 100, y: 50}], ['000b57fffe000001', {x: 600, y: 80}]]);
    const pins = new Map([['000b57fffe000001', {x: 520, y: 120}]]);
    const at = layoutNetwork(sample(), null, pins, {origin, held});

    assert.deepEqual(at.get(C), origin);
    assert.deepEqual(at.get('000b57fffe000002'), {x: 100, y: 50}, 'held where its mark is, not marked pinned');
    assert.deepEqual(at.get('000b57fffe000001'), {x: 520, y: 120, isPinned: true}, 'its pin, not its mark');
});

test('the coordinator pinned: at its pin, marked pinned, before the gateway; the others on their rings about it', () => {
    const pin = {x: -300, y: 450};
    const at = layoutNetwork(sample(), null, new Map([[C, pin]]), {origin: {x: 400, y: 300}});
    const network = sample();

    assert.deepEqual(at.get(C), {...pin, isPinned: true});

    for (const [key, p] of at) {
        const node = network.nodes.get(key);
        if (key === C || p.isApart || node.hop !== 1)
            continue;
        const r = Math.hypot(p.x - pin.x, p.y - pin.y);
        assert.ok(Math.abs(r - RING) < RING * 0.5, key + ' ' + r.toFixed(0) + ' from the coordinator, its ring ' + RING);
    }
});

test('about a gateway away from the middle: the nodes on their rings about it, a coordinator drawn before moved to it', () => {
    const origin = {x: 900, y: 700};
    const at = layoutNetwork(sample(), null, new Map(), {origin});
    const network = sample();

    for (const [key, p] of at) {
        const node = network.nodes.get(key);
        if (key === C || p.isApart || node.hop !== 1)
            continue;
        const r = Math.hypot(p.x - origin.x, p.y - origin.y);
        assert.ok(Math.abs(r - RING) < RING * 0.5, key + ' ' + r.toFixed(0) + ' from the gateway, its ring ' + RING);
    }

    const before = layoutNetwork(sample());
    assert.deepEqual(layoutNetwork(sample(), before, new Map(), {origin}).get(C), origin);
});

test('a device\'s name as the pages show it: its own, else its model, else its network address', () => {
    assert.equal(deviceName('Hall motion', {model: 'SML001', nwk: '0xc6d7'}), 'Hall motion');
    assert.equal(deviceName('', {model: 'SML001', nwk: '0xc6d7'}), 'SML001');
    assert.equal(deviceName(undefined, {model: '', nwk: '0xc6d7'}), '0xc6d7');
    assert.equal(deviceName('', null), '–');
});
