/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A floor plan, its devices moving with their state.

   While the page is shown and the key holds, it reads the plan's file of the REST API
   and every file it names, the resource links that bind its instances, the lights and
   the sensors; then legacy's stream keeps each bound instance's inputs as its resources
   change. Shown again, or the stream opened again after it closed, the lights and the
   sensors are read again, as changes went by unheard; the plan, or a file it names, put or
   removed, the plan is read again. An event an instance sends from the
   user's gesture is asked of the REST API as its action says, a click on a light's
   picture switching the light; one a device's state sent asks nothing. Hidden, the stream
   is closed and no frame is painted.

   A device has one place, the map's and the plan's (places.js): a mark bound to a device is
   drawn at the device's pin when it is pinned, read with the plan and again each time the
   page is shown, so a node dragged on the map is where the plan shows it; a mark dropped on
   the plan pins its device there, as a node dropped on the map does.

   While the page is shown, and its browser tab is not in the background, a socket asks for
   the APS events, as the map's does, and each is played from the mark of its source's
   device to its destination's, by their network addresses in the snapshot, the
   coordinator's the gateway mark's. */

import * as view from '../views/plan.js';
import {read} from '../grph.js';
import {ChangeStream, bindingsOf, callsOf, inputsOf, isSwitchable, planFiles, summaryOf, withChange} from '../plan.js';
import {markDevices, marksOf, toMap, toPlan} from '../places.js';
import {ApsStream} from '../aps.js';
import {addressOf, keyOf} from '../network.js';

export const PLAN = 'plan/ground';

