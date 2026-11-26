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
   GET /config, then each router's table, the nearest first, and each device's name once;
   then a table again once it is READ_AGAIN_MS old, as p4 reads them no faster. Only
   while shown, and while the traffic is not paused, a socket asks for the APS events;
   hidden, or the browser's tab in the background, it is closed, so p4 makes none. */

import * as view from '../views/network.js';
import {ApsStream} from '../aps.js';
import {buildNetwork, keyOf, layoutNetwork, tablesToRead} from '../network.js';

const READ_AGAIN_MS = 60000;
const ASK_EVERY_MS = 300;               /* between two calls while some are due */
const IDLE_MS = 5000;                   /* between two looks when none is */

export const page = {
    id: 'network',
    title: 'Network',

    create(root, context) {
        const api = context.api;
        const reducedMotion = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null;
        let coordinator = null;
        let tables = new Map();
        let names = new Map();
        let readAt = new Map();         /* key → when its table was last asked for */
        let nameAsked = new Set();
        let keyVersion = api.version();
        let devices = null;
        let built = null;
        let positions = null;
        let signature = '';
        let shown = false;
        let wantTraffic = true;
        let timer = null;
        let asking = false;

        const drawing = view.create(root.querySelector('#network'), {
            reducedMotion: () => Boolean(reducedMotion && reducedMotion.matches),
            onTraffic(on) {
                wantTraffic = on;
                drawing.setTraffic(on);
                stream();
            },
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

            if (parts === signature && built)
                return;

            signature = parts;
            built = buildNetwork({devices, coordinator, tables, names, previous: built});
            positions = layoutNetwork(built, positions);
            drawing.setNetwork(built, positions);
        }

        function forget() {
            coordinator = null;
            tables = new Map();
            names = new Map();
            readAt = new Map();
            nameAsked = new Set();
            signature = '';
            positions = null;
        }

        /* The next call that is due: the coordinator's address, a table, a name. */
        function nextCall(now) {
            if (!coordinator)
                return async () => {
                    const config = await api.config();
                    coordinator = keyOf(config && config.bridgeid);
                };

            for (const key of built ? tablesToRead(built) : [coordinator]) {
                const at = readAt.get(key);

                if (at === undefined || now - at >= READ_AGAIN_MS)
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

            let call = api.hasKey() ? nextCall(Date.now()) : null;

            if (call) {
                asking = true;

                try {
                    await call();
                } catch {
                    call = null;        /* asked again in its turn */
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
