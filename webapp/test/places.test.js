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
import {CHUNKS, read} from '../js/grph.js';
import {pose} from '../js/grph-pose.js';
import {DEVICE_MARK, MARK_FILES, PINNED_ID, deviceKeyOf, deviceResources, gatewayPlace, markDevices, markOfType, markPlaces,
        marksOf, toMap, toPlan, unmarkedOf, unmarkedPlaces, unreachableDevices, withMarks} from '../js/places.js';

const GRAPHICS = new URL('../../graphics/', import.meta.url).pathname;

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

test('a device\'s mark by the REST type of its first sub-device, any other type the plain one', () => {
    const marks = {'Extended color light': 'mark/light', 'Color temperature light': 'mark/light', 'Color light': 'mark/light',
                   'Dimmable light': 'mark/light', 'On/Off light': 'mark/light', 'Smart plug': 'mark/plug',
                   'On/Off plug-in unit': 'mark/plug', 'Dimmable plug-in unit': 'mark/plug', 'Range extender': 'mark/repeater',
                   'ZHAPresence': 'mark/motion', 'ZHATemperature': 'mark/climate', 'ZHAHumidity': 'mark/climate',
                   'ZHAPressure': 'mark/climate', 'ZHALightLevel': 'mark/light-level', 'ZHASwitch': DEVICE_MARK,
                   'Window covering device': DEVICE_MARK, 'On/Off output': DEVICE_MARK, '': DEVICE_MARK, undefined: DEVICE_MARK};
    for (const [type, file] of Object.entries(marks))
        assert.equal(markOfType(type === 'undefined' ? undefined : type), file, type);
    assert.deepEqual([...MARK_FILES].sort(), ['mark/climate', 'mark/device', 'mark/light', 'mark/light-level', 'mark/motion',
                                              'mark/plug', 'mark/repeater']);
    for (const file of MARK_FILES)
        assert.ok(readFileSync(GRAPHICS + file + '.grph').length > 0, file + ' is in the library');
});

