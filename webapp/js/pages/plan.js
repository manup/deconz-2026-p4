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

   A device of the snapshot with sub-devices that the plan's file has no mark for is read
   as well: its pin, and by GET /devices/<uniqueid> its name and its sub-devices, asked
   again when the snapshot counts others for it and each time the page is shown. Pinned,
   it is drawn at its pin with the mark of its first sub-device's type, added to the plan
   as read and never written to its file, following every light and sensor of the device;
   else it is a row of the devices not on the plan, until it is dragged onto the plan or
   placed in the middle of the view, and pinned there as a mark dropped is. Rows and marks
   come and go with the snapshot and with the lights and sensors the stream says are added
   or deleted. Nothing is placed unasked.

   While the page is shown, and its browser tab is not in the background, a socket asks for
   the APS events, as the map's does, and each is played from the mark of its source's
   device to its destination's, by their network addresses in the snapshot, the
   coordinator's the gateway mark's.

   A mark chosen on the plan shows its device's panel over the plan's edge, the map's
   (device-panel.js): its state, its controls, its name to change; with none chosen there is
   no panel. The names on the plan are shown or hidden by the view's toggle, the choice kept
   in the browser. */

import * as view from '../views/plan.js';
import {read} from '../grph.js';
import {ChangeStream, bindingsOf, callsOf, inputsOf, isLit, isSwitchable, planFiles, summaryOf,
        withChange} from '../plan.js';
import {DEVICE_MARK, MARK_FILES, PINNED_ID, deviceResources, markDevices, marksOf, toMap, toPlan, unmarkedOf, unmarkedPlaces,
        withMarks} from '../places.js';
