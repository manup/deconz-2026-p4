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
   coordinator's place. Pure. */

import {keyOf} from './network.js';

export const PLAN_PER_UNIT = 100;       /* a map unit, 1 cm, in the plan's tenths of a millimetre */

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
