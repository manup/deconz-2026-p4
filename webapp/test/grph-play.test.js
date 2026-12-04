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
import {createCycles, createPlayer, cycleAt, pageTheme} from '../js/grph-play.js';
import {stepInputs} from '../js/grph-figures.js';

/* A clock a suite moves by hand, its timers run as it passes them. */
function fakeClock() {
    let t = 0;
    let id = 0;
    const timers = new Map();

    return {
        now: () => t,
        setTimer(f, ms) {
            timers.set(++id, {f, at: t + ms});
            return id;
        },
        clearTimer(timer) {
            timers.delete(timer);
        },
        pending: () => timers.size,
        advance(ms) {
            const end = t + ms;

            for (;;) {
                const due = [...timers.entries()].filter(([, x]) => x.at <= end).sort((a, b) => a[1].at - b[1].at)[0];
                if (!due)
                    break;
                timers.delete(due[0]);
                t = due[1].at;
                due[1].f();
            }

            t = end;
        },
    };
}

test('a cycle holds each step its time in turn, the first again after the last', () => {
    const cycle = {every: 1000, steps: [{a: 0}, {a: 1}, {a: 2}]};

    assert.deepEqual(cycleAt(cycle, 0), {step: 0, next: 1000});
    assert.deepEqual(cycleAt(cycle, 999), {step: 0, next: 1000});
    assert.deepEqual(cycleAt(cycle, 1000), {step: 1, next: 2000});
    assert.deepEqual(cycleAt(cycle, 2500), {step: 2, next: 3000});
    assert.deepEqual(cycleAt(cycle, 3000), {step: 0, next: 4000});
    assert.deepEqual(cycleAt(cycle, 7200), {step: 1, next: 8000});
});

test('an offset holds the first step longer the first time only; a time for each step holds each its own', () => {
    const cycle = {every: [3000, 1000], offset: 500, steps: [{a: 0}, {a: 1}]};

    assert.deepEqual(cycleAt(cycle, 3400), {step: 0, next: 3500});
    assert.deepEqual(cycleAt(cycle, 3500), {step: 1, next: 4500});
    assert.deepEqual(cycleAt(cycle, 4500), {step: 0, next: 7500});
    assert.deepEqual(cycleAt(cycle, 7500), {step: 1, next: 8500});
});

test('a cycle of one step never moves on', () => {
    assert.deepEqual(cycleAt({every: 1000, steps: [{a: 0}]}, 5000), {step: 0, next: Infinity});
});

test('cycles on one clock show their first step at once, then each step as it comes, in time order', () => {
    const clock = fakeClock();
    const cycles = createCycles(clock);
    const shown = [];

    cycles.add({every: 1000, steps: [{}, {}]}, (i) => shown.push(['a', i, clock.now()]));
    cycles.add({every: 1000, offset: 400, steps: [{}, {}, {}]}, (i) => shown.push(['b', i, clock.now()]));
    assert.deepEqual(shown, [['a', 0, 0], ['b', 0, 0]]);

    cycles.start();
    clock.advance(3000);
    assert.deepEqual(shown.slice(2), [['a', 1, 1000], ['b', 1, 1400], ['a', 0, 2000], ['b', 2, 2400], ['a', 1, 3000]]);
});

test('a held clock shows nothing new and goes on where it held, with no step caught up on', () => {
    const clock = fakeClock();
    const cycles = createCycles(clock);
    const shown = [];

    cycles.add({every: 1000, steps: [{}, {}, {}]}, (i) => shown.push([i, clock.now()]));
    cycles.start();
    clock.advance(1500);
    cycles.pause();
    assert.equal(clock.pending(), 0);
    clock.advance(60000);
    assert.deepEqual(shown, [[0, 0], [1, 1000]]);

    cycles.resume();
    assert.deepEqual(shown, [[0, 0], [1, 1000]]);
    clock.advance(500);
    assert.deepEqual(shown.at(-1), [2, 62000]);
});

test('reset shows the first step of each cycle not at it and holds the clock; start runs it again from there', () => {
    const clock = fakeClock();
    const cycles = createCycles(clock);
    const shown = [];

    cycles.add({every: 1000, steps: [{}, {}]}, (i) => shown.push(['a', i]));
    cycles.add({every: 5000, steps: [{}, {}]}, (i) => shown.push(['b', i]));
    cycles.start();
    clock.advance(1000);
    cycles.reset();
    assert.deepEqual(shown, [['a', 0], ['b', 0], ['a', 1], ['a', 0]]);
    assert.equal(cycles.isRunning, false);
    clock.advance(10000);
    assert.equal(shown.length, 4);

    cycles.start();
    clock.advance(1000);
    assert.deepEqual(shown.at(-1), ['a', 1]);
});

