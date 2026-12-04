/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A graphic played on a canvas: each instance's runner, the inputs given to it, the
   gestures its HITS take, and the frames asked for while something moves. The page that
   uses it poses and paints in `draw`; the Plan page and the documentation's figures play
   their graphics with it.

   A frame is asked of requestAnimationFrame while an input eases or a once state plays;
   while only a loop turns, LOOP_MS after the last; none while nothing moves, the player is
   hidden or the canvas is out of sight. An instance opens at its inputs as they are,
   nothing eased. With reduced motion asked for, nothing eases or turns, and a once state
   is played to its end. The colours are the page's own tokens, read again when the theme
   or the colour theme changes, and the page told, so what else it paints with them is
   painted again at once.

   A cycle gives a graphic its inputs over time, with no control: a list of steps, each a
   set of inputs, each held for its time in turn and the first again after the last. The
   cycles of one page run on one clock, so their offsets keep them apart. */

import {ENUMS} from './grph.js';
import {createRunner} from './grph-pose.js';
import {THEME_LIGHT, hitTest} from './grph-paint.js';
import {COLOUR_NUMBERS, RAMPS} from './colour-themes.js';

const EASE_MS = 450;
const LOOP_MS = 33;              /* a loop alone turns at 30 frames a second */

const asGiven = (value) => (typeof value === 'boolean' ? Number(value) : value);

/* An instance's chain of its key: '17/4' → [17, 4]; '' a symbol drawn on its own, []. */
const chainOf = (key) => (key === '' ? [] : key.split('/').map(Number));

/* The page's tokens as a painter's theme, read off el's style, a hairline `hairline` of the
   canvas's pixels wide: each colour number's token, the painter's own for the first ten
   where the page names none, and none, so the ink, for a number past them; a ramp's stops
   its token's colours, apart by spaces. */
export function pageTheme(el, hairline) {
    const style = getComputedStyle(el);
    const token = (name, fallback) => style.getPropertyValue(name).trim() || fallback;
    const colours = [];
    for (const [n, name] of COLOUR_NUMBERS)
        colours[n] = token('--' + name, THEME_LIGHT.colours[n]);
    const ramps = RAMPS.map((name) => (name ? (token('--ramp-' + name, '').split(/\s+/).filter(Boolean)) : null))
        .map((stops, n) => (stops && stops.length > 0 ? stops : THEME_LIGHT.ramps[n]));
    return {colours, ramps, font: token('--sans', THEME_LIGHT.font), hairline, mono: token('--mono', 'monospace'),
            faint: token('--faint', THEME_LIGHT.colours[2])};
}

/* A player of the graphic `draw(now)` poses and paints on `canvas`, false when it has
   nothing to paint yet; `themeRoot` the element whose tokens colour it, `hairline()` a
   hairline's width in the canvas's pixels; onEvent(chain, event, isGesture) told each event
   an instance sends, and whether a gesture sent it; onTheme() told the theme was read again
   as it changed, the player's `theme` the new one; `easeMs` how long a number given eases. */
