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
import {deviceKeyOf, gatewayPlace, markDevices, markPlaces, marksOf, toMap, toPlan} from '../js/places.js';

function plan() {
    const instance = (id, file, position) => ({id, group: 0, symbol: 0, file, symbolName: file.split('/')[1], position,
                                               rotation: 0, scaleX: 1000, scaleY: 1000, flags: 0, order: 0});
    return {
        points: [{id: 1, x: 30500, y: 20000}, {id: 2, x: 7000, y: 32500}, {id: 3, x: 19000, y: 33500},
                 {id: 4, x: 8500, y: 3000}],
        instances: [instance(208, 'mark/light', 1), instance(204, 'mark/plug', 2), instance(100, 'mark/gateway', 3),
                    instance(401, 'opening/window', 4), instance(209, 'mark/light', 1)],
    };
}

const known = new Map([
    ['/lights/8', {uniqueid: '00:0b:57:ff:fe:26:56:80-01'}],
    ['/lights/4', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01'}],
    ['/sensors/3', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0b04'}],
]);

test('a map unit is a centimetre of the plan', () => {
    assert.deepEqual(toPlan({x: 305, y: 200}), [30500, 20000]);
    assert.deepEqual(toMap([30500, 20000]), {x: 305, y: 200});
});

test('a resource\'s device by its uniqueid, as the map keys a node', () => {
    assert.equal(deviceKeyOf(known.get('/sensors/3')), 'f0d1b8be240ad56a');
    assert.equal(deviceKeyOf({}), null);
    assert.equal(deviceKeyOf(undefined), null);
});

test('the plan\'s marks, a bound one\'s device, one place a device', () => {
    assert.deepEqual(marksOf(plan()).map((m) => m.chain), ['208', '204', '100', '209'], 'marks alone, not a window');
    const bindings = new Map([['208', ['/lights/8']], ['204', ['/lights/4', '/sensors/3']], ['209', ['/lights/8']]]);
    assert.deepEqual([...markDevices(plan(), bindings, known)],
                     [['208', '000b57fffe265680'], ['204', 'f0d1b8be240ad56a']], 'a device bound twice keeps its first mark');
    assert.deepEqual(markPlaces(plan(), bindings, known).get('f0d1b8be240ad56a'), {x: 70, y: 325});
    assert.deepEqual(gatewayPlace(plan()), {x: 190, y: 335});
    assert.deepEqual(gatewayPlace({points: [{id: 1, x: 0, y: 0}, {id: 2, x: 60000, y: 40000}], instances: []}),
                     {x: 300, y: 200}, 'no gateway mark: the middle of the plan');
    const bound = new Map([['100', ['/lights/8']]]);
    assert.equal(markDevices(plan(), bound, known).size, 0, 'the gateway mark is never a device\'s');
});
