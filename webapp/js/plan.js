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
   follows, the inputs a resource gives, whether a device answers, the map's devices too,
   the calls an event asks for, and deCONZ v2's stream of changes, the lights and sensors it
   adds and deletes among them. Pure but for the stream. */

import {deviceKeyOf, deviceResources} from './places.js';
import {keyOf} from './network.js';
import {deviceSummary, isReading} from './values.js';

/* A resource link of a graphic: its links an instance's address, then the devices it
   follows, '/devices/00:0b:57:ff:fe:13:05:3f', or their lights and sensors, '/lights/8'; or a
   file's address alone, which makes the file a plan. p4's own class. */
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

/* The plan shown when no resource link names one: the plan p4 ships. */
export const DEFAULT_PLAN = 'plan/ground';

/* The files shown as plans: each resource link of a graphic whose first link is a file's
   own address, '/graphics/plan/upstairs', and no instance's, its name the plan's title:
   [{file, title}] in their links' ids' order, a file named twice once. */
export function plansOf(links) {
    const out = [];
    const seen = new Set();
    const entries = Object.entries(links || {}).sort(([a], [b]) => (Number(a) - Number(b)) || (a < b ? -1 : a > b ? 1 : 0));

    for (const [, link] of entries) {
        if (!link || link.classid !== LINK_CLASSID || !Array.isArray(link.links) || typeof link.links[0] !== 'string')
            continue;

        const file = link.links[0].startsWith('/graphics/') ? link.links[0].slice('/graphics/'.length) : '';

        if (!isGraphicName(file) || seen.has(file))
            continue;

        seen.add(file);
        out.push({file, title: typeof link.name === 'string' && link.name ? link.name : file});
    }

    return out;
}

/* The plan to show: the one chosen last while it still is a plan, else the first plan,
   else the plan p4 ships. */
export function planShown(plans, remembered) {
    if (plans.some((p) => p.file === remembered))
        return remembered;

    return plans.length > 0 ? plans[0].file : DEFAULT_PLAN;
}

/* Each bound instance of the plan `name` by its chain, '108' or '17/4': what it follows in
   its links' order, a device's address, '/devices/00:0b:57:ff:fe:13:05:3f', or a light's or a
   sensor's, '/lights/8'; withDevices gives a device's lights and sensors in its place. */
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
        out.set(chain, [...(out.get(chain) || []),
                        ...resources.filter((r) => /^\/(lights|sensors)\/\d+$/.test(r) ||
                                                   (r.startsWith('/devices/') && keyOf(r.slice('/devices/'.length))))]);
    }

    return out;
}

/* The devices bound to an instance of a file other than `name`, a plan of another floor's:
   the keys of those named by their /devices address, and of the lights' and sensors' named,
   as heard (known). They have a place, if not on this plan. */
export function devicesBoundElsewhere(links, name, known) {
    const out = new Set();

    for (const link of Object.values(links || {})) {
        if (!link || link.classid !== LINK_CLASSID || !Array.isArray(link.links) || typeof link.links[0] !== 'string')
            continue;

        const [address, ...resources] = link.links;
        const file = /^\/graphics\/([a-z0-9-]+\/[a-z0-9-]+)\/\d+(\/\d+)*$/.exec(address);

        if (!file || file[1] === name)
            continue;

        for (const r of resources) {
            const key = r.startsWith('/devices/') ? keyOf(r.slice('/devices/'.length)) : deviceKeyOf(known.get(r));
            if (key)
                out.add(key);
        }
    }

    return out;
}

/* Each instance the plan's file places that bindings bind to a device and no mark is of: a
   garage door, a washing machine or a door drawn as itself, its chain → the key of the first
   device its lights and sensors are of, as heard (known); marks the marks' chains. */
export function pictureDevices(bindings, marks, known) {
    const out = new Map();

    for (const [chain, resources] of bindings) {
        if (chain.includes('/') || marks.has(chain))
            continue;

        const key = resources.map((r) => deviceKeyOf(known.get(r))).find(Boolean);
        if (key)
            out.set(chain, key);
    }

    return out;
}

