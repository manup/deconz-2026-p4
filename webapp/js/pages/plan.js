/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A floor plan, its devices moving with their state (docs/internal/graphics-plan.md).

   While the page is shown and the key holds, it reads the plan's file of the REST API
   and every file it names, the resource links that bind its instances, the lights and
   the sensors; then legacy's stream keeps each bound instance's inputs as its resources
   change. An event an instance sends from the user's gesture is asked of the REST API as
   its action says, a click on a light's picture switching the light; one a device's
   state sent asks nothing. Hidden, the stream is closed and no frame is painted. */

import * as view from '../views/plan.js';
import {read} from '../grph.js';
import {ChangeStream, bindingsOf, callsOf, inputsOf, withChange} from '../plan.js';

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

        function describe() {
            drawing.describe([...bindings].map(([key, resources]) => {
                const first = known.get(resources[0]);
                const light = resources.find((r) => r.startsWith('/lights/'));
                const on = light && known.get(light)?.state?.on;
                const words = resources.map((r) => known.get(r)).filter(Boolean).map((r) => {
                    const s = r.state || {};
                    if (typeof s.on === 'boolean')
                        return s.on ? 'on' : 'off';
                    if (Number.isFinite(s.temperature))
                        return (s.temperature / 100).toFixed(1) + ' °C';
                    if (typeof s.presence === 'boolean')
                        return s.presence ? 'presence' : 'no presence';
                    if (typeof s.open === 'boolean')
                        return s.open ? 'open' : 'closed';
                    return null;
                }).filter(Boolean);
                return {key, text: [(first && first.name) || key, ...words].join(', '),
                        action: light ? (on ? 'Switch off' : 'Switch on') : null,
                        onAction: light ? () => api.put(light + '/state', {on: !on}).catch((e) => say(e.message)) : null};
            }));
        }

        const stream = new ChangeStream({
            url: (location.protocol === 'https:' ? 'wss:' : 'ws:') + '//' + location.host + '/',
            WebSocket,
            setTimeout: (run, ms) => setTimeout(run, ms),
            clearTimeout: (id) => clearTimeout(id),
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

        /* The plan and every file it names, those to any depth. */
        async function files() {
            const docs = new Map();
            const plan = read(await api.graphic(PLAN));
            const todo = [plan];

            while (todo.length > 0) {
                for (const inst of todo.pop().instances) {
                    if (inst.file && !docs.has(inst.file)) {
                        docs.set(inst.file, null);
                        try {
                            docs.set(inst.file, read(await api.graphic(inst.file)));
                            todo.push(docs.get(inst.file));
                        } catch {
                            /* drawn without it */
                        }
                    }
                }
            }

            return {plan, resolve: (name) => docs.get(name) || null};
        }

        async function load() {
            loadedFor = api.version();

            if (!api.hasKey()) {
                drawing.say('The plan is read with the REST API’s key.');
                return;
            }

            try {
                const {plan, resolve} = await files();
                const [links, lights, sensors] = await Promise.all([api.resourceLinks(), api.lights(), api.sensors()]);

                known.clear();
                for (const [id, light] of Object.entries(lights || {}))
                    known.set('/lights/' + id, light);
                for (const [id, sensor] of Object.entries(sensors || {}))
                    known.set('/sensors/' + id, sensor);

                bindings = bindingsOf(links, PLAN);
                drawing.say('');
                drawing.load(plan, resolve);
                for (const [key, resources] of bindings)
                    drawing.setInputs(key, inputsFor(resources));
                describe();
            } catch (error) {
                drawing.say(error.status === 404 ? 'No plan is kept yet.' : 'The plan could not be read: ' + error.message);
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
            },
            hide() {
                drawing.hide();
                stream.stop();
            },
        };
    },
};
