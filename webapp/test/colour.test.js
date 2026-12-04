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
import {colourOfLch, distance, hex, lchOf, oklab, parse, rgbOf} from '../js/colour.js';

test('a colour to OKLab and back is the colour', () => {
    for (const c of ['#161719', '#f2f1ed', '#f8c448', '#1b7340', '#b3261e', '#3b6fb6'])
        assert.equal(hex(rgbOf(oklab(parse(c)))), c);
    assert.equal(colourOfLch(lchOf('#a8763e')), '#a8763e');
});

test('white is lightness 1, black 0, a grey has no chroma', () => {
    assert.ok(Math.abs(lchOf('#ffffff')[0] - 1) < 1e-6);
    assert.ok(Math.abs(lchOf('#000000')[0]) < 1e-6);
    assert.ok(lchOf('#808080')[1] < 1e-4);
});

test('the distance of a colour from itself is 0, black from white 1', () => {
    assert.equal(distance('#4e7a3c', '#4e7a3c'), 0);
    assert.ok(Math.abs(distance('#000000', '#ffffff') - 1) < 1e-6);
});
