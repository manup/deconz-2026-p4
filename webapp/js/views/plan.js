/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Plan page's drawing: a plan's file painted on a canvas, each instance moving with
   the inputs it is given.

   The plan is fitted to the window, its width and the height left below the canvas's top,
   on the page's own ground; a frame narrower than MIN_WIDTH, a phone's, holds it at that
   width, as wide as it is tall, and scrolls across, as a figure does rather than shrink
   its text. A device's mark, an instance of a `mark/` file, is drawn at a
   fixed size on the screen however the plan is fitted, as the map's nodes are, its name
   and its state under it at fixed sizes; a room's name, its tag, a caps label in its
   corner. A line of no width is a pixel wide.

   A frame is asked of requestAnimationFrame while an input eases or a once state plays;
   while only a loop turns, LOOP_MS after the last; none while nothing moves, the page is
   hidden or the canvas is out of sight. An instance opens at its inputs as they are,
   nothing eased. With reduced motion asked for, nothing eases or turns, and a once state
   is painted at its end. A press, a release, a click, the pointer entering or leaving
   what an instance painted is given to the instance's symbol as its HITS say; the events
   it sends are handed to onEvent with the instance's chain, and whether a gesture sent
   them. The colours are the page's own tokens, read again when the theme changes. What
   the canvas shows a screen reader does not see is said beside it, in a list that comes
   into sight when a key's focus is in it. */

import {h, keyed, setText} from '../dom.js';
import {ENUMS} from '../grph.js';
import {createRunner, pose} from '../grph-pose.js';
import {THEME_LIGHT, boundsOf, fit, hitTest, paint} from '../grph-paint.js';

const EASE_MS = 450;
const LOOP_MS = 33;                     /* a loop alone turns at 30 frames a second */
const PAD = 24;                         /* px around the plan */
const BELOW = 24;                       /* px left under the canvas in the window */
const MIN_HEIGHT = 260;                 /* px: no smaller on a short window */
const MIN_WIDTH = 640;                  /* px: narrower, its marks and their labels would crowd */
const MARK_PX = 11;                     /* a mark's radius on the screen */
const MARK_UNITS = 100;                 /* its radius in its file, 10 mm */
const LABEL_GAP = 2;                    /* its name below it, in its radii: past its rays at their reach */
const NAMES = {'mark/gateway': 'Coordinator'};  /* a mark no device's state labels */

/* The token each colour number takes: 0, the default, and 1 are both the ink. */
const TOKENS = ['--ink', '--ink', '--muted', '--hair-strong', '--page', '--amber', '--ok', '--ochre', '--err', '--well'];

const asGiven = (value) => (typeof value === 'boolean' ? Number(value) : value);

