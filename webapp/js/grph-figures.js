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
   button, a colour a choice of a few, and a number with `values` a button for each,
   given again on each press. With `actions`, toggle, on and off sent by a gesture switch
   the instance that sent them, as the web app switches the light it follows.

   Where a file cannot be fetched, a page opened from the disk, the still stays. */

import {ENUMS, FLAGS, read} from './grph.js';
import {createRunner, pose} from './grph-pose.js';
import {boundsOf, fit, paint} from './grph-paint.js';
import {createPlayer} from './grph-play.js';

const PAD = 16;                         /* px around a figure's graphic */

const COLOURS = [['Warm white', {ct: 454}], ['White', {ct: 300}], ['Cool white', {ct: 175}],
                 ['Red', {xy: [0.675, 0.322]}], ['Green', {xy: [0.17, 0.7]}], ['Blue', {xy: [0.167, 0.04]}]];

const STYLE = `
.grph-figure canvas { display: block; max-width: 100%; touch-action: manipulation; }
.grph-controls { display: flex; flex-wrap: wrap; gap: .5rem 1.25rem; align-items: center; margin-top: .75rem;
  font-size: .875rem; color: var(--muted); }
.grph-controls label { display: inline-flex; gap: .45rem; align-items: center; }
.grph-controls input, .grph-controls select { accent-color: var(--ink); }
.grph-controls output { font-family: var(--mono); color: var(--ink); min-width: 6ch; }
.grph-controls button { font: inherit; color: var(--ink); background: none; border: 1px solid var(--hair-strong);
  border-radius: 999px; padding: .15rem .7rem; cursor: pointer; }
.grph-controls button:hover { border-color: var(--ink); }
.grph-sent { font-family: var(--mono); font-size: .8125rem; color: var(--muted); min-height: 1.3em; margin: .35rem 0 0; }
`;

function h(tag, attributes = {}, ...children) {
    const el = document.createElement(tag);
    for (const [name, value] of Object.entries(attributes))
        el.setAttribute(name, value);
    el.append(...children.filter((c) => c !== null));
    return el;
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
    const box = h('div', {class: 'grph-figure'}, canvas, controls, sent);
    const ctx = canvas.getContext('2d');
    const reducedMotion = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null;
    const values = new Map();           /* a control's key, chain and input, → its value as last given */
    const shown = new Map();            /* the same key → how its control shows a value */
    let ratio = window.devicePixelRatio || 1;
    let view = null;
    let ops = [];

    /* The instance's symbol and its document, by its chain from the drawing. */
    function symbolAt(key) {
        if (key === '')
            return {d: doc, s: symbol};
        let d = doc;
        let s = null;
        for (const id of key.split('/').map(Number)) {
            const inst = d.instances.find((i) => i.id === id);
            if (!inst)
                return null;
            d = inst.file ? docs.get(inst.file) : d;
            s = inst.file ? d && d.symbols.find((x) => x.name === inst.symbolName) : d.symbols.find((x) => x.id === inst.symbol);
            if (!d || !s)
                return null;
        }
        return {d, s};
    }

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

    function size() {
        ratio = window.devicePixelRatio || 1;
        const [w0, h0] = settings.size;
        const w = Math.min(w0, box.clientWidth || w0);
        const hgt = Math.round((w * h0) / w0);
        canvas.style.width = w + 'px';
        canvas.style.height = hgt + 'px';
        canvas.width = Math.round(w * ratio);
        canvas.height = Math.round(hgt * ratio);
        view = bounds ? fit(bounds, canvas.width, canvas.height, PAD * ratio) : null;
        player.readTheme();
    }

    function draw(now) {
        if (!view)
            return false;
        ops = pose(doc, root, symbol ? player.runnerFor([], null, doc, symbol) : null, now, {resolve, runnerFor: player.runnerFor});
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        paint(ctx, ops, view, player.theme);
        return true;
    }

    function set(key, name, value) {
        values.set(key + ':' + name, value);
        if (shown.has(key + ':' + name))
            shown.get(key + ':' + name)(value);
        player.setInputs(key, {[name]: value});
    }

    function onEvent(chain, event, isGesture) {
        const key = chain.join('/');
        const on = values.get(key + ':state/on');
        sent.textContent = `Sent ${event.name} ${event.value}`;

        if (!settings.actions || !isGesture || !['toggle', 'on', 'off'].includes(event.name))
            return;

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
        const at = symbolAt(key);
        const input = at && at.s.inputs.find((i) => i.name === c.input);
        if (!input)
            continue;

        const kind = ENUMS.inputKind[input.kind];
        const id = key + ':' + c.input;
        const current = values.has(id) ? values.get(id) : input.initial;
        values.set(id, current);

        if (c.values) {
            const buttons = c.values.map((v) => {
                const b = h('button', {type: 'button', 'aria-label': `${c.label} ${v}`}, String(v));
                b.addEventListener('click', () => player.give(key, c.input, v));
                return b;
            });
            controls.append(h('span', {}, c.label + ' '), ...buttons);
        } else if (kind === 'trigger') {
            const b = h('button', {type: 'button'}, c.label);
            b.addEventListener('click', () => player.give(key, c.input, 1));
            controls.append(b);
        } else if (kind === 'bool') {
            const box = h('input', {type: 'checkbox'});
            box.checked = Boolean(current);
            box.addEventListener('change', () => set(key, c.input, Number(box.checked)));
            shown.set(id, (v) => {
                box.checked = Boolean(v);
            });
            controls.append(h('label', {}, box, c.label));
        } else if (kind === 'number') {
            const slider = h('input', {type: 'range', min: String(input.min), max: String(input.max), step: '1'});
            const out = h('output', {});
            const say = (v) => {
                out.textContent = (v / (c.divisor || 1)).toFixed(c.divisor > 1 ? 1 : 0) + (c.unit ? ' ' + c.unit : '');
            };
            slider.value = String(current);
            say(current);
            slider.addEventListener('input', () => {
                say(Number(slider.value));
                set(key, c.input, Number(slider.value));
            });
            controls.append(h('label', {}, c.label, slider, out));
        } else if (kind === 'colour') {
            const select = h('select', {});
            COLOURS.forEach(([name], i) => select.append(h('option', {value: String(i)}, name)));
            const at0 = COLOURS.findIndex(([, v]) => JSON.stringify(v) === JSON.stringify(current));
            select.value = String(Math.max(0, at0));
            select.addEventListener('change', () => set(key, c.input, COLOURS[Number(select.value)][1]));
            controls.append(h('label', {}, c.label, select));
        }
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

    img.replaceWith(box);
    size();
    player.request();

    let width = box.clientWidth;

    if (typeof ResizeObserver === 'function')
        new ResizeObserver(() => {
            if (box.clientWidth !== width) {
                width = box.clientWidth;
                size();
                player.request();
            }
        }).observe(box);
}

async function main() {
    const element = document.getElementById('grph-figures');
    if (!element)
        return;

    const settings = JSON.parse(element.textContent);
    const urls = linkedFiles();
    document.head.append(h('style', {}, STYLE));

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

main();
