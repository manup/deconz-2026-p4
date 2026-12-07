/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The network as a map: the snapshot's devices, the
   neighbour tables asked of the REST API device by device, and the APS events of
   deCONZ v2's stream played on it.

   While the page is shown and the key holds, it asks the coordinator's IEEE address of
   GET /config, then the lights and the sensors, each device's place on the map once, each
   router's table, the nearest first, and each device's name once; then a table again once
   it is READ_AGAIN_MS old, as p4 reads them no faster. While the page is shown a socket asks
   for the APS events, with nothing to switch; hidden, or the browser's tab in the
   background, it is closed, so p4 makes none.

   A device whose lights and sensors say it is not reachable, as the plan reads them
   (plan.js), is drawn grey with its state "unreachable". The APS events' socket is deCONZ
   v2's stream, so its changes keep them, and a device that answers again is drawn as
   before at once; they are read again each time the socket opens, as changes went by
   unheard, and what it says while they are read is laid over them. Nothing is laid out
   again for it.

   With a key, nothing is drawn until p4 has read the coordinator's table (or a call
   failed, or READY_MS passed), so the map comes in from the coordinator rather than as
   rows that then move; a table p4 has not read yet is asked again after UNREAD_AGAIN_MS.
   The nodes are laid out again only when the network's shape changed, its nodes, hops
   and links: a name, an LQI or a table read again moves nothing.

   The layout places every node, about the coordinator: the map reads no pin and the
   plan's places none, and a node is not dragged. The Plan page keeps its pins. */

import * as view from '../views/network.js';
import {ApsStream} from '../aps.js';
import {buildNetwork, keyOf, layoutNetwork, tablesToRead} from '../network.js';
import {changeOf, createMissed, heardOf, isReachChange, listingOf, unreachableDevices, withChange} from '../plan.js';

const READ_AGAIN_MS = 60000;
const UNREAD_AGAIN_MS = 10000;          /* p4 reads the coordinator's 30 s after its start */
const READY_MS = 45000;                 /* the map drawn without its links after this long */
const ASK_EVERY_MS = 300;               /* between two calls while some are due */
const IDLE_MS = 5000;                   /* between two looks when none is */

/* What the layout depends on: the nodes, their hops and parents, the links. */
function shapeOf(network) {
    return [network.coordinator || '',
            [...network.nodes.values()].map((node) => node.key + ':' + (node.hop ?? '') + ':' + (node.parent || '')).sort().join(','),
            [...network.links.keys()].sort().join(',')].join(';');
}

export const page = {
    id: 'map',
    title: 'Map',

    create(root, context) {
        const api = context.api;
        const reducedMotion = window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null;
        let coordinator = null;
        let tables = new Map();
        let names = new Map();
        let readAt = new Map();         /* key → when its table was last asked for */
        let nameAsked = new Set();
        let known = new Map();          /* '/lights/8' → the resource as last heard */
        let opened = 0;                 /* the socket's openings since the page was shown */
        let heardFor = -1;              /* the opening the lights and sensors were read after; -1 none */
        const missed = createMissed();  /* what the socket says while they are read */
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
        let timer = null;
        let asking = false;

        const drawing = view.create(root.querySelector('#network'), {
            api,
            reducedMotion: () => Boolean(reducedMotion && reducedMotion.matches),
            onRenamed(key, name) {
                names.set(key, name);
                rebuild();
            },
        });

        const scheme = location.protocol === 'https:' ? 'wss:' : 'ws:';
        const aps = new ApsStream({
            url: scheme + '//' + location.host + '/',
            WebSocket,
            setTimeout: (run, ms) => setTimeout(run, ms),
            clearTimeout: (id) => clearTimeout(id),
            onEvent: (event) => drawing.play(event),
            /* opened again, the lights and sensors read again: changes went by unheard */
            onState(word) {
                drawing.streamState(word);
                if (word !== 'live')
                    return;
                opened++;
                if (shown && !asking) {
                    clearTimeout(timer);
                    ask();
                }
            },
            /* a light or a sensor changed, added or deleted; only whether one is reachable
               draws anything */
            onOther(json) {
                const change = changeOf(json);
                const listing = listingOf(json);

                if (change) {
                    missed.heard({change});
                    if (!known.has(change.address))
                        return;
                    known.set(change.address, withChange(known.get(change.address), change));
                    if (isReachChange(change))
                        drawUnreachable();
                } else if (listing) {
                    missed.heard({listing});
                    if (listing.resource)
                        known.set(listing.address, listing.resource);
                    else
                        known.delete(listing.address);
                    drawUnreachable();
                }
            },
        });

        function stream() {
            if (shown && !document.hidden)
                aps.start();
            else
                aps.stop();
        }

        document.addEventListener('visibilitychange', () => stream());

        /* the devices that do not answer, as the lights and sensors heard say */
        function drawUnreachable() {
            drawing.setUnreachable(unreachableDevices(known));
        }

        /* The network built again when what it is built from changed. */
        function rebuild() {
            const parts = [coordinator || '', (devices || []).map((d) => d.ieee + d.nwk + (Number.isFinite(d.lastheard) ? 'h' : ''))
                .join(','), [...tables.entries()].map(([k, t]) => k + (t.lastread || '')).join(','),
                           [...names.entries()].map(([k, n]) => k + n).join(',')].join(';');

            const isOpen = built || isLate || !api.hasKey() || isReady;

            if ((parts === signature && built) || !isOpen)
                return;

            signature = parts;
            built = buildNetwork({devices, coordinator, tables, names, previous: built});
            layOut();
        }

        function layOut() {
            const next = shapeOf(built);

            if (next !== shape || !positions) {
                shape = next;
                positions = layoutNetwork(built, positions);
            }

            drawing.setNetwork(built, positions);
        }

        function forget() {
            coordinator = null;
            tables = new Map();
            names = new Map();
            readAt = new Map();
            nameAsked = new Set();
            known = new Map();
            heardFor = -1;
            drawUnreachable();
            signature = '';
            shape = '';
            positions = null;
        }

        /* The next call that is due: the coordinator's address, the lights and sensors, a table, a name. */
        function nextCall(now) {
            if (!coordinator)
                return async () => {
                    const config = await api.config();
                    coordinator = keyOf(config && config.bridgeid);
                };

            /* the lights and the sensors: which device answers */
            if (heardFor !== opened)
                return async () => {
                    const since = missed.begin();
                    heardFor = opened;
                    try {
                        const [lights, sensors] = await Promise.all([api.lights(), api.sensors()]);
                        known = heardOf(lights, sensors, since);
                    } catch (failed) {
                        heardFor = -1;
                        throw failed;
                    } finally {
                        missed.end(since);
                    }
                    drawUnreachable();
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
                        let device;

                        try {
                            device = await api.device(node.device.ieee);
                        } catch (failed) {
                            /* asked again in its turn */
                            if (failed.status !== 404)
                                nameAsked.delete(node.key);
                            throw failed;
                        }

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
                opened = 0;             /* the lights and sensors read again, as changes went by unheard */
                heardFor = -1;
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
