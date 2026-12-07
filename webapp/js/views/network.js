/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Network page's drawing: the network network.js
   builds, as an SVG after the v21 page's map, and the APS events played on it.

   The coordinator in amber, a router a ring, an end device a triangle, a node of no known
   type a square, a node not heard in this run dashed; under a device's name its state in
   a few words, else its network address; a device that does not answer, as the page says
   (setUnreachable), grey, its name faint and its state "unreachable" in the error's red; a
   link as thick as its weaker side's LQI. Nodes come in hop by hop from the coordinator
   the first time there are links; a node that moves glides. An event is a
   dot from its source to its destination, whose ring flashes as it lands, amber, or red
   when the request was not delivered. APS source and destination are the ends of a route,
   not a radio hop: a dot runs along the link where the two are neighbours, and along a
   dashed line of its own where they are not, so no route is drawn that no table told.
   With reduced motion asked for, nothing travels: the link or line and the ring light
   where the dot would have landed.

   A node is a button: chosen, the map dims the rest, and the panel shows the device as
   its user sees it, its values and its controls, and folded below them its addresses,
   its neighbours, each side's LQI and the table's age, and its Delete. Escape, or a press on the map
   beside the nodes, lets it go. Given onPin, a device's node dragged is pinned where it
   is dropped, the others laid out around it, and stays pinned; without it no node is dragged. The coordinator is moved as a
   device is; never moved, it is at the centre, or at a plan's gateway mark.

   With a plan (setGround) the plan is the map's ground, in its frame, a map unit a
   centimetre of it (places.js): its walls, windows and doors drawn faint under the links,
   its marks left out, as the nodes are the devices; the drawing fitted to the plan and the
   nodes both; drawn again when the theme changes.

   The drawing is never shown larger than a pixel a unit: a few nodes close together are
   drawn at their sizes, the space about them left, rather than magnified to fill the
   frame; fitted again when the frame's size changes. */

import {h, svg, setText, setClass} from '../dom.js';
import {count} from '../format.js';
import {Playback} from '../aps.js';
import {keyOf, linkLqi, macOfKey, neighboursOf, nwkText, otherEnd} from '../network.js';
import {deviceSummary} from '../values.js';
import {createLoader} from './device-controls.js';
import {devicePanel} from './device-panel.js';
import {pose} from '../grph-pose.js';
import {boundsOf, fit, paint} from '../grph-paint.js';
import {PLAN_PER_UNIT} from '../places.js';
import {pageTheme} from '../grph-play.js';

const GROUND_PX = 3;                    /* the ground's pixels a map unit: sharp at the map's scale on a dense screen */
const GROUND_PIXELS = 4e6;              /* at most: a large floor's image drawn coarser, within a phone's canvas limit */

const TRAVEL_MS = 700;                  /* a dot along its way */
const RING_MS = 700;                    /* a landing's ring */
const HIT_MS = 900;                     /* a link lit after a dot */
const MOVE_MS = 600;                    /* a node gliding to its new place */
const REVEAL_HOP_MS = 450;              /* the first drawing: each hop after the one before */
const REVEAL_EACH_MS = 35;
const MARGIN_X = 160;                   /* room for a node's label while its size is not known */
const MARGIN_Y = 44;
const PAD = 16;                         /* around the nodes and their labels */
const DRAG_PX = 4;                      /* a press that moves less is a click */
const MIN_W = 620;
const MIN_H = 380;
const CROWDED = 28;                     /* more nodes than this: their addresses only when chosen */
const MIN_SCALE = 0.72;                 /* the drawing no smaller: 11 units of text 8 px at least */

const KIND_WORDS = {coordinator: 'coordinator', router: 'router', end: 'end device', unknown: 'type not known'};
const RADIUS = {coordinator: 8, router: 6, end: 5, unknown: 5};

/* A node's mark about its centre, of about r: a circle, a triangle for an end device, a
   square for a node of no known type; each of about a circle's weight to the eye. */
