/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The model's devices, a row each, by IEEE address: its addresses, what it is, its state
   (values.js says how a value reads) with its controls in it, and how p4 has heard from it.

   A device's controls are those its sub-devices are offered commands for (controls.js),
   asked of the REST API once a device, with the key the page holds; a switch for on and
   off, sliders for brightness and colour temperature, each sending its command when let
   go. A control takes the place of the values it shows; the rest stay text beside it.
   What they show is what the device reported, from the snapshot; what was asked for only
   until the device reports it, so a light on its way does not move them back. A device
   whose interview is not done says where it is under its name. */

import {h, keyed, setText, setClass} from '../dom.js';
import {count, span} from '../format.js';
import {deviceRows} from '../state.js';
import {deviceControls, kelvinOf, percentOf, settle, valueOf} from '../controls.js';

const COLUMNS = ['ieee', 'device', 'state', 'heard', 'frames'];
const HEADS = {ieee: 'Address', device: 'Device', state: 'State', heard: 'Heard', frames: 'RX · TX'};
const NUMERIC = new Set(['heard', 'frames']);
const MONO = new Set(['ieee', 'heard', 'frames']);

/* the values a control shows, by the control's kind */
const COVERS = {onoff: 'state/on', bri: 'state/bri', ct: 'state/ct'};

function createRow() {
    const cells = {};

    for (const column of COLUMNS) {
        const classes = [NUMERIC.has(column) ? 'num' : '', MONO.has(column) ? 'mono' : '', 'col-' + column].filter(Boolean);
        cells[column] = h(column === 'ieee' ? 'th' : 'td', {class: classes.join(' '),
                                                          'data-head': column === 'ieee' ? null : HEADS[column],
                                                          scope: column === 'ieee' ? 'row' : null});
    }

    cells.mac = h('span', {class: 'device-ieee'});
    cells.nwk = h('span', {class: 'device-nwk'});
    cells.ieee.append(cells.mac, cells.nwk);
    cells.model = h('span', {class: 'device-model'});
    cells.maker = h('span', {class: 'device-maker'});
    cells.interview = h('span', {class: 'device-interview'});
    cells.device.append(cells.model, cells.maker, cells.interview);
    cells.controls = h('div', {class: 'device-controls'});
    cells.values = h('div', {class: 'device-values'});
    cells.state.append(cells.controls, cells.values);
    cells.counts = h('span', {class: 'device-counts'});
    cells.failed = h('span', {class: 'device-failed'});
    cells.frames.append(cells.counts, cells.failed);

    const element = h('tr', {}, COLUMNS.map((column) => cells[column]));
    element.cells_ = cells;
    return element;
}

/* A value a span, an alarm that went off in ochre; drawn again only when one changed.
   Neither a value nor a control yet is a dash. */
function drawValues(cell, shown, hasControls) {
    const drawn = JSON.stringify(shown) + hasControls;

    if (cell.drawn_ === drawn)
        return;

    cell.drawn_ = drawn;
    cell.replaceChildren(...(shown.length > 0
        ? shown.map((value) => h('span', {class: value.attention ? 'value is-attention' : 'value'}, value.text))
        : hasControls ? [] : [h('span', {class: 'is-faint'}, '–')]));
    cell.hidden = shown.length === 0 && hasControls;
}

function updateRow(element, row, covered) {
    const c = element.cells_;
    const isDone = row.state === 'done' || row.state === 'kept';

    setText(c.mac, row.ieee || '–');
    setText(c.nwk, row.nwk || '–');
    setText(c.model, row.model || 'unknown model');
    setText(c.maker, row.manufacturer || '');
    setClass(c.model, 'is-faint', !row.model);
    setText(c.interview, isDone ? '' : 'interview: ' + (row.state || '–'));
    c.interview.hidden = isDone;
    drawValues(c.values, row.shown.filter((value) => !covered.has(value.name)), covered.size > 0);
    setText(c.heard, row.heardAgo === null ? '–' : span(row.heardAgo) + ' ago');
    setText(c.counts, (Number.isFinite(row.rx) ? count(row.rx) : '–') + ' · ' + (Number.isFinite(row.tx) ? count(row.tx) : '–'));
    setText(c.failed, row.txFailed > 0 ? count(row.txFailed) + ' failed' : '');
    c.failed.hidden = !(row.txFailed > 0);
    setClass(element, 'is-pending', !isDone);
}

