/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The network's APS frames on one line: received and sent, each its total, how many in
   the last minute and a bar a frame of it; then those that failed. A bar's height is
   set through the style object, which the page's security policy allows. */

import {h, setText, setClass} from '../dom.js';
import {count, span} from '../format.js';
import {apsTraffic, TRAFFIC_WINDOW_MS} from '../state.js';

const BARS = 60;

function series(word) {
    const total = h('span', {class: 'traffic-total num'}, '–');
    const recent = h('span', {class: 'traffic-recent'});
    const bars = Array.from({length: BARS}, () => h('span', {class: 'spark-bar'}));
    const spark = h('span', {class: 'spark', 'aria-hidden': 'true'}, bars);
    const element = h('div', {class: 'traffic-series'}, h('span', {class: 'traffic-word'}, word), total, recent, spark);
    return {element, total, recent, bars};
}

/* The bars right-aligned, newest last, each against the window's tallest. */
function drawBars(target, values) {
    const shown = values.slice(-BARS);
    const top = Math.max(1, ...shown);
    const offset = BARS - shown.length;

    target.bars.forEach((bar, i) => {
        const value = i < offset ? 0 : shown[i - offset];
        bar.style.setProperty('--h', ((value / top) * 100).toFixed(1) + '%');
        setClass(bar, 'is-none', value === 0);
    });
}

function inWindow(value, windowMs) {
    if (windowMs <= 0)
        return '';

    if (windowMs >= TRAFFIC_WINDOW_MS)
        return count(value) + ' in the last minute';

    return count(value) + ' in the last ' + span(windowMs).replace(' ', '\u00a0');
}

export function create(root) {
    const received = series('Received');
    const sent = series('Sent');
    const failed = h('span', {class: 'traffic-failed num'});
    const none = h('span', {class: 'traffic-none'}, 'no network');

    root.append(h('span', {class: 'label traffic-label'}, 'APS'), received.element, sent.element, failed, none);

    return {
        update(state) {
            const traffic = apsTraffic(state);

            none.hidden = traffic !== null;
            received.element.hidden = traffic === null;
            sent.element.hidden = traffic === null;
            failed.hidden = traffic === null;

            if (!traffic)
                return;

            setText(received.total, count(traffic.received));
            setText(sent.total, count(traffic.sent));
            setText(received.recent, inWindow(traffic.receivedInWindow, traffic.windowMs));
            setText(sent.recent, inWindow(traffic.sentInWindow, traffic.windowMs));
            drawBars(received, traffic.bars.map((bar) => bar.received));
            drawBars(sent, traffic.bars.map((bar) => bar.sent));
            setText(failed, count(traffic.failed) + ' failed');
            setClass(failed, 'is-attention', traffic.failed > 0);
        },
    };
}
