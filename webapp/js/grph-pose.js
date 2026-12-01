/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A graphic's pose: what to paint, where and in what colour, at an instance's inputs and a
   time. A runner keeps one instance's own: its inputs, each machine's state, a loop's
   place; pose walks the drawing or the symbol and lays the runner's values over the file's
   records. Pure: no DOM, no clock; time is given. */

import {ENUMS, FLAGS, PROPERTIES, propertyByCode} from './grph.js';

const STEPPED = new Set(['id', 'index', 'flag']);
const COLOUR = ENUMS.inputKind.indexOf('colour');

/* Each property's code by its name: P.visible, P.rotation. */
const P = Object.fromEntries(PROPERTIES.map(([code, name]) => [name, code]));

function key(id, code) {
    return id + ':' + code;
}

/* The value of a track at `at` ms: the first key's before it, the last's after it, eased
   between two by the earlier key's easing; a colour, an id or a flag never eased. */
export function trackValue(track, at, stepped) {
    const keys = track.keys;

    if (keys.length === 0)
        return undefined;

    if (at <= keys[0].time)
        return keys[0].value;

    for (let i = 0; i < keys.length - 1; i++) {
        const k0 = keys[i];
        const k1 = keys[i + 1];

        if (at >= k1.time)
            continue;

        const easing = ENUMS.easing[k0.easing];

        if (stepped || easing === 'step' || k1.time === k0.time)
            return k0.value;

        let f = (at - k0.time) / (k1.time - k0.time);

        if (easing === 'cubic')
            f = cubicEase(f, k0.e1 / 1000, k0.e2 / 1000, k0.e3 / 1000, k0.e4 / 1000);

        return Math.round(k0.value + (k1.value - k0.value) * f);
    }

    return keys[keys.length - 1].value;
}

/* CSS's cubic-bezier(x1, y1, x2, y2) at x = f, by bisection on x. */
function cubicEase(f, x1, y1, x2, y2) {
    const at = (t, a, b) => 3 * a * t * (1 - t) * (1 - t) + 3 * b * t * t * (1 - t) + t * t * t;
    let lo = 0;
    let hi = 1;

    for (let i = 0; i < 24; i++) {
        const mid = (lo + hi) / 2;
        if (at(mid, x1, x2) < f)
            lo = mid;
        else
            hi = mid;
    }

    return at((lo + hi) / 2, y1, y2);
}

function fraction(input, value) {
    if (input.max === input.min)
        return 0;

    return Math.min(1, Math.max(0, (value - input.min) / (input.max - input.min)));
}

function holds(t, value) {
    switch (ENUMS.test[t.test]) {
    case 'equal': return value === t.a;
    case 'unequal': return value !== t.a;
    case 'below': return value < t.a;
    case 'above': return value > t.a;
    case 'within': return value >= t.a && value <= t.b;
    case 'any': return true;
    default: return false;
    }
}

/* One instance's runner of `symbol` of `doc`, its machines in their initial states at
   `now`; an initial state sends no event, as nothing entered it. setInput gives an input a
   value and returns the events it sent; tick moves time on; values gives what the drives
   and the states' timelines set, by object and property. A transition's crossfade is not
   run yet: a state's values replace the last's at once.

   With `easeMs`, a number's change is eased over that long where it moves something, a
   scrub's place and a loop's rate, so values that arrive in steps still move smoothly; a
   transition tests the value as given, a label shows it, and a drive sets it at once.
   easing(ms) changes it later, as when reduced motion is asked for. */
