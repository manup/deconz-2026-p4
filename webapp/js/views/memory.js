/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The fixed regions: a row each, a bar of used and peak against the size. */

import {h, keyed, setText, setClass} from '../dom.js';
import {bytes, count, percent} from '../format.js';
import {regionRows} from '../state.js';

function amount(row, value) {
    if (value === null)
        return '–';

    return row.unit === 'entries' ? count(value) : bytes(value);
}

function createRow() {
    const cells = {
        name: h('span', {class: 'region-name'}),
        owner: h('span', {class: 'region-owner'}),
        used: h('td', {class: 'num', 'data-head': 'Used'}),
        share: h('td', {class: 'num share'}),
        peak: h('td', {class: 'num', 'data-head': 'Peak'}),
        size: h('td', {class: 'num', 'data-head': 'Size'}),
        refused: h('td', {class: 'num', 'data-head': 'Refused'}),
        usedBar: h('span', {class: 'bar-used'}),
        peakMark: h('span', {class: 'bar-peak'}),
    };
    const bar = h('span', {class: 'bar', 'aria-hidden': 'true'}, cells.usedBar, cells.peakMark);
    const element = h('tr', {}, h('th', {scope: 'row'}, cells.name, cells.owner), h('td', {class: 'bar-cell'}, bar), cells.used,
                      cells.share, cells.peak, cells.size, cells.refused);
    element.cells_ = cells;
    return element;
}

function updateRow(element, row) {
    const c = element.cells_;

    setText(c.name, row.name);
    setText(c.owner, row.source + (row.thread ? ' · ' + row.thread : '') + (row.answered ? '' : ' · not answered'));
    setText(c.used, row.fixed ? 'fixed' : amount(row, row.used));
    setText(c.share, row.fixed ? '' : percent(row.used, row.size));
    setText(c.peak, amount(row, row.peak));
    setText(c.size, amount(row, row.size));
    setText(c.refused, row.refused > 0 ? count(row.refused) : '0');
    c.usedBar.style.width = row.usedShare === null ? '0' : (row.usedShare * 100).toFixed(2) + '%';
    c.peakMark.style.left = row.peakShare === null ? '0' : (row.peakShare * 100).toFixed(2) + '%';
    c.peakMark.hidden = row.peakShare === null;
    c.usedBar.parentElement.hidden = row.fixed;
    setClass(element, 'is-attention', row.attention);
    setClass(element, 'is-refused', row.refused > 0);
    setClass(element, 'is-unanswered', !row.answered);
}

export function create(root) {
    const body = root.querySelector('tbody');
    const empty = root.querySelector(':scope > .empty');

    return {
        update(state) {
            const rows = regionRows(state);
            keyed(body, rows, createRow, updateRow);
            empty.hidden = rows.length > 0;
        },
    };
}
