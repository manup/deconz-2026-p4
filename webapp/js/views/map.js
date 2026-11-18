/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The memory block: a band per region of bytes, its cells filled as much as the region
   is. A cell's fill and its peak are two custom properties the stylesheet draws, set
   through the style object, which the page's security policy allows where a style
   attribute would not be. */

import {h, keyed, setText, setClass} from '../dom.js';
import {bytes, count, percent} from '../format.js';
import {memoryMap} from '../state.js';

const NOTES = {
    arena: 'filled from its start',
    heap: 'an allocator’s: how much, not where',
    fixed: 'fixed, used whole',
};

/* A cell's size, a power of two: 32 KiB, never 32.0 KiB. */
function cellSize(value) {
    const units = ['B', 'KiB', 'MiB', 'GiB'];
    let unit = 0;

    while (value >= 1024 && value % 1024 === 0 && unit < units.length - 1) {
        value /= 1024;
        unit++;
    }

    return count(value) + ' ' + units[unit];
}

function createBand() {
    const parts = {
        name: h('span', {class: 'band-name'}),
        owner: h('span', {class: 'band-owner'}),
        cellNote: h('span', {class: 'band-cells'}),
        layout: h('span', {class: 'band-layout'}),
        cells: h('div', {class: 'band-grid', role: 'img'}),
    };
    const element = h('div', {class: 'band'},
                      h('div', {class: 'band-head'}, h('span', {class: 'band-line'}, parts.name, parts.cellNote), parts.owner,
                        parts.layout),
                      parts.cells);
    element.parts_ = parts;
    element.shown_ = [];
    return element;
}

function cellTitle(band, cell, index) {
    const where = 'cell ' + (index + 1) + ' of ' + band.cells.length + ', ' + bytes(cell.start) + ' to ' +
                  bytes(cell.start + cell.room);

    if (band.layout === 'fixed')
        return where + ': fixed';

    return where + ': ' + percent(cell.used, 1) + ' used, ' + percent(cell.peak, 1) + ' at the peak';
}

function updateCells(element, band) {
    const grid = element.parts_.cells;
    const shown = element.shown_;

    if (grid.childElementCount !== band.cells.length) {
        grid.replaceChildren(...band.cells.map(() => h('span', {class: 'cell'})));
        shown.length = 0;
    }

    band.cells.forEach((cell, i) => {
        const was = shown[i];

        if (was && was.used === cell.used && was.peak === cell.peak && was.room === cell.room)
            return;

        const el = grid.children[i];
        el.style.setProperty('--used', (cell.used * 100).toFixed(1) + '%');
        el.style.setProperty('--peak', (cell.peak * 100).toFixed(1) + '%');
        el.title = cellTitle(band, cell, i);
        shown[i] = cell;
    });
}

function updateBand(element, band) {
    const p = element.parts_;
    const amount = band.layout === 'fixed' ? bytes(band.size) : bytes(band.used ?? 0) + ' of ' + bytes(band.size);

    setText(p.name, band.name);
    setText(p.owner, band.source + (band.thread ? ' · ' + band.thread : '') + (band.answered ? '' : ' · not answered'));
    setText(p.cellNote, count(band.cells.length) + ' × ' + cellSize(band.chunk));
    /* the arena is the rule, said by the key; the others say what they are */
    setText(p.layout, band.layout === 'arena' ? '' : NOTES[band.layout]);
    p.layout.hidden = band.layout === 'arena';
    p.cells.setAttribute('aria-label', band.name + ': ' + amount + ', ' + NOTES[band.layout]);
    element.dataset.layout = band.layout;
    setClass(element, 'is-attention', band.attention);
    setClass(element, 'is-unanswered', !band.answered);
    updateCells(element, band);
}

export function create(root) {
    const bands = root.querySelector('.bands');
    const total = root.querySelector('.map-total');
    const empty = root.querySelector('.empty');

    return {
        update(state) {
            const map = memoryMap(state);
            keyed(bands, map.bands, createBand, updateBand);
            empty.hidden = map.bands.length > 0;
            total.hidden = map.bands.length === 0;
            setText(total.querySelector('.map-reserved'), bytes(map.reserved));
            setText(total.querySelector('.map-regions'), count(map.bands.length));
            setText(total.querySelector('.map-used'), bytes(map.used));
            setText(total.querySelector('.map-share'), percent(map.used, map.reserved));
        },
    };
}
