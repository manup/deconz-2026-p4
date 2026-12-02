/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The network as the Network page draws it (docs/internal/network-map-plan.md): its
   nodes, the coordinator and the snapshot's devices; its links, as the neighbour tables
   read so far say; each node's hops from the coordinator; and where each is drawn. Pure:
   the snapshot's devices, the tables and the names in, the network out.

   A node is keyed by its IEEE address as 16 lower-case hex digits, whichever way the
   snapshot (0x…) or a table (colons) writes it. A link joins two nodes one of whose
   tables names the other, whichever named it: the LQI of each side is kept apart. A node
   no table names is in no link and drawn apart, in a row below: nothing is guessed. */

export const RING = 120;               /* between two hops' rings */
export const SPACING = 64;             /* two nodes at least this far apart */
export const ROW_SPACING = 170;        /* the unlinked row's nodes */

/* "0x1a2b" → 0x1a2b; null for anything else. */
export function addressOf(text) {
    if (typeof text !== 'string' || !/^0x[0-9a-fA-F]{1,4}$/.test(text))
        return null;

    return parseInt(text.slice(2), 16);
}

/* "0x00124b0000a1b2c3", "00:12:4b:00:00:a1:b2:c3" or "00124B0000A1B2C3" → "00124b0000a1b2c3". */
export function keyOf(text) {
    if (typeof text !== 'string')
        return null;

    const hex = text.replace(/^0x/i, '').replace(/:/g, '').toLowerCase();
    return /^[0-9a-f]{1,16}$/.test(hex) ? hex.padStart(16, '0') : null;
}

/* The REST API's uniqueid of a key: "00:12:4b:…". */
export function macOfKey(key) {
    return key.match(/../g).join(':');
}

export function nwkText(nwk) {
    return Number.isInteger(nwk) ? '0x' + nwk.toString(16).padStart(4, '0') : '–';
}

/* A device's name as the pages show it: the name it was given, else its model, else its
   network address. */
export function deviceName(name, device) {
    return name || (device && device.model) || nwkText(device ? addressOf(device.nwk) : null);
}

const linkKey = (a, b) => (a < b ? a + '|' + b : b + '|' + a);

/* The nodes and links of the snapshot's devices, the coordinator's key (null while not
   known), the tables read ({key → {lastread, neighbors}}) and the names known ({key →
   name}). previous, the network built before, keeps each node's parent while it still
   is one, so a table read anew does not turn the drawing for an LQI that moved. */
export function buildNetwork({devices, coordinator, tables, names, previous}) {
    const nodes = new Map();
    const byNwk = new Map();
    const tableOf = (key) => (tables && tables.get(key)) || null;

    if (coordinator) {
        nodes.set(coordinator, {key: coordinator, nwk: 0, kind: 'coordinator', device: null,
                                name: (names && names.get(coordinator)) || 'Coordinator', table: tableOf(coordinator)});
        byNwk.set(0, coordinator);
    }

    for (const device of devices || []) {
        const key = keyOf(device.ieee);

        if (!key || nodes.has(key))
            continue;

        const nwk = addressOf(device.nwk);
        nodes.set(key, {key, nwk, kind: 'unknown', device, name: deviceName(names && names.get(key), device),
                        table: tableOf(key)});

        if (nwk !== null && !byNwk.has(nwk))
            byNwk.set(nwk, key);
    }

    /* a record's node: by its IEEE address, else by its network address */
    const nodeOf = (record) => {
        const key = keyOf(record.uniqueid);

        if (key && nodes.has(key))
            return key;

        const nwk = addressOf(record.nwk);
        return nwk !== null && byNwk.has(nwk) ? byNwk.get(nwk) : null;
    };

    const links = new Map();

    for (const owner of nodes.values()) {
        const records = owner.table && Array.isArray(owner.table.neighbors) ? owner.table.neighbors : [];

        if (records.length > 0 && owner.kind !== 'coordinator')
            owner.kind = 'router';          /* only a router keeps a table */

        for (const record of records) {
            const other = nodeOf(record);

            if (other === null || other === owner.key || record.relationship === 'previous child')
                continue;

            const node = nodes.get(other);

            if (node.kind === 'unknown' && (record.type === 'router' || record.type === 'end device'))
                node.kind = record.type === 'router' ? 'router' : 'end';

            const key = linkKey(owner.key, other);
            const link = links.get(key) || {key, a: owner.key < other ? owner.key : other, b: owner.key < other ? other : owner.key,
                                             lqi: {}, relationship: {}};
            link.lqi[owner.key] = Number.isFinite(record.lqi) ? record.lqi : null;
            link.relationship[owner.key] = record.relationship || null;
            links.set(key, link);
        }
    }

    const network = {nodes, links, byNwk, coordinator: coordinator || null};
    hopsOf(network, previous);
    return network;
}

