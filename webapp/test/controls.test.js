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
import {clockOf, deviceControls, HOLD_MS, kelvinOf, percentOf, settle, subControls, valueOf} from '../js/controls.js';

/* as GET …/commands lists them (ddf-commands.md §7) */
const light = {
    on: {params: {}, targets: ['state/on'], from: 'generic'},
    off: {params: {}, targets: ['state/on'], from: 'generic'},
    toggle: {params: {}, targets: ['state/on'], from: 'generic'},
    bri: {params: {bri: {datatype: 'UInt8', range: [1, 254]}, transitiontime: {datatype: 'UInt16', default: 4}},
          targets: ['state/bri'], from: 'generic'},
    'bri/on': {params: {bri: {datatype: 'UInt8', range: [1, 254]}, transitiontime: {datatype: 'UInt16', default: 4}},
               targets: ['state/bri', 'state/on'], from: 'generic'},
    ct: {params: {ct: {datatype: 'UInt16', range: [153, 500]}}, targets: ['state/ct'], from: 'generic'},
};

test('a light offered on, off, bri and ct has a switch and both sliders, their ranges the commands\'', () => {
    assert.deepEqual(subControls('aa-01', 'Color temperature light', light),
                     {uniqueid: 'aa-01', type: 'Color temperature light', onoff: true,
                      bri: {min: 1, max: 254, command: 'bri/on'}, ct: {min: 153, max: 500}});
});

test('the slider switches a light on through bri/on; offered bri alone, it moves the brightness alone', () => {
    const {'bri/on': _, ...plain} = light;

    assert.deepEqual(subControls('aa-01', 'Dimmable light', plain).bri, {min: 1, max: 254, command: 'bri'});
});

test('a plug offered on and off alone has the switch; a sensor offered none has no control', () => {
    assert.deepEqual(subControls('p-01', 'Smart plug', {on: light.on, off: light.off}),
                     {uniqueid: 'p-01', type: 'Smart plug', onoff: true, bri: null, ct: null});
    assert.equal(subControls('p-01-0b04', 'ZHAPower', {}), null);
    assert.equal(subControls('x', 'y', null), null);
});

test('on without off is no switch', () => {
    assert.equal(subControls('a', 'b', {on: light.on}), null);
});

test('a device\'s controls are its sub-devices\' that have one, each at its index', () => {
    const device = {subdevices: [{uniqueid: 'p-01', type: 'Smart plug'}, {uniqueid: 'p-01-0702', type: 'ZHAConsumption'},
                                 {uniqueid: 'p-01-0b04', type: 'ZHAPower'}]};
    const controls = deviceControls(device, [{on: light.on, off: light.off}, {}, null]);

    assert.equal(controls.length, 1);
    assert.equal(controls[0].index, 0);
    assert.equal(controls[0].uniqueid, 'p-01');
    assert.deepEqual(deviceControls({}, []), []);
});

test('a sub-device\'s value from the snapshot\'s pairs, none when it gave none', () => {
    const values = [[['state/on', true], ['state/bri', 200]], [['state/power', 0]]];

    assert.equal(valueOf(values, 0, 'state/on'), true);
    assert.equal(valueOf(values, 0, 'state/bri'), 200);
    assert.equal(valueOf(values, 1, 'state/on'), undefined);
    assert.equal(valueOf(values, 2, 'state/on'), undefined);
    assert.equal(valueOf(null, 0, 'state/on'), undefined);
});

test('mired as kelvin to 50, the seconds as m:ss', () => {
    assert.equal(kelvinOf(370), 2700);
    assert.equal(kelvinOf(153), 6550);
    assert.equal(kelvinOf(0), null);
    assert.equal(clockOf(254), '4:14');
    assert.equal(clockOf(5), '0:05');
    assert.equal(clockOf(-1), '0:00');
});

test('a value asked for is held while the device moves towards it, and let go once it reports it', () => {
    const hold = {target: 200, at: 1000};

    assert.deepEqual(settle(null, 120, 1000), {value: 120, hold: null});
    assert.deepEqual(settle(hold, 120, 1500), {value: 200, hold}, 'the old report: held');
    assert.deepEqual(settle(hold, 160, 2000), {value: 200, hold}, 'a step on the way: held');
    assert.deepEqual(settle(hold, 199, 2500, 1), {value: 199, hold: null}, 'there, within near: let go');
    assert.deepEqual(settle(hold, 150, 1000 + HOLD_MS + 1), {value: 150, hold: null}, 'never there: let go after HOLD_MS');
    assert.deepEqual(settle(hold, undefined, 1200), {value: 200, hold}, 'no report yet: held');
});

test('on and off are held until reported, exactly', () => {
    const hold = {target: true, at: 0};

    assert.deepEqual(settle(hold, false, 100), {value: true, hold});
    assert.deepEqual(settle(hold, true, 200), {value: true, hold: null});
});

test('a brightness as the State column shows it: 1 % at least while on', () => {
    assert.equal(percentOf(254), 100);
    assert.equal(percentOf(1), 1);
    assert.equal(percentOf(0), 0);
});
