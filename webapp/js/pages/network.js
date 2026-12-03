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

   With a key, nothing is drawn until p4 has read the coordinator's table and every
   device's place, and the coordinator's, is known (or a call failed, or READY_MS passed),
   so the map comes in from the coordinator rather than as rows that then move, a pinned node where it was
   put; a table p4 has not read yet is asked again after UNREAD_AGAIN_MS. The nodes are
   laid out again only when the network's shape changed, its nodes, hops, links and pins:
   a name, an LQI or a table read again moves nothing.

   A node dropped, the coordinator's too, is pinned at once and its place kept by PUT
   …/position; one let go placed by the layout again. A PUT that fails puts the node back
   as it was, and says why in the tool bar.

   A device has one place, the map's and the plan's (places.js). The gateway's plan, not
   drawn, gives the places: read each time the page is shown, before the map is first
   drawn, its resource links and the lights' and sensors' uniqueids telling which device
   each mark is; a device bound to a mark and not pinned held at the mark, the coordinator
   not pinned at the gateway's mark. Each time the page is shown the places are read
   again, so a mark dragged on the plan is where the map shows its node. A gateway with no
   plan lays the map out about the coordinator. */

import * as view from '../views/network.js';
import {ApsStream} from '../aps.js';
import {buildNetwork, keyOf, layoutNetwork, tablesToRead} from '../network.js';
import {read} from '../grph.js';
import {bindingsOf, changeOf, createMissed, heardOf, isReachChange, listingOf, unreachableDevices, withChange,
        withDevices} from '../plan.js';
import {gatewayPlace, markPlaces} from '../places.js';
import {shownPlan} from './plan.js';

const READ_AGAIN_MS = 60000;
const UNREAD_AGAIN_MS = 10000;          /* p4 reads the coordinator's 30 s after its start */
const READY_MS = 45000;                 /* the map drawn without its links after this long */
const ASK_EVERY_MS = 300;               /* between two calls while some are due */
const IDLE_MS = 5000;                   /* between two looks when none is */

/* What the layout depends on: the nodes, their hops and parents, the links, the pins, a
   plan's places. */
function shapeOf(network, pins, planPlaces) {
    const places = (map) => [...map].map(([key, p]) => key + ':' + p.x + ':' + p.y).sort().join(',');
    return [network.coordinator || '',
            [...network.nodes.values()].map((node) => node.key + ':' + (node.hop ?? '') + ':' + (node.parent || '')).sort().join(','),
            [...network.links.keys()].sort().join(','), places(pins),
            planPlaces ? places(planPlaces.held) + '@' + planPlaces.origin.x + ':' + planPlaces.origin.y : ''].join(';');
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
        let planAsked = false;
        let planPlaces = null;          /* {held, origin}: a plan's places, null without one */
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
            onPin: (key, p) => place(key, p),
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

            const isOpen = built || isLate || !api.hasKey() || (isReady && pinsKnown() && planAsked);

            if ((parts === signature && built) || !isOpen)
                return;

            signature = parts;
            built = buildNetwork({devices, coordinator, tables, names, previous: built});
            layOut();
        }

        /* laid out again with what changed since the map was drawn, if it was */
        function layOutAgain() {
            if (built)
                layOut();
        }

        function layOut() {
            const next = shapeOf(built, pins, planPlaces);

            if (next !== shape || !positions) {
                shape = next;
                positions = layoutNetwork(built, positions, pins, planPlaces || {});
            }

            drawing.setNetwork(built, positions);
        }

        /* What has a place to ask for: the coordinator and every device of the snapshot, [{key, ieee}]. */
        function placeable() {
            return [...(coordinator ? [{key: coordinator, ieee: '0x' + coordinator}] : []),
                    ...(devices || []).map((device) => ({key: keyOf(device.ieee), ieee: device.ieee}))];
        }

        /* every one asked for its place */
        function pinsKnown() {
            return Array.isArray(devices) && placeable().every(({key}) => pinAsked.has(key));
        }

        /* A node pinned at p: drawn so at once, then kept. */
        async function place(key, p) {
            const before = pins.get(key) || null;
            const node = built && built.nodes.get(key);
            const ieee = node && (node.device ? node.device.ieee : node.kind === 'coordinator' ? '0x' + key : null);

            if (!ieee)
                return;

            pins.set(key, p);
            layOut();

            try {
                await api.pin(ieee, p.x, p.y);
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
            planAsked = false;
            planPlaces = null;
            known = new Map();
            heardFor = -1;
            drawUnreachable();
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

            /* the lights and the sensors: which device answers, and which a plan's mark is */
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

            /* the plan, its links and its devices' resources: its places; the plan itself is
               not drawn under the map */
            if (!planAsked)
                return async () => {
                    planAsked = true;
                    try {
                        const links = await api.resourceLinks();
                        const name = shownPlan(links);
                        const plan = read(await api.graphic(name));
                        const held = markPlaces(plan, withDevices(bindingsOf(links, name), known), known);
                        planPlaces = {held, origin: gatewayPlace(plan)};
                        layOutAgain();
                    } catch (failed) {
                        /* none: the map as without a plan; else asked again in its turn */
                        if (failed.status !== 404) {
                            planAsked = false;
                            throw failed;
                        }
                        planPlaces = null;
                        layOutAgain();
                    }
                };

            /* every place in one turn, one call after another: each is a lookup of p4's */
            const unasked = placeable().filter(({key}) => !pinAsked.has(key));

            if (unasked.length > 0)
                return async () => {
                    for (const {key, ieee} of unasked) {
                        pinAsked.add(key);

                        try {
                            const position = await api.position(ieee);

                            if (position && position.pinned && Number.isFinite(position.x) && Number.isFinite(position.y))
                                pins.set(key, {x: position.x, y: position.y});
                            else
                                pins.delete(key);
                        } catch (failed) {
                            /* asked again in its turn */
                            if (failed.status !== 404) {
                                pinAsked.delete(key);
                                throw failed;
                            }
                        }
                    }

                    layOutAgain();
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
                pinAsked = new Set();   /* the places read again: one moved on the plan is moved here, */
                planAsked = false;      /* and the plan's, a mark bound since or a plan put; */
                opened = 0;             /* the lights and sensors, as changes went by unheard */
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