const KEY_SETTLE_MS = 400;          /* keys moving a slider send once they rest this long */

/* A slider of a command's range. It shows what the device reports, but while one is held,
   or once it was let go until the device reports that value (settle), it keeps the value
   asked for; a faint mark on the track shows where the device is meanwhile. invert puts the
   range's top at the left, as warm light is drawn left of cool. */
function slider(label, range, {figureOf, near, invert, kind}, send) {
    const toInput = (v) => (invert ? range.min + range.max - v : v);
    const input = h('input', {type: 'range', class: 'slider slider-' + kind, min: String(range.min), max: String(range.max),
                              step: '1', 'aria-label': label});
    const mark = h('span', {class: 'slider-mark', 'aria-hidden': 'true', hidden: ''});
    const track = h('span', {class: 'slider-track'}, input, mark);
    const figure = h('span', {class: 'slider-figure mono'});
    const element = h('label', {class: 'control-slider'}, h('span', {class: 'control-label'}, label), track, figure);
    let hold = null;
    let isHeld = false;
    let keyTimer = null;
    let pressedAt = null;
    let reported;

    const valueOfInput = () => toInput(Number(input.value));
    const share = (v) => (toInput(v) - range.min) / (range.max - range.min);

    function draw(value) {
        if (!isHeld && Number.isFinite(value))
            input.value = String(toInput(value));

        const shown = isHeld ? valueOfInput() : value;

        track.style.setProperty('--fill', Number.isFinite(shown) ? String(share(shown)) : '0');
        input.setAttribute('aria-valuetext', Number.isFinite(shown) ? figureOf(shown) : 'not reported');
        setText(figure, Number.isFinite(shown) ? figureOf(shown) : '–');

        /* the device on its way: where it is, while the control holds where it goes */
        const isMoving = (isHeld || hold) && Number.isFinite(reported) && Math.abs(reported - shown) > near;

        mark.hidden = !isMoving;

        if (isMoving)
            mark.style.setProperty('--at', String(share(reported)));
    }

    function commit() {
        clearTimeout(keyTimer);
        keyTimer = null;
        isHeld = false;

        /* a press that moved nothing asks nothing */
        if (pressedAt !== null && valueOfInput() === pressedAt) {
            pressedAt = null;
            draw(hold ? hold.target : reported);
            return;
        }

        pressedAt = null;
        hold = {target: valueOfInput(), at: performance.now()};
        draw(hold.target);
        send(hold.target).catch(() => {
            hold = null;
            draw(reported);
        });
    }

    input.addEventListener('pointerdown', () => {
        isHeld = true;
        pressedAt = valueOfInput();
        window.addEventListener('pointerup', () => {
            if (isHeld)
                commit();
        }, {once: true});
    });
    input.addEventListener('input', () => {
        isHeld = true;
        draw(valueOfInput());
    });
    input.addEventListener('keydown', (event) => {
        if (/^(Arrow|Page|Home|End)/.test(event.key)) {
            clearTimeout(keyTimer);
            keyTimer = setTimeout(commit, KEY_SETTLE_MS);
        }
    });

    return {
        element,
        show(value, now) {
            reported = value;
            const settled = settle(hold, value, now, near);

            hold = settled.hold;
            draw(settled.value);
        },
    };
}

/* A switch: on and off as the device reports them, but what was asked for until it does
   (settle). Before any report its state is not known, and a press asks for on. */
