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
import {COLOUR_NUMBERS, COLOUR_THEMES, MATERIALS, PAGE_TOKENS, RAMPS, closePairs, cssOf, darkOf, materialOf,
        resolveTheme} from '../js/colour-themes.js';
import {lchOf} from '../js/colour.js';
import {THEME_LIGHT} from '../js/grph-paint.js';

const fileOf = (name) => JSON.parse(readFileSync(new URL(`../themes/${name}.json`, import.meta.url), 'utf8'));

/* css/app.css's tokens of a block that begins with `head`, by name. */
function cssTokens(head) {
    const css = readFileSync(new URL('../css/app.css', import.meta.url), 'utf8');
    const at = css.indexOf(head);
    const block = css.slice(at, css.indexOf('}', at));
    return Object.fromEntries([...block.matchAll(/--([a-z-]+):\s*(#[0-9a-f]{6});/g)].map((m) => [m[1], m[2]]));
}

test('Clear is the page as css/app.css draws it, in both modes', () => {
    const clear = resolveTheme(fileOf('clear'));
    const light = cssTokens(':root {');
    const dark = {...light, ...cssTokens(':root[data-theme="dark"] {')};

    for (const name of PAGE_TOKENS) {
        assert.equal(clear.light[name], light[name], `light ${name}`);
        assert.equal(clear.dark[name], dark[name], `dark ${name}`);
    }
});

test('Clear\'s ramps are the painter\'s own, in both modes', () => {
    const clear = resolveTheme(fileOf('clear'));

    for (const mode of ['light', 'dark']) {
        for (let n = 1; n < RAMPS.length; n++)
            assert.deepEqual(clear[mode]['ramp-' + RAMPS[n]], THEME_LIGHT.ramps[n]);
    }
});

test('every theme names a colour for every number in both modes, and its ramps', () => {
    const clear = resolveTheme(fileOf('clear'));

    for (const name of COLOUR_THEMES) {
        const own = resolveTheme(fileOf(name));
        const theme = resolveTheme(fileOf(name), clear);
        for (const mode of ['light', 'dark']) {
            for (const [n, token] of COLOUR_NUMBERS) {
                assert.match(theme[mode][token], /^#[0-9a-f]{6}$/, `${name} ${mode} ${n} ${token}`);
                assert.ok(own[mode][token], `${name} names ${mode} ${token} itself`);
            }
            for (const ramp of RAMPS.slice(1))
                assert.ok(own[mode]['ramp-' + ramp].length >= 2, `${name} ${mode} ${ramp}`);
        }
    }
});

test('the numbers: the page\'s ten as before, the materials three each from 40', () => {
    assert.equal(COLOUR_NUMBERS.get(0), 'ink');
    assert.equal(COLOUR_NUMBERS.get(3), 'hair-strong');
    assert.equal(COLOUR_NUMBERS.get(9), 'well');
    assert.equal(COLOUR_NUMBERS.get(13), 'water');
    assert.equal(COLOUR_NUMBERS.get(27), 'category-8');
    assert.equal(COLOUR_NUMBERS.get(40), 'furniture');
    assert.equal(COLOUR_NUMBERS.get(41), 'furniture-edge');
    assert.equal(COLOUR_NUMBERS.get(42), 'furniture-shade');
    assert.equal(COLOUR_NUMBERS.get(40 + 3 * MATERIALS.indexOf('foliage')), 'foliage');
    assert.equal(new Set(COLOUR_NUMBERS.values()).size, COLOUR_NUMBERS.size - 1, 'one token a number but the two inks');
});

test('a material\'s edge and shade go towards the ink, its hue kept; dark lowers its lightness', () => {
    const oak = '#b8874f';
    const light = materialOf(oak, 'light');
    const dark = materialOf(darkOf(oak), 'dark');
    const [l, c, h] = lchOf(oak);

    assert.ok(lchOf(light.edge)[0] < lchOf(light.shade)[0] && lchOf(light.shade)[0] < l);
    assert.ok(lchOf(light.edge)[1] < c);
    assert.ok(Math.abs(lchOf(light.edge)[2] - h) < 0.05);
    assert.ok(lchOf(darkOf(oak))[0] < l - 0.2);
    assert.ok(Math.abs(lchOf(darkOf(oak))[2] - h) < 0.05);
    assert.ok(lchOf(dark.edge)[0] > lchOf(dark.surface)[0], 'on a dark page the edge is lighter');
});

test('a file gives a material by one colour, by its colour in each mode, or by its parts; a token stands over all', () => {
    const theme = resolveTheme({
        materials: {furniture: '#b8874f', floor: {light: '#ead8b8', dark: '#2c251d'},
                    wall: {light: {surface: '#fdfcf9', edge: '#6f665a'}}},
        tokens: {light: {'furniture-edge': '#000000', err: '#ff0000'}},
    });

    assert.equal(theme.light.furniture, '#b8874f');
    assert.equal(theme.light['furniture-edge'], '#000000');
    assert.equal(theme.dark.furniture, darkOf('#b8874f'));
    assert.equal(theme.dark.floor, '#2c251d');
    assert.equal(theme.light['wall-edge'], '#6f665a');
    assert.equal(theme.light['wall-shade'], materialOf('#fdfcf9', 'light').shade);
    assert.equal(theme.dark.wall, darkOf('#fdfcf9'));
    assert.equal(theme.light.err, '#ff0000');
    assert.equal(theme.light.stone, undefined, 'what the file leaves out is not made');
});

test('the stylesheet sets the light tokens on the root and the dark where app.css sets its own', () => {
    const css = cssOf({light: {page: '#ffffff', 'ramp-light': ['#000000', '#ffffff']}, dark: {page: '#000000'}});

    assert.match(css, /^:root \{ --page: #ffffff; --ramp-light: #000000 #ffffff; \}/);
    assert.match(css, /@media \(prefers-color-scheme: dark\) \{ :root:not\(\[data-theme="light"\]\) \{ --page: #000000; \} \}/);
    assert.match(css, /:root\[data-theme="dark"\] \{ --page: #000000; \}/);
});

test('roles too alike are warned of, nearest first, and nothing refused', () => {
    const theme = resolveTheme({tokens: {light: {ok: '#1b7340', foliage: '#1d7542', err: '#b3261e', furniture: '#b3281f',
                                                 ink: '#161719', page: '#f2f1ed'}}});
    const close = closePairs(theme);

    assert.deepEqual(close.map((w) => [w.a, w.b]), [['err', 'furniture'], ['ok', 'foliage']]);
    assert.ok(close.every((w) => w.mode === 'light' && w.distance < 0.06));
    assert.deepEqual(closePairs(resolveTheme({tokens: {light: {ok: '#1b7340', foliage: '#e0b0ff'}}})), []);
});

test('a theme names its drawing style, none the library\'s own, never a base\'s', () => {
    const clear = resolveTheme(fileOf('clear'));

    assert.equal(clear.style, 'technical');
    assert.equal(resolveTheme(fileOf('playful'), clear).style, 'cute');
    assert.equal(resolveTheme(fileOf('homely'), clear).style, '');
    assert.equal(resolveTheme({style: '../x'}).style, '', 'a style no address may carry is none');
});
