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
   is closed and no frame is painted. */

import * as view from '../views/plan.js';
import {read} from '../grph.js';
import {ChangeStream, bindingsOf, callsOf, inputsOf, isGraphicName, isSwitchable, withChange} from '../plan.js';
import {deviceSummary, isReading} from '../values.js';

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

        const drawing = view.create(root.querySelector('#plan'), {
            reducedMotion: window.matchMedia ? window.matchMedia('(prefers-reduced-motion: reduce)') : null,
            onEvent(chain, event, fromGesture) {
                if (!fromGesture)
                    return;
                for (const call of callsOf(event, bindings.get(chain.join('/')) || [], known))
                    api.put(call.path, call.body).catch((error) => say(error.message));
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
                const heard = resources.map((r) => known.get(r)).filter(Boolean);
                if (rows.has(key) || heard.length === 0)
                    continue;

                const name = heard[0].name || resources[0];
                /* the values the map reads, not each of a resource's state as it came */
                const pairs = heard.map((r) => Object.entries(inputsOf(r))
                    .filter(([k, v]) => typeof v !== 'object' && isReading(k)));
                const summary = deviceSummary(pairs);
                for (const [chain, bound] of bindings)
                    if (bound.join(' ') === key)
                        labels.set(chain, {name, state: summary ? summary.text : ''});
                const light = resources.find((r) => r.startsWith('/lights/') && isSwitchable(known.get(r)));
                const on = light && known.get(light).state.on;
                const action = light ? (on ? 'Switch off' : 'Switch on') : null;

                rows.set(key, {key, text: summary ? name + ', ' + summary.text : name, action,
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

        async function refresh() {
            if (!isLoaded)
                return;
            try {
                await hear();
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

        /* The plan and every file it names, those to any depth, a level at a time. */
        async function files() {
            const docs = new Map();
            const plan = read(await api.graphic(PLAN));
            let level = [plan];

            while (level.length > 0) {
                const wanted = [...new Set(level.flatMap((d) => d.instances.map((i) => i.file)))]
                    .filter((name) => isGraphicName(name) && !docs.has(name));
                for (const name of wanted)
                    docs.set(name, null);
                const found = await Promise.all(wanted.map((name) => api.graphic(name).then(read).catch(() => null)));
                wanted.forEach((name, i) => docs.set(name, found[i]));
                level = found.filter(Boolean);
            }

            names = new Set([PLAN, ...docs.keys()]);
            return {plan, resolve: (name) => docs.get(name) || null};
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
                drawing.say('');
                drawing.load(plan, resolve);
                isLoaded = true;
                feed();
            } catch (error) {
                if (mine === loading)
                    drawing.say(error.status === 404 ? 'This gateway keeps no plan yet.' :
                        'The plan could not be read: ' + error.message);
            }
        }

        return {
            update() {
                if (loadedFor !== api.version())
                    load();
            },
            show() {
                drawing.show();
                stream.start();
                if (loadedFor !== api.version())
                    load();
                else
                    refresh();
            },
            hide() {
                drawing.hide();
                stream.stop();
            },
        };
    },
};
