/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The masthead's version and link, on every page; and the Stats page's status line:
   label over value. */

import {h, setText, setClass} from '../dom.js';
import {bytes, count, span} from '../format.js';
import {freshness} from '../state.js';

function figure(label) {
    const value = h('span', {class: 'figure-value'}, '–');
    const unit = h('span', {class: 'figure-unit'});
    const note = h('span', {class: 'figure-note'});
    const element = h('div', {class: 'figure'}, h('span', {class: 'label'}, label), h('span', {class: 'figure-line'}, value, unit),
                      note);
    return {element, value, unit, note};
}

/* "921.8 KiB" as the number and its unit apart, so the unit can be set smaller. */
function split(text) {
    const at = text.lastIndexOf(' ');
    return at < 0 ? [text, ''] : [text.slice(0, at), text.slice(at + 1)];
}

function show(fig, text, note) {
    const [value, unit] = split(text);
    setText(fig.value, value);
    setText(fig.unit, unit);
    setText(fig.note, note || '');
}

export function createLink({version, link}) {
    const word = link.querySelector('.link-word');

    return {
        update(state, now) {
            const fresh = freshness(state, now);
            const words = {
                waiting: state.link === 'closed' ? 'no connection' : 'connecting',
                live: state.link === 'polling' ? 'live, polled' : 'live',
                stale: 'stale',
            };

            link.dataset.state = fresh;
            setText(word, fresh === 'stale' ? words.stale + ', ' + span(now - state.frameAt).replace(' ', ' ') : words[fresh]);
            setText(version, state.status && state.status.version ? 'p4 ' + state.status.version : '');
        },
    };
}

export function create(status) {
    const figures = {
        uptime: figure('Uptime'),
        network: figure('Network'),
        resident: figure('Resident memory'),
        devices: figure('Devices'),
    };

    status.append(...Object.values(figures).map((fig) => fig.element));

    return {
        update(state, now) {
            setClass(status, 'is-stale', freshness(state, now) === 'stale');

            const s = state.status;

            if (!s)
                return;

            show(figures.uptime, span(state.t));

            const network = s.network || {};
            setText(figures.network.value, network.state || '–');
            setText(figures.network.unit, '');
            setText(figures.network.note, network.channel ? 'channel ' + network.channel + ' · PAN ' + (network.pan || '–') : '');

            const process = s.process || {};
            show(figures.resident, bytes(process.resident), Number.isFinite(process.residentPeak) ? 'peak ' + bytes(process.residentPeak) : '');

            if (state.devices)
                show(figures.devices, count(state.devices.length));
        },
    };
}
