/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The network as a map (docs/internal/network-map-plan.md): the snapshot's devices, the
   neighbour tables asked of the REST API device by device, and the APS events of
   legacy's stream played on it.

   While the page is shown and the key holds, it asks the coordinator's IEEE address of
   GET /config, then each device's place on the map once, each router's table, the
   nearest first, and each device's name once;
   then a table again once it is READ_AGAIN_MS old, as p4 reads them no faster. Only
   while shown, and while the traffic is not paused, a socket asks for the APS events;
   hidden, or the browser's tab in the background, it is closed, so p4 makes none.

   With a key, nothing is drawn until p4 has read the coordinator's table and every
   device's place is known (or a call failed, or READY_MS passed), so the map comes in
   from the coordinator rather than as rows that then move, a pinned node where it was
   put; a table p4 has not read yet is asked again after UNREAD_AGAIN_MS. The nodes are
   laid out again only when the network's shape changed, its nodes, hops, links and pins:
   a name, an LQI or a table read again moves nothing.

   A node dropped is pinned at once and its place kept by PUT …/position; one let go
   placed by the layout again. A PUT that fails puts the node back as it was, and says
   why in the tool bar. */

import * as view from '../views/network.js';
import {ApsStream} from '../aps.js';
import {buildNetwork, keyOf, layoutNetwork, tablesToRead} from '../network.js';

const READ_AGAIN_MS = 60000;
const UNREAD_AGAIN_MS = 10000;          /* p4 reads the coordinator's 30 s after its start */
const READY_MS = 45000;                 /* the map drawn without its links after this long */
const ASK_EVERY_MS = 300;               /* between two calls while some are due */
const IDLE_MS = 5000;                   /* between two looks when none is */

/* What the layout depends on: the nodes, their hops and parents, the links, the pins. */
function shapeOf(network, pins) {
    return [network.coordinator || '',
            [...network.nodes.values()].map((node) => node.key + ':' + (node.hop ?? '') + ':' + (node.parent || '')).sort().join(','),
            [...network.links.keys()].sort().join(','),
            [...pins].map(([key, p]) => key + ':' + p.x + ':' + p.y).sort().join(',')].join(';');
}