export function createPlayer({canvas, themeRoot, hairline, reducedMotion, draw, onEvent, onTheme, easeMs = EASE_MS}) {
    const runners = new Map();          /* an instance's chain, '17/4' → its runner */
    const pending = new Map();          /* inputs given before the instance was first drawn */
    let raf = 0;
    let loopTimer = 0;
    let shown = true;
    let inSight = true;
    let theme = null;

    const still = () => Boolean(reducedMotion && reducedMotion.matches);

    function readTheme() {
        theme = pageTheme(themeRoot, hairline());
    }

    function apply(runner, chain, inputs, now) {
        for (const [name, value] of Object.entries(inputs)) {
            const input = runner.inputByName(name);
            if (!input || JSON.stringify(runner.inputs.get(input.id)) === JSON.stringify(asGiven(value)))
                continue;
            for (const event of runner.setInput(name, value, now))
                onEvent(chain, event, false);
        }
    }

    function frame(now) {
        raf = 0;

        if (!shown)
            return;

        for (const [key, runner] of runners) {
            const chain = chainOf(key);
            const sent = runner.tick(now);
            if (still())
                sent.push(...runner.settle(now));
            for (const event of sent)
                onEvent(chain, event, false);
        }

        if (draw(now) === false || still())
            return;

        const motions = [...runners.values()].map((r) => r.motion());

        if (motions.includes('busy'))
            request();
        else if (motions.includes('loop') && !loopTimer)
            loopTimer = setTimeout(() => {
                loopTimer = 0;
                request();
            }, LOOP_MS);
    }

    function request() {
        if (!raf && shown && inSight)
            raf = requestAnimationFrame(frame);
    }

    if (typeof IntersectionObserver === 'function')
        new IntersectionObserver((entries) => {
            inSight = entries.some((e) => e.isIntersecting);
            request();
        }).observe(canvas);

    /* the theme switched by the page, or the system's changed under it */
    const repaint = () => {
        readTheme();
        request();
        if (onTheme)
            onTheme();
    };

    new MutationObserver(repaint).observe(document.documentElement, {attributes: true,
                                                                     attributeFilter: ['data-theme', 'data-colour-theme']});
    if (window.matchMedia)
        window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', repaint);

    if (reducedMotion && reducedMotion.addEventListener)
        reducedMotion.addEventListener('change', () => {
            for (const runner of runners.values())
                runner.easing(still() ? 0 : easeMs);
            request();
        });

    readTheme();

    return {
        still,
        request,

        get theme() {
            return theme;
        },

        get isInSight() {
            return inSight;
        },

        /* The theme read again, as when the canvas's ratio changed. */
        readTheme,

        /* A nested instance's runner, made when it is first drawn: pose's runnerFor; a symbol
           drawn on its own has the chain []. */
        runnerFor(chain, instance, doc, symbol) {
            const key = chain.join('/');

            if (!runners.has(key)) {
                const now = performance.now();
                const runner = createRunner(doc, symbol, now, 0);
                runners.set(key, runner);
                if (pending.has(key))
                    apply(runner, chain, pending.get(key), now);
                pending.delete(key);
                runner.easing(still() ? 0 : easeMs);
            }

            return runners.get(key);
        },

        /* Every runner and every input waiting dropped, as for another graphic. */
        clear() {
            runners.clear();
            pending.clear();
        },

        /* An instance's inputs by name, its chain '17/4': those that changed are given to it. */
        setInputs(key, inputs) {
            const runner = runners.get(key);

            if (runner)
                apply(runner, chainOf(key), inputs, performance.now());
            else
                pending.set(key, {...(pending.get(key) || {}), ...inputs});

            request();
        },

        /* An input given a value as the user gave it, though it holds that value already: a
           button's event again, a trigger; the events it sends handed on as a gesture's. */
        give(key, name, value) {
            const runner = runners.get(key);

            for (const event of runner ? runner.setInput(name, value, performance.now()) : [])
                onEvent(chainOf(key), event, true);

            request();
        },

        /* What a gesture at the canvas's point (x, y) reaches: the instance whose painting it
           is on, and the HITS of its symbol on that path or a group around it; null for none. */
        targetAt(ctx, ops, view, x, y) {
            const hit = hitTest(ctx, ops, view, x, y, theme);

            if (!hit)
                return null;

            const key = hit.instance.join('/');
            const runner = runners.get(key);

            if (!runner)
                return null;

            const on = [hit.id, ...hit.groups];
            const mine = new Set(runner.symbol.inputs.map((i) => i.id));
            const hits = runner.doc.hits.filter((x) => on.includes(x.object) && mine.has(x.input));
            return hits.length > 0 ? {key, chain: hit.instance, runner, hits} : null;
        },

        /* Whether a target takes a press or a click, for a pointer's cursor. */
        isPressable(target) {
            return Boolean(target && target.hits.some((x) => ['click', 'press'].includes(ENUMS.gesture[x.gesture])));
        },

        /* A gesture, `press`, `release`, `click`, `enter` or `leave`, given to the inputs the
           target's HITS name as a trigger. */
        gesture(target, name) {
            if (!target)
                return;

            const now = performance.now();

            for (const x of target.hits.filter((g) => ENUMS.gesture[g.gesture] === name)) {
                const input = target.runner.symbol.inputs.find((i) => i.id === x.input);
                for (const event of input ? target.runner.setInput(input.name, 1, now) : [])
                    onEvent(target.chain, event, true);
            }

            request();
        },

        show() {
            shown = true;
            readTheme();
            request();
        },

        hide() {
            shown = false;
            cancelAnimationFrame(raf);
            clearTimeout(loopTimer);
            raf = 0;
            loopTimer = 0;
        },
    };
}

