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
import {createApi, isKey, KEY_STORAGE, macOf, RETRIES, RETRY_MS} from '../js/api.js';

function fakeStorage(initial) {
    const map = new Map(Object.entries(initial || {}));
    return {getItem: (k) => (map.has(k) ? map.get(k) : null), setItem: (k, v) => map.set(k, v),
            removeItem: (k) => map.delete(k), map};
}

/* answers in order, each {status, json}; the calls kept */
function fakeFetch(answers) {
    const calls = [];
    const fetch = async (url, options) => {
        calls.push({url, ...options});
        const next = answers.shift() || {status: 200, json: []};
        return {status: next.status, ok: next.status >= 200 && next.status < 300, json: async () => next.json};
    };
    return {fetch, calls};
}

test('a key is 1 to 40 letters and digits; a device\'s uniqueid its IEEE as REST writes it', () => {
    assert.ok(isKey('ABCDEF0123'));
    assert.ok(isKey('12345'));
    assert.ok(!isKey(''));
    assert.ok(!isKey('a'.repeat(41)));
    assert.ok(!isKey('has/slash01'));
    assert.equal(macOf('0x000b57fffe265680'), '00:0b:57:ff:fe:26:56:80');
});

test('without a key nothing is asked', async () => {
    const {fetch, calls} = fakeFetch([]);
    const api = createApi({fetch, storage: fakeStorage()});

    assert.equal(api.hasKey(), false);
    await assert.rejects(api.permitJoin(254), /no API key/);
    assert.equal(calls.length, 0);
});

test('a key kept is used; opening joining is PUT /config, a command POSTs deCONZ v2\'s list', async () => {
    const {fetch, calls} = fakeFetch([{status: 200, json: [{success: {'/config/permitjoin': 254}}]},
                                      {status: 200, json: [{success: {id: 7}}]}]);
    const api = createApi({fetch, storage: fakeStorage({[KEY_STORAGE]: 'ABCDEF0123'})});

    assert.equal(api.hasKey(), true);
    await api.permitJoin(254);
    assert.equal(calls[0].url, '/api/ABCDEF0123/config');
    assert.equal(calls[0].method, 'PUT');
    assert.equal(calls[0].body, '{"permitjoin":254}');

    await api.command('0x000b57fffe265680', '00:0b:57:ff:fe:26:56:80-01', 'bri', {bri: 200});
    assert.equal(calls[1].url, '/api/ABCDEF0123/devices/00:0b:57:ff:fe:26:56:80/subdevices/00:0b:57:ff:fe:26:56:80-01/commands');
    assert.equal(calls[1].method, 'POST');
    assert.equal(calls[1].body, '[{"command":"bri","params":{"bri":200}}]');
});

test('unlocking the gateway is PUT /config unlock, as the Phoscon App does it', async () => {
    const {fetch, calls} = fakeFetch([{status: 200, json: [{success: {'/config/unlock': 60}}]}]);
    const api = createApi({fetch, storage: fakeStorage({[KEY_STORAGE]: 'ABCDEF0123'})});

    await api.unlock(60);
    assert.equal(calls[0].url, '/api/ABCDEF0123/config');
    assert.equal(calls[0].method, 'PUT');
    assert.equal(calls[0].body, '{"unlock":60}');
});

test('an error is deCONZ v2\'s description; a key refused (403) is forgotten', async () => {
    const storage = fakeStorage({[KEY_STORAGE]: 'ABCDEF0123'});
    const {fetch} = fakeFetch([{status: 400, json: [{error: {address: '/config/permitjoin', type: 7,
                                                             description: 'invalid value, 300, for parameter, permitjoin'}}]},
                               {status: 403, json: [{error: {type: 1, description: 'unauthorized user'}}]}]);
    const api = createApi({fetch, storage});
    const before = api.version();

    await assert.rejects(api.permitJoin(300), /invalid value, 300/);
    await assert.rejects(api.permitJoin(10), /unauthorized user/);
    assert.equal(api.hasKey(), false);
    assert.equal(storage.map.has(KEY_STORAGE), false);
    assert.ok(api.version() > before);
});

test('a key set is kept; one that is no key is refused and none kept', () => {
    const storage = fakeStorage();
    const api = createApi({fetch: async () => null, storage});

    assert.equal(api.setKey('no pe'), false);
    assert.equal(api.hasKey(), false);
    assert.equal(api.setKey('ABCDEF0123'), true);
    assert.equal(storage.map.get(KEY_STORAGE), 'ABCDEF0123');
});

test('a GET answered 503 is asked again after a second, RETRIES times; a write is not', async () => {
    const waits = [];
    const wait = async (ms) => { waits.push(ms); };
    const storage = fakeStorage({[KEY_STORAGE]: 'ABCDEF0123'});
    let {fetch, calls} = fakeFetch([{status: 503, json: null}, {status: 503, json: null}, {status: 200, json: {1: {name: 'a'}}}]);
    let api = createApi({fetch, storage, wait});

    assert.deepEqual(await api.lights(), {1: {name: 'a'}}, 'the third answer, the gateway no longer busy');
    assert.equal(calls.length, 1 + RETRIES);
    assert.deepEqual(waits, [RETRY_MS, RETRY_MS]);

    ({fetch, calls} = fakeFetch([{status: 503, json: null}, {status: 503, json: null}, {status: 503, json: null},
                                 {status: 200, json: {}}]));
    api = createApi({fetch, storage, wait});
    await assert.rejects(api.sensors(), (error) => error.status === 503, 'busy each time: the 503 is the caller\'s');
    assert.equal(calls.length, 1 + RETRIES);

    ({fetch, calls} = fakeFetch([{status: 503, json: null}, {status: 200, json: []}]));
    api = createApi({fetch, storage, wait});
    await assert.rejects(api.permitJoin(60), (error) => error.status === 503, 'a write is not sent twice');
    assert.equal(calls.length, 1);
});
