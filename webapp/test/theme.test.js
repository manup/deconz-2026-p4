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
import {otherTheme, themeOf} from '../js/theme.js';

test('the theme chosen stands; without one the system\'s', () => {
    assert.equal(themeOf('light', true), 'light');
    assert.equal(themeOf('dark', false), 'dark');
    assert.equal(themeOf(null, true), 'dark');
    assert.equal(themeOf(null, false), 'light');
    assert.equal(themeOf('sepia', false), 'light');
});

test('a press switches to the other', () => {
    assert.equal(otherTheme('light'), 'dark');
    assert.equal(otherTheme('dark'), 'light');
});