import {ApsStream} from '../aps.js';
import {addressOf, keyOf, nwkText} from '../network.js';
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
        let fileDoc = null;             /* the plan as its file has it */
        let drawnPlan = null;           /* as drawn: a mark added for each device pinned that the file has none for */
        let resolveFile = null;         /* a file the plan names, or a mark's, by name */
        let fileBindings = new Map();   /* a file instance's chain → the resources its links bind it to */
        let bindings = new Map();       /* an instance's chain → the resources it follows, an added mark's too */
        let loadedFor = -1;             /* the key's version the plan was read with */
        let loading = 0;                /* counted up each load: a load overtaken drops what it read */
        let isLoaded = false;
        let names = new Set([PLAN]);    /* the plan's and every file's it names; the plan's before it is read */
        let fileDevices = new Map();    /* a file mark's chain → its device's key */
        let devices = new Map();        /* a bound mark's chain → its device's key, an added mark's too */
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
        let pins = new Map();           /* a device the file has no mark for → its pin, a point of the plan */
        let pinAsked = new Set();       /* those whose pin was read */
        const infos = new Map();        /* those → {count, name, subdevices, isStale}: GET /devices/<uniqueid>, count the snapshot's then */
        const ids = new Map();          /* a device → the id of the mark added for it, the same for the page's life */
        let added = null;               /* the marks added, device and file, as the plan was last made */
        let rowsSaid = '';              /* the devices not on the plan, as last shown */
        let snapshotSaid = '';          /* the devices without a mark and their sub-devices' counts, as last read */
        let isDiscovering = false;
        let isDiscoverAgain = false;
        const loader = createLoader(api);

        const drawing = view.create(root.querySelector('#plan'), {
            reducedMotion: window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null,
            onEvent(chain, event, fromGesture) {
                if (!fromGesture)
                    return;
                for (const call of callsOf(event, bindings.get(chain.join('/')) || [], known))
                    api.put(call.path, call.body).catch((error) => say(error.message));
            },
            onPlace(chain, point) {
                const key = placedKey(chain);
                if (key)
                    pin(chain, key, point);
            },
            /* a device not on the plan dropped on it, or placed in the middle of the view */
            onPin(key, point) {
                if (unmarkedPlaces(unmarked(), pins, infos, nameless).rows.some((row) => row.key === key))
                    pin(String(idOf(key)), key, point);
            },
            onSelect(chain) {
                chosen = chain;
                panel = null;
                drawPanel();
            },
            onNames: storeNames,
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
                        labels.set(chain, Object.assign({isLit: isLit(resources, known)}, said));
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

        /* The id of the mark added for a device. */
        function idOf(key) {
            if (!ids.has(key))
                ids.set(key, PINNED_ID + ids.size);
            return ids.get(key);
        }

        /* The devices of the snapshot the file has no mark for, by key. */
        function unmarked() {
            return unmarkedOf(snapshot, coordinator, new Set(fileDevices.values()));
        }

        /* A device of no name named as the map names its node: by its model, else its network
           address. */
        function nameless(key) {
            const device = deviceOf(key);
            return (device && device.model) || nwkText(device ? addressOf(device.nwk) : null);
        }

        /* A device's pin as a point of the plan; null when it is not pinned. */
        async function pinOf(key) {
            const p = await api.position(key);
            return p && p.pinned && Number.isFinite(p.x) && Number.isFinite(p.y) ? toPlan(p) : null;
        }

        /* Each file mark's pin, as the plan's marks' places, one not pinned at its mark's
           point; and the pin of each device the file has no mark for. */
        async function readPlaces(isCurrent = () => true) {
            const read = new Map();
            const pinned = new Map();
            const fileMarks = new Map([...fileDevices, ...(gateway && coordinator ? [[gateway, coordinator]] : [])]);

            /* one whose place cannot be read keeps the one it had */
            for (const [chain, key] of fileMarks) {
                try {
                    const point = await pinOf(key);
                    if (point)
                        read.set(chain, point);
                } catch {
                    if (places.has(chain))
                        read.set(chain, places.get(chain));
                }
            }

            for (const key of unmarked()) {
                try {
                    const point = await pinOf(key);
                    pinAsked.add(key);
                    if (point)
                        pinned.set(key, point);
                } catch {
                    if (pins.has(key))
                        pinned.set(key, pins.get(key));
                }
            }

            if (!isCurrent())
                return;

            for (const [chain, point] of dropped) {
                if (fileMarks.has(chain))
                    read.set(chain, point);
                else if (devices.has(chain))
                    pinned.set(devices.get(chain), point);
            }

            places = read;
            pins = pinned;
            arrange();
        }

        /* A mark's device pinned at point, its mark drawn there at once and kept over any read
           until the PUT is answered; put back where it was when the PUT fails, as the map puts
           a node back, a device the file has no mark for a row again. */
        function pin(chain, key, point) {
            const isAdded = !fileDevices.has(chain) && chain !== gateway;
            const before = places.get(chain);
            const pinBefore = pins.get(key);
            const p = toMap(point);

            places.set(chain, point);
            dropped.set(chain, point);
            if (isAdded) {
                pins.set(key, point);
                arrange();
            } else {
                drawPanel();
            }

            api.pin(key, Math.round(p.x), Math.round(p.y))
                .catch((error) => {
                    if (before)
                        places.set(chain, before);
                    else
                        places.delete(chain);
                    if (isAdded && pinBefore)
                        pins.set(key, pinBefore);
                    else if (isAdded)
                        pins.delete(key);
                    say('Plan: ' + error.message);
                })
                .finally(() => {
                    if (dropped.get(chain) === point)
                        dropped.delete(chain);
                    if (isAdded)
                        arrange();
                    drawing.setPlaces(places);
                    drawPanel();
                });
        }

        /* A device's name and sub-devices as GET /devices/<uniqueid> gives them, count the
           snapshot's now; one that cannot be read has none, or keeps what was read before. */
        async function readInfo(key, count) {
            try {
                const device = await api.device(key);
                return {count, name: typeof device.name === 'string' ? device.name : '', isStale: false,
                        subdevices: Array.isArray(device.subdevices) ? device.subdevices.filter(Boolean) : []};
            } catch (error) {
                const before = infos.get(key);
                return before && error.status !== 404 ? {...before, count, isStale: false} :
                    {count, name: '', subdevices: [], isStale: false};
            }
        }

        /* Each device's count of sub-devices, as the snapshot says it. */
        function counts() {
            return new Map((snapshot || []).map((device) => [keyOf(device.ieee), (device.values || []).length]));
        }

        /* The devices the file has no mark for and their sub-devices' counts. */
        function snapshotKey() {
            const count = counts();
            return unmarked().map((key) => key + ':' + count.get(key)).join(',');
        }

        /* Each device the file has no mark for read as it is not yet: its pin once, its name and
           sub-devices when not read, read stale, or the snapshot counts others; the lights and
           the sensors heard again when a sub-device is one not heard. Then arranged. One run at
           a time, run again when asked meanwhile. */
        async function discover() {
            if (isDiscovering) {
                isDiscoverAgain = true;
                return;
            }

            isDiscovering = true;
            const version = api.version();

            try {
                do {
                    isDiscoverAgain = false;
                    const count = counts();
                    let isUnheard = false;

                    for (const key of unmarked()) {
                        if (!pinAsked.has(key)) {
                            try {
                                const point = await pinOf(key);
                                pinAsked.add(key);
                                if (point && !dropped.has(String(idOf(key))))
                                    pins.set(key, point);
                            } catch {
                                /* asked again with the next change */
                            }
                        }

                        const info = infos.get(key);
                        if (!info || info.isStale || info.count !== count.get(key)) {
                            const next = await readInfo(key, count.get(key));
                            const heard = new Set([...known.values()].map((r) => r.uniqueid));
                            isUnheard = isUnheard || next.subdevices.some((sub) => !heard.has(sub.uniqueid));
                            infos.set(key, next);
                        }
                    }

                    if (api.version() !== version)
                        return;
                    if (isUnheard)
                        await hear();
                    arrange();
                } while (isDiscoverAgain);
            } catch (error) {
                say('Plan: ' + error.message);
            } finally {
                isDiscovering = false;
            }
        }

        /* What the plan shows of the devices its file has no mark for: a mark at each one's
           pin, the plan made again when they or their files change, each following its
           device's lights and sensors; the rest as rows not on the plan. The bindings, the
           devices, the places and the draggable marks with them. */
        function arrange() {
            if (!fileDoc)
                return;

            const {marks, rows} = unmarkedPlaces(unmarked(), pins, infos, nameless);
            const own = marks.map((m) => ({...m, id: idOf(m.key), file: resolveFile(m.file) ? m.file : DEVICE_MARK}));
            const signature = own.map((m) => m.key + '=' + m.file).join(',');

            bindings = new Map([...fileBindings,
                                ...own.map((m) => [String(m.id), deviceResources(m.key, known, infos.get(m.key).subdevices)])]);
            devices = new Map([...fileDevices, ...own.map((m) => [String(m.id), m.key])]);
            for (const chain of [...places.keys()].filter((c) => Number(c) >= PINNED_ID && !devices.has(c)))
                places.delete(chain);
            for (const m of own)
                places.set(String(m.id), m.at);
            index();

            if (signature !== added) {
                added = signature;
                drawnPlan = withMarks(fileDoc, own);
                if (isLoaded)
                    drawing.extend(drawnPlan);
            }

            const said = isLoaded ? rows.map((row) => row.key + '=' + row.name).join(',') : '';
            if (said !== rowsSaid) {
                rowsSaid = said;
                drawing.setUnplaced(isLoaded ? rows : []);
            }

            if (!isLoaded)
                return;

            drawing.setPlaces(places);
            drawing.setDraggable(placedMarks().keys());
            feed();
            drawPanel();
        }

        drawing.setNames(namesStored());

        function deviceOf(key) {
            return (snapshot || []).find((device) => keyOf(device.ieee) === key) || null;
        }

        /* The chosen mark's device's panel, built when another is chosen and drawn again with
           each snapshot; none with none chosen. */
        function drawPanel() {
            const key = (chosen && devices.get(chosen)) || null;
            const isGateway = chosen !== null && chosen === gateway;
            const device = key ? deviceOf(key) : null;
            const builtFor = [chosen, key, Boolean(device)].join('|');

            /* none chosen, or a mark of no device: no panel */
            if (!chosen || (!key && !isGateway)) {
                panel = null;
                drawing.panel.replaceChildren();
                drawing.showPanel(false);
                return;
            }

            drawing.showPanel(true);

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
                        drawing.focusPlan();
                    },
                    onRenamed: () => refresh(),
                });
                drawing.panel.replaceChildren(...panel.elements);
            }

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
            } catch (error) {
                say(error.message);
            }
            for (const info of infos.values())
                info.isStale = true;
            discover();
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
            /* a light or a sensor added or deleted: what each mark follows made again */
            onListing(listing) {
                if (listing.resource)
                    known.set(listing.address, listing.resource);
                else if (!known.delete(listing.address))
                    return;
                arrange();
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

        /* The plan and every file it names, and every mark a device may be drawn with. */
        async function files() {
            const found = await planFiles((name) => api.graphic(name).then(read), PLAN, MARK_FILES);
            names = found.names;
            return found;
        }

        async function load() {
            const mine = ++loading;
            if (loadedFor !== api.version()) {
                infos.clear();
                pins = new Map();
                pinAsked = new Set();
            }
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

                fileDoc = plan;
                resolveFile = resolve;
                added = null;
                fileBindings = bindingsOf(links, PLAN);
                fileDevices = markDevices(plan, fileBindings, known);
                bindings = fileBindings;
                devices = fileDevices;
                gateway = (marksOf(plan).find((m) => m.item.file === 'mark/gateway') || {}).chain || null;
                coordinator = keyOf(config && config.bridgeid);
                index();

                /* the places read before the plan is drawn, so no mark jumps to its pin */
                await readPlaces(() => mine === loading);
                if (mine !== loading)
                    return;

                drawing.say('');
                drawing.load(drawnPlan, resolve);
                isLoaded = true;
                arrange();
                snapshotSaid = snapshotKey();
                discover();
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
                    /* a device without a mark come or gone, or its sub-devices counted anew */
                    const said = isLoaded ? snapshotKey() : '';
                    if (said !== snapshotSaid) {
                        snapshotSaid = said;
                        discover();
                    }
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