/* The other end of link from key. */
export function otherEnd(link, key) {
    return link.a === key ? link.b : link.a;
}

/* The LQI a link is drawn with: the weaker side's, of those known; null for none. */
export function linkLqi(link) {
    const known = Object.values(link.lqi).filter((lqi) => Number.isFinite(lqi));
    return known.length > 0 ? Math.min(...known) : null;
}

/* Each node's hop from the coordinator, by the links, and its parent, a neighbour one
   hop nearer: the one it had while still one, else the best heard, else the first by key.
   Nodes no link reaches keep hop null. */
function hopsOf(network, previous) {
    const {nodes, links, coordinator} = network;
    const around = new Map([...nodes.keys()].map((key) => [key, []]));

    for (const link of links.values()) {
        around.get(link.a).push(link);
        around.get(link.b).push(link);
    }

    for (const node of nodes.values()) {
        node.hop = null;
        node.parent = null;
    }

    network.around = around;

    if (!coordinator)
        return;

    nodes.get(coordinator).hop = 0;
    const queue = [coordinator];

    while (queue.length > 0) {
        const key = queue.shift();
        const hop = nodes.get(key).hop;

        for (const link of around.get(key)) {
            const other = nodes.get(otherEnd(link, key));

            if (other.hop === null) {
                other.hop = hop + 1;
                queue.push(other.key);
            }
        }
    }

    for (const node of nodes.values()) {
        if (!node.hop)
            continue;

        const nearer = around.get(node.key)
            .filter((link) => nodes.get(otherEnd(link, node.key)).hop === node.hop - 1)
            .map((link) => ({key: otherEnd(link, node.key), lqi: linkLqi(link) ?? -1}))
            .sort((x, y) => y.lqi - x.lqi || (x.key < y.key ? -1 : 1));
        const before = previous && previous.nodes.get(node.key);

        if (before && before.parent && nearer.some((n) => n.key === before.parent))
            node.parent = before.parent;
        else
            node.parent = nearer.length > 0 ? nearer[0].key : null;
    }
}

/* Where each node is drawn, {key → {x, y}}, the coordinator at 0, 0, each hop drawn near
   a ring of its own. A node starts where it was (previous, the positions before) or, new,
   where a radial tree puts it, each given a share of its parent's arc as large as the
   nodes it leads to, turned a little by its key so no chain lies on one line; then the
   links pull, the nodes push each other off and each is held to its ring, a fixed number
   of rounds, and nodes still too close are pushed apart. A node that was drawn stays near
   where it was. A pinned node (pins, {key → {x, y}}, where its user put it) stays exactly
   there, held as the coordinator is, the others laid out around it. A node held
   (options.held, {key → {x, y}}, where a plan's mark puts it) stays there too, but not
   marked pinned; a pin goes before it. The coordinator is at its pin, else at
   options.origin, {x, y}, the middle when none is given, the rings about it. The unlinked go
   in rows below, but for the pinned and the held. */