function markPath(kind, r) {
    if (kind === 'end') {
        const R = r * 1.35;
        const x = R * Math.sqrt(3) / 2;
        return 'M0 ' + (-R).toFixed(2) + 'L' + x.toFixed(2) + ' ' + (R / 2).toFixed(2) + 'L' + (-x).toFixed(2) + ' ' +
               (R / 2).toFixed(2) + 'Z';
    }

    if (kind === 'unknown') {
        const a = r * 0.85;
        return 'M' + -a + ' ' + -a + 'H' + a + 'V' + a + 'H' + -a + 'Z';
    }

    return 'M' + -r + ' 0a' + r + ' ' + r + ' 0 1 0 ' + 2 * r + ' 0a' + r + ' ' + r + ' 0 1 0 ' + -2 * r + ' 0Z';
}

const linkKey = (a, b) => (a < b ? a + '|' + b : b + '|' + a);

function createKey() {
    const item = (cls, text, mark) => h('li', {}, svg('svg', {class: 'net-key-mark', viewBox: '-9 -9 18 18', 'aria-hidden': 'true'},
                                                     mark), text);
    const node = (kind, more = '') => svg('path', {class: 'node-dot kind-' + kind + more, d: markPath(kind, 5)});
    return h('ul', {class: 'net-key'},
             item('', 'coordinator', node('coordinator')),
             item('', 'router', node('router')),
             item('', 'end device', node('end')),
             item('', 'type unknown', node('unknown')),
             item('', 'not heard', node('end', ' is-quiet')),
             item('', 'unreachable', node('router', ' is-unreachable')),
             item('', 'link, by LQI', svg('line', {class: 'link', x1: -8, y1: 0, x2: 8, y2: 0})),
             item('', 'route unknown', svg('line', {class: 'route', x1: -8, y1: 0, x2: 8, y2: 0})),
             item('', 'APS frame', svg('circle', {class: 'packet', r: 3})),
             item('', 'not delivered', svg('circle', {class: 'packet is-failed', r: 3})));
}