export function createRunner(doc, symbol, now, easeMs = 0) {
    const inputs = new Map(symbol.inputs.map((i) => [i.id, i.kind === COLOUR ? null : i.initial]));
    const eased = new Map();            /* input id → {from, to, start} while easing */
    const byId = new Map(symbol.inputs.map((i) => [i.id, i]));
    const machinesOf = doc.machines.filter((m) => m.symbol === symbol.id);

    /* the inputs a scrub or a loop reads: the only ones whose change moves something */
    const moves = new Set(machinesOf.flatMap((m) => m.states)
        .filter((st) => ['scrub', 'loop'].includes(ENUMS.mode[st.mode]) && st.input).map((st) => st.input));

    /* the input's value as it moves things at `at` */
    const moving = (id, at) => {
        const e = eased.get(id);
        if (!e)
            return inputs.get(id) || 0;
        const f = Math.min(1, (at - e.start) / easeMs);
        if (f >= 1) {
            eased.delete(id);
            return e.to;
        }
        return e.from + (e.to - e.from) * (1 - Math.pow(1 - f, 3));
    };
    const timelines = new Map(doc.timelines.filter((t) => t.symbol === symbol.id).map((t) => [t.id, t]));
    const machines = machinesOf.map((m) => ({
        machine: m,
        state: m.states.find((s) => s.id === m.initial),
        since: now,
        phase: 0,
    }));
    const inputIds = new Set(symbol.inputs.map((i) => i.id));
    const drives = doc.drives.filter((d) => inputIds.has(d.input));
    const events = new Map(doc.events.map((e) => [e.id, e]));
    let last = now;

    const enter = (m, state, at, sent) => {
        m.state = state;
        m.since = at;
        m.phase = 0;
        if (state && state.event && events.has(state.event))
            sent.push(events.get(state.event));
    };

    const rate = (state, at) => {
        const input = byId.get(state.input);
        const speed = (state.speed || 1000) / 1000;
        return input ? fraction(input, moving(input.id, at)) * speed : speed;
    };

    const runner = {
        doc,
        symbol,
        inputs,

        inputByName(name) {
            return symbol.inputs.find((i) => i.name === name);
        },

        /* The events the transitions taken and the states entered sent. */
        setInput(name, value, at) {
            const input = runner.inputByName(name);
            const sent = [];

            if (!input)
                return sent;

            const number = typeof value === 'boolean' ? Number(value) : value;

            if (easeMs > 0 && moves.has(input.id) && typeof number === 'number' && number !== inputs.get(input.id))
                eased.set(input.id, {from: moving(input.id, at), to: number, start: at});

            inputs.set(input.id, number);

            if (input.kind === COLOUR)
                return sent;

            for (const m of machines) {
                const t = m.machine.transitions.find((tr) => tr.input === input.id &&
                    (tr.from === 0 || (m.state && tr.from === m.state.id)) && holds(tr, number));

                if (!t)
                    continue;

                if (t.event && events.has(t.event))
                    sent.push(events.get(t.event));
                enter(m, m.machine.states.find((s) => s.id === t.to), at, sent);
            }

            return sent;
        },

        tick(at) {
            const sent = [];
            const dt = Math.max(0, at - last);
            last = at;

            for (const m of machines) {
                const state = m.state;
                const timeline = state && timelines.get(state.timeline);
                const mode = state && ENUMS.mode[state.mode];

                if (mode === 'loop')
                    m.phase += dt * rate(state, at);

                if (mode === 'once' && state.next && (!timeline || at - m.since >= timeline.length)) {
                    const length = timeline ? timeline.length : 0;
                    enter(m, m.machine.states.find((s) => s.id === state.next), m.since + length, sent);
                }
            }

            return sent;
        },

        /* The frames wanted: 'busy' while an input eases or a once state plays or is about
           to go on, 'loop' while only a loop turns, 'none' while nothing moves. */
        motion() {
            for (const [id, e] of eased) {
                if (last - e.start >= easeMs)
                    eased.delete(id);
            }

            let turning = false;

            for (const m of machines) {
                const mode = m.state && ENUMS.mode[m.state.mode];
                const timeline = m.state && timelines.get(m.state.timeline);
                if (mode === 'loop')
                    turning = turning || rate(m.state, last) > 0;
                else if (mode === 'once' && (timeline ? last - m.since < timeline.length : m.state.next !== 0))
                    return 'busy';
            }

            if (eased.size > 0)
                return 'busy';

            return turning ? 'loop' : 'none';
        },

        isMoving() {
            return runner.motion() !== 'none';
        },

        /* Every once state played to its end and gone on, for a picture that does not move. */
        settle(at) {
            const sent = [];

            for (const m of machines) {
                for (let n = 0; n < m.machine.states.length && m.state && ENUMS.mode[m.state.mode] === 'once' &&
                     m.state.next; n++)
                    enter(m, m.machine.states.find((st) => st.id === m.state.next), at, sent);
                if (m.state && ENUMS.mode[m.state.mode] === 'once')
                    m.since = at - (timelines.get(m.state.timeline)?.length || 0);
            }

            eased.clear();
            return sent;
        },

        easing(ms) {
            easeMs = ms;
            if (ms === 0)
                eased.clear();
        },

        values(at) {
            const out = new Map();

            for (const d of drives) {
                const value = inputs.get(d.input);
                if (value !== null && value !== undefined)
                    out.set(key(d.object, d.property), value);
            }

            for (const m of machines) {
                const state = m.state;
                const timeline = state && timelines.get(state.timeline);

                if (!timeline)
                    continue;

                const length = timeline.length;
                let place = 0;

                switch (ENUMS.mode[state.mode]) {
                case 'scrub': {
                    const input = byId.get(state.input);
                    place = input ? fraction(input, moving(input.id, at)) * length : 0;
                    break;
                }
                case 'loop':
                    place = length > 0 ? m.phase % length : 0;
                    break;
                default:
                    place = Math.min(length, at - m.since);
                }

                for (const track of timeline.tracks) {
                    const property = propertyByCode(track.property);
                    const value = trackValue(track, place, property && STEPPED.has(property[3]));
                    if (value !== undefined)
                        out.set(key(track.object, track.property), value);
                }
            }

            return out;
        },
    };

    return runner;
}

