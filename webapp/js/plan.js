/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Plan page's world without a browser: which resources each instance of a plan
   follows, the inputs a resource gives, the calls an event asks for, and legacy's stream
   of changes. Pure but for the stream, whose socket and timers are passed in. */

import {deviceSummary, isReading} from './values.js';

/* A resource link of a graphic: its links an instance's address, then the resources it
   follows. p4's own class, proposed. */
export const LINK_CLASSID = 15001;
export const BACKOFF_MS = [1000, 2000, 5000];

const NAME = /^[a-z0-9-]+\/[a-z0-9-]+$/;

/* A graphic's name as the library gives them: two parts of lower-case letters, digits and
   '-', 64 characters at most; a file named otherwise is not asked for. */
export function isGraphicName(text) {
    return typeof text === 'string' && text.length <= 64 && NAME.test(text);
}

/* Whether a resource is a light with an on and off to switch: a range extender is not. */
export function isSwitchable(resource) {
    return Boolean(resource && resource.state && typeof resource.state.on === 'boolean');
}

/* Each bound instance of the plan `name` by its chain, '108' or '17/4': the resources
   it follows, '/lights/8', in their links' order. */
export function bindingsOf(links, name) {
    const out = new Map();
    const prefix = '/graphics/' + name + '/';

    for (const link of Object.values(links || {})) {
        if (!link || link.classid !== LINK_CLASSID || !Array.isArray(link.links) || typeof link.links[0] !== 'string')
            continue;

        const [address, ...resources] = link.links;

        if (!address.startsWith(prefix) || !/^\d+(\/\d+)*$/.test(address.slice(prefix.length)))
            continue;

        const chain = address.slice(prefix.length);
        out.set(chain, [...(out.get(chain) || []), ...resources.filter((r) => /^\/(lights|sensors)\/\d+$/.test(r))]);
    }

    return out;
}

/* A light's colour as its colour mode says it: {xy}, {ct} or {hs}; null when it has none. */
function colourOf(state) {
    switch (state.colormode) {
    case 'xy': return Array.isArray(state.xy) ? {xy: state.xy} : null;
    case 'ct': return Number.isFinite(state.ct) ? {ct: state.ct} : null;
    case 'hs': return Number.isFinite(state.hue) ? {hs: [state.hue, state.sat || 0]} : null;
    default: return null;
    }
}

/* The inputs a resource gives by their items' names: 'state/on', 'config/battery'; a
   light's colour as 'state/colormode'. Numbers and yes or no alone. An instance bound to
   several resources takes them in their links' order, a later one's item of a name over
   an earlier's. */
export function inputsOf(resource) {
    const out = {};

    for (const part of ['state', 'config']) {
        for (const [k, v] of Object.entries((resource && resource[part]) || {})) {
            if (typeof v === 'number' || typeof v === 'boolean')
                out[part + '/' + k] = v;
        }
    }

    const colour = resource && resource.state ? colourOf(resource.state) : null;

    if (colour)
        out['state/colormode'] = colour;

    return out;
}

/* A plan and every file it names, those to any depth, a level at a time: {plan, resolve,
   names}, resolve(name) a named file's document or null, names the plan's and theirs. docOf
   (name) reads one, a promise of its document; a named file that cannot be read is null,
   the plan's own failure the promise's. */
export async function planFiles(docOf, name) {
    const docs = new Map();
    const plan = await docOf(name);
    let level = [plan];

    while (level.length > 0) {
        const wanted = [...new Set(level.flatMap((d) => d.instances.map((i) => i.file)))]
            .filter((file) => isGraphicName(file) && !docs.has(file));
        for (const file of wanted)
            docs.set(file, null);
        const found = await Promise.all(wanted.map((file) => docOf(file).catch(() => null)));
        wanted.forEach((file, i) => docs.set(file, found[i]));
        level = found.filter(Boolean);
    }

    return {plan, resolve: (file) => docs.get(file) || null, names: new Set([name, ...docs.keys()])};
}

/* What a mark says under it of the resources it follows as last heard, in the map's words:
   {name, state, attention}, the name the first heard's; the values values.js reads, not
   each of a resource's state as it came; null when none is heard. */
export function summaryOf(resources, known) {
    const heard = resources.map((r) => known.get(r)).filter(Boolean);

    if (heard.length === 0)
        return null;

    const pairs = heard.map((r) => Object.entries(inputsOf(r)).filter(([k, v]) => typeof v !== 'object' && isReading(k)));
    const summary = deviceSummary(pairs);
    return {name: heard[0].name || resources[0], state: summary ? summary.text : '',
            attention: Boolean(summary && summary.attention)};
}

/* Whether a mark's device is lit, of the resources it follows as last heard: a light or a
   plug on, or someone there. */
export function isLit(resources, known) {
    return resources.some((r) => {
        const state = (known.get(r) || {}).state || {};
        return state.on === true || state.presence === true;
    });
}

/* What a room's devices say together, of the sets of resources its marks follow as last
   heard: its lights and how many are on, a plug not one; the mean temperature and humidity,
   null where none says one; whether someone is there, and whether a door or a window is open. */
