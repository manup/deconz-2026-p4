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
import {POOL, createPlanPlaces, eachPooled} from '../js/plan-places.js';
import {PINNED_ID} from '../js/places.js';

const PLUG = 'f0d1b8be240ad56a';
const MOTION = '00178801020021f4';
const LAMP = '000b57fffe265680';
const COORDINATOR = '00212effff0e212e';

const settle = () => new Promise((done) => setTimeout(done, 0));

/* A REST API whose answers the test gives, each call kept: calls [{what, key, done(value),
   fail(status)}], answered in any order. */
function fakeApi() {
    const calls = [];
    let version = 1;
    const call = (what, key, more = {}) => new Promise((resolve, reject) => {
        calls.push({what, key, ...more, done: resolve, fail: (status) => reject(Object.assign(new Error('HTTP ' + status), {status}))});
    });
    return {
        calls,
        pending: (what) => calls.filter((c) => c.what === what && !c.isAnswered),
        answer(what, key, value) {
            const c = calls.find((x) => x.what === what && x.key === key && !x.isAnswered);
            c.isAnswered = true;
            if (typeof value === 'number')
                c.fail(value);
            else
                c.done(value);
        },
        changeKey: () => version++,
        version: () => version,
        position: (key) => call('position', key),
        device: (key) => call('device', key),
        pin: (key, x, y) => call('pin', key, {x, y}),
    };
}

const device = (ieee, count) => ({ieee: '0x' + ieee, values: Array.from({length: count}, () => [])});
const network = (marked = []) => ({devices: [device(PLUG, 3), device(MOTION, 3), device(LAMP, 1), device(COORDINATOR, 0)],
                                    coordinator: COORDINATOR, marked: new Set(marked)});
