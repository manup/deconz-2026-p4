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
   the plan pins its device there, as a node dropped on the map does. The gateway mark is
   the coordinator's, by GET /config's bridge id, and is moved and let go as a device's
   mark is.

   While the page is shown, and its browser tab is not in the background, a socket asks for
   the APS events, as the map's does, and each is played from the mark of its source's
   device to its destination's, by their network addresses in the snapshot, the
   coordinator's the gateway mark's.

   A mark chosen on the plan shows its device's panel beside it, the map's (device-panel.js):
   its state, its controls, its name to change, its pin to let go; with none chosen the panel
   counts the plan's devices. The names on the plan are shown or hidden by a toggle under
   it, kept in the browser. */

import * as view from '../views/plan.js';
import {read} from '../grph.js';
import {ChangeStream, bindingsOf, callsOf, inputsOf, isSwitchable, planFiles, summaryOf, withChange} from '../plan.js';
import {markDevices, marksOf, toMap, toPlan} from '../places.js';
import {ApsStream} from '../aps.js';
import {addressOf, keyOf} from '../network.js';
import {h, setText} from '../dom.js';
import {count} from '../format.js';
import {createLoader} from '../views/device-controls.js';
import {devicePanel} from '../views/device-panel.js';

const NAMES_KEY = 'p4.plan.names';

/* The browser's stored choice of names; true when it keeps none or cannot be read. */
function namesStored() {
    try {
        return window.localStorage.getItem(NAMES_KEY) !== 'hidden';
    } catch {
        return true;
    }
}