export function layoutNetwork(network, previous, pins = new Map(), {origin = {x: 0, y: 0}, held = new Map()} = {}) {
    const {nodes, coordinator} = network;
    const centre = (coordinator && pins.get(coordinator)) || origin;
    const at = new Map();
    const children = new Map([...nodes.keys()].map((key) => [key, []]));
    const byKey = (x, y) => (x < y ? -1 : x > y ? 1 : 0);

    for (const node of nodes.values()) {
        if (node.parent)
            children.get(node.parent).push(node.key);
    }

    for (const list of children.values())
        list.sort(byKey);

    const weight = new Map();
    const weigh = (key) => {
        const w = Math.max(1, children.get(key).reduce((sum, child) => sum + weigh(child), 0));
        weight.set(key, w);
        return w;
    };

    if (coordinator && nodes.has(coordinator)) {
        weigh(coordinator);
        at.set(coordinator, {x: centre.x, y: centre.y, ...(pins.has(coordinator) ? {isPinned: true} : {})});

        const place = (key, from, to) => {
            const total = Math.max(1, children.get(key).reduce((sum, child) => sum + weight.get(child), 0));
            let start = from;

            for (const child of children.get(key)) {
                const share = (to - from) * weight.get(child) / total;
                const angle = start + share / 2 + (turnOf(child) - 0.5) * Math.min(share, 0.6);
                const radius = nodes.get(child).hop * RING;
                at.set(child, {x: centre.x + radius * Math.cos(angle), y: centre.y + radius * Math.sin(angle)});
                place(child, start, start + share);
                start += share;
            }
        };

        /* from the top, clockwise */
        place(coordinator, -Math.PI / 2, Math.PI * 1.5);

        for (const [key, p] of at) {
            const before = previous && previous.get(key);

            if (before && !before.isApart && key !== coordinator)
                at.set(key, {x: before.x, y: before.y});
        }
    }

    const fixed = new Set(coordinator && at.has(coordinator) ? [coordinator] : []);

    for (const [key, p] of held) {
        if (nodes.has(key) && key !== coordinator && !pins.has(key)) {
            at.set(key, {x: p.x, y: p.y});
            fixed.add(key);
        }
    }

    for (const [key, pin] of pins) {
        if (nodes.has(key) && key !== coordinator) {
            at.set(key, {x: pin.x, y: pin.y, isPinned: true});
            fixed.add(key);
        }
    }

    if (coordinator && at.has(coordinator)) {
        settle(at, network, fixed, previous ? 60 : FORCE_ROUNDS, centre);
        relax(at, fixed);
    }

    const unlinked = [...nodes.values()].filter((node) => !at.has(node.key)).map((node) => node.key).sort(byKey);

    if (unlinked.length > 0) {
        const ys = [...at.values()].map((p) => p.y);
        const top = ys.length > 0 ? Math.max(...ys) + RING : 0;
        const perRow = Math.max(3, Math.min(6, unlinked.length));
        const width = (Math.min(perRow, unlinked.length) - 1) * ROW_SPACING;

        unlinked.forEach((key, i) => {
            const row = Math.floor(i / perRow);
            const inRow = Math.min(perRow, unlinked.length - row * perRow);
            const rowWidth = (inRow - 1) * ROW_SPACING;
            at.set(key, {x: centre.x - width / 2 + (width - rowWidth) / 2 + (i % perRow) * ROW_SPACING, y: top + row * 70,
                         isApart: true});
        });
    }

    return at;
}

const FORCE_ROUNDS = 300;

/* 0 to 1, a node's own, from its key */
function turnOf(key) {
    return parseInt(key.slice(-4), 16) / 0xffff;
}

/* The links as springs RING long, every two nodes pushing each other off, each node held
   to its hop's ring about origin, the coordinator's place; rounds rounds, each moving less than the one before. The fixed, the
   coordinator and the pinned, are held; a node of no hop known is held to no ring. */