export function roomFacts(resourceSets, known) {
    const heard = [...new Set(resourceSets.flat())].map((r) => [r, known.get(r)]).filter(([, x]) => x && x.state);
    const lights = heard.filter(([r, x]) => r.startsWith('/lights/') && isSwitchable(x) && !/plug/i.test(x.type || ''));
    const mean = (name) => {
        const values = heard.map(([, x]) => x.state[name]).filter(Number.isFinite);
        return values.length > 0 ? values.reduce((a, b) => a + b, 0) / values.length : null;
    };

    return {lights: lights.length, on: lights.filter(([, x]) => x.state.on === true).length,
            temperature: mean('temperature'), humidity: mean('humidity'),
            presence: heard.some(([, x]) => x.state.presence === true), open: heard.some(([, x]) => x.state.open === true)};
}

/* A room's facts as the parts of its line: ['2 of 3 lights on', '20.4 °C', '55 %',
   'presence'], its devices counted where nothing else is said; of all the rooms, their
   devices and lights alone. */
export function roomParts(facts, devices, isAll) {
    const counted = devices === 0 ? 'no devices' : devices + (devices === 1 ? ' device' : ' devices');
    const lights = facts.on === 0 ? 'lights off' : `${facts.on} of ${facts.lights} lights on`;
    const parts = isAll ? [counted] : [];

    if (facts.lights > 0)
        parts.push(lights);
    if (!isAll && facts.temperature !== null)
        parts.push((facts.temperature / 100).toFixed(1) + ' °C');
    if (!isAll && facts.humidity !== null)
        parts.push(Math.round(facts.humidity / 100) + ' %');
    if (!isAll && facts.presence)
        parts.push('presence');
    if (!isAll && facts.open)
        parts.push('open');
    if (parts.length === 0)
        parts.push(counted);

    return parts;
}

/* The calls an event of an instance asks for, of the resources it follows as they are:
   [{path, body}]. toggle, on and off a light's that has an on; anything else none. */
export function callsOf(event, resources, known) {
    const calls = [];

    for (const address of resources) {
        const resource = known.get(address);

        if (!address.startsWith('/lights/') || !isSwitchable(resource))
            continue;

        const on = resource.state && resource.state.on === true;

        if (event.name === 'toggle')
            calls.push({path: address + '/state', body: {on: !on}});
        else if (event.name === 'on' || event.name === 'off')
            calls.push({path: address + '/state', body: {on: event.name === 'on'}});
    }

    return calls;
}

/* A graphic file put or removed, of an event p4 sends only to a socket that asked for
   them: its name; null for any other event. */
export function graphicOf(json) {
    if (!json || json.t !== 'event' || json.r !== 'graphics' || !['added', 'changed', 'deleted'].includes(json.e) ||
        !isGraphicName(json.id))
        return null;

    return json.id;
}

/* A change of legacy's stream to a light or a sensor: {address, state, config}; null for
   any other event. */
export function changeOf(json) {
    if (!json || json.t !== 'event' || json.e !== 'changed' || (json.r !== 'lights' && json.r !== 'sensors') ||
        typeof json.id !== 'string' || !/^\d+$/.test(json.id))
        return null;

    return {address: '/' + json.r + '/' + json.id, state: json.state || null, config: json.config || null};
}

/* A resource with a change laid over it. */
export function withChange(resource, change) {
    return {...resource,
            state: change.state ? {...(resource.state || {}), ...change.state} : resource.state,
            config: change.config ? {...(resource.config || {}), ...change.config} : resource.config};
}

/* Legacy's event stream, its changes to lights and sensors handed on, and, asked for as
   the socket opens, the graphic files' changes; reopened after BACKOFF_MS while it is
   wanted, onReopen told when a socket opens after one closed, as changes were missed
   between them. */
export class ChangeStream {
    constructor({url, WebSocket, setTimeout, clearTimeout, onChange, onGraphic, onReopen}) {
        Object.assign(this, {url, WebSocket, setTimeout, clearTimeout, onChange, onGraphic, onReopen});
        this.hasClosed = false;
        this.socket = null;
        this.timer = null;
        this.failures = 0;
        this.stopped = true;
    }

    start() {
        if (!this.stopped)
            return;

        this.stopped = false;
        this.connect();
    }

    stop() {
        this.stopped = true;
        this.clearTimeout(this.timer);
        this.timer = null;

        if (this.socket) {
            const socket = this.socket;
            this.socket = null;
            socket.close();
        }
    }

    connect() {
        const socket = new this.WebSocket(this.url);
        this.socket = socket;

        socket.onopen = () => {
            this.failures = 0;
            try {
                socket.send('{"graphics": true}');
            } catch {
                /* closing already */
            }
            if (this.hasClosed && this.onReopen)
                this.onReopen();
        };

        socket.onmessage = (message) => {
            let json = null;

            try {
                json = JSON.parse(message.data);
            } catch {
                return;
            }

            const change = changeOf(json);
            const graphic = graphicOf(json);

            if (change)
                this.onChange(change);
            else if (graphic && this.onGraphic)
                this.onGraphic(graphic);
        };

        socket.onclose = () => {
            if (this.socket !== socket || this.stopped)
                return;

            this.socket = null;
            this.hasClosed = true;
            const wait = BACKOFF_MS[Math.min(this.failures, BACKOFF_MS.length - 1)];
            this.failures++;
            this.timer = this.setTimeout(() => this.connect(), wait);
        };
    }
}
