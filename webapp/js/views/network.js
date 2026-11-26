/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Network page's drawing (docs/internal/network-map-plan.md): the network network.js
   builds, as an SVG after the v21 page's map, and the APS events played on it.

   The coordinator in amber, routers filled, end devices hollow, a node not heard in this
   run faded; a link as thick as its weaker side's LQI. Nodes come in hop by hop from the
   coordinator the first time there are links; a node that moves glides. An event is a
   dot from its source to its destination, whose ring flashes as it lands, amber, or red
   when the request was not delivered. APS source and destination are the ends of a route,
   not a radio hop: a dot runs along the link where the two are neighbours, and along a
   dashed line of its own where they are not, so no route is drawn that no table told.
   With reduced motion asked for, nothing travels: the link or line and the ring light
   where the dot would have landed.

   A node is a button: chosen, the panel lists its neighbours, each side's LQI and the
   table's age, and the map dims the rest. Escape lets it go. */

import {h, svg, setText, setClass} from '../dom.js';
import {count, span} from '../format.js';
import {Playback} from '../aps.js';
import {keyOf, linkLqi, macOfKey, neighboursOf, nwkText, otherEnd} from '../network.js';

const TRAVEL_MS = 700;                  /* a dot along its way */
const RING_MS = 700;                    /* a landing's ring */
const HIT_MS = 900;                     /* a link lit after a dot */
const MOVE_MS = 600;                    /* a node gliding to its new place */
const REVEAL_HOP_MS = 450;              /* the first drawing: each hop after the one before */
const REVEAL_EACH_MS = 35;
const COUNT_WINDOW_MS = 60000;
const MARGIN_X = 160;                   /* room for the labels beside the outer nodes */
const MARGIN_Y = 44;
const MIN_W = 620;
const MIN_H = 380;
const CROWDED = 28;                     /* more nodes than this: their addresses only when chosen */
const MIN_SCALE = 0.72;                 /* the drawing no smaller: 11 units of text 8 px at least */
const LABEL_MAX = 22;                   /* a longer name cut, whole in its title and the panel */

const KIND_WORDS = {coordinator: 'coordinator', router: 'router', end: 'end device', unknown: 'type not known'};
const RADIUS = {coordinator: 8, router: 6, end: 5, unknown: 5};
const STREAM_WORDS = {off: 'off', connecting: 'connecting', live: 'live', closed: 'reconnecting'};

const linkKey = (a, b) => (a < b ? a + '|' + b : b + '|' + a);

function createBar(onTraffic) {
    const toggle = h('button', {type: 'button', class: 'button', 'aria-pressed': 'true'}, 'Pause traffic');
    const stream = h('span', {class: 'net-stream'});
    const counts = h('span', {class: 'net-counts mono'});
    const element = h('div', {class: 'net-bar'},
                      h('span', {class: 'label'}, 'APS traffic'), stream, counts, h('span', {class: 'net-bar-end'}, toggle));

    toggle.addEventListener('click', () => onTraffic(toggle.getAttribute('aria-pressed') !== 'true'));
    return {element, toggle, stream, counts};
}

function createKey() {
    const item = (cls, text, mark) => h('li', {}, svg('svg', {class: 'net-key-mark', viewBox: '-9 -9 18 18', 'aria-hidden': 'true'},
                                                     mark || svg('circle', {class: 'node-dot ' + cls, r: 5})), text);
    return h('ul', {class: 'net-key'},
             item('kind-coordinator', 'coordinator'),
             item('kind-router', 'router'),
             item('kind-end', 'end device'),
             item('kind-unknown', 'type not known yet'),
             item('kind-end is-quiet', 'not heard in this run'),
             item('', 'link, thicker as its LQI is higher', svg('line', {class: 'link', x1: -8, y1: 0, x2: 8, y2: 0})),
             item('', 'not neighbours: the route is not known', svg('line', {class: 'route', x1: -8, y1: 0, x2: 8, y2: 0})),
             item('', 'an APS frame on its way', svg('circle', {class: 'packet', r: 3})),
             item('', 'a request not delivered', svg('circle', {class: 'packet is-failed', r: 3})));
}

