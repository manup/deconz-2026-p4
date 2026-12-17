/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A floor plan, its devices moving with their state: the page reads the plan's file and
   every file it names in the colour theme's drawing style, the resource links that bind its
   instances, and the lights and the sensors, which deCONZ v2's stream then keeps; it places
   each device at its one place, the map's and the plan's, plays the APS events from mark to
   mark, and shows a chosen mark's device's panel. The pins are plan-places.js's. */

import * as view from '../views/plan.js';
import {read} from '../grph.js';
import {ChangeStream, DEFAULT_PLAN, bindingsOf, pictureDevices, callsOf, changesOfAnswer, devicesBound, devicesBoundElsewhere, planShown, plansOf, withDevices, createMissed, heardOf, inputsFor, isDrawnOn, isLit, isSwitchable, isUnreachable,
        createGraphicFiles, planFiles, summaryOf, withChange} from '../plan.js';
import {DEVICE_MARK, MARK_FILES, deviceResources, markDevices, marksOf, withMarks} from '../places.js';
import {createPlanPlaces} from '../plan-places.js';
import {ApsStream} from '../aps.js';
import {addressOf, deviceName, keyOf} from '../network.js';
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

const PLAN_KEY = 'p4.plan.file';

/* The plan chosen last on this browser, '' when none. */
function planStored() {
    try {
        return window.localStorage.getItem(PLAN_KEY) || '';
    } catch {
        return '';
    }
}

function storePlan(file) {
    try {
        window.localStorage.setItem(PLAN_KEY, file);
    } catch {
        /* a private window: the choice lasts the page */
    }
}

/* The drawing style the colour theme names, '' for the library's own. */
function graphicStyle() {
    return document.documentElement.dataset.graphicStyle || '';
}

/* The plan the page shows of the resource links: the one chosen last while it is one,
   else the first a link names, else the plan p4 ships. */
export function shownPlan(links) {
    return planShown(plansOf(links), planStored());
}