/* Where `cycle` is `t` ms after it began, {step, next}: the index of the step it shows and
   when the step after it begins, Infinity for a cycle of one step. A cycle is {steps,
   every, offset}: `every` the ms each step is held, a number for all or one for each, and
   the first step held `offset` ms longer the first time, so cycles of one pace stay apart. */
export function cycleAt(cycle, t) {
    const n = cycle.steps.length;
    const holds = cycle.steps.map((s, i) => (Array.isArray(cycle.every) ? cycle.every[i] : cycle.every));
    const period = holds.reduce((a, b) => a + b, 0);
    const offset = cycle.offset || 0;

    if (n < 2 || !(period > 0))
        return {step: 0, next: Infinity};

    if (t < offset + holds[0])
        return {step: 0, next: offset + holds[0]};

    const since = t - offset;
    const into = since % period;
    let step = 0;
    let end = holds[0];

    while (into >= end) {
        step++;
        end += holds[step];
    }

    return {step, next: t - into + end};
}

/* The cycles of a page on one clock: add(cycle, show) has show(step) told each step its
   cycle comes to, the first at once; start() runs them from now, pause() holds the clock,
   as while the page is hidden, and resume() goes on from where it held, each cycle shown
   where it is with no step caught up on. `now`, `setTimer` and `clearTimer` are the
   clock's, performance.now and setTimeout in a page. */
export function createCycles({now, setTimer, clearTimer}) {
    const cycles = [];                  /* {cycle, show, step} */
    let elapsed = 0;                    /* ms run before the clock last went on */
    let since = null;                   /* when it last went on; null while held */
    let timer = 0;

    const at = () => elapsed + (since === null ? 0 : now() - since);

    function run() {
        const t = at();
        let next = Infinity;

        timer = 0;

        for (const c of cycles) {
            const {step, next: due} = cycleAt(c.cycle, t);

            if (step !== c.step) {
                c.step = step;
                c.show(step);
            }

            next = Math.min(next, due);
        }

        if (since !== null && next !== Infinity)
            timer = setTimer(run, next - t);
    }

    function hold() {
        if (timer)
            clearTimer(timer);
        timer = 0;
    }

    return {
        add(cycle, show) {
            cycles.push({cycle, show, step: 0});
            show(0);
        },

        start() {
            hold();
            elapsed = 0;
            since = now();
            for (const c of cycles)
                c.step = 0;
            run();
        },

        pause() {
            if (since === null)
                return;
            elapsed = at();
            since = null;
            hold();
        },

        resume() {
            if (since !== null)
                return;
            since = now();
            run();
        },

        /* Every cycle at its first step, the clock held there. */
        reset() {
            hold();
            elapsed = 0;
            since = null;
            for (const c of cycles) {
                if (c.step !== 0)
                    c.show(0);
                c.step = 0;
            }
        },

        get isRunning() {
            return since !== null;
        },
    };
}
