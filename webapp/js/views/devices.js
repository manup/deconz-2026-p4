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

   A device's controls (device-controls.js) take the place of the values they show; the
   rest stay text beside them. A device
   whose interview is not done says where it is under its name; each has its Delete under
   it (device-delete.js). */

import {h, keyed, setText, setClass} from '../dom.js';
import {count, span} from '../format.js';
import {deviceRows} from '../state.js';
import {createLoader, drawControls} from './device-controls.js';
import {createDelete} from './device-delete.js';

const COLUMNS = ['ieee', 'device', 'state', 'heard', 'frames'];
const HEADS = {ieee: 'Address', device: 'Device', state: 'State', heard: 'Heard', frames: 'RX · TX'};
const NUMERIC = new Set(['heard', 'frames']);
const MONO = new Set(['ieee', 'heard', 'frames']);

function createRow(api) {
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

    if (api) {
        cells.delete = createDelete(api);
        cells.device.append(cells.delete.element);
    }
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

    if (c.delete)
        c.delete.set(row.ieee);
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

            keyed(body, rows, () => createRow(api), (element, row) => {
                const covered = loader ? drawControls(element.cells_.controls, api, row, loader.of(row), now) : new Set();

                updateRow(element, row, covered);
            });
            empty.hidden = rows.length > 0;
        },
    };
}
