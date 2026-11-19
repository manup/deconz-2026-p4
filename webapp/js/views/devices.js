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
   (values.js says how), and how p4 has heard from it. */

import {h, keyed, setText, setClass} from '../dom.js';
import {count, span} from '../format.js';
import {deviceRows} from '../state.js';

const COLUMNS = ['ieee', 'nwk', 'device', 'values', 'state', 'heard', 'frames', 'items'];
const HEADS = {ieee: 'IEEE', nwk: 'Address', device: 'Device', values: 'State', state: 'Interview', heard: 'Heard',
               frames: 'RX · TX', items: 'Items'};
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

export function create(root) {
    const head = root.querySelector('thead tr');
    const body = root.querySelector('tbody');
    const empty = root.querySelector('.empty');

    head.append(...COLUMNS.map((column) => h('th', {scope: 'col', class: [NUMERIC.has(column) ? 'num' : '', 'col-' + column]
                                                     .filter(Boolean).join(' ')}, HEADS[column])));

    return {
        update(state) {
            const rows = deviceRows(state);

            if (rows === null)
                return;

            keyed(body, rows, createRow, updateRow);
            empty.hidden = rows.length > 0;
        },
    };
}
