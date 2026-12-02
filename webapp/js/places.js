/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* One place a device, shared by the map and the plan. Places are in the plan's frame; the
   map's unit is a centimetre of it, so the map's spacing reads as a room's, and a pin kept
   by …/devices/<uniqueid>/position is in the map's units. A device's place is its pin when
   pinned, else the point of the plan's mark bound to it; a plan's gateway mark is the
   coordinator's place.

   A device pinned that the plan's file has no mark for is drawn at its pin with a mark
   chosen by the REST type of its first sub-device, added to the plan as read and never
   written to it; one neither marked nor pinned is not on the plan. Pure. */

import {keyOf} from './network.js';
import {isUnreachable} from './plan.js';

export const PLAN_PER_UNIT = 100;       /* a map unit, 1 cm, in the plan's tenths of a millimetre */
export const PINNED_ID = 2 ** 32;       /* the first id of a mark added for a pinned device: past a file's every id */
export const DEVICE_MARK = 'mark/device';
const ORDER_TOP = 32767;                /* a mark added drawn over all its file draws */

/* A device's mark by the REST type of its first sub-device, its main one: by type alone,
   never by a model. */
const MARKS = new Map([
    ...['Color light', 'Color temperature light', 'Dimmable light', 'Extended color light', 'On/Off light']
        .map((type) => [type, 'mark/light']),
    ...['Smart plug', 'On/Off plug-in unit', 'Dimmable plug-in unit'].map((type) => [type, 'mark/plug']),
    ['Range extender', 'mark/repeater'],
    ['ZHAPresence', 'mark/motion'],
    ...['ZHATemperature', 'ZHAHumidity', 'ZHAPressure'].map((type) => [type, 'mark/climate']),
    ['ZHALightLevel', 'mark/light-level'],
]);

/* Every file a device's mark may be, so the plan reads them with its own. */
export const MARK_FILES = [...new Set([...MARKS.values(), DEVICE_MARK])];

/* A map place, {x, y}, as a point of the plan, [x, y]. */
export function toPlan(p) {
    return [p.x * PLAN_PER_UNIT, p.y * PLAN_PER_UNIT];
}

/* A point of the plan, [x, y], as a map place, {x, y}. */
export function toMap(point) {
    return {x: point[0] / PLAN_PER_UNIT, y: point[1] / PLAN_PER_UNIT};
}

/* A resource's device's key, as the map keys a node, from its uniqueid "00:0b:…-01"; null
   for a resource of none. */
export function deviceKeyOf(resource) {
    const uniqueid = resource && typeof resource.uniqueid === 'string' ? resource.uniqueid : '';
    return keyOf(uniqueid.split('-')[0]);
}

/* The plan's own marks, those placed in it rather than in a file it names: [{chain, item,
   at}], at the mark's point. */
export function marksOf(doc) {
    const points = new Map(doc.points.map((p) => [p.id, [p.x, p.y]]));

    return doc.instances.filter((item) => item.file.startsWith('mark/') && points.has(item.position))
        .map((item) => ({chain: String(item.id), item, at: points.get(item.position)}));
}

/* Each bound mark's device, by the first of its resources that names one: chain → key. A
   device bound to two marks keeps the first, as one device has one place; the gateway mark
   is the coordinator's, never a device's. */
export function markDevices(doc, bindings, known) {
    const out = new Map();
    const taken = new Set();

    for (const {chain, item} of marksOf(doc)) {
        if (item.file === 'mark/gateway')
            continue;

        const key = (bindings.get(chain) || []).map((r) => deviceKeyOf(known.get(r))).find(Boolean);

        if (key && !taken.has(key)) {
            out.set(chain, key);
            taken.add(key);
        }
    }

    return out;
}

/* Where each bound device is when no pin says otherwise: key → its mark's point as a map
   place. */
export function markPlaces(doc, bindings, known) {
    const marks = new Map(marksOf(doc).map((m) => [m.chain, m.at]));
    const out = new Map();

    for (const [chain, key] of markDevices(doc, bindings, known))
        out.set(key, toMap(marks.get(chain)));

    return out;
}

/* The coordinator's place: the plan's gateway mark as a map place; without one the middle
   of the plan's points, so it is not drawn in the plan's corner. */
