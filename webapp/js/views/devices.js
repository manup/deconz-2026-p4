/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The model's devices, a row each, by IEEE address: what each is, what it reports now
   (values.js says how), its controls, and how p4 has heard from it.

   A device's controls are those its sub-devices are offered commands for (controls.js),
   asked of the REST API once a device, with the key the page holds; a switch for on and
   off, sliders for brightness and colour temperature, each sending its command when let
   go. What they show is what the device reported, from the snapshot, not what was sent. */

import {h, keyed, setText, setClass} from '../dom.js';
import {count, span} from '../format.js';
import {deviceRows} from '../state.js';
import {deviceControls, kelvinOf, percentOf, valueOf} from '../controls.js';

const COLUMNS = ['ieee', 'nwk', 'device', 'values', 'control', 'state', 'heard', 'frames', 'items'];
const HEADS = {ieee: 'IEEE', nwk: 'Address', device: 'Device', values: 'State', control: 'Control', state: 'Interview',
               heard: 'Heard', frames: 'RX · TX', items: 'Items'};
const NUMERIC = new Set(['heard', 'frames', 'items']);
const MONO = new Set(['ieee', 'nwk', 'heard', 'frames', 'items']);

function createRow() {
    const cells = {};

    for (const column of COLUMNS) {
        const classes = [NUMERIC.has(column) ? 'num' : '', MONO.has(column) ? 'mono' : '', 'col-' + column].filter(Boolean);
        cells[column] = h(column === 'ieee' ? 'th' : 'td', {class: classes.join(' '),
                                                          'data-head': column === 'ieee' ? null : HEADS[column],
                                                          scope: column === 'ieee' ? 'row' : null});
    }

    cells.model = h('span', {class: 'device-model'});
    cells.maker = h('span', {class: 'device-maker'});
    cells.device.append(cells.model, cells.maker);
    cells.counts = h('span', {class: 'device-counts'});
    cells.failed = h('span', {class: 'device-failed'});
    cells.frames.append(cells.counts, cells.failed);

    const element = h('tr', {}, COLUMNS.map((column) => cells[column]));
    element.cells_ = cells;
    return element;
}

/* A value a span, an alarm that went off in ochre; drawn again only when one changed.
   None heard yet is a dash. */
function drawValues(cell, shown) {
    const drawn = JSON.stringify(shown);

    if (cell.drawn_ === drawn)
        return;

    cell.drawn_ = drawn;
    cell.replaceChildren(...(shown.length > 0
        ? shown.map((value) => h('span', {class: value.attention ? 'value is-attention' : 'value'}, value.text))
        : [h('span', {class: 'is-faint'}, '–')]));
}

function updateRow(element, row) {
    const c = element.cells_;

    setText(c.ieee, row.ieee || '–');
    setText(c.nwk, row.nwk || '–');
    setText(c.model, row.model || 'unknown model');
    setText(c.maker, row.manufacturer || '');
    setClass(c.model, 'is-faint', !row.model);
    drawValues(c.values, row.shown);
    setText(c.state, row.state || '–');
    setText(c.heard, row.heardAgo === null ? '–' : span(row.heardAgo) + ' ago');
    setText(c.counts, (Number.isFinite(row.rx) ? count(row.rx) : '–') + ' · ' + (Number.isFinite(row.tx) ? count(row.tx) : '–'));
    setText(c.failed, row.txFailed > 0 ? count(row.txFailed) + ' failed' : '');
    c.failed.hidden = !(row.txFailed > 0);
    setText(c.items, Number.isFinite(row.items) ? count(row.items) : '–');
    setClass(element, 'is-pending', row.state !== 'done' && row.state !== 'kept');
}

/* A slider of a command's range; its figure beside it, while it is moved as it is let go. */
function slider(label, range, figureOf, send) {
    const input = h('input', {type: 'range', class: 'slider', min: String(range.min), max: String(range.max), step: '1',
                              'aria-label': label});
    const figure = h('span', {class: 'slider-figure mono'});
    const element = h('label', {class: 'control-slider'}, h('span', {class: 'control-label'}, label), input, figure);

    input.addEventListener('pointerdown', () => { input.isHeld_ = true; });
    input.addEventListener('input', () => setText(figure, figureOf(Number(input.value))));
    input.addEventListener('change', () => {
        input.isHeld_ = false;
        send(Number(input.value));
    });

    return {
        element,
        show(value) {
            if (input.isHeld_ || document.activeElement === input)
                return;

            if (Number.isFinite(value))
                input.value = String(value);

            setText(figure, Number.isFinite(value) ? figureOf(value) : '–');
        },
    };
}