test('a device\'s own resources, its lights and sensors, in the order of its sub-devices', () => {
    const plug = new Map([
        ['/sensors/3', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0b04'}],
        ['/lights/8', {uniqueid: '00:0b:57:ff:fe:26:56:80-01'}],
        ['/sensors/2', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0702'}],
        ['/lights/4', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01'}],
        ['/sensors/9', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0000'}],
    ]);
    const subdevices = [{type: 'Smart plug', uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01'},
                        {type: 'ZHAConsumption', uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0702'},
                        {type: 'ZHAPower', uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0b04'}];
    assert.deepEqual(deviceResources('f0d1b8be240ad56a', plug, subdevices), ['/lights/4', '/sensors/2', '/sensors/3', '/sensors/9'],
                     'the main one first; one not listed last');
    assert.deepEqual(deviceResources('f0d1b8be240ad56a', plug), ['/sensors/3', '/sensors/2', '/lights/4', '/sensors/9'],
                     'with none listed, as heard');
    assert.deepEqual(deviceResources('0000000000000001', plug, subdevices), []);
});

test('the devices with a place of their own: with sub-devices, not the coordinator, not marked by the plan\'s file', () => {
    const devices = [{ieee: '0x00212effff0e212e', values: [[]]}, {ieee: '0xf0d1b8be240ad56a', values: [[], []]},
                     {ieee: '0x000b57fffe265680', values: [[]]}, {ieee: '0x00212effff00c5ff', values: []},
                     {ieee: '0x00178801020021f4', values: [[], [], []]}, {ieee: 'none', values: [[]]},
                     {ieee: '0xbc33acfffe08fb7a'}];
    assert.deepEqual(unmarkedOf(devices, '00212effff0e212e', new Set(['000b57fffe265680'])),
                     ['f0d1b8be240ad56a', '00178801020021f4'], 'one of no sub-devices, still interviewing, is none');
    assert.deepEqual(unmarkedOf(null, null, new Set()), []);
});

test('of those, the pinned drawn with their mark at their pin, the others not on the plan, by name', () => {
    const unmarked = ['f0d1b8be240ad56a', '00178801020021f4', '000d6ffffe9f7f52', 'ec1bbdfffee5e66c', 'bc33acfffe08fb7a'];
    const answers = new Map([
        ['f0d1b8be240ad56a', {name: 'Heater Plug', subdevices: [{type: 'Smart plug'}, {type: 'ZHAConsumption'}]}],
        ['00178801020021f4', {name: 'Presence 6', subdevices: [{type: 'ZHAPresence'}, {type: 'ZHALightLevel'}]}],
        ['000d6ffffe9f7f52', {name: 'Range extender 1', subdevices: [{type: 'Range extender'}]}],
        ['ec1bbdfffee5e66c', {name: '', subdevices: [{type: 'Extended color light'}]}],
        ['bc33acfffe08fb7a', {name: 'New', subdevices: []}],
    ]);
    const pins = new Map([['00178801020021f4', [12000, 8000]], ['0000000000000009', [1, 1]]]);
    const {marks, rows} = unmarkedPlaces(unmarked, pins, answers, (key) => (key === 'ec1bbdfffee5e66c' ? 'TRADFRI bulb' : '?'));
    assert.deepEqual(marks, [{key: '00178801020021f4', file: 'mark/motion', at: [12000, 8000]}],
                     'a pin of a device not among them is not drawn');
    assert.deepEqual(rows, [{key: 'f0d1b8be240ad56a', name: 'Heater Plug'}, {key: '000d6ffffe9f7f52', name: 'Range extender 1'},
                            {key: 'ec1bbdfffee5e66c', name: 'TRADFRI bulb'}],
                     'one of no sub-devices yet, or whose are not known, is in neither; one of no name named as the map names it');
    assert.equal(unmarkedPlaces(unmarked, pins, answers).rows[0].name, 'ec1bbdfffee5e66c', 'else by its key');
});

test('marks added to the plan as read, the file\'s document left as it was, each posed and found by its own chain', () => {
    const empty = Object.fromEntries(Object.values(CHUNKS).filter((c) => c.key).map((c) => [c.key, []]));
    const doc = {...empty, ...plan()};
    const before = JSON.stringify(doc);
    const id = PINNED_ID + 1;
    const added = withMarks(doc, [{id, file: 'mark/motion', at: [12000, 8000]}]);
    assert.equal(JSON.stringify(doc), before, 'the file\'s own unchanged');
    assert.notEqual(added, doc);
    const fullest = {...doc, points: [...doc.points, {id: 0xffffffff, x: 0, y: 0}],
                     instances: [...doc.instances, {...doc.instances[0], id: 0xffffffff, position: 0xffffffff}]};
    const both = withMarks(fullest, [{id: PINNED_ID, file: 'mark/light', at: [0, 0]}, {id, file: 'mark/motion', at: [1, 1]}]);
    for (const kind of ['instances', 'points']) {
        const ids = both[kind].map((o) => o.id);
        assert.equal(new Set(ids).size, ids.length, kind + ': no id added is one of the file\'s, its largest a u32 holds among them');
    }
    assert.deepEqual(marksOf(added).at(-1), {chain: String(id), item: added.instances.at(-1), at: [12000, 8000]});

    const motion = read(new Uint8Array(readFileSync(GRAPHICS + 'mark/motion.grph')));
    const placed = [];
    const ops = pose(added, {drawing: true}, null, 0, {resolve: (file) => (file === 'mark/motion' ? motion : null),
                                                       place: (chain) => placed.push(chain.join('/')) && null});
    assert.ok(placed.includes(String(id)), 'placed by its chain, as the file\'s marks are');
    const own = ops.filter((op) => op.instance.join('/') === String(id));
    assert.ok(own.length > 0, 'its file\'s symbol drawn');
    assert.deepEqual([own[0].matrix[4], own[0].matrix[5]], [12000, 8000], 'at its own point');
});

test('the devices that do not answer, by key, of every light and sensor heard', () => {
    const known = new Map([
        ['/lights/8', {uniqueid: '00:0b:57:ff:fe:00:00:08-01', state: {on: true, reachable: false}}],
        ['/lights/4', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01', state: {on: true, reachable: false}}],
        ['/sensors/3', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0b04', state: {power: 0}, config: {reachable: true}}],
        ['/sensors/6', {uniqueid: '00:17:88:01:02:00:21:f4-02-0406', state: {presence: true}, config: {reachable: false}}],
        ['/sensors/7', {uniqueid: '00:17:88:01:02:00:21:f4-02-0400', state: {lux: 9}, config: {reachable: false}}],
        ['/sensors/1', {uniqueid: '00:21:2e:ff:ff:0e:21:2e-01', state: {daylight: true}, config: {on: true}}],
        ['/sensors/40', {state: {flag: true}, config: {reachable: false}}],
    ]);

    assert.deepEqual([...unreachableDevices(known)].sort(), ['000b57fffe000008', '00178801020021f4'],
                     'the plug answers by its power sensor; the daylight says nothing; a CLIP sensor is of no device');
    assert.deepEqual([...unreachableDevices(new Map())], []);
});