const plug = {name: 'Garden plug', subdevices: [{type: 'Smart plug', uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01'}]};
const motion = {name: 'Hall motion', subdevices: [{type: 'ZHAPresence', uniqueid: '00:17:88:01:02:00:21:f4-02-0406'}]};

/* Every call of what answered in turn, by key: answers[key]. */
async function answerAll(api, what, answers) {
    for (let i = 0; i < 10 && api.pending(what).length > 0; i++) {
        for (const c of api.pending(what))
            api.answer(what, c.key, answers[c.key]);
        await settle();
    }
}

test('at most POOL at once', async () => {
    let now = 0;
    let most = 0;
    await eachPooled(Array.from({length: 11}, (_, i) => i), POOL, async () => {
        most = Math.max(most, ++now);
        await settle();
        now--;
    });
    assert.equal(most, POOL);
});

test('the devices without a mark asked their pin and their sub-devices: the pinned a mark, the others rows', async () => {
    const api = fakeApi();
    const changes = [];
    const places = createPlanPlaces({api, onChange: (c) => changes.push(c)});
    places.setNetwork(network([LAMP]));
    await settle();
    assert.deepEqual(api.pending('position').map((c) => c.key), [PLUG, MOTION], 'not the marked, not the coordinator');
    await answerAll(api, 'position', {[PLUG]: {pinned: false}, [MOTION]: {pinned: true, x: 120, y: 80}});
    await answerAll(api, 'device', {[PLUG]: plug, [MOTION]: motion});

    const {marks, rows} = places.arranged((key) => key);
    assert.deepEqual(marks, [{key: MOTION, file: 'mark/motion', at: [12000, 8000], id: PINNED_ID,
                              subdevices: motion.subdevices}]);
    assert.deepEqual(rows, [{key: PLUG, name: 'Garden plug'}]);
    assert.deepEqual(changes.at(-1), {isAnswered: true});

    places.setNetwork(network([LAMP]));
    await settle();
    assert.equal(api.calls.length, 4, 'the same network asks nothing again');
});

test('a pin is shown at once, and put back as it was when the PUT is refused', async () => {
    const api = fakeApi();
    const refused = [];
    const places = createPlanPlaces({api, onRefused: (e) => refused.push(e.status)});
    const kept = places.pin(PLUG, [5000, 6000]);
    assert.deepEqual(places.pinOf(PLUG), [5000, 6000]);
    assert.deepEqual(api.pending('pin').map((c) => [c.key, c.x, c.y]), [[PLUG, 50, 60]], 'in the map\'s units');
    api.answer('pin', PLUG, 400);
    assert.equal(await kept, false);
    assert.equal(places.pinOf(PLUG), undefined);
    assert.deepEqual(refused, [400]);
});

test('a read sent before a pin, or before the pin\'s answer, never takes the pin away', async () => {
    const api = fakeApi();
    const places = createPlanPlaces({api});
    const before = places.readPins([PLUG]);
    const kept = places.pin(PLUG, [5000, 6000]);
    const during = places.readPins([PLUG]);
    api.answer('position', PLUG, {pinned: false});
    await before;
    assert.deepEqual(places.pinOf(PLUG), [5000, 6000], 'a GET sent before the pin');
    api.answer('position', PLUG, {pinned: false});
    await during;
    assert.deepEqual(places.pinOf(PLUG), [5000, 6000], 'a GET sent before the PUT was answered');
    api.answer('pin', PLUG, [{success: {}}]);
    assert.equal(await kept, true);

    const after = places.readPins([PLUG]);
    api.answer('position', PLUG, {pinned: true, x: 70, y: 80});
    await after;
    assert.deepEqual(places.pinOf(PLUG), [7000, 8000], 'one sent after it is taken');
});

test('a round that sees the key change starts again, what it read with the old key let go', async () => {
    const api = fakeApi();
    const places = createPlanPlaces({api});
    places.setNetwork(network([LAMP, MOTION]));
    await settle();
    api.changeKey();
    places.setNetwork(network([LAMP]));
    api.answer('position', PLUG, {pinned: true, x: 1, y: 1});
    await settle();
    await answerAll(api, 'device', {[PLUG]: plug});
    await settle();
    assert.deepEqual(api.pending('position').map((c) => c.key), [PLUG, MOTION], 'asked again with the new key');
    await answerAll(api, 'position', {[PLUG]: {pinned: false}, [MOTION]: {pinned: false}});
    await answerAll(api, 'device', {[PLUG]: plug, [MOTION]: motion});
    assert.equal(places.pinOf(PLUG), undefined, 'the old key\'s pin forgotten');
    assert.deepEqual(places.arranged((key) => key).rows.map((r) => r.name), ['Garden plug', 'Hall motion']);
});

test('a device answered with no sub-devices, still interviewed, asked again when the stream adds one of it', async () => {
    const api = fakeApi();
    const places = createPlanPlaces({api});
    places.setNetwork({...network([LAMP, MOTION])});
    await settle();
    await answerAll(api, 'position', {[PLUG]: {pinned: false}});
    await answerAll(api, 'device', {[PLUG]: {name: '', subdevices: []}});
    assert.deepEqual(places.arranged((key) => key).rows, [], 'none yet: no row');

    places.heardAdded({uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01', type: 'Smart plug'});
    await settle();
    await answerAll(api, 'device', {[PLUG]: plug});
    assert.deepEqual(places.arranged((key) => key).rows, [{key: PLUG, name: 'Garden plug'}]);
});

test('read again as the page is shown: every pin, and only the devices never answered with sub-devices', async () => {
    const api = fakeApi();
    const places = createPlanPlaces({api});
    places.setNetwork(network([LAMP]));
    await settle();
    await answerAll(api, 'position', {[PLUG]: {pinned: false}, [MOTION]: {pinned: false}});
    await answerAll(api, 'device', {[PLUG]: plug, [MOTION]: {name: '', subdevices: []}});
    const asked = api.calls.length;

    const again = places.readAgain([LAMP, COORDINATOR]);
    await settle();
    await answerAll(api, 'position', {[LAMP]: {pinned: false}, [COORDINATOR]: {pinned: false}, [PLUG]: {pinned: false},
                                      [MOTION]: {pinned: false}});
    await answerAll(api, 'device', {[MOTION]: motion});
    await again;
    assert.deepEqual(api.calls.slice(asked).filter((c) => c.what === 'device').map((c) => c.key), [MOTION]);
    assert.deepEqual(api.calls.slice(asked).filter((c) => c.what === 'position').map((c) => c.key).sort(),
                     [COORDINATOR, LAMP, MOTION, PLUG].sort());
});