export function create(root, {onEvent, reducedMotion}) {
    const canvas = h('canvas', {class: 'plan-canvas', role: 'img', 'aria-label': 'Floor plan'});
    const frameBox = h('div', {class: 'plan-frame'}, canvas);
    const says = h('ul', {class: 'plan-says', 'aria-label': 'On the plan'});
    const note = h('p', {class: 'plan-note', role: 'status', hidden: true});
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
    let loopTimer = 0;
    let shown = true;
    let inSight = true;
    let width = 0;
    let hovered = null;
    let pressed = null;
    let theme = null;
    let marks = new Map();              /* each mark's chain, '17/4', → its file, as the last pose met them */
    let labels = new Map();             /* a mark's chain → {name, state, attention} */
    let ratio = window.devicePixelRatio || 1;   /* the backing store's, as size() made it */

    const still = () => Boolean(reducedMotion && reducedMotion.matches);

    function readTheme() {
        const style = getComputedStyle(root);
        const token = (name, fallback) => style.getPropertyValue(name).trim() || fallback;
        theme = {colours: TOKENS.map((t, i) => token(t, THEME_LIGHT.colours[i])),
                 ramps: THEME_LIGHT.ramps, font: token('--sans', THEME_LIGHT.font), hairline: ratio,
                 mono: token('--mono', 'monospace'), faint: token('--faint', THEME_LIGHT.colours[2])};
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

    function runnerFor(chain, instance, d, symbol) {
        const key = chain.join('/');

        if (!runners.has(key)) {
            const now = performance.now();
            const runner = createRunner(d, symbol, now, 0);
            runners.set(key, runner);
            if (pending.has(key))
                apply(runner, chain, pending.get(key), now);
            pending.delete(key);
            runner.easing(still() ? 0 : EASE_MS);
        }

        return runners.get(key);
    }

    /* The canvas as wide as its frame, MIN_WIDTH at least, as tall as the plan's shape asks
       within the window's height below it, in device pixels at the window's ratio now. */
    function size() {
        if (!box)
            return;

        ratio = window.devicePixelRatio || 1;
        if (theme)
            theme.hairline = ratio;

        const r = ratio;
        const isNarrow = frameBox.clientWidth < MIN_WIDTH;
        const w = Math.max(MIN_WIDTH, frameBox.clientWidth);
        const top = frameBox.getBoundingClientRect().top + window.scrollY;
        const room = Math.max(MIN_HEIGHT, window.innerHeight - top - BELOW);
        const bw = Math.max(1, box[2] - box[0]);
        const bh = Math.max(1, box[3] - box[1]);
        const across = (w - 2 * PAD) / bw;
        const scale = isNarrow ? across : Math.min(across, (room - 2 * PAD) / bh);
        const h0 = Math.round(bh * scale + 2 * PAD);
        width = frameBox.clientWidth;
        canvas.style.width = w + 'px';
        canvas.style.height = h0 + 'px';
        canvas.width = Math.round(w * r);
        canvas.height = Math.round(h0 * r);
        view = fit(box, canvas.width, canvas.height, PAD * r);
    }

    /* A mark, at any depth, at its file's point and at the scale that keeps it MARK_PX on the
       screen however the frames around it scale; any other instance as its file says. Each
       mark met is noted. */
    function place(chain, item) {
        if (!item.file.startsWith('mark/'))
            return null;

        marks.set(chain.join('/'), item.file);
        return view ? {scale: MARK_PX * ratio / (view[0] * MARK_UNITS)} : null;
    }

    /* The chain of the mark an op was drawn through, or null. */
    function markOf(op) {
        for (let n = op.instance.length; n > 0; n--) {
            const key = op.instance.slice(0, n).join('/');
            if (marks.has(key))
                return key;
        }
        return null;
    }

    /* The plan's bounds, its marks left out: they keep their size, so the plan alone is fitted. */
    function planBounds(drawn) {
        return boundsOf(drawn.filter((op) => !markOf(op)));
    }

    /* Where each mark is in the plan's frame: the origin of what it painted. */
    function markPlaces(drawn) {
        const at = new Map();
        for (const op of drawn) {
            const key = markOf(op);
            if (key && !at.has(key) && op.instance.join('/') === key)
                at.set(key, [op.matrix[4], op.matrix[5]]);
        }
        return at;
    }

    function onScreen(p) {
        return [view[0] * p[0] + view[2] * p[1] + view[4], view[1] * p[0] + view[3] * p[1] + view[5]];
    }

    /* Text knocked out of what is under it by the page's colour, so it reads over a wall. */
    function knockout(text, x, y) {
        ctx.lineWidth = 3 * ratio;
        ctx.lineJoin = 'round';
        ctx.strokeStyle = theme.colours[4];
        ctx.strokeText(text, x, y);
        ctx.fillText(text, x, y);
    }

    /* Each mark's name and state under it, a state that asks to be looked at in ochre and
       bold, as the map's; each room's name in its corner. */
    function drawLabels(drawn) {
        const r = ratio;

        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.textAlign = 'center';
        ctx.textBaseline = 'top';

        for (const [key, at] of markPlaces(drawn)) {
            const file = marks.get(key);
            const label = labels.get(key) || (NAMES[file] && {name: NAMES[file], state: '', attention: false});
            if (!label)
                continue;

            const [x, y] = onScreen(at);
            const y0 = y + LABEL_GAP * MARK_PX * r;
            ctx.font = `600 ${12 * r}px ${theme.font}`;
            ctx.fillStyle = theme.colours[1];
            knockout(label.name, x, y0);
            if (label.state) {
                ctx.font = `${label.attention ? 700 : 500} ${11 * r}px ${theme.font}`;
                ctx.fillStyle = label.attention ? theme.colours[7] : theme.colours[2];
                knockout(label.state, x, y0 + 15 * r);
            }
        }

        ctx.textAlign = 'left';
        ctx.font = `600 ${12 * r}px ${theme.mono}`;
        ctx.fillStyle = theme.faint;
        if ('letterSpacing' in ctx)
            ctx.letterSpacing = `${0.08 * 12 * r}px`;

        for (const tag of doc.tags.filter((t) => t.key === 'room')) {
            const room = boundsOf(drawn.filter((op) => op.kind === 'path' && op.id === tag.object && op.instance.length === 0));
            if (!room)
                continue;
            const [x, y] = onScreen([room[0], room[1]]);
            ctx.fillText(tag.value.toUpperCase(), x + 14 * r, y + 14 * r);
        }

        if ('letterSpacing' in ctx)
            ctx.letterSpacing = '0px';
    }

    function frame(now) {
        raf = 0;

        if (!doc || !shown)
            return;

        for (const [key, runner] of runners) {
            const chain = key.split('/').map(Number);
            const sent = runner.tick(now);
            if (still())
                sent.push(...runner.settle(now));
            for (const event of sent)
                onEvent(chain, event, false);
        }

        if (!box) {
            box = planBounds(pose(doc, {drawing: true}, null, now, {resolve, runnerFor}));
            if (!box)
                return;
            size();
        }

        ops = pose(doc, {drawing: true}, null, now, {resolve, runnerFor, place});
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        paint(ctx, ops, view, theme);
        drawLabels(ops);

        /* the marks again over the labels, so a label's knockout never cuts into one */
        paint(ctx, ops.filter((op) => markOf(op)), view, theme);

        if (still())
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
        if (!raf && doc && shown && inSight)
            raf = requestAnimationFrame(frame);
    }

    /* What a gesture at the pointer reaches: the instance whose painting it is on, and the
       HITS of its symbol on that path or a group around it. */
    function targetAt(event) {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        const hit = hitTest(ctx, ops, view, event.offsetX * k, event.offsetY * k, theme);

        if (!hit || hit.instance.length === 0)
            return null;

        const key = hit.instance.join('/');
        const runner = runners.get(key);

        if (!runner)
            return null;

        const on = [hit.id, ...hit.groups];
        const mine = new Set(runner.symbol.inputs.map((i) => i.id));
        const hits = runner.doc.hits.filter((x) => on.includes(x.object) && mine.has(x.input));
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
        if (pressed && canvas.setPointerCapture)
            canvas.setPointerCapture(event.pointerId);
        gesture(pressed, 'press');
    });

    canvas.addEventListener('pointerup', (event) => {
        const target = targetAt(event);
        gesture(pressed, 'release');

        if (pressed && target && pressed.key === target.key)
            gesture(target, 'click');

        pressed = null;
    });

    canvas.addEventListener('pointercancel', () => {
        gesture(pressed, 'release');
        pressed = null;
    });

    if (typeof ResizeObserver === 'function')
        new ResizeObserver(() => {
            if (frameBox.clientWidth !== width) {
                size();
                request();
            }
        }).observe(frameBox);

    /* a window made taller or shorter, zoomed or moved to a display of another ratio, fits
       the plan again; a ratio's change is not always told by a resize */
    const refit = () => {
        if (shown) {
            size();
            request();
        }
    };

    window.addEventListener('resize', refit);

    function watchRatio() {
        if (!window.matchMedia)
            return;
        window.matchMedia(`(resolution: ${window.devicePixelRatio || 1}dppx)`).addEventListener('change', () => {
            refit();
            watchRatio();
        }, {once: true});
    }

    watchRatio();

    if (typeof IntersectionObserver === 'function')
        new IntersectionObserver((entries) => {
            inSight = entries.some((e) => e.isIntersecting);
            request();
        }).observe(canvas);

    /* the theme switched by the page, or the system's changed under it */
    const repaint = () => {
        readTheme();
        request();
    };

    new MutationObserver(repaint).observe(document.documentElement, {attributes: true, attributeFilter: ['data-theme']});
    if (window.matchMedia)
        window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', repaint);

    if (reducedMotion && reducedMotion.addEventListener)
        reducedMotion.addEventListener('change', () => {
            for (const runner of runners.values())
                runner.easing(still() ? 0 : EASE_MS);
            request();
        });

    readTheme();

    return {
        /* A plan's document, and how another file it names is found. */
        load(planDoc, resolveFile) {
            doc = planDoc;
            resolve = resolveFile;
            marks = new Map();
            runners.clear();
            pending.clear();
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

        /* Each mark's name and state, by its chain: {name, state}. */
        setLabels(next) {
            labels = next;
            request();
        },

        /* The rows said beside the canvas: {key, text, action, label, onAction}. */
        describe(rows) {
            keyed(says, rows, () => {
                const button = h('button', {type: 'button', class: 'button'});
                button.addEventListener('click', () => button.onAction && button.onAction());
                return h('li', {}, h('span'), ' ', button);
            }, (li, row) => {
                const [text, button] = [li.firstChild, li.lastChild];
                setText(text, row.text);
                button.hidden = !row.action;
                setText(button, row.action || '');
                button.setAttribute('aria-label', row.label || row.action || '');
                button.onAction = row.onAction;
            });
        },

        say(text) {
            setText(note, text);
            note.hidden = !text;
        },

        show() {
            shown = true;
            readTheme();
            size();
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