/* One sub-device's controls, sending through api; note says how the last went. */
function createControl(api, ieee, control, note) {
    const parts = [];
    let isOn = false;

    async function send(name, params) {
        setText(note, 'sending');
        setClass(note, 'is-error', false);

        try {
            await api.command(ieee, control.uniqueid, name, params);
            setText(note, '');
        } catch (failed) {
            setText(note, failed.message);
            setClass(note, 'is-error', true);
        }
    }

    const element = h('div', {class: 'control'});
    let onoff = null;

    if (control.onoff) {
        onoff = h('button', {type: 'button', class: 'switch', 'aria-pressed': 'false', 'aria-label': 'On'}, 'Off');
        onoff.addEventListener('click', () => send(isOn ? 'off' : 'on'));
        element.append(onoff);
    }

    if (control.bri) {
        const bri = slider('Brightness', control.bri, (v) => percentOf(v) + ' %', (v) => send('bri', {bri: v}));
        parts.push(['state/bri', bri]);
        element.append(bri.element);
    }

    if (control.ct) {
        const ct = slider('Colour', control.ct, (v) => kelvinOf(v) + ' K', (v) => send('ct', {ct: v}));
        parts.push(['state/ct', ct]);
        element.append(ct.element);
    }

    return {
        element,
        show(values) {
            const on = valueOf(values, control.index, 'state/on');

            isOn = on === true;

            if (onoff) {
                onoff.setAttribute('aria-pressed', String(isOn));
                setText(onoff, on === undefined ? 'On · Off' : isOn ? 'On' : 'Off');
            }

            for (const [name, part] of parts)
                part.show(valueOf(values, control.index, name));
        },
    };
}

/* The controls of each device, asked of the REST API once while the key holds. */
function createLoader(api) {
    const byIeee = new Map();
    let keyVersion = api.version();

    async function load(entry, ieee) {
        try {
            const device = await api.device(ieee);
            const subs = Array.isArray(device.subdevices) ? device.subdevices : [];
            const listings = await Promise.all(subs.map((sub) => api.commands(ieee, sub.uniqueid).catch(() => null)));

            entry.controls = deviceControls(device, listings);
            entry.status = 'ready';
        } catch {
            entry.status = 'failed';
        }
    }

    return {
        of(row) {
            if (api.version() !== keyVersion) {
                keyVersion = api.version();
                byIeee.clear();
            }

            if (!api.hasKey() || (row.state !== 'done' && row.state !== 'kept'))
                return null;

            let entry = byIeee.get(row.ieee);

            if (!entry) {
                entry = {status: 'loading', controls: []};
                byIeee.set(row.ieee, entry);
                load(entry, row.ieee);
            }

            return entry;
        },
    };
}

function drawControls(cell, api, row, entry) {
    const shape = entry ? entry.status + ':' + entry.controls.map((c) => c.uniqueid).join(',') : 'none';

    if (cell.shape_ !== shape) {
        cell.shape_ = shape;
        cell.note_ = h('span', {class: 'control-note'});
        cell.controls_ = entry && entry.status === 'ready' ? entry.controls.map((c) => createControl(api, row.ieee, c, cell.note_)) : [];
        cell.replaceChildren(...(cell.controls_.length > 0 ? [...cell.controls_.map((c) => c.element), cell.note_]
                                                           : [h('span', {class: 'is-faint'}, '–')]));
    }

    for (const control of cell.controls_)
        control.show(row.values);
}

export function create(root, api) {
    const head = root.querySelector('thead tr');
    const body = root.querySelector('tbody');
    const empty = root.querySelector('.empty');

    head.append(...COLUMNS.map((column) => h('th', {scope: 'col', class: [NUMERIC.has(column) ? 'num' : '', 'col-' + column]
                                                     .filter(Boolean).join(' ')}, HEADS[column])));

    const loader = api ? createLoader(api) : null;

    return {
        update(state) {
            const rows = deviceRows(state);

            if (rows === null)
                return;

            keyed(body, rows, createRow, (element, row) => {
                updateRow(element, row);

                if (loader)
                    drawControls(element.cells_.control, api, row, loader.of(row));
            });
            empty.hidden = rows.length > 0;
        },
    };
}