export function gatewayPlace(doc) {
    const gateway = marksOf(doc).find((m) => m.item.file === 'mark/gateway');

    if (gateway)
        return toMap(gateway.at);

    if (doc.points.length === 0)
        return {x: 0, y: 0};

    const xs = doc.points.map((p) => p.x);
    const ys = doc.points.map((p) => p.y);
    return toMap([(Math.min(...xs) + Math.max(...xs)) / 2, (Math.min(...ys) + Math.max(...ys)) / 2]);
}

/* The mark of a device whose first sub-device is of a REST type: any type not known a plain
   mark/device. */
export function markOfType(type) {
    return MARKS.get(type) || DEVICE_MARK;
}

/* The resources a device's own mark follows: each light and sensor of known whose uniqueid
   is the device's, in the order its sub-devices are listed, the main one first; any they do
   not list after them, in known's order. */
export function deviceResources(key, known, subdevices = []) {
    const order = subdevices.map((sub) => sub && sub.uniqueid);
    const rank = (address) => {
        const i = order.indexOf(known.get(address).uniqueid);
        return i < 0 ? order.length : i;
    };

    return [...known.keys()].filter((address) => deviceKeyOf(known.get(address)) === key).sort((a, b) => rank(a) - rank(b));
}

/* The devices that do not answer, by key, of the lights and sensors as last heard: each
   whose resources do not, as the plan reads a mark's (plan.js). */
export function unreachableDevices(known) {
    const byDevice = new Map();

    for (const address of known.keys()) {
        const key = deviceKeyOf(known.get(address));
        if (key)
            byDevice.set(key, [...(byDevice.get(key) || []), address]);
    }

    return new Set([...byDevice].filter(([, resources]) => isUnreachable(resources, known)).map(([key]) => key));
}

/* The snapshot's devices that may have a place of their own: each with sub-devices, not the
   coordinator, and bound to no mark of the plan's file (marked, a set of keys); by key, in
   the snapshot's order. */
export function unmarkedOf(devices, coordinator, marked) {
    const out = [];

    for (const device of devices || []) {
        const key = keyOf(device.ieee);
        if (key && key !== coordinator && !marked.has(key) && !out.includes(key) &&
            Array.isArray(device.values) && device.values.length > 0)
            out.push(key);
    }

    return out;
}

/* What the plan shows of the devices its file has no mark for, of pins (key → a point of the
   plan) and answers (key → {name, subdevices}, as GET /devices/<uniqueid> gave them): `marks`,
   each pinned device's mark at its pin, [{key, file, at}]; `rows`, each not pinned, the
   devices not on the plan, [{key, name}] by name, a device of no name named by nameless(key),
   as the map names its node. A device whose sub-devices are not known, or still none, is in
   neither. */
export function unmarkedPlaces(unmarked, pins, answers, nameless = (key) => key) {
    const marks = [];
    const rows = [];

    for (const key of unmarked) {
        const answer = answers.get(key);
        if (!answer || !Array.isArray(answer.subdevices) || answer.subdevices.length === 0)
            continue;

        if (pins.has(key))
            marks.push({key, file: markOfType(answer.subdevices[0].type), at: pins.get(key)});
        else
            rows.push({key, name: answer.name || nameless(key)});
    }

    rows.sort((a, b) => a.name.localeCompare(b.name) || (a.key < b.key ? -1 : 1));
    return {marks, rows};
}

/* The plan as read with marks added, [{id, file, at}]: a new document, the file's own left as
   it was, so what is drawn of it is posed anew. Each mark is an instance of its file's
   symbol at a point of its own of the mark's id, in the plan's frame, over all the file
   draws; its id, from PINNED_ID, is never one of the file's. */
export function withMarks(doc, marks) {
    return {...doc,
            points: [...doc.points, ...marks.map((m) => ({id: m.id, x: m.at[0], y: m.at[1], z: 0}))],
            instances: [...doc.instances, ...marks.map((m) => ({id: m.id, group: 0, symbol: 0, file: m.file,
                                                                symbolName: m.file.split('/')[1], position: m.id,
                                                                rotation: 0, scaleX: 1000, scaleY: 1000, flags: 0,
                                                                order: ORDER_TOP}))]};
}