function powerSwitch(send) {
    const element = h('button', {type: 'button', role: 'switch', class: 'switch', 'aria-checked': 'false',
                                 'aria-label': 'Power'}, h('span', {class: 'switch-knob', 'aria-hidden': 'true'}));
    let hold = null;
    let isOn = false;
    let reported;

    function draw(value, isPending) {
        isOn = value === true;
        element.setAttribute('aria-checked', String(isOn));
        element.title = value === undefined ? 'Not reported yet' : isOn ? 'On: turn off' : 'Off: turn on';
        setClass(element, 'is-unknown', value === undefined);
        setClass(element, 'is-pending', isPending);
    }

    element.addEventListener('click', () => {
        hold = {target: !isOn, at: performance.now()};
        draw(hold.target, true);
        send(hold.target).catch(() => {
            hold = null;
            draw(reported, false);
        });
    });

    return {
        element,
        show(value, now) {
            reported = value;
            const settled = settle(hold, value, now);

            hold = settled.hold;
            draw(settled.value, hold !== null);
        },
    };
}

/* One sub-device's controls, sending through api; note says how the last went. A send
   resolves when the API took it, and rejects with its error, which note shows. */
function createControl(api, ieee, control, note) {
    const parts = [];

    async function send(name, params) {
        setText(note, '');
        setClass(note, 'is-error', false);

        try {
            await api.command(ieee, control.uniqueid, name, params);
        } catch (failed) {
            setText(note, failed.message);
            setClass(note, 'is-error', true);
            throw failed;
        }
    }

    const element = h('div', {class: 'control'});

    if (control.onoff) {
        const power = powerSwitch((on) => send(on ? 'on' : 'off'));
        parts.push(['state/on', power]);
        element.append(power.element);
    }

    if (control.bri) {
        const bri = slider('Brightness', control.bri, {figureOf: (v) => percentOf(v) + ' %', near: 1, kind: 'bri'},
                           (v) => send('bri', {bri: v}));
        parts.push(['state/bri', bri]);
        element.append(bri.element);
    }

    if (control.ct) {
        const ct = slider('Colour', control.ct, {figureOf: (v) => kelvinOf(v) + ' K', near: 2, invert: true, kind: 'ct'},
                          (v) => send('ct', {ct: v}));
        parts.push(['state/ct', ct]);
        element.append(ct.element);
    }

    return {
        element,
        show(values, now) {
            for (const [name, part] of parts)
                part.show(valueOf(values, control.index, name), now);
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

/* The device's controls into cell; the names of the values they show. */
function drawControls(cell, api, row, entry, now) {
    const shape = entry ? entry.status + ':' + entry.controls.map((c) => c.uniqueid).join(',') : 'none';
    const isReady = Boolean(entry && entry.status === 'ready');

    if (cell.shape_ !== shape) {
        cell.shape_ = shape;
        cell.note_ = h('span', {class: 'control-note'});
        cell.controls_ = isReady ? entry.controls.map((c) => createControl(api, row.ieee, c, cell.note_)) : [];
        cell.replaceChildren(...(cell.controls_.length > 0 ? [...cell.controls_.map((c) => c.element), cell.note_] : []));
        cell.hidden = cell.controls_.length === 0;
    }

    for (const control of cell.controls_)
        control.show(row.values, now);

    const covered = new Set();

    for (const control of isReady ? entry.controls : []) {
        for (const kind of Object.keys(COVERS)) {
            if (control[kind])
                covered.add(COVERS[kind]);
        }
    }

    return covered;
}

export function create(root, api) {
    const head = root.querySelector('thead tr');
    const body = root.querySelector('tbody');
    const empty = root.querySelector('.empty');

    head.append(...COLUMNS.map((column) => h('th', {scope: 'col', class: [NUMERIC.has(column) ? 'num' : '', 'col-' + column]
                                                     .filter(Boolean).join(' ')}, HEADS[column])));

    const loader = api ? createLoader(api) : null;

    return {
        update(state, now) {
            const rows = deviceRows(state);

            if (rows === null)
                return;

            keyed(body, rows, createRow, (element, row) => {
                const covered = loader ? drawControls(element.cells_.controls, api, row, loader.of(row), now) : new Set();

                updateRow(element, row, covered);
            });
            empty.hidden = rows.length > 0;
        },
    };
}