test('a clock never started runs from its start once resumed, as for a page first shown from behind', () => {
    const clock = fakeClock();
    const cycles = createCycles(clock);
    const shown = [];

    cycles.add({every: 1000, steps: [{}, {}]}, (i) => shown.push([i, clock.now()]));
    clock.advance(5000);
    assert.deepEqual(shown, [[0, 0]]);

    cycles.resume();
    clock.advance(1000);
    assert.deepEqual(shown, [[0, 0], [1, 6000]]);
});

test('a step gives a symbol its inputs, a drawing\'s instances each theirs by chain', () => {
    assert.deepEqual(stepInputs({'state/on': 1}, true), [['', {'state/on': 1}]]);
    assert.deepEqual(stepInputs({1: {'state/on': 1}, 2: {'state/on': 0}}, false),
                     [['1', {'state/on': 1}], ['2', {'state/on': 0}]]);
});

/* A page without a browser, as far as a player looks: its tokens `ink` and `page` as the
   theme now is, the theme's attribute and the system's setting each a change the test
   sends. Restored by its `restore`. */
function fakePage() {
    const names = ['document', 'window', 'getComputedStyle', 'MutationObserver', 'requestAnimationFrame'];
    const had = names.map((name) => Object.getOwnPropertyDescriptor(globalThis, name));
    const tokens = {'--ink': '#161719', '--page': '#f2f1ed'};
    const page = {observed: [], schemes: [], tokens};

    globalThis.document = {documentElement: {}};
    globalThis.window = {matchMedia: () => ({addEventListener: (type, f) => page.schemes.push(f)})};
    globalThis.getComputedStyle = () => ({getPropertyValue: (name) => tokens[name] || ''});
    globalThis.MutationObserver = class {
        constructor(f) {
            this.f = f;
        }

        observe() {
            page.observed.push(this.f);
        }
    };
    globalThis.requestAnimationFrame = () => 1;
    page.restore = () => names.forEach((name, i) => {
        if (had[i])
            Object.defineProperty(globalThis, name, had[i]);
        else
            delete globalThis[name];
    });

    return page;
}

test('the theme switched, or the system\'s changed, the page is told once each, the new theme already read', () => {
    const page = fakePage();

    try {
        const told = [];
        const player = createPlayer({canvas: {}, themeRoot: {}, hairline: () => 1, reducedMotion: null, draw: () => true,
                                     onEvent: () => {}, onTheme: () => told.push(player.theme.colours[1])});

        assert.equal(player.theme.colours[1], '#161719');
        assert.deepEqual(told, []);

        page.tokens['--ink'] = '#f4f4f2';
        page.observed.forEach((f) => f());
        assert.deepEqual(told, ['#f4f4f2']);

        page.tokens['--ink'] = '#161719';
        page.schemes.forEach((f) => f());
        assert.deepEqual(told, ['#f4f4f2', '#161719']);

        /* read again as the canvas's ratio changed: the theme is the same, the page not told */
        player.readTheme();
        assert.equal(told.length, 2);
    } finally {
        page.restore();
    }
});

test('a colour theme\'s numbers and ramps are read off the page\'s tokens, a number it names none for the ink', () => {
    const page = fakePage();

    try {
        Object.assign(page.tokens, {'--furniture': '#b8874f', '--foliage-edge': '#37531f',
                                    '--ramp-temperature': '#000000 #808080  #ffffff'});
        const theme = pageTheme({}, 1);

        assert.equal(theme.colours[40], '#b8874f');
        assert.equal(theme.colours[62], '#37531f');
        assert.equal(theme.colours[9], '#e4e3de', 'the well the painter\'s own while the page names none');
        assert.equal(theme.colours[43], undefined, 'a material the page names none for: none, painted as the ink');
        assert.deepEqual(theme.ramps[1], ['#000000', '#808080', '#ffffff']);
        assert.deepEqual(theme.ramps[2], ['#d8c9a3', '#7fb2c9', '#2f6f9f'], 'a ramp the page names none for the painter\'s');
    } finally {
        page.restore();
    }
});