export const page = {
    id: 'map',
    title: 'Map',

    create(root, context) {
        const api = context.api;
        const say = context.say || (() => {});
        const reducedMotion = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null;
        let coordinator = null;
        let tables = new Map();
        let names = new Map();
        let readAt = new Map();         /* key → when its table was last asked for */
        let nameAsked = new Set();
        let pins = new Map();           /* key → {x, y}: where a device's node was put */
        let pinAsked = new Set();
        let keyVersion = api.version();
        let devices = null;
        let built = null;
        let positions = null;
        let signature = '';
        let shape = '';
        let isReady = false;            /* the coordinator's table read, or a call failed */
        let isLate = false;             /* READY_MS passed: drawn with what there is */
        let firstAskAt = null;
        let shown = false;
        let wantTraffic = true;
        let timer = null;
        let asking = false;

        const drawing = view.create(root.querySelector('#network'), {
            api,
            reducedMotion: () => Boolean(reducedMotion && reducedMotion.matches),
            onTraffic(on) {
                wantTraffic = on;
                drawing.setTraffic(on);
                stream();
            },
            onPin: (key, p) => place(key, p),
            onUnpin: (key) => place(key, null),
        });

        const scheme = location.protocol === 'https:' ? 'wss:' : 'ws:';
        const aps = new ApsStream({
            url: scheme + '//' + location.host + '/',
            WebSocket,
            setTimeout: (run, ms) => setTimeout(run, ms),
            clearTimeout: (id) => clearTimeout(id),
            onEvent: (event) => drawing.play(event),
            onState: (word) => drawing.drawStream(word),
        });

        function stream() {
            if (shown && wantTraffic && !document.hidden)
                aps.start();
            else
                aps.stop();
        }

        document.addEventListener('visibilitychange', () => stream());

        /* The network built again when what it is built from changed. */
        function rebuild() {
            const parts = [coordinator || '', (devices || []).map((d) => d.ieee + d.nwk + (Number.isFinite(d.lastheard) ? 'h' : ''))
                .join(','), [...tables.entries()].map(([k, t]) => k + (t.lastread || '')).join(','),
                           [...names.entries()].map(([k, n]) => k + n).join(',')].join(';');

            const isOpen = built || isLate || !api.hasKey() || (isReady && pinsKnown());

            if ((parts === signature && built) || !isOpen)
                return;

            signature = parts;
            built = buildNetwork({devices, coordinator, tables, names, previous: built});
            layOut();
        }

        function layOut() {
            const next = shapeOf(built, pins);

            if (next !== shape || !positions) {
                shape = next;
                positions = layoutNetwork(built, positions, pins);
            }

            drawing.setNetwork(built, positions);
        }

        /* every device of the snapshot asked for its place */
        function pinsKnown() {
            return Array.isArray(devices) && devices.every((device) => pinAsked.has(keyOf(device.ieee)));
        }

        /* A node pinned at p, or let go (p null): drawn so at once, then kept. */
        async function place(key, p) {
            const before = pins.get(key) || null;
            const node = built && built.nodes.get(key);

            if (!node || !node.device)
                return;

            if (p)
                pins.set(key, p);
            else
                pins.delete(key);

            layOut();

            try {
                if (p)
                    await api.pin(node.device.ieee, p.x, p.y);
                else
                    await api.unpin(node.device.ieee);

                say('');
            } catch (failed) {
                if (before)
                    pins.set(key, before);
                else
                    pins.delete(key);

                layOut();
                say('Map: ' + failed.message);
            }
        }

        function forget() {
            coordinator = null;
            tables = new Map();
            names = new Map();
            readAt = new Map();
            nameAsked = new Set();
            pins = new Map();
            pinAsked = new Set();
            signature = '';
            shape = '';
            positions = null;
        }

        /* The next call that is due: the coordinator's address, the places, a table, a name. */
        function nextCall(now) {
            if (!coordinator)
                return async () => {
                    const config = await api.config();
                    coordinator = keyOf(config && config.bridgeid);
                };

            /* every place in one turn, one call after another: each is a lookup of p4's */
            const unasked = (devices || []).filter((device) => !pinAsked.has(keyOf(device.ieee)));

            if (unasked.length > 0)
                return async () => {
                    for (const device of unasked) {
                        const key = keyOf(device.ieee);

                        pinAsked.add(key);

                        try {
                            const position = await api.position(device.ieee);

                            if (position && position.pinned && Number.isFinite(position.x) && Number.isFinite(position.y))
                                pins.set(key, {x: position.x, y: position.y});
                        } catch (failed) {
                            if (failed.status !== 404)
                                throw failed;
                        }
                    }
                };

            for (const key of built ? tablesToRead(built) : [coordinator]) {
                const at = readAt.get(key);

                const table = tables.get(key);
                const again = table && !table.lastread ? UNREAD_AGAIN_MS : READ_AGAIN_MS;

                if (at === undefined || now - at >= again)
                    return async () => {
                        readAt.set(key, now);

                        try {
                            const table = await api.neighbors('0x' + key);
                            tables.set(key, {lastread: table.lastread || null,
                                             neighbors: Array.isArray(table.neighbors) ? table.neighbors : []});
                        } catch (failed) {
                            if (failed.status !== 404)
                                throw failed;
                        }

                        if (key === coordinator && tables.get(key)?.lastread)
                            isReady = true;
                    };
            }

            for (const node of built ? built.nodes.values() : []) {
                if (node.device && !nameAsked.has(node.key))
                    return async () => {
                        nameAsked.add(node.key);
                        const device = await api.device(node.device.ieee);

                        if (device && typeof device.name === 'string' && device.name !== '')
                            names.set(node.key, device.name);
                    };
            }

            return null;
        }

        async function ask() {
            timer = null;

            if (!shown || asking)
                return;

            if (api.version() !== keyVersion) {
                keyVersion = api.version();
                forget();
            }

            firstAskAt = firstAskAt ?? Date.now();

            if (!isLate && Date.now() - firstAskAt >= READY_MS) {
                isLate = true;
                rebuild();
            }

            let call = api.hasKey() ? nextCall(Date.now()) : null;

            if (call) {
                asking = true;

                try {
                    await call();
                } catch {
                    call = null;        /* asked again in its turn */
                    isReady = true;
                }

                asking = false;
                rebuild();
            }

            if (shown)
                timer = setTimeout(ask, call ? ASK_EVERY_MS : IDLE_MS);
        }

        return {
            update(state, now) {
                if (state.devices !== devices) {
                    devices = state.devices;
                    rebuild();
                }

                if (api.version() !== keyVersion && !asking) {
                    clearTimeout(timer);
                    ask();
                }

                drawing.update(state, now);
            },

            show() {
                shown = true;
                drawing.show();
                stream();
                clearTimeout(timer);
                ask();
            },

            hide() {
                shown = false;
                clearTimeout(timer);
                timer = null;
                stream();
                drawing.hide();
            },
        };
    },
};