function storeNames(isShown) {
    try {
        window.localStorage.setItem(NAMES_KEY, isShown ? 'shown' : 'hidden');
    } catch {
        /* a private window: the choice lasts the page */
    }
}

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
        let coordinator = null;         /* the coordinator's key, as /config names it */
        let snapshot = null;            /* the snapshot's devices, their network addresses */
        let byNwk = new Map();          /* a network address → the chain of its device's mark */
        let lastState = null;
        let shown = false;
        let chosen = null;              /* the chosen mark's chain */
        let panel = null;               /* its device's panel, null for the plan's counts */
        let panelFor = '';              /* what the panel was built for: the chain, its device, whether heard */
        let places = new Map();         /* the marks' pins as last read, by chain */
        const dropped = new Map();      /* marks dropped whose PUT is not answered yet: their points, by chain */
        const loader = createLoader(api);

        const drawing = view.create(root.querySelector('#plan'), {
            reducedMotion: window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null,
            onEvent(chain, event, fromGesture) {
                if (!fromGesture)
                    return;
                for (const call of callsOf(event, bindings.get(chain.join('/')) || [], known))
                    api.put(call.path, call.body).catch((error) => say(error.message));
            },
            /* pinned where it is dropped, kept over any read until the PUT is answered; put
               back where it was when the PUT fails, as the map puts a node back */
            onPlace(chain, point) {
                const key = placedKey(chain);
                const p = toMap(point);
                if (!key)
                    return;

                const before = places.get(chain);
                places.set(chain, point);
                dropped.set(chain, point);
                drawPanel();
                api.pin(key, Math.round(p.x), Math.round(p.y))
                    .catch((error) => {
                        if (before)
                            places.set(chain, before);
                        else
                            places.delete(chain);
                        say('Plan: ' + error.message);
                    })
                    .finally(() => {
                        if (dropped.get(chain) === point)
                            dropped.delete(chain);
                        drawing.setPlaces(places);
                        drawPanel();
                    });
            },
            onSelect(chain) {
                chosen = chain;
                panel = null;
                drawPanel();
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

                const chain = [...bindings].find(([, bound]) => bound.join(' ') === key)[0];
                rows.set(key, {key, text: said.state ? name + ', ' + said.state : name, action,
                               onChoose() {
                                   chosen = chain;
                                   panel = null;
                                   drawing.select(chain);
                                   drawPanel();
                               },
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

        /* The key a mark places: its device's, or the coordinator's for the gateway mark; null for none. */
        function placedKey(chain) {
            return devices.get(chain) || (chain !== null && chain === gateway ? coordinator : null);
        }

        /* The marks that place something: chain → key. */
        function placedMarks() {
            return new Map([...devices, ...(gateway && coordinator ? [[gateway, coordinator]] : [])]);
        }

        /* Each placed mark's pin, as the plan's marks' places; one not pinned at its mark's point. */
        async function readPlaces(isCurrent = () => true) {
            const read = new Map();

            /* one whose place cannot be read keeps the one it had */
            for (const [chain, key] of placedMarks()) {
                try {
                    const p = await api.position(key);
                    if (p && p.pinned && Number.isFinite(p.x) && Number.isFinite(p.y))
                        read.set(chain, toPlan(p));
                } catch {
                    if (places.has(chain))
                        read.set(chain, places.get(chain));
                }
            }

            if (!isCurrent())
                return;

            for (const [chain, point] of dropped)
                read.set(chain, point);

            places = read;
            drawing.setPlaces(places);
            drawPanel();
        }

        /* the names' toggle under the plan */
        const namesButton = h('button', {type: 'button', class: 'tool', 'aria-pressed': 'true'},
                              h('span', {class: 'tool-mark', 'aria-hidden': 'true'}), 'Names');
        namesButton.addEventListener('click', () => {
            const isShown = namesButton.getAttribute('aria-pressed') !== 'true';
            namesButton.setAttribute('aria-pressed', String(isShown));
            drawing.setNames(isShown);
            storeNames(isShown);
        });
        drawing.tools.append(namesButton);
        namesButton.setAttribute('aria-pressed', String(namesStored()));
        drawing.setNames(namesStored());

        function deviceOf(key) {
            return (snapshot || []).find((device) => keyOf(device.ieee) === key) || null;
        }

        /* The plan's counts: its devices, those of them heard, the lights on. */
        function countsPanel() {
            const lights = [...new Set([...bindings.values()].flat())].filter((r) => r.startsWith('/lights/') && known.has(r));
            const on = lights.filter((r) => known.get(r).state && known.get(r).state.on === true).length;
            const row = (term, value) => [h('dt', {}, term), h('dd', {class: 'mono'}, value)];
            return [h('h3', {class: 'net-panel-title'}, 'The plan'),
                    h('dl', {class: 'net-facts'}, row('Devices', count(devices.size)), row('Lights on', count(on)))];
        }

        /* The chosen mark's device's panel, built when another is chosen and drawn again with
           each snapshot; the plan's counts with none chosen. */
        function drawPanel() {
            const key = (chosen && devices.get(chosen)) || null;
            const isGateway = chosen !== null && chosen === gateway;
            const device = key ? deviceOf(key) : null;
            const builtFor = [chosen, key, Boolean(device)].join('|');

            /* none chosen, or a mark of no device: the plan's counts */
            if (!chosen || (!key && !isGateway)) {
                panel = null;
                drawing.panel.replaceChildren(...countsPanel());
                return;
            }

            /* built again when the mark's device, or whether the snapshot has it, changed */
            if (!panel || panelFor !== builtFor) {
                const said = summaryOf(bindings.get(chosen) || [], known);
                panelFor = builtFor;
                panel = devicePanel({
                    api, loader,
                    model: {name: isGateway ? 'Coordinator' : (said && said.name) || '', isCoordinator: isGateway, device,
                            sub: device ? [device.model, device.manufacturer].filter(Boolean).join(' · ') : ''},
                    onClose() {
                        chosen = null;
                        panel = null;
                        drawing.select(null);
                        drawPanel();
                        drawing.focusList();
                    },
                    onUnpin() {
                        api.unpin(placedKey(chosen)).then(() => readPlaces()).catch((error) => say(error.message));
                    },
                    onRenamed: () => refresh(),
                });
                drawing.panel.replaceChildren(...panel.elements);
            }

            panel.setPinned(places.has(chosen));
            panel.draw(performance.now(), device, {t: lastState ? lastState.t : null});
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
                /* without /config the plan is drawn all the same, its gateway mark not moved */
                const [links, config] = await Promise.all([api.resourceLinks(), api.config().catch(() => null)]);
                await hear();

                if (mine !== loading)
                    return;

                bindings = bindingsOf(links, PLAN);
                devices = markDevices(plan, bindings, known);
                gateway = (marksOf(plan).find((m) => m.item.file === 'mark/gateway') || {}).chain || null;
                coordinator = keyOf(config && config.bridgeid);
                index();

                /* the places read before the plan is drawn, so no mark jumps to its pin */
                await readPlaces(() => mine === loading);
                if (mine !== loading)
                    return;

                drawing.say('');
                drawing.load(plan, resolve);
                drawing.setDraggable(placedMarks().keys());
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
                lastState = state;
                if (state && state.devices !== snapshot) {
                    snapshot = state.devices;
                    index();
                    drawPanel();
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
