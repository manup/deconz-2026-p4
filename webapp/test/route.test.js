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
import {hashOf, pageOfKey, routeOf} from '../js/route.js';

const ids = ['stats', 'devices'];

test('a page by its address, what follows it its own', () => {
    assert.deepEqual(routeOf('#/devices', ids), {page: 'devices', rest: []});
    assert.deepEqual(routeOf('#/devices/0x000b57fffe265680', ids), {page: 'devices', rest: ['0x000b57fffe265680']});
    assert.deepEqual(routeOf('#devices/', ids), {page: 'devices', rest: []});
    assert.deepEqual(routeOf(hashOf('devices', 'a b/c'), ids), {page: 'devices', rest: ['a b/c']});
    assert.equal(hashOf('stats'), '#/stats');
});

test('an address that names no page is the first page', () => {
    for (const hash of ['', '#', '#/', '#/nothing', '#/Devices', '#/%E0%A4%A', undefined])
        assert.deepEqual(routeOf(hash, ids), {page: 'stats', rest: []}, String(hash));

    assert.deepEqual(routeOf('#/stats', []), {page: null, rest: []});
});

test('the digits open the pages in their order, a modifier or a field leaves the key alone', () => {
    const key = (k, more = {}) => pageOfKey({key: k, ...more}, ids);

    assert.equal(key('1'), 'stats');
    assert.equal(key('2'), 'devices');
    assert.equal(key('3'), null);
    assert.equal(key('0'), null);
    assert.equal(key('d'), null);
    assert.equal(key('12'), null);
    assert.equal(key('2', {metaKey: true}), null);
    assert.equal(key('2', {ctrlKey: true}), null);
    assert.equal(key('2', {altKey: true}), null);
    assert.equal(key('2', {isTyping: true}), null);
    assert.equal(key(undefined), null);
});