export function create(root, {api, onSelect, onPin, onRenamed, reducedMotion}) {
    const layers = {links: svg('g', {class: 'links'}), routes: svg('g', {class: 'routes'}),
                    nodes: svg('g', {class: 'nodes'}), packets: svg('g', {class: 'packets'})};
    const ground = svg('image', {class: 'net-ground', 'aria-hidden': 'true'});
    const map = svg('svg', {class: 'net', role: 'group', 'aria-label': 'Network map', preserveAspectRatio: 'xMidYMid meet'},
                    ground, layers.links, layers.routes, layers.packets, layers.nodes);
    const panel = h('aside', {class: 'net-panel', 'aria-label': 'Chosen node'});
    const figure = h('figure', {class: 'net-figure'}, h('div', {class: 'net-frame'}, map), createKey());

    root.append(h('div', {class: 'net-body'}, figure, panel));

    const nodeEls = new Map();
    const linkEls = new Map();
    const playback = new Playback();
    const flights = [];                 /* {dot, from, to, startAt, isOk, route} */
    let network = null;
    let state = null;
    let byKey = new Map();              /* the latest snapshot's devices by key */
    let byKeyOf = null;                 /* the snapshot's list byKey was made of */
    let selected = null;
    let panelFor = null;                /* the node the panel was built for, '' the network's */
    let panelParts = null;
    let moreOpen = false;               /* a device's network part unfolded, kept from one to the next */
    const loader = api ? createLoader(api) : null;
    let box = null;                     /* the viewBox drawn, gliding to target */
    let boxTarget = null;
    let boxFrom = null;
    let boxAt = 0;
    let revealed = false;               /* the hop by hop entrance done, or begun */
    let positions = new Map();          /* the last laid out, isPinned among them */
    let drag = null;                    /* {el, pointerId, startX, startY, offX, offY, origin, isMoving} */
    let isClickTaken = false;           /* a drag just ended: its click chooses nothing */
    let raf = 0;
    let shown = false;
    let plan = null;                    /* {doc, resolve}: the ground's plan, null for none */
    let unreachable = new Set();        /* the keys of the devices that do not answer */
    let groundBox = null;               /* its bounds in map units, {x0, y0, x1, y1} */

    const motion = () => !reducedMotion();

    /* ---- the nodes and links ---- */

    function createNode(node) {
        const dot = svg('path', {class: 'node-dot'});
        const halo = svg('circle', {class: 'node-halo'});
        const ring = svg('circle', {class: 'node-ring', opacity: 0});
        const name = svg('text', {class: 'node-name', y: -2});
        const addr = svg('text', {class: 'node-addr', y: 10});
        const title = svg('title');
        const g = svg('g', {class: 'node', tabindex: 0, role: 'button'}, title, halo, ring, dot, name, addr);
        const el = {g, dot, halo, ring, name, addr, title, at: null, from: null, to: null, moveAt: 0, revealAt: 0,
                    flashAt: -1e9, flashFailed: false};

        g.addEventListener('click', () => {
            if (isClickTaken) {
                isClickTaken = false;
                return;
            }

            choose(el.key === selected ? null : el.key);
        });
        g.addEventListener('pointerdown', (event) => pressNode(el, event));
        g.addEventListener('pointermove', (event) => dragNode(event));
        g.addEventListener('pointerup', (event) => dropNode(event, false));
        g.addEventListener('pointercancel', (event) => dropNode(event, true));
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
        setClass(el.g, 'is-pinned', Boolean(p.isPinned));
        el.said_ = node.name + ', ' + KIND_WORDS[node.kind] + ', ' + nwkText(node.nwk) + ', ' + hop + (p.isPinned ? ', pinned' : '');
        el.dot.setAttribute('d', markPath(node.kind, r));
        el.halo.setAttribute('r', r + 5);
        el.ring.setAttribute('r', r + 3);

        for (const text of [el.name, el.addr]) {
            text.setAttribute('x', right ? r + 6 : -(r + 6));
            text.setAttribute('text-anchor', right ? 'start' : 'end');
        }

        setText(el.name, node.name);
        el.line_ = null;
        drawLine(el, node);

        if (drag && drag.el === el) {
            /* held by the pointer: where it is dropped is its place */
        } else if (el.at === null) {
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

    /* The line under a node's name: its device's state as the latest snapshot has it, in a
       few words, else its network address, or "unreachable" for a device that does not
       answer, the node grey with it; 1 when it changed. */
    function drawLine(el, node) {
        const device = node.device ? deviceNow(node) : null;
        const isUnreachable = Boolean(node.device) && unreachable.has(node.key);
        const summary = isUnreachable ? {text: 'unreachable', attention: false} : device ? deviceSummary(device.values) : null;
        const text = summary ? summary.text : nwkText(node.nwk);
        const drawn = text + (summary && summary.attention ? '!' : '');

        if (el.line_ === drawn)
            return 0;

        el.line_ = drawn;
        setText(el.addr, text);
        setClass(el.g, 'is-unreachable', isUnreachable);
        setClass(el.addr, 'is-state', Boolean(summary));
        setClass(el.addr, 'is-attention', Boolean(summary && summary.attention));
        setClass(el.addr, 'is-unreachable', isUnreachable);
        setText(el.title, node.name + ' · ' + nwkText(node.nwk) + (summary ? ' · ' + summary.text : ''));
        el.g.setAttribute('aria-label', el.said_ + (isUnreachable ? ', unreachable' : ''));
        return 1;
    }

    function drawLink(el, link) {
        const lqi = linkLqi(link);
        el.line.setAttribute('stroke-width', lqi === null ? 0.8 : (0.6 + 2.4 * lqi / 255).toFixed(2));
        setClass(el.line, 'is-unrated', lqi === null);
    }

    /* The network built anew and where its nodes go: nodes and links made, kept or let go. */
    function setNetwork(next, laidOut) {
        const now = performance.now();
        const firstWithLinks = !revealed && next.links.size > 0;

        network = next;
        positions = laidOut;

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
        drawPanel(true);
        run();
    }

    /* Where a node and its label reach, about p: its drawing's box, or room for a label
       while the page is not drawn and the box is not known. */
    function reachOf(key, p) {
        const el = nodeEls.get(key);
        let b = null;

        try {
            b = el ? el.g.getBBox() : null;
        } catch {
            b = null;
        }

        if (!b || (b.width === 0 && b.height === 0))
            return {x0: p.x - MARGIN_X, x1: p.x + MARGIN_X, y0: p.y - MARGIN_Y, y1: p.y + MARGIN_Y};

        return {x0: p.x + b.x - PAD, x1: p.x + b.x + b.width + PAD, y0: p.y + b.y - PAD, y1: p.y + b.y + b.height + PAD};
    }

    /* The plan painted without its marks into an image in the map's units, under the links. */
    function drawGround() {
        if (!plan) {
            ground.removeAttribute('href');
            groundBox = null;
            return;
        }

        const marks = new Set(plan.doc.instances.filter((i) => i.file.startsWith('mark/')).map((i) => i.id));
        const ops = pose(plan.doc, {drawing: true}, null, 0, {resolve: plan.resolve})
            .filter((op) => !(op.instance.length > 0 && marks.has(op.instance[0])));
        const b = boundsOf(ops);

        if (!b)
            return;

        const canvas = document.createElement('canvas');
        const w = (b[2] - b[0]) / PLAN_PER_UNIT;
        const hgt = (b[3] - b[1]) / PLAN_PER_UNIT;
        const px = Math.min(GROUND_PX, Math.sqrt(GROUND_PIXELS / Math.max(1, w * hgt)));
        canvas.width = Math.ceil(w * px);
        canvas.height = Math.ceil(hgt * px);
        paint(canvas.getContext('2d'), ops, fit(b, canvas.width, canvas.height, 0), pageTheme(root, px * 0.8));
        ground.setAttribute('href', canvas.toDataURL());
        ground.setAttribute('x', (b[0] / PLAN_PER_UNIT).toFixed(1));
        ground.setAttribute('y', (b[1] / PLAN_PER_UNIT).toFixed(1));
        ground.setAttribute('width', w.toFixed(1));
        ground.setAttribute('height', hgt.toFixed(1));
        groundBox = {x0: b[0] / PLAN_PER_UNIT, y0: b[1] / PLAN_PER_UNIT, x1: b[2] / PLAN_PER_UNIT, y1: b[3] / PLAN_PER_UNIT};
    }

    function fitBox(positions, now) {
        if (positions.size === 0 || (drag && drag.isMoving))
            return;

        const reach = [...positions].map(([key, p]) => reachOf(key, p));
        if (groundBox)
            reach.push(groundBox);
        const x0 = Math.min(...reach.map((r) => r.x0));
        const x1 = Math.max(...reach.map((r) => r.x1));
        const y0 = Math.min(...reach.map((r) => r.y0));
        const y1 = Math.max(...reach.map((r) => r.y1));
        const frame = map.getBoundingClientRect();
        const w = Math.max(MIN_W, x1 - x0, frame.width);
        const hgt = Math.max(MIN_H, y1 - y0, frame.height);
        const target = {x: (x0 + x1) / 2 - w / 2, y: (y0 + y1) / 2 - hgt / 2, w, h: hgt};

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

    /* ---- dragging a node: pinned where it is dropped ---- */

    function mapPoint(event) {
        const matrix = map.getScreenCTM();

        if (!matrix)
            return null;

        const point = new DOMPoint(event.clientX, event.clientY).matrixTransform(matrix.inverse());
        return {x: point.x, y: point.y};
    }

    function pressNode(el, event) {
        const node = network && network.nodes.get(el.key);
        const point = mapPoint(event);

        isClickTaken = false;

        if (event.button !== 0 || !onPin || !node || (!node.device && node.kind !== 'coordinator') || !point || !el.at)
            return;

        drag = {el, pointerId: event.pointerId, startX: event.clientX, startY: event.clientY,
                offX: point.x - el.at.x, offY: point.y - el.at.y, origin: {...el.at}, isMoving: false};
        el.g.setPointerCapture(event.pointerId);
    }

    function dragNode(event) {
        if (!drag || event.pointerId !== drag.pointerId)
            return;

        if (!drag.isMoving && Math.hypot(event.clientX - drag.startX, event.clientY - drag.startY) < DRAG_PX)
            return;

        const point = mapPoint(event);

        if (!point)
            return;

        drag.isMoving = true;
        setClass(drag.el.g, 'is-dragging', true);
        setClass(map, 'is-dragging', true);
        drag.el.from = null;
        drag.el.at = {x: point.x - drag.offX, y: point.y - drag.offY};
        drag.el.to = {...drag.el.at};
        place(drag.el, drag.el.at);
        run();
    }

    function dropNode(event, isCancelled) {
        if (!drag || event.pointerId !== drag.pointerId)
            return;

        const {el, isMoving, origin} = drag;

        drag = null;
        setClass(el.g, 'is-dragging', false);
        setClass(map, 'is-dragging', false);

        if (!isMoving)
            return;

        isClickTaken = !isCancelled;

        if (isCancelled) {
            el.from = {...el.at};
            el.to = origin;
            el.moveAt = performance.now();
            run();
            return;
        }

        el.at = {x: Math.round(el.at.x), y: Math.round(el.at.y)};
        el.to = {...el.at};
        place(el, el.at);
        onPin(el.key, {...el.at});
    }

    /* ---- choosing a node ---- */

    function choose(key) {
        selected = key;
        drawSelection();
        drawPanel(true);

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
            setClass(el.line, 'is-dim', selected !== null && !mine);
        }
    }

    root.addEventListener('keydown', (event) => {
        if (event.key === 'Escape' && selected !== null)
            choose(null);
    });

    /* a press on the map beside the nodes lets the chosen go */
    map.addEventListener('click', (event) => {
        if (selected !== null && !event.target.closest('.node'))
            choose(null);
    });

    /* The device as the latest snapshot has it: the network keeps the one it was built from. */
    function deviceNow(node) {
        const devices = state && Array.isArray(state.devices) ? state.devices : [];

        if (byKeyOf !== devices) {
            byKeyOf = devices;
            byKey = new Map([...devices].reverse().map((device) => [keyOf(device.ieee), device]));
        }

        return byKey.get(node.key) || node.device;
    }

    function framesText(device) {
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

    /* The network's counts, and its channel and PAN IDs as the snapshot tells them while it is up. */
    function summaryRows() {
        const nodes = network ? [...network.nodes.values()] : [];
        const by = (kind) => nodes.filter((node) => node.kind === kind).length;
        const up = (state && state.status && state.status.network) || {};

        return [['Devices', count(Math.max(nodes.length - (network && network.coordinator ? 1 : 0), 0))],
                ['Routers', count(by('router'))],
                ['End devices', count(by('end'))],
                ['Channel', up.channel ? String(up.channel) : '–'],
                ['PAN ID', up.pan || '–'],
                ['Extended PAN ID', up.extpan || '–']];
    }

    function summaryPanel(rows) {
        return [h('h3', {class: 'net-panel-title'}, 'The network'),
                h('dl', {class: 'net-facts'}, rows.flatMap(([term, value]) => row(term, value, true)))];
    }

    /* A device first as its user sees it (device-panel.js); then, folded, what the map is
       drawn from. */
    function nodePanel(node) {
        const device = deviceNow(node);
        const sub = node.kind === 'coordinator' ? 'Coordinator'
            : device ? [device.model, device.manufacturer].filter(Boolean).join(' · ') : '';
        const parts = {
            key: node.key,
            summary: h('summary', {class: 'net-more-title'}),
            more: h('div', {class: 'net-more-body'}),
            frames: null,
        };
        const details = h('details', {class: 'net-more'}, parts.summary, parts.more);

        details.open = !node.device || moreOpen;
        details.addEventListener('toggle', () => {
            if (node.device)
                moreOpen = details.open;
        });

        parts.panel = devicePanel({
            api, loader,
            model: {name: node.name, sub, device: node.device, isCoordinator: node.kind === 'coordinator', extra: [details]},
            onClose() {
                const el = nodeEls.get(node.key);
                choose(null);
                if (el)
                    el.g.focus();
            },
            onRenamed: (name) => onRenamed && onRenamed(node.key, name),
        });
        panelParts = parts;
        return parts.panel.elements;
    }

    /* The folded part, from the network as last built: its facts and its neighbours. */
    function drawMore(node) {
        const device = deviceNow(node);
        const hops = node.hop === null ? 'in no table' : node.hop === 0 ? '' : node.hop + (node.hop === 1 ? ' hop' : ' hops');
        const rows = neighboursOf(network, node.key);
        const frames = h('dd', {class: 'mono'});
        const facts = h('dl', {class: 'net-facts'},
                        row('Type', KIND_WORDS[node.kind]),
                        row('Address', nwkText(node.nwk), true),
                        row('IEEE', macOfKey(node.key), true),
                        row('Hops', node.hop === null ? 'in no neighbour table' : node.hop === 0 ? '–' : count(node.hop), true),
                        device ? [h('dt', {}, 'RX · TX'), frames] : null,
                        row('Table', tableText(node)));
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
        const table = rows.length === 0 ? null
            : h('table', {class: 'table net-neighbours'},
                h('caption', {class: 'visually-hidden'}, 'Neighbours of ' + node.name),
                h('thead', {}, h('tr', {},
                                 h('th', {scope: 'col'}, 'Neighbour'), h('th', {scope: 'col'}, 'Relation'),
                                 h('th', {scope: 'col', class: 'num', title: 'how this node hears the neighbour'}, 'LQI here'),
                                 h('th', {scope: 'col', class: 'num', title: 'how the neighbour hears this node'}, 'there'))),
                h('tbody', {}, body));

        setText(panelParts.summary, ['Network', KIND_WORDS[node.kind], hops].filter(Boolean).join(' · '));
        panelParts.frames = device ? frames : null;
        panelParts.more.replaceChildren(facts, table ? h('h4', {class: 'net-panel-sub'}, 'Neighbours') : null, table);
    }

    /* The device's state, from the latest snapshot: drawn again each time, changing only
       what changed. */
    function drawDevice(node, now) {
        const device = deviceNow(node);

        if (panelParts.frames && device)
            setText(panelParts.frames, framesText(device));

        panelParts.panel.draw(now, device, state);
        panelParts.panel.setUnreachable(Boolean(node.device) && unreachable.has(node.key));
    }

    /* The panel built anew only when another node is chosen, so a control in it is not
       taken from under the pointer; the folded part when the network changed. */
    function drawPanel(isNetworkNew) {
        const node = selected && network ? network.nodes.get(selected) : null;
        const key = node ? node.key : '';

        if (!node) {
            const rows = summaryRows();
            const drawn = JSON.stringify(rows);

            if (panelFor !== key || panel.drawn_ !== drawn) {
                panelFor = key;
                panelParts = null;
                panel.drawn_ = drawn;
                panel.replaceChildren(...summaryPanel(rows));
                setClass(panel, 'is-node', false);
            }

            return;
        }

        if (panelFor !== key) {
            panelFor = key;
            panelParts = null;
            panel.drawn_ = null;
            panel.replaceChildren(...nodePanel(node));
            setClass(panel, 'is-node', true);
            isNetworkNew = true;
        }

        if (isNetworkNew) {
            drawMore(node);
            panelParts.panel.setName(node.name);
        }

        drawDevice(node, performance.now());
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

    /* the stream's state: a socket opened anew may face p4 started anew, its at from 0 again */
    function streamState(word) {
        if (word === 'live')
            playback.reset();
    }

    /* ---- the frame loop: runs while anything moves ---- */

    function ease(k) {
        return k < 0.5 ? 2 * k * k : 1 - (-2 * k + 2) ** 2 / 2;
    }

    function frame(now) {
        raf = 0;
        let busy = Boolean(drag && drag.isMoving);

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

    /* the frame shown, or made wider or narrower: no larger than a pixel a unit again */
    if (typeof ResizeObserver === 'function')
        new ResizeObserver(() => {
            if (positions.size > 0)
                fitBox(positions, performance.now());
        }).observe(map);

    /* the theme switched by the page, or the system's changed under it: the ground's colours */
    new MutationObserver(drawGround).observe(document.documentElement, {attributes: true,
                                                                        attributeFilter: ['data-theme', 'data-colour-theme']});
    if (window.matchMedia)
        window.matchMedia('(prefers-color-scheme: dark)').addEventListener('change', drawGround);

    return {
        setNetwork,
        play,
        streamState,

        update(next, now) {
            let changed = 0;

            state = next;

            if (network) {
                for (const [key, el] of nodeEls) {
                    if (network.nodes.has(key))
                        changed += drawLine(el, network.nodes.get(key));
                }

                /* a line grown or shrunk: the drawing fitted to the labels again */
                if (changed > 0)
                    fitBox(positions, now);

                drawPanel(false);
            }

            run();
        },

        /* The keys of the devices that do not answer: their nodes and the panel drawn again,
           nothing moved. */
        setUnreachable(keys) {
            let changed = 0;
            const next = new Set(keys);

            if (next.size === unreachable.size && [...next].every((key) => unreachable.has(key)))
                return;

            unreachable = next;

            if (!network)
                return;

            for (const [key, el] of nodeEls) {
                if (network.nodes.has(key))
                    changed += drawLine(el, network.nodes.get(key));
            }

            if (changed > 0) {
                fitBox(positions, performance.now());
                drawPanel(false);
                run();
            }
        },

        /* A plan as the map's ground, {doc, resolve}; null for none. */
        setGround(next) {
            plan = next;
            drawGround();
            if (positions.size > 0)
                fitBox(positions, performance.now());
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