function settle(at, network, fixed, rounds, origin) {
    const keys = [...at.keys()].sort();
    const links = [...network.links.values()].filter((link) => at.has(link.a) && at.has(link.b));
    const push = new Map(keys.map((key) => [key, {x: 0, y: 0}]));

    for (let round = 0; round < rounds; round++) {
        const cool = 1 - round / rounds;

        for (const d of push.values()) {
            d.x = 0;
            d.y = 0;
        }

        for (let i = 0; i < keys.length; i++) {
            const p = at.get(keys[i]);

            for (let j = i + 1; j < keys.length; j++) {
                const q = at.get(keys[j]);
                const dx = q.x - p.x;
                const dy = q.y - p.y;
                const d2 = Math.max(dx * dx + dy * dy, 100);
                const d = Math.sqrt(d2);
                const f = RING * RING * 0.5 / d2;
                push.get(keys[i]).x -= dx / d * f;
                push.get(keys[i]).y -= dy / d * f;
                push.get(keys[j]).x += dx / d * f;
                push.get(keys[j]).y += dy / d * f;
            }
        }

        for (const link of links) {
            const p = at.get(link.a);
            const q = at.get(link.b);
            const dx = q.x - p.x;
            const dy = q.y - p.y;
            const d = Math.max(Math.hypot(dx, dy), 1);
            const f = (d - RING) * 0.06;
            push.get(link.a).x += dx / d * f;
            push.get(link.a).y += dy / d * f;
            push.get(link.b).x -= dx / d * f;
            push.get(link.b).y -= dy / d * f;
        }

        for (const key of keys) {
            if (fixed.has(key))
                continue;

            const p = at.get(key);
            const d = push.get(key);
            const hop = network.nodes.get(key).hop;

            /* its ring about the coordinator, wherever that is */
            if (hop !== null) {
                const ox = p.x - origin.x;
                const oy = p.y - origin.y;
                const r = Math.max(Math.hypot(ox, oy), 1);
                const f = (hop * RING - r) * 0.2;
                d.x += ox / r * f;
                d.y += oy / r * f;
            }

            const length = Math.hypot(d.x, d.y);
            const most = 2 + 18 * cool;

            if (length > most) {
                d.x *= most / length;
                d.y *= most / length;
            }

            p.x += d.x;
            p.y += d.y;
        }
    }
}

/* Nodes closer than SPACING pushed apart, the fixed held, the other of a fixed one pushed
   the whole way; a few rounds, in key order. */
function relax(at, fixed) {
    const keys = [...at.keys()].sort();

    for (let round = 0; round < 40; round++) {
        let moved = false;

        for (let i = 0; i < keys.length; i++) {
            for (let j = i + 1; j < keys.length; j++) {
                const p = at.get(keys[i]);
                const q = at.get(keys[j]);
                let dx = q.x - p.x;
                let dy = q.y - p.y;
                let d = Math.hypot(dx, dy);

                if (d >= SPACING)
                    continue;

                if (d < 0.01) {
                    dx = 1;
                    dy = 0;
                    d = 1;
                }

                const heldP = fixed.has(keys[i]);
                const heldQ = fixed.has(keys[j]);

                if (heldP && heldQ)
                    continue;

                const push = (SPACING - d) / (heldP || heldQ ? 1 : 2);
                const ux = dx / d * push;
                const uy = dy / d * push;

                if (!heldP) {
                    p.x -= ux;
                    p.y -= uy;
                }

                if (!heldQ) {
                    q.x += ux;
                    q.y += uy;
                }

                moved = true;
            }
        }

        if (!moved)
            break;
    }
}

/* The routers whose tables are worth asking for: the coordinator, and every node a table
   names a router, or that kept one; in hop order, the nearest first. */
export function tablesToRead(network) {
    return [...network.nodes.values()]
        .filter((node) => node.kind === 'coordinator' || node.kind === 'router')
        .sort((x, y) => (x.hop ?? 99) - (y.hop ?? 99) || (x.key < y.key ? -1 : 1))
        .map((node) => node.key);
}

/* A node's links as its panel lists them: the neighbour, the relationship as this node's
   table names it (else as the neighbour's names it, turned round), and each side's LQI. */
const TURNED = {parent: 'child', child: 'parent', sibling: 'sibling', none: 'none'};

export function neighboursOf(network, key) {
    const node = network.nodes.get(key);

    if (!node)
        return [];

    return network.around.get(key)
        .map((link) => {
            const other = otherEnd(link, key);
            const mine = link.relationship[key];
            const theirs = link.relationship[other];
            return {
                key: other,
                name: network.nodes.get(other).name,
                nwk: network.nodes.get(other).nwk,
                relationship: mine || (theirs ? TURNED[theirs] || theirs : null),
                heardHere: link.lqi[key] ?? null,      /* how this node hears the other */
                heardThere: link.lqi[other] ?? null,   /* how the other hears this one */
            };
        })
        .sort((x, y) => (y.heardHere ?? y.heardThere ?? -1) - (x.heardHere ?? x.heardThere ?? -1) ||
                        (x.key < y.key ? -1 : 1));
}
