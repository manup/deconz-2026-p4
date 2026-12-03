// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {join} from 'node:path';
import {isName, nested, parseValue} from '../grph.mjs';

const GRAPHICS = new URL('../../../graphics/', import.meta.url).pathname;

test('a name of the library: two parts, lower case, 64 characters at most', () => {
    assert.ok(isName('light/bulb-e27'));
    assert.ok(!isName('light'));
    assert.ok(!isName('../etc'));
    assert.ok(!isName('light/bulb.e27'));
    assert.ok(!isName('a/' + 'b'.repeat(63)));
});

test('an input\'s value on the command line', () => {
    assert.equal(parseValue('42'), 42);
    assert.equal(parseValue('-4.5'), -4.5);
    assert.equal(parseValue('true'), true);
    assert.deepEqual(parseValue('xy:0.458,0.41'), {xy: [0.458, 0.41]});
    assert.deepEqual(parseValue('ct:383'), {ct: 383});
    assert.deepEqual(parseValue('hs:1000,200'), {hs: [1000, 200]});
    assert.throws(() => parseValue('warm'));
});

test('a file an instance names is read from the first root that holds it', () => {
    const own = new URL('../../../docs/formats/graphics/', import.meta.url).pathname;
    const house = {instances: [{file: 'example/room'}, {file: 'kind/missing'}, {file: ''}]};
    const files = nested(house, [own, GRAPHICS]);
    assert.deepEqual(Object.keys(files).sort(),
                     ['example/room', 'mark/climate', 'mark/light', 'opening/door', 'opening/window']);
    assert.deepEqual(new Uint8Array(files['example/room']), new Uint8Array(readFileSync(join(own, 'example/room.grph'))));
    assert.deepEqual(Object.keys(nested(house, [GRAPHICS])), [], 'the page\'s own is not the library\'s');
});
