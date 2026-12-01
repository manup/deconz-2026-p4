/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Plan page's drawing (docs/internal/graphics-plan.md): a plan's file painted on a
   canvas, each instance moving with the inputs it is given.

   A frame is asked of requestAnimationFrame while something moves, an input easing, a
   once state playing, a loop turning, and none while nothing does. With reduced motion
   asked for, nothing eases and nothing turns: a change is painted as it lands. A press,
   a release, a click, the pointer entering or leaving what an instance painted is given
   to the instance's symbol as its HITS say; the events it sends are handed to onEvent
   with the instance's chain, and whether a gesture sent them. The colours are the page's
   own tokens, read as each frame is painted, so a change of theme is painted at once.
   What the canvas shows a screen reader does not see is said beside it, in a list that
   comes into sight when a key's focus is in it. */

import {h, keyed, setText} from '../dom.js';
import {ENUMS} from '../grph.js';
import {createRunner, pose} from '../grph-pose.js';
import {THEME_LIGHT, boundsOf, fit, hitTest, paint} from '../grph-paint.js';

const EASE_MS = 450;
const PAD = 16;                         /* px around the plan */
const TOKENS = ['--ink', '--ink', '--muted', '--hair-strong', '--page', '--amber', '--ok', '--ochre', '--err', '--well'];