/* The devices any instance of bindings follows, by the keys of their lights and sensors as
   heard (known): a ceiling fan drawn as a picture, not a mark, has its place too. */
export function devicesBound(bindings, known) {
    const out = new Set();

    for (const resources of bindings.values()) {
        for (const r of resources) {
            const key = deviceKeyOf(known.get(r));
            if (key)
                out.add(key);
        }
    }

    return out;
}

/* bindings with each device's address in place of the lights and sensors heard of that
   device (known: '/lights/8' → the resource), in its sub-devices' order; a device not heard
   yet follows nothing until it is. A resource named twice is followed once. */
export function withDevices(bindings, known) {
    const out = new Map();

    for (const [chain, followed] of bindings) {
        const resources = [];

        for (const address of followed) {
            const key = address.startsWith('/devices/') ? keyOf(address.slice('/devices/'.length)) : null;

            for (const r of key ? deviceResources(key, known) : [address]) {
                if (!resources.includes(r))
                    resources.push(r);
            }
        }

        out.set(chain, resources);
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
   light's colour as 'state/colormode'; a vibration sensor's orientation, [x, y, z], as
   'state/orientation_x', '_y' and '_z'. Numbers and yes or no alone. An instance bound to
   several resources takes them in their links' order, a later one's item of a name over
   an earlier's. */
export function inputsOf(resource) {
    const out = {};

    for (const part of ['state', 'config']) {
        for (const [k, v] of Object.entries((resource && resource[part]) || {})) {
            if (typeof v === 'number' || typeof v === 'boolean')
                out[part + '/' + k] = v;
            else if (k === 'orientation' && Array.isArray(v) && v.length === 3 && v.every(Number.isFinite))
                ['x', 'y', 'z'].forEach((axis, i) => { out[part + '/orientation_' + axis] = v[i]; });
        }
    }

    const colour = resource && resource.state ? colourOf(resource.state) : null;

    if (colour)
        out['state/colormode'] = colour;

    return out;
}

/* Whether a resource says its device answers: a light's state.reachable, a sensor's
   config.reachable; null when it says neither. */
export function reachableOf(resource) {
    for (const part of ['state', 'config']) {
        const said = resource && resource[part] ? resource[part].reachable : undefined;
        if (typeof said === 'boolean')
            return said;
    }

    return null;
}

/* Whether a device does not answer, of the resources it follows as last heard: each that
   says so says it is not reachable, and one at least says so; one that says neither, a
   daylight's or a CLIP sensor's, is left out. */
export function isUnreachable(resources, known) {
    const said = resources.map((r) => reachableOf(known.get(r))).filter((r) => r !== null);
    return said.length > 0 && said.every((r) => r === false);
}

/* The devices that do not answer, by key, of the lights and sensors as last heard: each
   whose resources do not, as the plan reads a mark's. */
export function unreachableDevices(known) {
    const byDevice = new Map();

    for (const address of known.keys()) {
        const key = deviceKeyOf(known.get(address));
        if (key)
            byDevice.set(key, [...(byDevice.get(key) || []), address]);
    }

    return new Set([...byDevice].filter(([, resources]) => isUnreachable(resources, known)).map(([key]) => key));
}

/* The inputs an instance is given of the resources it follows as last heard: each one's, a
   later one's item of a name over an earlier's; a device that does not answer as if off
   and no one there, whatever it last said. */
export function inputsFor(resources, known) {
    const inputs = Object.assign({}, ...resources.map((r) => inputsOf(known.get(r))));

    if (isUnreachable(resources, known)) {
        for (const name of ['state/on', 'state/presence']) {
            if (name in inputs)
                inputs[name] = false;
        }
    }

    return inputs;
}

/* A plan and every file it names, those to any depth, and the files of also with them as
   if it named them: {plan, resolve, names}, resolve(name) a named file's document or null,
   names the plan's and theirs. docOf(name) reads one, a promise of its document; a named
   file that cannot be read is null, the plan's own failure the promise's. The files of also
   are asked with the plan, and each file's own as soon as it is read, not once its level
   is, so the wait is the deepest chain's alone. */
export async function planFiles(docOf, name, also = []) {
    const docs = new Map();             /* a file → the promise of its document, null for none */

    function ask(file) {
        if (!isGraphicName(file) || docs.has(file))
            return null;

        const found = docOf(file).catch(() => null);
        docs.set(file, found);
        return found.then((doc) => Promise.all(doc ? doc.instances.map((i) => ask(i.file)) : []));
    }

    const planAsked = docOf(name);
    const alsoAsked = also.map(ask);
    const plan = await planAsked;
    await Promise.all([...plan.instances.map((i) => ask(i.file)), ...alsoAsked]);

    const read = new Map();
    for (const [file, found] of docs)
        read.set(file, await found);

    return {plan, resolve: (file) => read.get(file) || null, names: new Set([name, ...docs.keys()])};
}

/* The graphic files a page reads, each asked once in its life by its name and its drawing
   style: one asked again while on its way is the same promise, one read is kept as read,
   so going back to a style seen asks nothing. One that could not be read is not kept, so
   it is asked again. forget(name) drops a file put or removed, in every style; clear()
   drops all, as another key may read others. docOf(name, style) reads one. */
export function createGraphicFiles(docOf) {
    const kept = new Map();             /* 'style|name' → the promise of its document */

    return {
        get(name, style) {
            const key = style + '|' + name;

            if (!kept.has(key)) {
                const found = docOf(name, style);
                kept.set(key, found);
                found.catch(() => {
                    if (kept.get(key) === found)
                        kept.delete(key);
                });
            }

            return kept.get(key);
        },
        forget(name) {
            for (const key of [...kept.keys()]) {
                if (key.slice(key.indexOf('|') + 1) === name)
                    kept.delete(key);
            }
        },
        clear() {
            kept.clear();
        },
    };
}

/* What is said of the resources a mark follows as last heard, in the map's words: {name,
   state, attention, isUnreachable}, the name the first heard's, or "unreachable" for a
   device that does not answer, whatever it last said; null when none is heard. isUnderMark
   for the words under the mark, whose picture shows on and off. */
export function summaryOf(resources, known, isUnderMark = false) {
    const heard = resources.map((r) => known.get(r)).filter(Boolean);

    if (heard.length === 0)
        return null;

    const name = heard[0].name || resources[0];

    if (isUnreachable(resources, known))
        return {name, state: 'unreachable', attention: false, isUnreachable: true};

    const pairs = heard.map((r) => Object.entries(inputsOf(r)).filter(([k, v]) => typeof v !== 'object' && isReading(k)));
    const summary = deviceSummary(pairs, isUnderMark);
    return {name, state: summary ? summary.text : '', attention: Boolean(summary && summary.attention), isUnreachable: false};
}

/* Whether a mark's device is lit, of the resources it follows as last heard: a light or a
   plug on, or someone there, and the device answering. */
export function isLit(resources, known) {
    return !isUnreachable(resources, known) && resources.some((r) => {
        const state = (known.get(r) || {}).state || {};
        return state.on === true || state.presence === true;
    });
}

/* Whether a light an instance follows is on as the instance is drawn: as last heard, and
   off while the device of the resources it follows does not answer. */
export function isDrawnOn(address, resources, known) {
    const state = (known.get(address) || {}).state || {};
    return state.on === true && !isUnreachable(resources, known);
}

/* The calls an event of an instance asks for, of the resources it follows as they are:
   [{path, body}]. toggle, on and off a light's that has an on, a toggle from the light as
   it is drawn; anything else none. */
export function callsOf(event, resources, known) {
    const calls = [];

    for (const address of resources) {
        const resource = known.get(address);

        if (!address.startsWith('/lights/') || !isSwitchable(resource))
            continue;

        const on = isDrawnOn(address, resources, known);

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

/* A change of deCONZ v2's stream to a light or a sensor: {address, state, config}; null for
   any other event. */
export function changeOf(json) {
    if (!json || json.t !== 'event' || json.e !== 'changed' || (json.r !== 'lights' && json.r !== 'sensors') ||
        typeof json.id !== 'string' || !/^\d+$/.test(json.id))
        return null;

    return {address: '/' + json.r + '/' + json.id, state: json.state || null, config: json.config || null};
}

/* A light or a sensor added to deCONZ v2's lists or deleted from them, of its stream: {address,
   resource}, resource the whole of one added, null for one deleted; null for any other
   event. */
export function listingOf(json) {
    if (!json || json.t !== 'event' || (json.e !== 'added' && json.e !== 'deleted') ||
        (json.r !== 'lights' && json.r !== 'sensors') || typeof json.id !== 'string' || !/^\d+$/.test(json.id))
        return null;

    const resource = json.e === 'added' ? json[json.r === 'lights' ? 'light' : 'sensor'] : null;

    if (json.e === 'added' && (!resource || typeof resource !== 'object'))
        return null;

    return {address: '/' + json.r + '/' + json.id, resource};
}

/* The changes a PUT of a light's or a sensor's state or config was answered with, one
   success each: [{address, state, config}]. The light takes a value it has already, a
   command that changes nothing, without an event: its success alone puts the page right. */
export function changesOfAnswer(answer) {
    const changes = [];

    for (const entry of Array.isArray(answer) ? answer : []) {
        for (const [path, value] of Object.entries((entry && entry.success) || {})) {
            const parts = /^\/(lights|sensors)\/(\d+)\/(state|config)\/([a-z_]+)$/.exec(path);

            if (!parts)
                continue;

            const change = {address: '/' + parts[1] + '/' + parts[2], state: null, config: null};
            change[parts[3]] = {[parts[4]]: value};
            changes.push(change);
        }
    }

    return changes;
}

export function withChange(resource, change) {
    return {...resource,
            state: change.state ? {...(resource.state || {}), ...change.state} : resource.state,
            config: change.config ? {...(resource.config || {}), ...change.config} : resource.config};
}

export function isReachChange(change) {
    return Boolean((change.state && 'reachable' in change.state) || (change.config && 'reachable' in change.config));
}

/* What the stream says while the lights and the sensors are read, kept for each read under
   way so nothing heard meanwhile is lost: begin() a read's list, heard(event) noted in each,
   end(list) the read's own let go. */
export function createMissed() {
    const lists = new Set();

    return {
        begin() {
            const list = [];
            lists.add(list);
            return list;
        },

        heard(event) {
            for (const list of lists)
                list.push(event);
        },

        end(list) {
            lists.delete(list);
        },
    };
}

/* The lights and the sensors as a read answered them, by address, '/lights/8', with what
   the stream said while they were read laid over them in its order: {change} over the
   resource it names, {listing} one added or deleted (changeOf, listingOf). */
export function heardOf(lights, sensors, missed = []) {
    const known = new Map([...Object.entries(lights || {}).map(([id, r]) => ['/lights/' + id, r]),
                           ...Object.entries(sensors || {}).map(([id, r]) => ['/sensors/' + id, r])]);

    for (const {change, listing} of missed) {
        if (change && known.has(change.address))
            known.set(change.address, withChange(known.get(change.address), change));
        else if (listing && listing.resource)
            known.set(listing.address, listing.resource);
        else if (listing)
            known.delete(listing.address);
    }

    return known;
}

/* deCONZ v2's event stream, its changes to lights and sensors handed on, those it adds and
   deletes, and, asked for as the socket opens, the graphic files' changes; reopened after
   BACKOFF_MS while it is wanted, onReopen told when a socket opens after one closed, as
   changes were missed between them. */
export class ChangeStream {
    constructor({url, WebSocket, setTimeout, clearTimeout, onChange, onListing, onGraphic, onReopen}) {
        Object.assign(this, {url, WebSocket, setTimeout, clearTimeout, onChange, onListing, onGraphic, onReopen});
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

    /* Closed: started again, its first socket is no reopening, the page reading anew as it
       starts it. */
    stop() {
        this.stopped = true;
        this.hasClosed = false;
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
            const listing = listingOf(json);
            const graphic = graphicOf(json);

            if (change)
                this.onChange(change);
            else if (listing && this.onListing)
                this.onListing(listing);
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
