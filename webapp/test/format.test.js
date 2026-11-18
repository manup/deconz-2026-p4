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
import {bytes, count, percent, span} from '../js/format.js';

const G = ' ';
const S = ' ';

test('count groups digits by threes, and only whole numbers', () => {
    assert.equal(count(0), '0');
    assert.equal(count(999), '999');
    assert.equal(count(1000), '1' + G + '000');
    assert.equal(count(115200), '115' + G + '200');
    assert.equal(count(1048576), '1' + G + '048' + G + '576');
    assert.equal(count(-4096), '-4' + G + '096');
    assert.equal(count(12.9), '12');
    assert.equal(count(NaN), '–');
    assert.equal(count(undefined), '–');
});

test('bytes in binary units, one decimal from KiB on', () => {
    assert.equal(bytes(0), '0' + S + 'B');
    assert.equal(bytes(1023), '1' + G + '023' + S + 'B');
    assert.equal(bytes(1024), '1.0' + S + 'KiB');
    assert.equal(bytes(943936), '921.8' + S + 'KiB');
    assert.equal(bytes(1048576), '1.0' + S + 'MiB');
    assert.equal(bytes(33554432), '32.0' + S + 'MiB');
    assert.equal(bytes(1048575), '1' + G + '024.0' + S + 'KiB', 'rounding up does not change the unit');
    assert.equal(bytes(null), '–');
});

test('span gives the two largest units', () => {
    assert.equal(span(0), '0' + S + 's');
    assert.equal(span(45999), '45' + S + 's');
    assert.equal(span(60000), '1' + S + 'min');
    assert.equal(span(200000), '3' + S + 'min 20' + S + 's');
    assert.equal(span(3600000), '1' + S + 'h');
    assert.equal(span(8040000), '2' + S + 'h 14' + S + 'min');
    assert.equal(span(273600000), '3' + S + 'd 4' + S + 'h');
    assert.equal(span(-1), '–');
});

test('percent is 0 and 100 only when it is none and all', () => {
    assert.equal(percent(0, 64), '0' + S + '%');
    assert.equal(percent(1, 1000), '1' + S + '%');
    assert.equal(percent(999, 1000), '99' + S + '%');
    assert.equal(percent(64, 64), '100' + S + '%');
    assert.equal(percent(10, 0), '–');
});