export function create(root, {onTraffic, onSelect, reducedMotion}) {
    const bar = createBar(onTraffic);
    const layers = {links: svg('g', {class: 'links'}), routes: svg('g', {class: 'routes'}),
                    nodes: svg('g', {class: 'nodes'}), packets: svg('g', {class: 'packets'})};
    const map = svg('svg', {class: 'net', role: 'group', 'aria-label': 'Network map', preserveAspectRatio: 'xMidYMid meet'},
                    layers.links, layers.routes, layers.packets, layers.nodes);
    const note = h('p', {class: 'net-note'});
    const panel = h('aside', {class: 'net-panel', 'aria-label': 'Chosen node'});
    const figure = h('figure', {class: 'net-figure'}, h('div', {class: 'net-frame'}, map), note, createKey());

    root.append(bar.element, h('div', {class: 'net-body'}, figure, panel));

    const nodeEls = new Map();
    const linkEls = new Map();
    const playback = new Playback();
    const flights = [];                 /* {dot, from, to, startAt, isOk, route} */
    const counted = {in: [], out: [], failed: []};
    let network = null;
    let state = null;
    let selected = null;
    let panelFor = null;                /* what the panel was built for: selection and network */
    let panelParts = null;
    let box = null;                     /* the viewBox drawn, gliding to target */
    let boxTarget = null;
    let boxFrom = null;
    let boxAt = 0;
    let revealed = false;               /* the hop by hop entrance done, or begun */
    let raf = 0;
    let shown = false;

    const motion = () => !reducedMotion();

    /* ---- the nodes and links ---- */

    function createNode(node) {
        const dot = svg('circle', {class: 'node-dot'});
        const halo = svg('circle', {class: 'node-halo'});
        const ring = svg('circle', {class: 'node-ring', opacity: 0});
        const name = svg('text', {class: 'node-name', y: -2});
        const addr = svg('text', {class: 'node-addr', y: 10});
        const title = svg('title');
        const g = svg('g', {class: 'node', tabindex: 0, role: 'button'}, title, halo, ring, dot, name, addr);
        const el = {g, dot, halo, ring, name, addr, title, at: null, from: null, to: null, moveAt: 0, revealAt: 0,
                    flashAt: -1e9, flashFailed: false};

        g.addEventListener('click', () => choose(el.key === selected ? null : el.key));
        g.addEventListener('keydown', (event) => {
            if (event.key === 'Enter' || event.key === ' ') {
                event.preventDefault();
                choose(el.key === selected ? null : el.key);
            }
        });
        el.key = node.key;
        return el;
    }

    function place(el, p) {
        el.g.setAttribute('transform', 'translate(' + p.x.toFixed(1) + ' ' + p.y.toFixed(1) + ')');
    }

    function drawNode(el, node, p, now, order) {
        const r = RADIUS[node.kind];
        const right = p.isApart || p.x >= -1;
        const heard = node.kind === 'coordinator' || (node.device && Number.isFinite(node.device.lastheard));
        const hop = node.hop === null ? 'in no neighbour table' : node.hop === 0 ? 'the coordinator'
                                                                                : node.hop + (node.hop === 1 ? ' hop' : ' hops');

        /* the node's other classes kept: one taken off and put back a frame later fades */
        for (const kind of Object.keys(RADIUS))
            setClass(el.g, 'kind-' + kind, node.kind === kind);

        setClass(el.g, 'is-quiet', !heard);
        el.dot.setAttribute('r', r);
        el.halo.setAttribute('r', r + 5);
        el.ring.setAttribute('r', r + 3);

        for (const text of [el.name, el.addr]) {
            text.setAttribute('x', right ? r + 6 : -(r + 6));
            text.setAttribute('text-anchor', right ? 'start' : 'end');
        }

        setText(el.name, node.name.length > LABEL_MAX ? node.name.slice(0, LABEL_MAX - 1).trimEnd() + '…' : node.name);
        setText(el.addr, nwkText(node.nwk));
        setText(el.title, node.name + ' · ' + nwkText(node.nwk));
        el.g.setAttribute('aria-label', node.name + ', ' + KIND_WORDS[node.kind] + ', ' + nwkText(node.nwk) + ', ' + hop);

        if (el.at === null) {
            el.at = {...p};
            el.to = {...p};
            el.revealAt = revealed ? now : now + (node.hop ?? 0) * REVEAL_HOP_MS + order * REVEAL_EACH_MS;
            place(el, p);
        } else if (Math.abs(el.to.x - p.x) > 0.5 || Math.abs(el.to.y - p.y) > 0.5) {
            el.from = {...el.at};
            el.to = {...p};
            el.moveAt = now;
        }
    }

    function drawLink(el, link) {
        const lqi = linkLqi(link);
        el.line.setAttribute('stroke-width', lqi === null ? 0.8 : (0.6 + 2.4 * lqi / 255).toFixed(2));
        setClass(el.line, 'is-unrated', lqi === null);
    }

    /* The network built anew and where its nodes go: nodes and links made, kept or let go. */
    function setNetwork(next, positions) {
        const now = performance.now();
        const firstWithLinks = !revealed && next.links.size > 0;

        network = next;

        if (!revealed && !firstWithLinks && nodeEls.size === 0 && next.nodes.size > 0 && !next.coordinator)
            revealed = true;                /* no coordinator yet: nothing to come in from */

        const order = [...next.nodes.values()].sort((x, y) => (x.hop ?? 99) - (y.hop ?? 99) || (x.key < y.key ? -1 : 1));

        order.forEach((node, i) => {
            let el = nodeEls.get(node.key);

            if (!el) {
                el = createNode(node);
                nodeEls.set(node.key, el);
            }

            drawNode(el, node, positions.get(node.key), now, i);
        });

        for (const [key, el] of nodeEls) {
            if (!next.nodes.has(key)) {
                el.g.remove();
                nodeEls.delete(key);
            }
        }

        /* in hop order, the order Tab takes them in; moved only when it changed, as a
           node moved loses the focus */
        const wanted = order.map((node) => nodeEls.get(node.key).g);
        const children = layers.nodes.children;

        if (wanted.length !== children.length || wanted.some((g, i) => children[i] !== g)) {
            const focused = document.activeElement;

            layers.nodes.append(...wanted);

            if (focused && focused !== document.activeElement && layers.nodes.contains(focused))
                focused.focus({preventScroll: true});
        }

        for (const link of next.links.values()) {
            let el = linkEls.get(link.key);

            if (!el) {
                el = {line: svg('line', {class: 'link'}), hitAt: -1e9, revealAt: 0};
                const a = next.nodes.get(link.a);
                const b = next.nodes.get(link.b);
                el.revealAt = revealed ? now : now + Math.max(a.hop ?? 0, b.hop ?? 0) * REVEAL_HOP_MS + 200;
                linkEls.set(link.key, el);
                layers.links.append(el.line);
            }

            el.link = link;
            drawLink(el, link);
        }

        for (const [key, el] of linkEls) {
            if (!next.links.has(key)) {
                el.line.remove();
                linkEls.delete(key);
            }
        }

        if (firstWithLinks)
            revealed = true;

        if (!motion()) {
            for (const el of nodeEls.values())
                el.revealAt = now;

            for (const el of linkEls.values())
                el.revealAt = now;
        }

        if (selected && !next.nodes.has(selected))
            selected = null;

        drawSelection();
        setClass(map, 'is-crowded', next.nodes.size > CROWDED);
        fitBox(positions, now);
        drawNote();
        panelFor = null;
        drawPanel();
        run();
    }

    function fitBox(positions, now) {
        const points = [...positions.values()];

        if (points.length === 0)
            return;

        const xs = points.map((p) => p.x);
        const ys = points.map((p) => p.y);
        const cx = (Math.min(...xs) + Math.max(...xs)) / 2;
        const cy = (Math.min(...ys) + Math.max(...ys)) / 2;
        const w = Math.max(MIN_W, Math.max(...xs) - Math.min(...xs) + 2 * MARGIN_X);
        const hgt = Math.max(MIN_H, Math.max(...ys) - Math.min(...ys) + 2 * MARGIN_Y);
        const target = {x: cx - w / 2, y: cy - hgt / 2, w, h: hgt};

        map.style.minWidth = Math.round(w * MIN_SCALE) + 'px';

        if (boxTarget && ['x', 'y', 'w', 'h'].every((k) => Math.abs(boxTarget[k] - target[k]) < 0.5))
            return;

        if (!box || !motion()) {
            box = target;
            boxTarget = target;
            drawBox();
            return;
        }

        boxFrom = {...box};
        boxTarget = target;
        boxAt = now;
    }

    function drawBox() {
        map.setAttribute('viewBox', [box.x, box.y, box.w, box.h].map((n) => n.toFixed(1)).join(' '));
    }

    /* ---- choosing a node ---- */

    function choose(key) {
        selected = key;
        drawSelection();
        panelFor = null;
        drawPanel();

        if (onSelect)
            onSelect(key);
    }

    function drawSelection() {
        const near = new Set();

        if (selected && network) {
            near.add(selected);

            for (const link of network.around.get(selected) || [])
                near.add(otherEnd(link, selected));
        }

        for (const [key, el] of nodeEls) {
            setClass(el.g, 'is-selected', key === selected);
            setClass(el.g, 'is-dim', selected !== null && !near.has(key));
            el.g.setAttribute('aria-pressed', key === selected ? 'true' : 'false');
        }

        for (const el of linkEls.values()) {
            const mine = selected !== null && (el.link.a === selected || el.link.b === selected);
            setClass(el.line, 'is-mine', mine);
            setClass(el.line, 'is-dim', selected !== null && !mine);
        }
    }

    root.addEventListener('keydown', (event) => {
        if (event.key === 'Escape' && selected !== null)
            choose(null);
    });

    function drawNote() {
        if (!network) {
            setText(note, '');
            note.hidden = true;
            return;
        }

        let text = '';

        if (!network.coordinator)
            text = 'The links need the API key: enter it above, under Joining, and the neighbour tables are read.';
        else if (network.links.size === 0)
            text = 'No neighbour table read yet. p4 reads the coordinator’s 30 s after the start, then a router a minute.';

        setText(note, text);
        note.hidden = text === '';
    }

    /* The device as the latest snapshot has it: the network keeps the one it was built from. */
    function deviceNow(node) {
        const devices = state && Array.isArray(state.devices) ? state.devices : [];
        return devices.find((device) => keyOf(device.ieee) === node.key) || node.device;
    }

    function heardText(node) {
        const device = deviceNow(node);

        if (node.kind === 'coordinator')
            return 'this gateway';

        if (!device || !Number.isFinite(device.lastheard) || !state || state.t === null)
            return 'not in this run';

        return span(Math.max(state.t - device.lastheard, 0)) + ' ago';
    }

    function framesText(node) {
        const device = deviceNow(node);
        return count(device.rx) + ' · ' + count(device.tx) + (device.txFailed ? ' (' + count(device.txFailed) + ' failed)' : '');
    }

    function tableText(node) {
        if (node.kind === 'end')
            return 'none: an end device keeps no table';

        if (!node.table)
            return node.kind === 'unknown' ? 'none read' : 'not read yet';

        if (!node.table.lastread)
            return 'not read yet';

        return 'read ' + node.table.lastread.replace('T', ' ').replace('Z', ' UTC');
    }

    function row(term, value, mono) {
        const dd = h('dd', {class: mono ? 'mono' : null}, value);
        return [h('dt', {}, term), dd];
    }

    function summaryPanel() {
        const nodes = network ? [...network.nodes.values()] : [];
        const by = (kind) => nodes.filter((node) => node.kind === kind).length;
        const tablesRead = nodes.filter((node) => node.table && node.table.lastread).length;
        const unlinked = nodes.filter((node) => node.hop === null && node.kind !== 'coordinator').length;

        return [
            h('h3', {class: 'net-panel-title'}, 'The network'),
            h('dl', {class: 'net-facts'},
              row('Devices', count(Math.max(nodes.length - (network && network.coordinator ? 1 : 0), 0)), true),
              row('Routers', count(by('router')), true),
              row('End devices', count(by('end')), true),
              row('In no table', count(unlinked), true),
              row('Tables read', count(tablesRead), true)),
            h('p', {class: 'net-hint'}, 'Choose a node, by pointer or Tab and Enter, for its neighbours.'),
        ];
    }

    function nodePanel(node) {
        const device = node.device;
        const heard = h('dd', {class: 'mono'});
        const frames = h('dd', {class: 'mono'});
        const hop = node.hop === null ? 'in no neighbour table' : node.hop === 0 ? '–' : count(node.hop);
        const facts = h('dl', {class: 'net-facts'},
                        row('Type', KIND_WORDS[node.kind]),
                        row('Address', nwkText(node.nwk), true),
                        row('IEEE', macOfKey(node.key), true),
                        row('Hops', hop, true),
                        h('dt', {}, 'Heard'), heard,
                        device ? row('Model', [device.model || '–', device.manufacturer ? ' · ' + device.manufacturer : '']) : null,
                        device ? [h('dt', {}, 'RX · TX'), frames] : null,
                        row('Table', tableText(node)));
        const rows = neighboursOf(network, node.key);
        const body = rows.map((n) => {
            const pick = h('button', {type: 'button', class: 'net-link'}, n.name);
            pick.addEventListener('click', () => {
                choose(n.key);
                const el = nodeEls.get(n.key);

                if (el)
                    el.g.focus();
            });
            return h('tr', {},
                     h('th', {scope: 'row'}, pick, h('span', {class: 'net-nwk mono'}, nwkText(n.nwk))),
                     h('td', {}, n.relationship || '–'),
                     h('td', {class: 'num mono'}, n.heardHere ?? '–'),
                     h('td', {class: 'num mono'}, n.heardThere ?? '–'));
        });
        const table = rows.length === 0
            ? h('p', {class: 'net-hint'}, node.hop === null ? 'No table read names it, and it names none.' : 'No neighbours.')
            : h('table', {class: 'table net-neighbours'},
                h('caption', {class: 'visually-hidden'}, 'Neighbours of ' + node.name),
                h('thead', {}, h('tr', {},
                                 h('th', {scope: 'col'}, 'Neighbour'), h('th', {scope: 'col'}, 'Relation'),
                                 h('th', {scope: 'col', class: 'num', title: 'how this node hears the neighbour'}, 'LQI here'),
                                 h('th', {scope: 'col', class: 'num', title: 'how the neighbour hears this node'}, 'there'))),
                h('tbody', {}, body));
        const close = h('button', {type: 'button', class: 'button net-close'}, 'Close');

        close.addEventListener('click', () => {
            const el = nodeEls.get(node.key);
            choose(null);

            if (el)
                el.g.focus();
        });

        panelParts = {heard, frames: device ? frames : null, node};
        return [h('div', {class: 'net-panel-head'}, h('h3', {class: 'net-panel-title'}, node.name), close), facts,
                h('h4', {class: 'net-panel-sub'}, 'Neighbours'), table];
    }

    function drawPanel() {
        const node = selected && network ? network.nodes.get(selected) : null;
        const signature = node ? node.key : '';

        if (panelFor !== signature) {
            panelFor = signature;
            panelParts = null;
            panel.replaceChildren(...(node ? nodePanel(node) : summaryPanel()));
            setClass(panel, 'is-node', Boolean(node));
        }

        if (panelParts) {
            setText(panelParts.heard, heardText(panelParts.node));

            if (panelParts.frames)
                setText(panelParts.frames, framesText(panelParts.node));
        }
    }

    /* ---- the events ---- */

    function play(event) {
        playback.add(event, performance.now());
        run();
    }

    function flash(key, now, isOk) {
        const el = nodeEls.get(key);

        if (el) {
            el.flashAt = now;
            el.flashFailed = !isOk;
        }
    }

    function start(event, now) {
        if (!network || event.src === event.dst)
            return;

        if (event.isRequest) {
            counted.out.push(now);

            if (!event.isOk)
                counted.failed.push(now);
        } else {
            counted.in.push(now);
        }

        const from = network.byNwk.get(event.src) ?? null;
        const to = event.isGroup ? null : network.byNwk.get(event.dst) ?? null;

        if (event.isGroup) {
            if (from !== null)
                flash(from, now, true);
            return;
        }

        if (from === null || to === null) {
            if (from !== null || to !== null)
                flash(from ?? to, now, event.isOk);
            return;
        }

        const link = linkEls.get(linkKey(from, to));
        let route = null;

        if (link) {
            link.hitAt = now;
        } else {
            route = svg('line', {class: 'route'});
            layers.routes.append(route);
        }

        if (!motion()) {
            flash(to, now, event.isOk);
            flights.push({dot: null, from, to, startAt: now - TRAVEL_MS, isOk: event.isOk, route, landedAt: now});
            return;
        }

        const dot = svg('circle', {class: 'packet' + (event.isOk ? '' : ' is-failed'), r: 3});
        layers.packets.append(dot);
        flights.push({dot, from, to, startAt: now, isOk: event.isOk, route, landedAt: null});
    }

    function drawStream(word) {
        /* a socket opened anew may face p4 started anew, its at from 0 again */
        if (word === 'live')
            playback.reset();

        setText(bar.stream, STREAM_WORDS[word] || word);
        bar.stream.dataset.state = word;
    }

    function setTraffic(on) {
        bar.toggle.setAttribute('aria-pressed', on ? 'true' : 'false');
        setText(bar.toggle, on ? 'Pause traffic' : 'Show traffic');

        if (!on) {
            playback.reset();

            for (const flight of flights.splice(0)) {
                flight.dot?.remove();
                flight.route?.remove();
            }
        }
    }

    function drawCounts(now) {
        for (const list of Object.values(counted)) {
            while (list.length > 0 && now - list[0] > COUNT_WINDOW_MS)
                list.shift();
        }

        setText(bar.counts, count(counted.in.length) + ' in · ' + count(counted.out.length) + ' out' +
                            (counted.failed.length > 0 ? ' · ' + count(counted.failed.length) + ' not delivered' : '') +
                            ', last minute');
    }

    /* ---- the frame loop: runs while anything moves ---- */

    function ease(k) {
        return k < 0.5 ? 2 * k * k : 1 - (-2 * k + 2) ** 2 / 2;
    }

    function frame(now) {
        raf = 0;
        let busy = false;

        for (const event of playback.due(now))
            start(event, now);

        if (playback.next() !== null)
            busy = true;

        if (boxFrom && boxTarget) {
            const k = Math.min(1, (now - boxAt) / MOVE_MS);
            const e = ease(k);
            box = {x: boxFrom.x + (boxTarget.x - boxFrom.x) * e, y: boxFrom.y + (boxTarget.y - boxFrom.y) * e,
                   w: boxFrom.w + (boxTarget.w - boxFrom.w) * e, h: boxFrom.h + (boxTarget.h - boxFrom.h) * e};
            drawBox();

            if (k < 1)
                busy = true;
            else
                boxFrom = null;
        }

        for (const el of nodeEls.values()) {
            if (el.from) {
                const k = motion() ? Math.min(1, (now - el.moveAt) / MOVE_MS) : 1;
                const e = ease(k);
                el.at = {x: el.from.x + (el.to.x - el.from.x) * e, y: el.from.y + (el.to.y - el.from.y) * e};
                place(el, el.at);

                if (k < 1)
                    busy = true;
                else
                    el.from = null;
            }

            const isIn = now >= el.revealAt;
            setClass(el.g, 'is-in', isIn);

            if (!isIn)
                busy = true;

            const f = Math.max(0, 1 - (now - el.flashAt) / RING_MS);

            if (f > 0 || el.ring.getAttribute('opacity') !== '0') {
                const r = RADIUS[network?.nodes.get(el.key)?.kind || 'unknown'];
                el.ring.setAttribute('opacity', f.toFixed(2));
                el.ring.setAttribute('r', (r + 3 + (motion() ? (1 - f) * 9 : 2)).toFixed(1));
                setClass(el.ring, 'is-failed', el.flashFailed);
                busy = busy || f > 0;
            }
        }

        for (const el of linkEls.values()) {
            const a = nodeEls.get(el.link.a);
            const b = nodeEls.get(el.link.b);

            if (!a || !b)
                continue;

            el.line.setAttribute('x1', a.at.x.toFixed(1));
            el.line.setAttribute('y1', a.at.y.toFixed(1));
            el.line.setAttribute('x2', b.at.x.toFixed(1));
            el.line.setAttribute('y2', b.at.y.toFixed(1));
            setClass(el.line, 'is-in', now >= el.revealAt);
            const hit = now - el.hitAt < TRAVEL_MS + HIT_MS;
            setClass(el.line, 'is-hit', hit);
            busy = busy || hit || now < el.revealAt;
        }

        for (let i = flights.length - 1; i >= 0; i--) {
            const flight = flights[i];
            const a = nodeEls.get(flight.from);
            const b = nodeEls.get(flight.to);
            const k = Math.min(1, (now - flight.startAt) / TRAVEL_MS);

            if (!a || !b) {
                flight.dot?.remove();
                flight.route?.remove();
                flights.splice(i, 1);
                continue;
            }

            if (flight.route) {
                flight.route.setAttribute('x1', a.at.x.toFixed(1));
                flight.route.setAttribute('y1', a.at.y.toFixed(1));
                flight.route.setAttribute('x2', b.at.x.toFixed(1));
                flight.route.setAttribute('y2', b.at.y.toFixed(1));
            }

            if (flight.dot) {
                flight.dot.setAttribute('cx', (a.at.x + (b.at.x - a.at.x) * k).toFixed(1));
                flight.dot.setAttribute('cy', (a.at.y + (b.at.y - a.at.y) * k).toFixed(1));
            }

            if (k >= 1 && flight.landedAt === null) {
                flight.landedAt = now;
                flight.dot?.remove();
                flight.dot = null;
                flash(flight.to, now, flight.isOk);
            }

            if (flight.landedAt !== null && now - flight.landedAt >= HIT_MS) {
                flight.route?.remove();
                flights.splice(i, 1);
                continue;
            }

            busy = true;
        }

        if (busy && shown)
            raf = requestAnimationFrame(frame);
    }

    function run() {
        if (shown && !raf)
            raf = requestAnimationFrame(frame);
    }

    return {
        setNetwork,
        play,
        setTraffic,
        drawStream,

        update(next, now) {
            state = next;

            if (network)
                drawPanel();

            drawCounts(now);
            run();
        },

        show() {
            shown = true;
            run();
        },

        hide() {
            shown = false;
            playback.reset();

            if (raf) {
                cancelAnimationFrame(raf);
                raf = 0;
            }
        },

        selected: () => selected,
    };
}