export const page = {
    id: 'plan',
    title: 'Plan',

    create(root, context) {
        const api = context.api;
        const say = context.say || (() => {});
        const known = new Map();        /* '/lights/8' → the resource as last heard */
        let bindings = new Map();       /* an instance's chain → the resources it follows */
        let loadedFor = -1;             /* the key's version the plan was read with */
        let loading = 0;                /* counted up each load: a load overtaken drops what it read */
        let isLoaded = false;
        let names = new Set([PLAN]);    /* the plan's and every file's it names; the plan's before it is read */
        let devices = new Map();        /* a bound mark's chain → its device's key */
        let gateway = null;             /* the gateway mark's chain */
        let snapshot = null;            /* the snapshot's devices, their network addresses */
        let byNwk = new Map();          /* a network address → the chain of its device's mark */
        let shown = false;

        const drawing = view.create(root.querySelector('#plan'), {
            reducedMotion: window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null,
            onEvent(chain, event, fromGesture) {
                if (!fromGesture)
                    return;
                for (const call of callsOf(event, bindings.get(chain.join('/')) || [], known))
                    api.put(call.path, call.body).catch((error) => say(error.message));
            },
            onPlace(chain, point) {
                const key = devices.get(chain);
                const p = toMap(point);
                if (key)
                    api.pin(key, Math.round(p.x), Math.round(p.y)).catch((error) => say(error.message));
            },
        });

        const inputsFor = (resources) => Object.assign({}, ...resources.map((r) => inputsOf(known.get(r))));

        /* One row a set of resources: its name, its state in the few words the map uses, and
           a light's switch; the same name and words under each mark that follows them. */
        function describe() {
            const rows = new Map();
            const labels = new Map();

            for (const resources of bindings.values()) {
                const key = resources.join(' ');
                const said = summaryOf(resources, known);
                if (rows.has(key) || !said)
                    continue;

                const name = said.name;
                for (const [chain, bound] of bindings)
                    if (bound.join(' ') === key)
                        labels.set(chain, said);
                const light = resources.find((r) => r.startsWith('/lights/') && isSwitchable(known.get(r)));
                const on = light && known.get(light).state.on;
                const action = light ? (on ? 'Switch off' : 'Switch on') : null;

                rows.set(key, {key, text: said.state ? name + ', ' + said.state : name, action,
                               label: action ? action + ' ' + name : null,
                               onAction: light ? () => api.put(light + '/state', {on: !on}).catch((e) => say(e.message)) : null});
            }

            drawing.describe([...rows.values()]);
            drawing.setLabels(labels);
        }

        function feed() {
            for (const [key, resources] of bindings)
                drawing.setInputs(key, inputsFor(resources));
            describe();
        }

        /* The lights and the sensors as they are now. */
        async function hear() {
            const [lights, sensors] = await Promise.all([api.lights(), api.sensors()]);
            known.clear();
            for (const [id, light] of Object.entries(lights || {}))
                known.set('/lights/' + id, light);
            for (const [id, sensor] of Object.entries(sensors || {}))
                known.set('/sensors/' + id, sensor);
        }

        /* Each bound device's pin, as the plan's marks' places; a device not pinned at its
           mark's point. */
        async function readPlaces() {
            const places = new Map();

            for (const [chain, key] of devices) {
                try {
                    const p = await api.position(key);
                    if (p && p.pinned && Number.isFinite(p.x) && Number.isFinite(p.y))
                        places.set(chain, toPlan(p));
                } catch (failed) {
                    if (failed.status !== 404)
                        throw failed;
                }
            }

            drawing.setPlaces(places);
        }

        /* Each network address the snapshot knows, by its device, to that device's mark. */
        function index() {
            const chains = new Map([...devices].map(([chain, key]) => [key, chain]));
            byNwk = new Map(gateway ? [[0, gateway]] : []);

            for (const device of snapshot || []) {
                const chain = chains.get(keyOf(device.ieee));
                const nwk = addressOf(device.nwk);
                if (chain && nwk !== null)
                    byNwk.set(nwk, chain);
            }
        }

        const aps = new ApsStream({
            url: (location.protocol === 'https:' ? 'wss:' : 'ws:') + '//' + location.host + '/',
            WebSocket,
            setTimeout: (run, ms) => setTimeout(run, ms),
            clearTimeout: (id) => clearTimeout(id),
            onEvent(event) {
                if (event.src === event.dst)
                    return;
                const from = byNwk.get(event.src) ?? null;
                const to = event.isGroup ? null : byNwk.get(event.dst) ?? null;
                if (from !== null && to !== null)
                    drawing.play({at: event.at, from, to, isOk: event.isOk});
                else if (from !== null || to !== null)
                    drawing.play({at: event.at, from: from ?? to, to: null, isOk: event.isOk});
            },
            onState(word) {
                if (word === 'live')
                    drawing.replay();
            },
        });

        function streamAps() {
            if (shown && !document.hidden)
                aps.start();
            else
                aps.stop();
        }

        document.addEventListener('visibilitychange', streamAps);

        async function refresh() {
            if (!isLoaded)
                return;
            try {
                await hear();
                await readPlaces();
                feed();
            } catch (error) {
                say(error.message);
            }
        }

        const stream = new ChangeStream({
            url: (location.protocol === 'https:' ? 'wss:' : 'ws:') + '//' + location.host + '/',
            WebSocket,
            setTimeout: (run, ms) => setTimeout(run, ms),
            clearTimeout: (id) => clearTimeout(id),
            onReopen: refresh,
            onGraphic(name) {
                if (names.has(name))
                    load();
            },
            onChange(change) {
                if (!known.has(change.address))
                    return;
                known.set(change.address, withChange(known.get(change.address), change));
                for (const [key, resources] of bindings) {
                    if (resources.includes(change.address))
                        drawing.setInputs(key, inputsFor(resources));
                }
                describe();
            },
        });

        /* The plan and every file it names. */
        async function files() {
            const found = await planFiles((name) => api.graphic(name).then(read), PLAN);
            names = found.names;
            return found;
        }

        async function load() {
            const mine = ++loading;
            loadedFor = api.version();
            isLoaded = false;

            if (!api.hasKey()) {
                drawing.say('The plan is read with the REST API’s key.');
                return;
            }

            try {
                const {plan, resolve} = await files();
                const links = await api.resourceLinks();
                await hear();

                if (mine !== loading)
                    return;

                bindings = bindingsOf(links, PLAN);
                devices = markDevices(plan, bindings, known);
                gateway = (marksOf(plan).find((m) => m.item.file === 'mark/gateway') || {}).chain || null;
                index();
                drawing.say('');
                drawing.load(plan, resolve);
                drawing.setDraggable(devices.keys());
                await readPlaces();
                isLoaded = true;
                feed();
            } catch (error) {
                if (mine === loading)
                    drawing.say(error.status === 404 ? 'This gateway keeps no plan yet.' :
                        'The plan could not be read: ' + error.message);
            }
        }

        return {
            update(state) {
                if (state && state.devices !== snapshot) {
                    snapshot = state.devices;
                    index();
                }
                if (loadedFor !== api.version())
                    load();
            },
            show() {
                shown = true;
                drawing.show();
                stream.start();
                streamAps();
                if (loadedFor !== api.version())
                    load();
                else
                    refresh();
            },
            hide() {
                shown = false;
                drawing.hide();
                stream.stop();
                streamAps();
            },
        };
    },
};
