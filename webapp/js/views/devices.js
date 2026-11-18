/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The model's devices, a row each, by IEEE address. */

import {h, keyed, setText, setClass} from '../dom.js';
import {count, span} from '../format.js';
import {deviceRows} from '../state.js';

const COLUMNS = ['ieee', 'nwk', 'device', 'ddf', 'state', 'heard', 'items'];
const HEADS = {ieee: 'IEEE', nwk: 'Address', device: 'Device', ddf: 'DDF', state: 'Interview', heard: 'Heard', items: 'Items'};
const NUMERIC = new Set(['heard', 'items']);
const MONO = new Set(['ieee', 'nwk', 'heard', 'items']);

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

    const element = h('tr', {}, COLUMNS.map((column) => cells[column]));
    element.cells_ = cells;
    return element;
}

function updateRow(element, row) {
    const c = element.cells_;

    setText(c.ieee, row.ieee || '–');
    setText(c.nwk, row.nwk || '–');
    setText(c.model, row.model || 'unknown model');
    setText(c.maker, row.manufacturer || '');
    setClass(c.model, 'is-faint', !row.model);
    setText(c.ddf, row.ddf || 'none');
    setText(c.state, row.state || '–');
    setText(c.heard, row.heardAgo === null ? '–' : span(row.heardAgo) + ' ago');
    setText(c.items, Number.isFinite(row.items) ? count(row.items) : '–');
    setClass(c.ddf, 'is-faint', !row.ddf);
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
