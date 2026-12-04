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
   brought up to date once a frame of the screen; a tick each second ages the link. The
   controls write through the REST API (api.js), with the key the page holds.

   The shell, the masthead and the tool bar (Join, Unlock, the key) beside the tabs, is
   on every page and always drawn; of the pages (pages.js) only the one the address
   names is, the others hidden and left as they were. A page shown is drawn at once from the state as it is, and scrolled to
   where it was left; a page with show() and hide() is told, so it holds a socket or a
   timer only while it is seen. */

import {Live} from './live.js';
import {createApi} from './api.js';
import {apply, initial, withLink} from './state.js';
import {hashOf, pageOfKey, routeOf} from './route.js';
import {PAGES} from './pages.js';
import {h, setText} from './dom.js';
import * as status from './views/status.js';
import * as tabs from './views/tabs.js';
import * as joining from './views/joining.js';
import * as unlock from './views/unlock.js';
import * as key from './views/key.js';
import * as theme from './views/theme.js';
import * as colourTheme from './views/colour-theme.js';

const byId = (id) => document.getElementById(id);
const ids = PAGES.map((page) => page.id);
const title = document.title;

let storage = null;

try {
    storage = window.localStorage;
} catch {
    storage = null;
}

const api = createApi({
    fetch: (...args) => fetch(...args),
    storage: storage || {getItem: () => null, setItem() {}, removeItem() {}},
    onKey: () => schedule(),
});

theme.create(byId('masthead-end'), {
    storage: storage || {setItem() {}},
    matchMedia: window.matchMedia ? (query) => window.matchMedia(query) : null,
});

colourTheme.create(byId('masthead-end'), {
    storage: storage || {getItem: () => null, setItem() {}},
    fetchJson: (path) => fetch(path).then((r) => (r.ok ? r.json() : Promise.reject(new Error(`${path}: ${r.status}`)))),
});

const nav = tabs.create(byId('tabs'), PAGES);
const note = h('span', {class: 'tools-note', role: 'status'});
const say = (text) => setText(note, text);
const context = {api, say};

byId('tools').append(note);

const shell = [
    status.createLink({version: byId('version'), link: byId('link')}),
    joining.create(byId('tools'), api, say),
    unlock.create(byId('tools'), api, say),
    key.create(byId('tools'), api, say),
];

const pages = new Map(PAGES.map((page) => [page.id, {
    page,
    root: document.querySelector('[data-page="' + page.id + '"]'),
    view: null,
    scrollY: 0,
}]));

let current = null;

let state = initial();
let drawn = null;
let pending = false;

function draw() {
    pending = false;

    const now = performance.now();

    for (const view of shell)
        view.update(state, now);

    if (current && current.view)
        current.view.update(state, now);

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

/* The page the address names shown, the one before hidden, each keeping its place. */
function show() {
    const next = pages.get(routeOf(location.hash, ids).page);

    if (!next || next === current)
        return;

    if (current) {
        current.scrollY = window.scrollY;
        current.root.hidden = true;
        current.view.hide?.();
    }

    current = next;
    current.view = current.view || current.page.create(current.root, context);
    current.root.hidden = false;
    current.view.show?.();
    nav.select(current.page.id);
    document.title = title + ' · ' + current.page.title;

    if (drawn !== null)
        draw();

    window.scrollTo(0, current.scrollY);
}

function isTyping(target) {
    return Boolean(target && (target.isContentEditable || /^(INPUT|TEXTAREA|SELECT)$/.test(target.tagName)));
}

/* Back and forward would scroll to where the address was before hashchange tells: the
   pages keep their own places. */
history.scrollRestoration = 'manual';

window.addEventListener('hashchange', show);
window.addEventListener('keydown', (event) => {
    const id = pageOfKey({key: event.key, altKey: event.altKey, ctrlKey: event.ctrlKey, metaKey: event.metaKey,
                          isTyping: isTyping(event.target)}, ids);

    if (id === null || event.defaultPrevented)
        return;

    event.preventDefault();
    location.hash = hashOf(id);
});

for (const entry of pages.values())
    entry.root.hidden = true;

show();

setInterval(() => {
    if (drawn !== null)
        schedule();
}, 1000);

live.start();