export function create(root, {onEvent, reducedMotion}) {
    const canvas = h('canvas', {class: 'plan-canvas', role: 'img', 'aria-label': 'Floor plan'});
    const frameBox = h('div', {class: 'plan-frame'}, canvas);
    const says = h('ul', {class: 'plan-says', 'aria-label': 'On the plan'});
    const note = h('p', {class: 'plan-note', role: 'status'});
    root.append(note, frameBox, says);

    const ctx = canvas.getContext('2d');
    const runners = new Map();          /* an instance's chain, '17/4' → its runner */
    const pending = new Map();          /* inputs given before the instance was first drawn */
    let doc = null;
    let resolve = null;
    let ops = [];
    let box = null;
    let view = null;
    let raf = 0;
    let shown = true;
    let hovered = null;
    let pressed = null;

    const still = () => Boolean(reducedMotion && reducedMotion.matches);

    function theme() {
        const style = getComputedStyle(root);
        return {colours: TOKENS.map((t, i) => style.getPropertyValue(t).trim() || THEME_LIGHT.colours[i]),
                ramps: THEME_LIGHT.ramps, font: style.getPropertyValue('--sans').trim() || THEME_LIGHT.font};
    }

    function apply(runner, chain, inputs, now) {
        for (const [name, value] of Object.entries(inputs)) {
            const input = runner.inputByName(name);
            if (!input || JSON.stringify(runner.inputs.get(input.id)) === JSON.stringify(value))
                continue;
            for (const event of runner.setInput(name, value, now))
                onEvent(chain, event, false);
        }
    }

    function runnerFor(chain, instance, d, symbol) {
        const key = chain.join('/');

        if (!runners.has(key)) {
            const now = performance.now();
            const runner = createRunner(d, symbol, now, still() ? 0 : EASE_MS);
            runners.set(key, runner);
            if (pending.has(key))
                apply(runner, chain, pending.get(key), now);
            pending.delete(key);
        }

        return runners.get(key);
    }

    /* The canvas as wide as its frame, as tall as the plan's shape asks, in device pixels. */
    function size() {
        if (!box)
            return;

        const ratio = window.devicePixelRatio || 1;
        const w = Math.max(2 * PAD + 1, frameBox.clientWidth);
        const scale = (w - 2 * PAD) / Math.max(1, box[2] - box[0]);
        const h0 = Math.round((box[3] - box[1]) * scale + 2 * PAD);
        canvas.style.height = h0 + 'px';
        canvas.width = Math.round(w * ratio);
        canvas.height = Math.round(h0 * ratio);
        view = fit(box, canvas.width, canvas.height, PAD * ratio);
    }

    function frame(now) {
        raf = 0;

        if (!doc || !shown)
            return;

        for (const [key, runner] of runners) {
            for (const event of runner.tick(now))
                onEvent(key.split('/').map(Number), event, false);
        }

        ops = pose(doc, {drawing: true}, null, now, {resolve, runnerFor});

        if (!box) {
            box = boundsOf(ops);
            if (!box)
                return;
            size();
        }

        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        paint(ctx, ops, view, theme());

        if (!still() && [...runners.values()].some((r) => r.isMoving()))
            request();
    }

    function request() {
        if (!raf && doc && shown)
            raf = requestAnimationFrame(frame);
    }

    /* What a gesture at the pointer reaches: the instance whose painting it is on, and the
       HITS of its symbol on that path or a group around it. */
    function targetAt(event) {
        if (!view)
            return null;

        const ratio = window.devicePixelRatio || 1;
        const hit = hitTest(ctx, ops, view, event.offsetX * ratio, event.offsetY * ratio, theme());

        if (!hit || hit.instance.length === 0)
            return null;

        const key = hit.instance.join('/');
        const runner = runners.get(key);
        const on = [hit.id, ...hit.groups];
        const hits = runner ? runner.doc.hits.filter((x) => on.includes(x.object)) : [];
        return hits.length > 0 ? {key, chain: hit.instance, runner, hits} : null;
    }

    function gesture(target, name) {
        if (!target)
            return;

        const now = performance.now();

        for (const x of target.hits.filter((g) => ENUMS.gesture[g.gesture] === name)) {
            const input = target.runner.symbol.inputs.find((i) => i.id === x.input);
            for (const event of input ? target.runner.setInput(input.name, 1, now) : [])
                onEvent(target.chain, event, true);
        }

        request();
    }

    canvas.addEventListener('pointermove', (event) => {
        const target = targetAt(event);

        if ((target && target.key) !== (hovered && hovered.key)) {
            gesture(hovered, 'leave');
            gesture(target, 'enter');
            hovered = target;
        }

        canvas.style.cursor = target && target.hits.some((x) => ['click', 'press'].includes(ENUMS.gesture[x.gesture])) ?
            'pointer' : '';
    });

    canvas.addEventListener('pointerleave', () => {
        gesture(hovered, 'leave');
        hovered = null;
        canvas.style.cursor = '';
    });

    canvas.addEventListener('pointerdown', (event) => {
        pressed = targetAt(event);
        gesture(pressed, 'press');
    });

    canvas.addEventListener('pointerup', (event) => {
        const target = targetAt(event);
        gesture(pressed, 'release');

        if (pressed && target && pressed.key === target.key)
            gesture(target, 'click');

        pressed = null;
    });

    if (typeof ResizeObserver === 'function')
        new ResizeObserver(() => {
            size();
            request();
        }).observe(frameBox);

    if (reducedMotion && reducedMotion.addEventListener)
        reducedMotion.addEventListener('change', () => request());

    return {
        /* A plan's document, and how another file it names is found. */
        load(planDoc, resolveFile) {
            doc = planDoc;
            resolve = resolveFile;
            runners.clear();
            box = null;
            request();
        },

        /* An instance's inputs by name: those that changed are given to it. */
        setInputs(key, inputs) {
            const runner = runners.get(key);

            if (runner)
                apply(runner, key.split('/').map(Number), inputs, performance.now());
            else
                pending.set(key, {...(pending.get(key) || {}), ...inputs});

            request();
        },

        /* The rows said beside the canvas: {key, text, action, onAction}. */
        describe(rows) {
            keyed(says, rows, (row) => {
                const text = h('span');
                const button = h('button', {type: 'button', class: 'button'});
                button.addEventListener('click', () => button.onAction && button.onAction());
                return h('li', {}, text, ' ', button);
            }, (li, row) => {
                const [text, button] = [li.firstChild, li.lastChild];
                setText(text, row.text);
                button.hidden = !row.action;
                setText(button, row.action || '');
                button.onAction = row.onAction;
            });
        },

        say(text) {
            setText(note, text);
            note.hidden = !text;
        },

        show() {
            shown = true;
            size();
            request();
        },

        hide() {
            shown = false;
            cancelAnimationFrame(raf);
            raf = 0;
        },
    };
}
