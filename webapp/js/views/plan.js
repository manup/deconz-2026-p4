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

   A mark the page names draggable, a device's, is moved by a press held and dragged past
   DRAG_PX: it follows the pointer and is handed to onPlace where it is dropped, in the
   plan's frame, and a drag is no click. The page says where marks are in place of their
   files' points (setPlaces).

   A press on a mark's name, or on a mark that takes no gesture of its own, chooses it,
   onSelect told its chain, and the chosen mark is ringed; a press beside the marks lets it
   go, onSelect told null, as Escape does. The names are shown or hidden (setNames), the
   state moving up to the mark as they go, eased, at once with reduced motion asked for.

   The APS events the page hands on, from one mark to another, are played as the map plays
   them, in the order of their time a moment late (aps.js): a dot from the source's mark to
   the destination's, whose ring flashes as it lands, red when it was not delivered; an
   event of one mark alone, a group's or one whose other end has no mark, flashes that
   mark. With reduced motion asked for, nothing travels: the ring lights.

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
import {Playback} from '../aps.js';

const EASE_MS = 450;
const LOOP_MS = 33;                     /* a loop alone turns at 30 frames a second */
const PAD = 12;                         /* px around the plan */
const BELOW = 8;                        /* px left free under the page's end in the window */
const MIN_HEIGHT = 260;                 /* px: no smaller on a short window */
const MIN_WIDTH = 640;                  /* px: narrower, its marks and their labels would crowd */
const MARK_PX = 11;                     /* a mark's radius on the screen */
const MARK_UNITS = 100;                 /* its radius in its file, 10 mm */
const LABEL_GAP = 2;                    /* its name below it, in its radii: past its rays at their reach */
const NAMES = {'mark/gateway': 'Coordinator'};  /* a mark no device's state labels */
const DRAG_PX = 4;                      /* a press that moves less is a click */
const TRAVEL_MS = 700;                  /* a packet along its way, as on the map */
const RING_MS = 700;                    /* a landing's ring */
const DOT_PX = 3;                       /* a packet, as the map's */
const NAMES_MS = 220;                   /* the names going or coming, the state moving with them */
const NAME_PX = 15;                     /* the state's line below the name's */

/* The token each colour number takes: 0, the default, and 1 are both the ink. */
const TOKENS = ['--ink', '--ink', '--muted', '--hair-strong', '--page', '--amber', '--ok', '--ochre', '--err', '--well'];

const asGiven = (value) => (typeof value === 'boolean' ? Number(value) : value);

/* The page's tokens as a painter's theme, read off el's style, a hairline `hairline` of the
   canvas's pixels wide: the plan's, and the map's ground. */
export function pageTheme(el, hairline) {
    const style = getComputedStyle(el);
    const token = (name, fallback) => style.getPropertyValue(name).trim() || fallback;
    return {colours: TOKENS.map((t, i) => token(t, THEME_LIGHT.colours[i])), ramps: THEME_LIGHT.ramps,
            font: token('--sans', THEME_LIGHT.font), hairline, mono: token('--mono', 'monospace'),
            faint: token('--faint', THEME_LIGHT.colours[2])};
}