/* A light's colour as sRGB [r, g, b] of 0 to 255: {xy: [x, y]}, {ct: mired} or
   {hs: [hue 0..65535, sat 0..254]}; null of anything else. */
export function lightColour(colour) {
    if (!colour)
        return null;

    if (colour.xy) {
        const [x, y] = colour.xy;
        if (!(y > 0))
            return null;
        const X = x / y;
        const Z = (1 - x - y) / y;
        return normalise([3.2406 * X - 1.5372 - 0.4986 * Z, -0.9689 * X + 1.8758 + 0.0415 * Z,
                          0.0557 * X - 0.2040 + 1.0570 * Z]);
    }

    if (colour.ct)
        return kelvin(1e6 / colour.ct);

    if (colour.hs) {
        const h = (colour.hs[0] / 65536) * 6;
        const s = colour.hs[1] / 254;
        const f = h - Math.floor(h);
        const v = [1, 1 - s, 1 - s * f, 1 - s * (1 - f)];
        const sector = [[0, 3, 1], [2, 0, 1], [1, 0, 3], [1, 2, 0], [3, 1, 0], [0, 1, 2]][Math.floor(h) % 6];
        return sector.map((i) => Math.round(v[i] * 255));
    }

    return null;
}

function normalise(linear) {
    const clipped = linear.map((c) => Math.max(0, c));
    const max = Math.max(...clipped, 1e-6);
    return clipped.map((c) => {
        const l = c / max;
        const g = l <= 0.0031308 ? 12.92 * l : 1.055 * Math.pow(l, 1 / 2.4) - 0.055;
        return Math.round(Math.min(1, g) * 255);
    });
}

/* A black body's colour, Tanner Helland's fit, 1000 K to 40000 K. */
function kelvin(k) {
    const t = Math.min(40000, Math.max(1000, k)) / 100;
    const r = t <= 66 ? 255 : 329.698727446 * Math.pow(t - 60, -0.1332047592);
    const g = t <= 66 ? 99.4708025861 * Math.log(t) - 161.1195681661 : 288.1221695283 * Math.pow(t - 60, -0.0755148492);
    const b = t >= 66 ? 255 : t <= 19 ? 0 : 138.5177312231 * Math.log(t - 10) - 305.0447927307;
    return [r, g, b].map((c) => Math.round(Math.min(255, Math.max(0, c))));
}

/* A label's text: its pattern's `{}` the value divided and rounded, to 6 decimals at most. */
export function labelText(text, value) {
    if (!text.input || value === null || value === undefined)
        return text.text || '';

    const shown = (value / (text.divisor || 1)).toFixed(Math.min(6, text.decimals));
    return (text.text || '{}').replace('{}', shown);
}

/* [a, b, c, d, e, f] as a canvas's setTransform takes them. */
export const IDENTITY = [1, 0, 0, 1, 0, 0];

export function multiply(m, n) {
    return [m[0] * n[0] + m[2] * n[1], m[1] * n[0] + m[3] * n[1], m[0] * n[2] + m[2] * n[3], m[1] * n[2] + m[3] * n[3],
            m[0] * n[4] + m[2] * n[5] + m[4], m[1] * n[4] + m[3] * n[5] + m[5]];
}

/* A frame placed at (x, y), turned by `degrees` clockwise, scaled. */
export function frame(x, y, degrees, sx, sy) {
    const r = (degrees * Math.PI) / 180;
    const cos = Math.cos(r);
    const sin = Math.sin(r);
    return [cos * sx, sin * sx, -sin * sy, cos * sy, x, y];
}

const children = new WeakMap();

/* Each group's drawn members, 0 the drawing's own, in their order: the higher later, equal
   ones by id. */
