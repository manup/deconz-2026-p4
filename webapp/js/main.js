/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The wiring: live → state → views. A frame folds into the state, and the views are
   brought up to date once a frame of the screen; a tick each second ages the link. */

import {Live} from './live.js';
import {apply, initial, withLink} from './state.js';
import * as status from './views/status.js';
import * as traffic from './views/traffic.js';
import * as map from './views/map.js';
import * as memory from './views/memory.js';
import * as counters from './views/counters.js';
import * as devices from './views/devices.js';

const byId = (id) => document.getElementById(id);

const views = [
    status.create({version: byId('version'), link: byId('link'), status: byId('status')}),
    traffic.create(byId('traffic')),
    map.create(byId('memory-map')),
    memory.create(byId('memory')),
    counters.create(byId('counters')),
    devices.create(byId('devices')),
];

let state = initial();
let drawn = null;
let pending = false;

function draw() {
    pending = false;

    const now = performance.now();

    for (const view of views)
        view.update(state, now);

    drawn = state;
}

function schedule() {
    if (!pending) {
        pending = true;
        requestAnimationFrame(draw);
    }
}

const scheme = location.protocol === 'https:' ? 'wss:' : 'ws:';
const live = new Live({
    url: scheme + '//' + location.host + '/stats',
    pollUrl: '/stats',
    WebSocket,
    fetch: (...args) => fetch(...args),
    setTimeout: (run, ms) => setTimeout(run, ms),
    clearTimeout: (timer) => clearTimeout(timer),
    onFrame(frame) {
        state = apply(state, frame, performance.now());
        schedule();
    },
    onLink(link) {
        state = withLink(state, link);
        schedule();
    },
});

setInterval(() => {
    if (drawn !== null)
        schedule();
}, 1000);

live.start();