export function create(root, {onEvent, onPlace, onSelect, reducedMotion}) {
    const canvas = h('canvas', {class: 'plan-canvas', role: 'img', 'aria-label': 'Floor plan'});
    const frameBox = h('div', {class: 'plan-frame'}, canvas);
    const says = h('ul', {class: 'plan-says', 'aria-label': 'On the plan'});
    const note = h('p', {class: 'plan-note', role: 'status', hidden: true});
    const tools = h('div', {class: 'plan-tools'});
    const panel = h('aside', {class: 'net-panel plan-panel', 'aria-label': 'Plan details'});
    const layout = h('div', {class: 'net-body plan-body'}, h('div', {class: 'plan-figure'}, frameBox),
                     h('div', {class: 'plan-side'}, tools, panel));
    root.append(note, layout, says);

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
    let places = new Map();             /* a mark's chain → its point in place of its file's, as the page says */
    let draggable = new Set();          /* the chains of the marks a drag moves */
    let drag = null;                    /* {key, x, y, at, isMoving}: a press on a draggable mark */
    let selected = null;                /* the chosen mark's chain */
    let labelBoxes = new Map();         /* a mark's chain → its label's box on the canvas, [x0, y0, x1, y1] */
    let namesShown = true;
    let namesAt = -1e9;                 /* when the names last went or came */
    const playback = new Playback();
    let flights = [];                   /* {from, to, startAt, isOk}: packets under way, to null for a flash alone */
    let rings = [];                     /* {key, at, isOk}: landings flashing */
    let playTimer = 0;
    let ratio = window.devicePixelRatio || 1;   /* the backing store's, as size() made it */

    const still = () => Boolean(reducedMotion && reducedMotion.matches);

    function readTheme() {
        theme = pageTheme(root, ratio);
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
        /* the window's height less what is above the frame and what the page has below the
           plan's row; a panel taller than the plan beside it scrolls rather than shrink it */
        const frame = frameBox.getBoundingClientRect();
        const below = Math.max(0, document.body.getBoundingClientRect().bottom - layout.getBoundingClientRect().bottom);
        const room = Math.max(MIN_HEIGHT, window.innerHeight - (frame.top + window.scrollY) - below - BELOW);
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

        const key = chain.join('/');
        marks.set(key, item.file);
        return view ? {at: places.get(key), scale: MARK_PX * ratio / (view[0] * MARK_UNITS)} : null;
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

    /* How far the names are shown, 0 to 1, as they go or come. */
    function namesShare(now) {
        const k = still() ? 1 : Math.min(1, Math.max(0, (now - namesAt) / NAMES_MS));
        const e = k < 0.5 ? 2 * k * k : 1 - 2 * (1 - k) * (1 - k);
        return namesShown ? e : 1 - e;
    }

    /* Each mark's name and state under it, a state that asks to be looked at in ochre and
       bold, as the map's, the state moving up to the mark as the names go; the chosen mark
       ringed; each room's name in its corner. Each label's box kept, for a press to find. */
    function drawLabels(drawn, now) {
        const r = ratio;
        const shown = namesShare(now);

        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.textAlign = 'center';
        ctx.textBaseline = 'top';
        labelBoxes = new Map();

        for (const [key, at] of markPlaces(drawn)) {
            const file = marks.get(key);
            const label = labels.get(key) || (NAMES[file] && {name: NAMES[file], state: '', attention: false});
            const [x, y] = onScreen(at);

            if (key === selected) {
                ctx.beginPath();
                ctx.arc(x, y, MARK_PX * r * 1.45, 0, 2 * Math.PI);
                ctx.lineWidth = 1.5 * r;
                ctx.strokeStyle = theme.colours[1];
                ctx.stroke();
            }

            if (!label)
                continue;

            const y0 = y + LABEL_GAP * MARK_PX * r;
            let width = 0;
            ctx.font = `600 ${12 * r}px ${theme.font}`;
            if (shown > 0) {
                ctx.globalAlpha = shown;
                ctx.fillStyle = theme.colours[1];
                knockout(label.name, x, y0);
                ctx.globalAlpha = 1;
                width = ctx.measureText(label.name).width * shown;
            }
            const yState = y0 + NAME_PX * r * shown;
            if (label.state) {
                ctx.font = `${label.attention ? 700 : 500} ${11 * r}px ${theme.font}`;
                ctx.fillStyle = label.attention ? theme.colours[7] : theme.colours[2];
                knockout(label.state, x, yState);
                width = Math.max(width, ctx.measureText(label.state).width);
            }
            const bottom = label.state ? yState + 14 * r : y0 + 14 * r * shown;
            if (width > 0)
                labelBoxes.set(key, [x - width / 2 - 3 * r, y0 - 3 * r, x + width / 2 + 3 * r, bottom + 3 * r]);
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
        drawLabels(ops, now);

        /* the marks again over the labels, so a label's knockout never cuts into one */
        paint(ctx, ops.filter((op) => markOf(op)), view, theme);
        drawPackets(now);

        const motions = [...runners.values()].map((r) => r.motion());

        if (flights.length > 0 || rings.length > 0 || (!still() && now - namesAt < NAMES_MS))
            request();
        else if (playback.next() !== null)
            wakeForPackets();

        if (still())
            return;

        if (motions.includes('busy'))
            request();
        else if (motions.includes('loop') && !loopTimer)
            loopTimer = setTimeout(() => {
                loopTimer = 0;
                request();
            }, LOOP_MS);
    }

    /* A frame when the next packet is due. */
    function wakeForPackets() {
        const next = playback.next();

        clearTimeout(playTimer);
        if (next !== null)
            playTimer = setTimeout(() => {
                playTimer = 0;
                request();
            }, Math.max(0, next - performance.now()));
    }

    /* The packets due set off, those under way drawn, the landings' rings. */
    function drawPackets(now) {
        for (const event of playback.due(now)) {
            if (event.to === null || still())
                rings.push({key: event.to ?? event.from, at: now, isOk: event.isOk});
            else
                flights.push({from: event.from, to: event.to, startAt: now, isOk: event.isOk});
        }

        const at = markPlaces(ops);
        const r = ratio;
        ctx.setTransform(1, 0, 0, 1, 0, 0);

        flights = flights.filter((f) => {
            const k = (now - f.startAt) / TRAVEL_MS;
            if (k >= 1 || !at.has(f.from) || !at.has(f.to)) {
                if (at.has(f.to))
                    rings.push({key: f.to, at: now, isOk: f.isOk});
                return false;
            }
            const e = k < 0.5 ? 2 * k * k : 1 - 2 * (1 - k) * (1 - k);
            const [x0, y0] = onScreen(at.get(f.from));
            const [x1, y1] = onScreen(at.get(f.to));
            ctx.beginPath();
            ctx.arc(x0 + (x1 - x0) * e, y0 + (y1 - y0) * e, DOT_PX * r, 0, 2 * Math.PI);
            ctx.fillStyle = f.isOk ? theme.colours[5] : theme.colours[4];
            ctx.fill();
            ctx.lineWidth = (f.isOk ? 0.8 : 1.4) * r;
            ctx.strokeStyle = f.isOk ? theme.colours[0] : theme.colours[8];
            ctx.stroke();
            return true;
        });

        rings = rings.filter((ring) => {
            const k = (now - ring.at) / RING_MS;
            if (k >= 1 || !at.has(ring.key))
                return false;
            const [x, y] = onScreen(at.get(ring.key));
            ctx.beginPath();
            ctx.arc(x, y, MARK_PX * r * (still() ? 1.4 : 1.1 + 0.8 * k), 0, 2 * Math.PI);
            ctx.globalAlpha = 1 - k;
            ctx.lineWidth = 1.5 * r;
            ctx.strokeStyle = ring.isOk ? theme.colours[7] : theme.colours[8];
            ctx.stroke();
            ctx.globalAlpha = 1;
            return true;
        });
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

        canvas.style.cursor = labelAt(event) || (target && target.hits.some((x) => ['click', 'press'].includes(ENUMS.gesture[x.gesture]))) ?
            'pointer' : markAt(event) ? 'grab' : '';
    });

    canvas.addEventListener('pointerleave', () => {
        gesture(hovered, 'leave');
        hovered = null;
        canvas.style.cursor = '';
    });

    /* The canvas's point of a pointer event in the plan's frame. */
    function planPoint(event) {
        const k = canvas.width / canvas.clientWidth;
        return [(event.offsetX * k - view[4]) / view[0], (event.offsetY * k - view[5]) / view[3]];
    }

    /* The mark whose label is under the pointer, by its chain; null for none. */
    function labelAt(event) {
        const k = canvas.width / canvas.clientWidth;
        const x = event.offsetX * k;
        const y = event.offsetY * k;

        for (const [key, b] of labelBoxes) {
            if (x >= b[0] && x <= b[2] && y >= b[1] && y <= b[3])
                return key;
        }

        return null;
    }

    /* The mark under the pointer, any, by its chain; null for none. */
    function anyMarkAt(event) {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        const hit = hitTest(ctx, ops, view, event.offsetX * k, event.offsetY * k, theme);
        return hit ? markOf(hit) : null;
    }

    function choose(key) {
        if (key === selected)
            return;
        selected = key;
        request();
        if (onSelect)
            onSelect(key);
    }

    /* The draggable mark under the pointer, by its chain; null for none. */
    function markAt(event) {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        const hit = hitTest(ctx, ops, view, event.offsetX * k, event.offsetY * k, theme);
        const key = hit && markOf(hit);
        return key && draggable.has(key) ? key : null;
    }

    canvas.addEventListener('pointerdown', (event) => {
        const key = markAt(event);
        drag = key ? {key, x: event.offsetX, y: event.offsetY, isMoving: false, before: places.get(key)} : null;
        pressed = targetAt(event);
        if ((pressed || drag) && canvas.setPointerCapture)
            canvas.setPointerCapture(event.pointerId);
        gesture(pressed, 'press');
    });

    canvas.addEventListener('pointermove', (event) => {
        if (!drag)
            return;

        if (!drag.isMoving && Math.hypot(event.offsetX - drag.x, event.offsetY - drag.y) < DRAG_PX)
            return;

        drag.isMoving = true;
        drag.at = planPoint(event);
        places.set(drag.key, drag.at);
        canvas.style.cursor = 'grabbing';
        request();
    });

    canvas.addEventListener('pointerup', (event) => {
        const target = targetAt(event);
        const moved = drag && drag.isMoving ? drag : null;
        gesture(pressed, 'release');

        const named = moved ? null : labelAt(event);

        if (moved)
            onPlace && onPlace(moved.key, places.get(moved.key));
        else if (named)
            choose(named);
        else if (pressed && target && pressed.key === target.key)
            gesture(target, 'click');
        else
            choose(anyMarkAt(event));

        pressed = null;
        drag = null;
        canvas.style.cursor = '';
    });

    /* a drag the browser took back: the mark where it was */
    canvas.addEventListener('pointercancel', () => {
        gesture(pressed, 'release');
        if (drag && drag.isMoving) {
            if (drag.before)
                places.set(drag.key, drag.before);
            else
                places.delete(drag.key);
            request();
        }
        pressed = null;
        drag = null;
        canvas.style.cursor = '';
    });

    /* a touch on a mark that moves drags it, not the page */
    canvas.addEventListener('touchstart', (event) => {
        const touch = event.touches[0];
        const box = canvas.getBoundingClientRect();
        if (touch && markAt({offsetX: touch.clientX - box.left, offsetY: touch.clientY - box.top}))
            event.preventDefault();
    }, {passive: false});

    if (typeof ResizeObserver === 'function')
        new ResizeObserver(() => {
            if (frameBox.clientWidth !== width) {
                size();
                request();
            }
        }).observe(frameBox);

    /* Escape lets the chosen go wherever the focus is, a press on the canvas leaving it on the page */
    document.addEventListener('keydown', (event) => {
        if (event.key === 'Escape' && shown && selected !== null && !event.defaultPrevented)
            choose(null);
    });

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

        /* Where marks are in place of their files' points, by chain: [x, y] in the plan's
           frame; a mark being dragged keeps where the pointer is. */
        setPlaces(next) {
            places = new Map(next);
            if (drag && drag.isMoving)
                places.set(drag.key, drag.at);
            request();
        },

        /* The chains of the marks a drag moves. */
        setDraggable(next) {
            draggable = new Set(next);
        },

        /* An APS event between marks, by their chains: {at, from, to, isOk}, to null for one
           of the source's mark alone; played in the order of at, a moment late. */
        play(event) {
            /* out of sight nothing is drawn: none is kept to play all at once later */
            if (!inSight || !shown)
                return;
            playback.add(event, performance.now());
            wakeForPackets();
        },

        /* The gateway's clock may have started anew: the events waiting dropped. */
        replay() {
            playback.reset();
        },

        /* The names shown or hidden, eased. */
        setNames(isShown) {
            if (isShown === namesShown)
                return;
            const now = performance.now();
            /* turned back midway: from where it is, the ease undone to the time it stands for */
            const s = isShown ? namesShare(now) : 1 - namesShare(now);
            const k = s < 0.5 ? Math.sqrt(s / 2) : 1 - Math.sqrt((1 - s) / 2);
            namesShown = isShown;
            namesAt = now - k * NAMES_MS;
            request();
        },

        /* The mark chosen by the page, by chain, or none. */
        select(key) {
            selected = key;
            request();
        },

        /* The focus to the list said beside the canvas, its first row, once a panel closed. */
        focusList() {
            const first = says.querySelector('button');
            if (first)
                first.focus();
        },

        /* Where the page puts the chosen device's panel, and its tools above it. */
        panel,
        tools,

        /* Each mark's name and state, by its chain: {name, state}. */
        setLabels(next) {
            labels = next;
            request();
        },

        /* The rows said beside the canvas: {key, text, action, label, onAction, onChoose}, each
           row's text a button that chooses its mark, so the panel is a key's reach too. */
        describe(rows) {
            keyed(says, rows, () => {
                const text = h('button', {type: 'button', class: 'net-link'});
                const button = h('button', {type: 'button', class: 'button'});
                text.addEventListener('click', () => text.onChoose && text.onChoose());
                button.addEventListener('click', () => button.onAction && button.onAction());
                return h('li', {}, text, ' ', button);
            }, (li, row) => {
                const [text, button] = [li.firstChild, li.lastChild];
                setText(text, row.text);
                text.onChoose = row.onChoose;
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
            clearTimeout(playTimer);
            raf = 0;
            loopTimer = 0;
            playTimer = 0;
            playback.reset();
            flights = [];
            rings = [];
        },
    };
}