function membersOf(doc) {
    if (children.has(doc))
        return children.get(doc);

    const out = new Map();
    const add = (parent, kind, item) => {
        if (!out.has(parent))
            out.set(parent, []);
        out.get(parent).push({kind, item});
    };

    for (const p of doc.paths)
        add(p.group, 'path', p);
    for (const t of doc.texts)
        add(t.group, 'text', t);
    for (const g of doc.groups)
        add(g.parent, 'group', g);
    for (const i of doc.instances)
        add(i.group, 'instance', i);

    for (const list of out.values())
        list.sort((a, b) => (a.item.order - b.item.order) || (a.item.id - b.item.id));

    children.set(doc, out);
    return out;
}

const indexes = new WeakMap();

/* A document's objects by id, kind by kind, made once. */
function indexOf(doc) {
    if (!indexes.has(doc)) {
        const by = (list) => new Map(list.map((o) => [o.id, o]));
        indexes.set(doc, {points: by(doc.points), styles: by(doc.styles), textStyles: by(doc.textStyles),
                          paths: by(doc.paths), groups: by(doc.groups), symbols: by(doc.symbols)});
    }
    return indexes.get(doc);
}

/* The paint of a drawing or a symbol: a list of {kind: 'path' | 'text', id, groups,
   instance, matrix, opacity, clips, ...} in the order to paint them. `groups` are the ids
   of the groups around it in its file, outermost first; `instance` the ids of the
   instances it is drawn through, outermost first, so one floor placed twice is told
   apart. `root` is {symbol} or {drawing: true}; `runner` the symbol's; options.resolve(name)
   the document of another file, options.runnerFor(chain, instance, doc, symbol) a nested
   instance's runner, options.place(chain, instance) where its caller puts an instance in
   place of the file's point, its scale in place of the file's: {at: [x, y], scale}, either
   left out, or null for the file's own. A group inside itself and a symbol placed inside itself, at once or
   through other files, are drawn once and not entered again. */
export function pose(doc, root, runner, at, options = {}) {
    const ops = [];
    const ctx = {at, options, ops, chain: [], entered: new Set(), visiting: new Set()};

    if (root.symbol)
        poseSymbol(doc, root.symbol, runner, IDENTITY, 1, [], ctx);
    else
        poseGroup(doc, 0, runner ? runner.values(at) : new Map(), IDENTITY, 1, [], [], ctx, runner);

    return ops;
}

function poseSymbol(doc, symbol, runner, matrix, opacity, clips, ctx) {
    if (ctx.entered.has(symbol))
        return;

    const group = indexOf(doc).groups.get(symbol.root);

    if (!group)
        return;

    ctx.entered.add(symbol);
    poseMember(doc, {kind: 'group', item: group}, runner ? runner.values(ctx.at) : new Map(), matrix, opacity, clips,
               [], ctx, runner, true);
    ctx.entered.delete(symbol);
}

function value(values, id, code, fallback) {
    const k = key(id, code);
    return values.has(k) ? values.get(k) : fallback;
}

function pointAt(doc, values, id) {
    const p = indexOf(doc).points.get(id);

    if (!p)
        return null;

    return [value(values, id, P.x, p.x), value(values, id, P.y, p.y)];
}

function poseGroup(doc, id, values, matrix, opacity, clips, groups, ctx, runner) {
    for (const member of membersOf(doc).get(id) || [])
        poseMember(doc, member, values, matrix, opacity, clips, groups, ctx, runner, false);
}

