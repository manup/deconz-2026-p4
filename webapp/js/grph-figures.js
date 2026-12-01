/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A page's figures played: each still of a figure the page's settings name is put in
   place by a canvas that plays its graphic with grph-play.js, as the Plan page plays a
   plan, and a control for each input the settings list under it.

   The settings are the JSON of the page's element #grph-figures, by the still's name, its
   file's name without .png: {file, symbol, size: [w, h], inputs, instances, controls,
   actions}. `file` names a graphic as the library does, `opening/door`; the page links
   each file it plays, and each a file names, by a <link> or an <a> whose path ends in
   <kind>/<name>.grph. A symbol is played on its own, given `inputs`; a drawing's
   instances are given theirs by `instances`, by chain. A control is {input, label,
   instance, divisor, unit, values}: a bool a check box, a number a slider, a trigger a
   button, a colour a choice of a few of each colour mode, and a number with `values` a
   button for each, given again on each press; a value may be a preset, {label, inputs}, a
   button that gives each of its inputs, as two items of one device that move together. The
   last few events the graphic sent are
   said under it. With `actions`, toggle, on and off sent by a gesture switch the instance
   that sent them, as the web app switches the light it follows.

   The canvas's text is the still's, then each control's value, so a screen reader hears
   what the picture shows now. Where a file cannot be fetched, a page opened from the
   disk, the still stays. */

import {h} from './dom.js';
import {ENUMS, FLAGS, read} from './grph.js';
import {createRunner, pose, symbolAt} from './grph-pose.js';
import {boundsOf, fit, paint} from './grph-paint.js';
import {createPlayer} from './grph-play.js';

const PAD = 16;                         /* px around a figure's graphic */

const SENT = 4;                         /* the events said under a figure, the latest last */

/* A colour of each mode a light gives: ct in mired, xy, hue and saturation. */
export const COLOURS = [['Warm white, ct 454', {ct: 454}], ['White, ct 300', {ct: 300}], ['Cool white, ct 175', {ct: 175}],
                        ['Red, xy 0.675 0.322', {xy: [0.675, 0.322]}], ['Green, xy 0.17 0.7', {xy: [0.17, 0.7]}],
                        ['Blue, xy 0.167 0.04', {xy: [0.167, 0.04]}], ['Orange, hue 5000 sat 254', {hs: [5000, 254]}],
                        ['Violet, hue 49000 sat 200', {hs: [49000, 200]}], ['Pale cyan, hue 32000 sat 90', {hs: [32000, 90]}]];

/* The events said under a figure once `event` is sent: the last few, the latest last. */
export function lastEvents(events, event) {
    return [...events, `${event.name} ${event.value}`].slice(-SENT);
}

/* A button of a control's `values`: its text and the inputs it gives, a number to the
   control's input, a preset {label, inputs} each of its own. */
export function preset(control, value) {
    return value && typeof value === 'object' ? {text: value.label, inputs: value.inputs} :
        {text: String(value), inputs: {[control.input]: value}};
}

/* Each graphic the page links, by its name: <kind>/<name> → its URL. */
function linkedFiles() {
    const out = new Map();

    for (const el of document.querySelectorAll('link[href$=".grph"], a[href$=".grph"]')) {
        const url = new URL(el.getAttribute('href'), document.baseURI);
        const m = url.pathname.match(/([a-z0-9-]+\/[a-z0-9-]+)\.grph$/);

        if (m && url.origin === location.origin && !out.has(m[1]))
            out.set(m[1], url.href);
    }

    return out;
}

/* A file and every file its instances name, read: name → document. */
async function load(name, urls, docs = new Map()) {
    if (docs.has(name) || !urls.has(name))
        return docs;

    const response = await fetch(urls.get(name));

    if (!response.ok)
        throw new Error(`${name}: ${response.status}`);

    const doc = read(new Uint8Array(await response.arrayBuffer()));
    docs.set(name, doc);

    for (const inst of doc.instances) {
        if (inst.file)
            await load(inst.file, urls, docs);
    }

    return docs;
}

/* Whether a file draws itself, anything outside its symbols, or is a library of symbols. */
function drawsItself(doc) {
    return doc.paths.some((p) => !p.group) || doc.texts.some((t) => !t.group) || doc.instances.some((i) => !i.group) ||
        doc.groups.some((g) => !g.parent && !(g.flags & FLAGS.GROUP_SYMBOL));
}

/* A control's value as it is said: a number divided and with its unit, a bool yes or no. */
function spoken(c, kind, value) {
    if (kind === 'bool')
        return value ? 'on' : 'off';

    if (kind === 'colour')
        return (COLOURS.find(([, v]) => JSON.stringify(v) === JSON.stringify(value)) || ['as given'])[0];

    const n = value / (c.divisor || 1);
    return n.toFixed(c.divisor > 1 ? 1 : 0) + (c.unit ? ' ' + c.unit : '');
}