export const page = {
    id: 'plan',
    title: 'Plan',

    create(root, context) {
        const api = context.api;
        const say = context.say || (() => {});
        const known = new Map();        /* '/lights/8' → the resource as last heard */
        const missed = createMissed();  /* what the stream says while the lights and sensors are read */
        let fileDoc = null;             /* the plan as its file has it */
        let resolveFile = null;         /* a file the plan names, or a mark's, by name */
        let allLinks = {};              /* every resource link, as last read */
        let fileLinks = new Map();      /* a file instance's chain → what its links bind it to, devices among them */
        let fileBindings = new Map();   /* the same, each device's lights and sensors in its place */
        let bindings = new Map();       /* an instance's chain → the resources it follows, an added mark's too */
        let loadedFor = -1;             /* the key's version the plan was read with */
        let loading = 0;                /* counted up each load: a load overtaken drops what it read */
        let isLoaded = false;
        let planName = DEFAULT_PLAN;    /* the file shown as the plan */
        let names = new Set([planName]); /* the plan's and every file's it names; the plan's before it is read */
        let fileDevices = new Map();    /* a file mark's chain → its device's key */
        let devices = new Map();        /* a bound mark's chain → its device's key, an added mark's too */
        let pictures = new Map();       /* a file's picture of a device, bound but no mark → its first device's key */
        let gateway = null;             /* the gateway mark's chain */
        let coordinator = null;         /* the coordinator's key, as /config names it */
        let snapshot = null;            /* the snapshot's devices, their network addresses */
        let byNwk = new Map();          /* a network address → the chain of its device's mark */
        let lastState = null;
        let shown = false;
        let chosen = null;              /* the chosen mark's chain */
        let panel = null;               /* its device's panel, null for the plan's counts */
        let panelFor = '';              /* what the panel was built for: the chain, its device, whether heard */
        let addedSignature = null;      /* the marks added, device and file, as the plan was last made */
        let rowsSignature = '';         /* the devices not on the plan, as last shown */
        let style = graphicStyle();     /* the drawing style the files were read in */
        let isRestyleDue = false;       /* another style named while the page was hidden */
        let filesFor = -1;              /* the key's version the kept files were read with */
        const loader = createLoader(api);
        const graphicFiles = createGraphicFiles((name, inStyle) => api.graphic(name, inStyle).then(read));

        const places = createPlanPlaces({
            api,
            onChange({isAnswered}) {
                if (isAnswered && isUnheard())
                    hear().then(arrange, (error) => say(error.message));
                else
                    arrange();
            },
            onRefused: (error) => say('Plan: ' + error.message),
        });

        const drawing = view.create(root.querySelector('#plan'), {
            reducedMotion: window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null,
            onEvent(chain, event, fromGesture) {
                if (!fromGesture)
                    return;
                for (const call of callsOf(event, bindings.get(chain.join('/')) || [], known))
                    put(call.path, call.body);
            },
            onPlace(chain, point) {
                const key = placedKey(chain);
                if (key)
                    places.pin(key, point);
            },
            /* a device not on the plan dropped on it, or placed by Enter in the middle of the
               view: whether it was */
            onPin(key, point) {
                const row = places.arranged(nameless).rows.find((r) => r.key === key);
                if (!row)
                    return false;
                places.pin(key, point);
                drawing.announce(row.name + ' placed on the plan');
                return true;
            },
            onSelect(chain) {
                chosen = chain;
                panel = null;
                drawPanel();
            },
            onNames: storeNames,
            onPlan(file) {
                storePlan(file);
                load();
            },
        });

        /* One row a set of resources: its name, its state in the few words the map uses, and
           a light's switch; the same name under each mark that follows them, and the words
           but "on" where the mark shows it and another word remains. */
        function describe() {
            const rows = new Map();
            const labels = new Map();

            for (const resources of bindings.values()) {
                const key = resources.join(' ');
                const said = summaryOf(resources, known);
                if (rows.has(key) || !said)
                    continue;

                const name = said.name;
                const under = summaryOf(resources, known, true);
                for (const [chain, bound] of bindings)
                    if (bound.join(' ') === key)
                        labels.set(chain, Object.assign({isLit: isLit(resources, known)}, under));
                const light = resources.find((r) => r.startsWith('/lights/') && isSwitchable(known.get(r)));
                const on = light && isDrawnOn(light, resources, known);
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
                               onAction: light ? () => put(light + '/state', {on: !on}) : null});
            }

            drawing.describe([...rows.values()]);
            drawing.setLabels(labels);
        }

        function feed() {
            for (const [key, resources] of bindings)
                drawing.setInputs(key, inputsFor(resources, known));
            describe();
        }

        /* The lights and the sensors as they are now, what the stream said while they were
           read laid over them. */
        async function hear() {
            const since = missed.begin();

            try {
                const [lights, sensors] = await Promise.all([api.lights(), api.sensors()]);
                const heard = heardOf(lights, sensors, since);
                known.clear();
                for (const [address, resource] of heard)
                    known.set(address, resource);
            } finally {
                missed.end(since);
            }
        }

        /* Whether a device answered has a sub-device not among the lights and sensors heard. */
        function isUnheard() {
            const heard = new Set([...known.values()].map((resource) => resource.uniqueid));
            return places.arranged(nameless).marks.some((m) => m.subdevices.some((sub) => !heard.has(sub.uniqueid)));
        }

        /* The key a mark places: its device's, or the coordinator's for the gateway mark; null for none. */
        function placedKey(chain) {
            return devices.get(chain) || (chain !== null && chain === gateway ? coordinator : null);
        }

        /* The marks that place something: chain → key. */
        function placedMarks() {
            return new Map([...devices, ...(gateway && coordinator ? [[gateway, coordinator]] : [])]);
        }

        const nameless = (key) => deviceName('', deviceOf(key));

        /* The devices of the file's marks as the lights and sensors heard now say them, and the
           network as plan-places.js reads it. */
        function bindFile() {
            fileBindings = withDevices(fileLinks, known);
            fileDevices = markDevices(fileDoc, fileBindings, known);
            pictures = pictureDevices(fileBindings, fileDevices, known);
            /* a device bound to any of this plan's pictures, or on another floor's plan, has its
               place, so is not listed as unplaced here */
            const marked = new Set([...fileDevices.values(), ...devicesBound(fileBindings, known),
                                    ...devicesBoundElsewhere(allLinks, planName, known)]);
            places.setNetwork({devices: snapshot, coordinator, marked});
        }

        /* What the plan shows: each mark at its device's pin, the file's own at its point while
           not pinned; a mark added at the pin of each device the file has none for, following
           its device's lights and sensors, the plan made again when those or their files
           change; the others the rows of the devices not on the plan. The bindings, the
           devices and the draggable marks with them. */
        function arrange() {
            if (!fileDoc || !isLoaded)
                return;

            bindFile();
            const {marks, rows} = places.arranged(nameless);
            const addedMarks = marks.map((m) => ({...m, file: resolveFile(m.file) ? m.file : DEVICE_MARK}));
            const signature = addedMarks.map((m) => m.key + '=' + m.file).join(',');

            bindings = new Map([...fileBindings,
                                ...addedMarks.map((m) => [String(m.id), deviceResources(m.key, known, m.subdevices)])]);
            devices = new Map([...fileDevices, ...addedMarks.map((m) => [String(m.id), m.key])]);
            index();

            if (signature !== addedSignature) {
                addedSignature = signature;
                drawing.extend(withMarks(fileDoc, addedMarks));
            }

            const shownRows = rows.map((row) => row.key + '=' + row.name).join(',');
            if (shownRows !== rowsSignature) {
                rowsSignature = shownRows;
                drawing.setUnplaced(rows);
            }

            const pinned = new Map();
            for (const [chain, key] of placedMarks()) {
                const point = places.pinOf(key);
                if (point)
                    pinned.set(chain, point);
            }
            drawing.setPlaces(pinned);
            drawing.setDraggable(placedMarks().keys());
            drawing.setPictures(pictures.keys());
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
            const key = (chosen && (devices.get(chosen) || pictures.get(chosen))) || null;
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
            panel.setUnreachable(!isGateway && isUnreachable(bindings.get(chosen) || [], known));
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
            } catch (error) {
                say(error.message);
            }
            bindFile();
            places.readAgain(placedMarks().values());
        }

        const stream = new ChangeStream({
            url: (location.protocol === 'https:' ? 'wss:' : 'ws:') + '//' + location.host + '/',
            WebSocket,
            setTimeout: (run, ms) => setTimeout(run, ms),
            clearTimeout: (id) => clearTimeout(id),
            onReopen: refresh,
            onGraphic(name) {
                graphicFiles.forget(name);
                if (names.has(name))
                    load();
            },
            /* a light or a sensor added or deleted: what each mark follows made again, and the
               device of one added asked again, as it may have been answered while interviewed */
            onListing(listing) {
                missed.heard({listing});
                if (listing.resource)
                    known.set(listing.address, listing.resource);
                else if (!known.delete(listing.address))
                    return;
                if (listing.resource)
                    places.heardAdded(listing.resource);
                bindFile();
                arrange();
            },
            onChange: heard,
        });

        /* A change of a light or a sensor, of the stream or of a PUT's answer, laid over what
           was heard and drawn. */
        function heard(change) {
            missed.heard({change});
            if (!known.has(change.address))
                return;
            known.set(change.address, withChange(known.get(change.address), change));
            for (const [key, resources] of bindings) {
                if (resources.includes(change.address))
                    drawing.setInputs(key, inputsFor(resources, known));
            }
            describe();
            if (chosen && (bindings.get(chosen) || []).includes(change.address))
                drawPanel();
        }

        /* A light's state PUT, its answer taken as heard: one asking for the value the light
           has already changes nothing, so the stream tells nothing that would put a page right
           that had missed the light's last change. */
        function put(path, body) {
            api.put(path, body).then((answer) => changesOfAnswer(answer).forEach(heard),
                                     (error) => say(error.message));
        }

        /* The plan and every file it names, and every mark a device may be drawn with. */
        async function files() {
            const found = await planFiles((name) => graphicFiles.get(name, style), planName, MARK_FILES);
            names = found.names;
            return found;
        }

        /* another colour theme of another drawing style: the files read again in it */
        new MutationObserver(() => {
            if (graphicStyle() === style)
                return;
            style = graphicStyle();
            if (shown && isLoaded)
                restyle();
            else if (shown)
                load();
            else if (isLoaded)
                isRestyleDue = true;
            else
                loadedFor = -1;
        }).observe(document.documentElement, {attributes: true, attributeFilter: ['data-graphic-style']});

        /* The plan drawn in another style: its files alone read again, the old picture shown
           until they are, the bindings, the state heard and the pins kept. */
        async function restyle() {
            const mine = ++loading;
            isRestyleDue = false;
            drawing.setLoading(true);

            try {
                const {plan, resolve} = await files();
                if (mine !== loading)
                    return;

                fileDoc = plan;
                resolveFile = resolve;
                gateway = (marksOf(plan).find((m) => m.item.file === 'mark/gateway') || {}).chain || null;
                drawing.load(plan, resolve);
                addedSignature = '';
                arrange();
            } catch (error) {
                if (mine === loading)
                    drawing.say('The plan could not be read: ' + error.message);
            } finally {
                if (mine === loading)
                    drawing.setLoading(false);
            }
        }

        async function load() {
            const mine = ++loading;
            if (filesFor !== api.version())
                graphicFiles.clear();
            filesFor = api.version();
            loadedFor = api.version();
            isLoaded = false;
            isRestyleDue = false;

            if (!api.hasKey()) {
                drawing.setLoading(false);
                drawing.say('The plan is read with the REST API’s key.');
                return;
            }

            drawing.setLoading(true);

            try {
                /* the files once the links name the plan; the config and the state heard
                   meanwhile, which need neither; without /config the plan is drawn all the
                   same, its gateway mark not moved */
                const [[links, {plan, resolve}], config] = await Promise.all([
                    api.resourceLinks().then(async (links) => {
                        const plans = plansOf(links);
                        planName = planShown(plans, planStored());
                        drawing.setPlans(plans, planName);
                        return [links, await files()];
                    }),
                    api.config().catch(() => null),
                    hear(),
                ]);

                if (mine !== loading)
                    return;

                fileDoc = plan;
                resolveFile = resolve;
                allLinks = links;
                fileLinks = bindingsOf(links, planName);
                gateway = (marksOf(plan).find((m) => m.item.file === 'mark/gateway') || {}).chain || null;
                coordinator = keyOf(config && config.bridgeid);
                bindFile();

                /* the file's marks' pins read before the plan is drawn, so none jumps to its pin */
                await places.readPins(new Set(placedKeysOfFile()));
                if (mine !== loading)
                    return;

                drawing.say('');
                drawing.load(plan, resolve);
                addedSignature = '';
                isLoaded = true;
                arrange();
                /* then the devices without a mark, the plan already drawn */
                places.ask();
            } catch (error) {
                if (mine === loading)
                    drawing.say(error.status === 404 ? 'This gateway keeps no plan yet.' :
                        'The plan could not be read: ' + error.message);
            } finally {
                if (mine === loading)
                    drawing.setLoading(false);
            }
        }

        /* The devices the file's marks place, the coordinator's among them. */
        function placedKeysOfFile() {
            return [...fileDevices.values(), ...(gateway && coordinator ? [coordinator] : [])];
        }

        return {
            update(state) {
                lastState = state;
                if (state && state.devices !== snapshot) {
                    snapshot = state.devices;
                    index();
                    drawPanel();
                    if (fileDoc)
                        bindFile();
                }
                if (loadedFor !== api.version())
                    load();
            },
            show() {
                shown = true;
                drawing.show();
                stream.start();
                streamAps();
                if (loadedFor !== api.version()) {
                    load();
                    return;
                }
                if (isRestyleDue)
                    restyle();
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