function poseMember(doc, member, values, matrix, opacity, clips, groups, ctx, runner, isRoot) {
    const {kind, item} = member;
    const index = indexOf(doc);
    const instance = ctx.chain.slice();

    if (value(values, item.id, P.visible, 1) === 0)
        return;

    if (kind === 'group') {
        if (((item.flags & FLAGS.GROUP_SYMBOL) && !isRoot) || ctx.visiting.has(item))
            return;

        const origin = (item.origin && pointAt(doc, values, item.origin)) || [0, 0];
        const m = multiply(matrix, frame(origin[0], origin[1], value(values, item.id, P.rotation, item.rotation) / 1000,
                                         value(values, item.id, P.scaleX, item.scaleX) / 1000,
                                         value(values, item.id, P.scaleY, item.scaleY) / 1000));
        const o = opacity * value(values, item.id, P.opacity, item.opacity) / 1000;
        const clip = item.clip && index.paths.get(item.clip);

        /* the clip in the frame the group is placed in, so one room's outline clips every
           lamp's glow wherever the lamp's own origin is */
        const c = clip ? [...clips, {matrix, segments: segmentsOf(doc, clip, values)}] : clips;

        ctx.visiting.add(item);
        poseGroup(doc, item.id, values, m, o, c, [...groups, item.id], ctx, runner);
        ctx.visiting.delete(item);
        return;
    }

    if (kind === 'path') {
        const style = index.styles.get(value(values, item.id, P.style, item.style));

        if (!style)
            return;

        ctx.ops.push({
            kind: 'path', id: item.id, groups, instance, matrix, opacity, clips,
            closed: (item.flags & FLAGS.PATH_CLOSED) !== 0,
            segments: segmentsOf(doc, item, values),
            style: styleOf(style, values),
            trim: [value(values, item.id, P.trimStart, 0) / 1000, value(values, item.id, P.trimEnd, 1000) / 1000],
        });
        return;
    }

    if (kind === 'text') {
        const style = index.textStyles.get(value(values, item.id, P.textStyle, item.style));
        const anchor = pointAt(doc, values, item.anchor);

        if (!style || !anchor)
            return;

        const input = runner && item.input ? runner.inputs.get(item.input) : null;
        ctx.ops.push({
            kind: 'text', id: item.id, groups, instance, matrix, opacity, clips, x: anchor[0], y: anchor[1],
            text: labelText(item, input), size: style.size, colour: {index: style.colour},
            weight: (style.weight || 4) * 100, align: ENUMS.align[style.align] || 'left', maxWidth: item.maxWidth,
        });
        return;
    }

    if (kind === 'instance')
        poseInstance(doc, item, values, matrix, opacity, clips, ctx);
}

/* The symbol the instance at `chain` draws and its document, {doc, symbol}, the chain's ids
   read from `doc`'s drawing down, as pose gives them: an instance of another file whole is
   passed through, the next id one of that file's instances. null when an id is not there,
   a file is not resolved, or the last draws no symbol. */
export function symbolAt(doc, chain, resolve) {
    let d = doc;
    let symbol = null;

    for (const id of chain) {
        const inst = d.instances.find((i) => i.id === id);
        const target = inst && (inst.file ? resolve(inst.file) : d);

        if (!target)
            return null;

        if (inst.file && !inst.symbolName) {
            symbol = null;
        } else {
            symbol = inst.file ? target.symbols.find((s) => s.name === inst.symbolName) :
                target.symbols.find((s) => s.id === inst.symbol);

            if (!symbol)
                return null;
        }

        d = target;
    }

    return symbol ? {doc: d, symbol} : null;
}

function poseInstance(doc, item, values, matrix, opacity, clips, ctx) {
    const placed = (ctx.options.place && ctx.options.place([...ctx.chain, item.id], item)) || {};
    const at = placed.at || pointAt(doc, values, item.position) || [0, 0];
    const mx = (item.flags & FLAGS.INSTANCE_MIRROR_X) ? -1 : 1;
    const my = (item.flags & FLAGS.INSTANCE_MIRROR_Y) ? -1 : 1;
    const sx = placed.scale || value(values, item.id, P.scaleX, item.scaleX) / 1000;
    const sy = placed.scale || value(values, item.id, P.scaleY, item.scaleY) / 1000;
    const m = multiply(matrix, frame(at[0], at[1], value(values, item.id, P.rotation, item.rotation) / 1000,
                                     mx * sx, my * sy));
    const target = item.file ? ctx.options.resolve && ctx.options.resolve(item.file) : doc;

    const whole = item.file && !item.symbolName;

    if (!target || (whole && ctx.entered.has(target)))
        return;

    ctx.chain.push(item.id);

    if (whole) {
        /* another file whole: its drawing, not to be entered again inside itself */
        ctx.entered.add(target);
        poseGroup(target, 0, new Map(), m, opacity, clips, [], ctx, null);
        ctx.entered.delete(target);
    } else {
        const symbol = item.file ? target.symbols.find((s) => s.name === item.symbolName) :
            indexOf(target).symbols.get(item.symbol);

        if (symbol) {
            const runner = ctx.options.runnerFor ? ctx.options.runnerFor(ctx.chain.slice(), item, target, symbol) : null;
            poseSymbol(target, symbol, runner, m, opacity, clips, ctx);
        }
    }

    ctx.chain.pop();
}