/* The still `img` put in place by its graphic played, of the documents `docs`. */
function play(img, settings, docs) {
    const doc = docs.get(settings.file);
    const symbol = settings.symbol ? doc.symbols.find((s) => s.name === settings.symbol) :
        drawsItself(doc) ? null : doc.symbols[0];
    const root = symbol ? {symbol} : {drawing: true};
    const resolve = (name) => docs.get(name);
    const given = new Map(symbol ? [['', settings.inputs || {}]] : Object.entries(settings.instances || {}));

    const canvas = h('canvas', {role: 'img', 'aria-label': img.alt});
    const controls = h('div', {class: 'grph-controls'});
    const sent = h('p', {class: 'grph-sent', role: 'status'});
    const figure = h('div', {class: 'grph-figure'}, canvas, controls, sent);
    const ctx = canvas.getContext('2d');
    const reducedMotion = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null;
    const values = new Map();           /* a control's key, chain and input, → its value as last given */
    const shown = new Map();            /* the same key → how its control shows a value */
    const said = [];                    /* each control's label and how its value is said */
    let log = [];                       /* the events sent, as said */
    let ratio = window.devicePixelRatio || 1;
    let view = null;
    let ops = [];

    /* The box of the graphic at its inputs as given, all at their least and all at their
       most, so nothing it can show leaves the canvas. */
    function measure() {
        let out = null;

        for (const at of ['given', 'min', 'max']) {
            const prepared = (key, d, s) => {
                const runner = createRunner(d, s, 0);

                for (const input of s.inputs) {
                    const kind = ENUMS.inputKind[input.kind];
                    if (at !== 'given' && (kind === 'bool' || kind === 'number'))
                        runner.setInput(input.name, input[at], 0);
                }

                for (const [name, value] of Object.entries(at === 'given' ? given.get(key) || {} : {}))
                    runner.setInput(name, value, 0);

                return runner;
            };
            const b = boundsOf(pose(doc, root, symbol ? prepared('', doc, symbol) : null, 0,
                                    {resolve, runnerFor: (chain, inst, d, s) => prepared(chain.join('/'), d, s)}));

            if (b)
                out = out ? [Math.min(out[0], b[0]), Math.min(out[1], b[1]), Math.max(out[2], b[2]), Math.max(out[3], b[3])] : b;
        }

        return out;
    }

    const bounds = measure();

    /* The canvas as wide as the figure, the settings' width at most, of their shape, in
       device pixels at the window's ratio now. */
    function size() {
        ratio = window.devicePixelRatio || 1;
        const [w0, h0] = settings.size;
        const w = Math.min(w0, figure.clientWidth || w0);
        const hgt = Math.round((w * h0) / w0);
        canvas.style.width = w + 'px';
        canvas.style.height = hgt + 'px';
        canvas.width = Math.round(w * ratio);
        canvas.height = Math.round(hgt * ratio);
        view = bounds ? fit(bounds, canvas.width, canvas.height, PAD * ratio) : null;
        player.readTheme();
    }

    /* The graphic posed and painted; false while it has no box. */
    function draw(now) {
        if (!view)
            return false;

        ops = pose(doc, root, symbol ? player.runnerFor([], null, doc, symbol) : null, now, {resolve, runnerFor: player.runnerFor});
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        paint(ctx, ops, view, player.theme);
        return true;
    }

    function describe() {
        canvas.setAttribute('aria-label', [img.alt, ...said.map((say) => say())].join('. '));
    }

    /* An input given by a control or an action: kept, shown by its control, played. */
    function set(key, name, value) {
        values.set(key + ':' + name, value);

        if (shown.has(key + ':' + name))
            shown.get(key + ':' + name)(value);

        player.setInputs(key, {[name]: value});
        describe();
    }

    /* An event said under the canvas after the last few; toggle, on and off of a gesture
       applied as an action. */
    function onEvent(chain, event, isGesture) {
        const key = chain.join('/');
        log = lastEvents(log, event);
        sent.textContent = 'Sent ' + log.join(', ');

        if (!settings.actions || !isGesture || !['toggle', 'on', 'off'].includes(event.name))
            return;

        const on = values.get(key + ':state/on');
        set(key, 'state/on', event.name === 'toggle' ? Number(!on) : Number(event.name === 'on'));
    }

    const player = createPlayer({canvas, themeRoot: document.documentElement, hairline: () => ratio, reducedMotion,
                                 draw, onEvent});

    for (const [key, inputs] of given) {
        for (const [name, value] of Object.entries(inputs))
            values.set(key + ':' + name, value);

        player.setInputs(key, inputs);
    }

    for (const c of settings.controls || []) {
        const key = c.instance || '';
        const at = key === '' ? {symbol} : symbolAt(doc, key.split('/').map(Number), resolve);
        const input = at && at.symbol && at.symbol.inputs.find((i) => i.name === c.input);

        if (!input)
            continue;

        const kind = ENUMS.inputKind[input.kind];
        const id = key + ':' + c.input;
        const current = values.has(id) ? values.get(id) : input.initial;
        values.set(id, current);

        if (c.values) {
            const buttons = c.values.map((v) => {
                const {text, inputs} = preset(c, v);
                const button = h('button', {type: 'button', 'aria-label': `${c.label} ${text}`}, text);
                button.addEventListener('click', () => {
                    for (const [name, value] of Object.entries(inputs))
                        player.give(key, name, value);
                });
                return button;
            });
            controls.append(h('span', {}, c.label + ' '), ...buttons);
        } else if (kind === 'trigger') {
            const button = h('button', {type: 'button'}, c.label);
            button.addEventListener('click', () => player.give(key, c.input, 1));
            controls.append(button);
        } else if (kind === 'bool') {
            const check = h('input', {type: 'checkbox'});
            check.checked = Boolean(current);
            check.addEventListener('change', () => set(key, c.input, Number(check.checked)));
            shown.set(id, (v) => {
                check.checked = Boolean(v);
            });
            controls.append(h('label', {}, check, c.label));
        } else if (kind === 'number') {
            const slider = h('input', {type: 'range', min: input.min, max: input.max, step: 1, value: current});
            const out = h('output', {});
            const say = (v) => {
                out.textContent = spoken(c, kind, v);
                slider.setAttribute('aria-valuetext', out.textContent);
            };
            say(current);
            slider.addEventListener('input', () => {
                say(Number(slider.value));
                set(key, c.input, Number(slider.value));
            });
            controls.append(h('label', {}, c.label, slider, out));
        } else if (kind === 'colour') {
            const select = h('select', {});
            COLOURS.forEach(([name], i) => select.append(h('option', {value: i}, name)));
            select.value = String(Math.max(0, COLOURS.findIndex(([, v]) => JSON.stringify(v) === JSON.stringify(current))));
            select.addEventListener('change', () => set(key, c.input, COLOURS[Number(select.value)][1]));
            controls.append(h('label', {}, c.label, select));
        }

        if (kind !== 'trigger' && !c.values)
            said.push(() => `${c.label}: ${spoken(c, kind, values.get(id))}`);
    }

    /* the pointer's gestures, as the Plan page gives them */
    let hovered = null;
    let pressed = null;

    const targetAt = (event) => {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        return player.targetAt(ctx, ops, view, event.offsetX * k, event.offsetY * k);
    };

    canvas.addEventListener('pointermove', (event) => {
        const target = targetAt(event);

        if ((target && target.key) !== (hovered && hovered.key)) {
            player.gesture(hovered, 'leave');
            player.gesture(target, 'enter');
            hovered = target;
        }

        canvas.style.cursor = player.isPressable(target) ? 'pointer' : '';
    });

    canvas.addEventListener('pointerleave', () => {
        player.gesture(hovered, 'leave');
        hovered = null;
    });

    canvas.addEventListener('pointerdown', (event) => {
        pressed = targetAt(event);
        player.gesture(pressed, 'press');
    });

    canvas.addEventListener('pointerup', (event) => {
        const target = targetAt(event);
        player.gesture(pressed, 'release');

        if (pressed && target && pressed.key === target.key)
            player.gesture(target, 'click');

        pressed = null;
    });

    img.replaceWith(figure);
    describe();
    size();
    player.request();

    let width = figure.clientWidth;

    if (typeof ResizeObserver === 'function')
        new ResizeObserver(() => {
            if (figure.clientWidth !== width) {
                width = figure.clientWidth;
                size();
                player.request();
            }
        }).observe(figure);
}

async function main() {
    const element = document.getElementById('grph-figures');

    if (!element)
        return;

    const settings = JSON.parse(element.textContent);
    const urls = linkedFiles();

    for (const img of document.querySelectorAll('figure img')) {
        const name = new URL(img.src).pathname.split('/').pop().replace(/\.png$/, '');
        const figure = settings[name];

        if (!figure)
            continue;

        try {
            play(img, figure, await load(figure.file, urls));
        } catch (error) {
            /* the still stays */
        }
    }
}

/* a page plays its figures; Node, reading the choices, does not */
if (typeof document !== 'undefined')
    main();