function styleOf(style, values) {
    const stroke = value(values, style.id, P.stroke, style.stroke);
    const fill = value(values, style.id, P.fill, style.fill);
    const fillKind = ENUMS.fillKind[style.fillKind] || 'none';
    const colour = (v) => (typeof v === 'object' && v !== null ? {rgb: lightColour(v)} : {index: v});

    return {
        width: value(values, style.id, P.width, style.width),
        stroke: colour(stroke),
        fill: fillKind === 'ramp' ? {ramp: style.fill, place: value(values, style.id, P.place, 0) / 1000} : colour(fill),
        fillKind,
        line: ENUMS.line[style.line] || 'solid',
        cap: ENUMS.cap[style.cap] || 'butt',
        join: ENUMS.join[style.join] || 'miter',
    };
}

/* A path's segments in its frame: [{type: 'M' | 'L' | 'A' | 'C', ...}], an arc's radius
   from where it starts, a whole circle back to there. A segment whose point is missing
   ends the path where it is. */
export function segmentsOf(doc, path, values) {
    const start = pointAt(doc, values, path.start);

    if (!start)
        return [];

    const out = [{type: 'M', x: start[0], y: start[1]}];
    let here = start;

    for (const seg of path.segments) {
        const kind = ENUMS.segment[seg.kind];
        const p1 = pointAt(doc, values, seg.p1);

        if (!p1)
            break;

        if (kind === 'line' || kind === 'move') {
            out.push({type: kind === 'line' ? 'L' : 'M', x: p1[0], y: p1[1]});
            here = p1;
        } else if (kind === 'arc') {
            const c = pointAt(doc, values, seg.p2);
            if (!c)
                break;
            const cw = (seg.flags & FLAGS.ARC_CLOCKWISE) !== 0;
            const r = Math.hypot(here[0] - c[0], here[1] - c[1]);
            const a0 = Math.atan2(here[1] - c[1], here[0] - c[0]);
            let a1 = Math.atan2(p1[1] - c[1], p1[0] - c[0]);
            if (seg.flags & FLAGS.ARC_CIRCLE)
                a1 = a0 + (cw ? 2 * Math.PI : -2 * Math.PI);
            out.push({type: 'A', cx: c[0], cy: c[1], r, a0, a1, cw, x: p1[0], y: p1[1]});
            here = (seg.flags & FLAGS.ARC_CIRCLE) ? here : p1;
        } else if (kind === 'cubic') {
            const p2 = pointAt(doc, values, seg.p2);
            const p3 = pointAt(doc, values, seg.p3);
            if (!p2 || !p3)
                break;
            out.push({type: 'C', x1: p1[0], y1: p1[1], x2: p2[0], y2: p2[1], x: p3[0], y: p3[1]});
            here = p3;
        }
    }

    return out;
}

/* A path's length in its frame: arcs exact, cubics by 32 chords; a closed path's every
   outline closed. */
export function lengthOf(segments, closed) {
    let total = 0;
    let here = null;
    let first = null;

    for (const s of segments) {
        if (s.type === 'M') {
            if (closed && here && first)
                total += Math.hypot(first[0] - here[0], first[1] - here[1]);
            here = [s.x, s.y];
            first = here;
        } else if (s.type === 'L') {
            total += Math.hypot(s.x - here[0], s.y - here[1]);
            here = [s.x, s.y];
        } else if (s.type === 'A') {
            let sweep = s.a1 - s.a0;
            if (Math.abs(sweep) < 2 * Math.PI - 1e-9) {
                if (s.cw && sweep < 0)
                    sweep += 2 * Math.PI;
                if (!s.cw && sweep > 0)
                    sweep -= 2 * Math.PI;
            }
            total += Math.abs(sweep) * s.r;
            here = [s.cx + s.r * Math.cos(s.a1), s.cy + s.r * Math.sin(s.a1)];
        } else if (s.type === 'C') {
            let prev = here;
            for (let i = 1; i <= 32; i++) {
                const t = i / 32;
                const u = 1 - t;
                const p = [u * u * u * here[0] + 3 * u * u * t * s.x1 + 3 * u * t * t * s.x2 + t * t * t * s.x,
                           u * u * u * here[1] + 3 * u * u * t * s.y1 + 3 * u * t * t * s.y2 + t * t * t * s.y];
                total += Math.hypot(p[0] - prev[0], p[1] - prev[1]);
                prev = p;
            }
            here = [s.x, s.y];
        }
    }

    if (closed && here && first)
        total += Math.hypot(first[0] - here[0], first[1] - here[1]);

    return total;
}
