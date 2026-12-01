// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

/* The CLI's text form of a graphic, JSON, compiled to a document of grph.js and back. An
   object is named, and named where it is referenced; its id is given by "id" or, where
   none is, the lowest free one in the order the sections come. Lengths are millimetres,
   angles degrees, fractions 0 to 1, times milliseconds; an input's values, a test's and a
   colour's index are the item's own numbers. A name is one kind's: a point, a style and a
   path may share one; a reference that could be of two kinds and finds both is refused. An
   id is a whole number from 1 to 2^32 - 1; a key the form does not know is refused, so a
   typo is not lost. An arc and a circle turn clockwise unless "ccw" says otherwise.

   {"grph": 0,
    "points": {"o": [0, 0], "a": [12.5, -3, 0], "b": {"id": 7, "at": [1, 2]}},
    "styles": {"line": {"width": 0.8, "stroke": 1, "fill": 4, "fillKind": "solid",
                        "line": "solid", "cap": "round", "join": "round"}},
    "textStyles": {"value": {"size": 4, "colour": 2, "weight": 600, "align": "centre"}},
    "groups": {"body": {"parent": null, "origin": "o", "clip": null, "rotation": 0,
                        "scale": 1, "opacity": 1, "order": 0, "symbol": true}},
    "paths": {"case": {"group": "body", "style": "line", "closed": true, "order": 0,
                       "start": "a", "segments": [["line", "b"], ["arc", "a", "o", "cw"],
                                                  ["circle", "o"], ["cubic", "c1", "c2", "a"]]}},
    "texts": {"t": {"group": "body", "style": "value", "at": [0, 30], "maxWidth": 40,
                    "text": "{} °C", "input": "state/temperature", "divisor": 100, "decimals": 1}},
    "instances": {"lamp": {"symbol": "bulb", "at": [100, 50], "rotation": 0, "scale": 1,
                           "mirror": "x"}, "e27": {"file": "light/bulb-e27", "symbol": "bulb-e27",
                           "at": "o"}},
    "tags": [["case", "kind", "body"]],
    "symbols": {"bulb": {"root": "body",
                         "inputs": {"state/on": {"kind": "bool", "initial": 0}},
                         "hits": [["case", "click", "pressed"]],
                         "drives": [["state/on", "glow", "visible"]],
                         "timelines": {"spin": {"length": 2000,
                                                "tracks": [["rotor", "rotation", [[0, 0], [2000, 360]]]]}},
                         "machines": {"m": {"initial": "idle",
                                            "states": {"idle": {}, "on": {"timeline": "spin", "mode": "loop",
                                                                          "input": "state/power", "speed": 2}},
                                            "transitions": [{"from": "*", "to": "on", "input": "state/on",
                                                             "test": "equal", "a": 1,
                                                             "event": ["toggle", 0]}]}}}}} */

import {ENUMS, FLAGS, GrphError, VERSION, propertyByCode, propertyByName} from '../../webapp/js/grph.js';

/* The keys each object may have. */
const KEYS = {
    top: ['grph', 'points', 'styles', 'textStyles', 'groups', 'paths', 'texts', 'instances', 'tags', 'symbols'],
    point: ['id', 'at'],
    style: ['id', 'width', 'stroke', 'fill', 'fillKind', 'line', 'cap', 'join'],
    textStyle: ['id', 'size', 'colour', 'weight', 'align'],
    group: ['id', 'parent', 'origin', 'clip', 'rotation', 'scale', 'opacity', 'order', 'symbol'],
    path: ['id', 'group', 'style', 'closed', 'order', 'start', 'segments'],
    text: ['id', 'group', 'style', 'at', 'maxWidth', 'text', 'order', 'input', 'divisor', 'decimals'],
    instance: ['id', 'group', 'symbol', 'file', 'at', 'rotation', 'scale', 'mirror', 'order'],
    symbol: ['id', 'root', 'inputs', 'hits', 'drives', 'timelines', 'machines'],
    input: ['id', 'kind', 'min', 'max', 'initial'],
    timeline: ['id', 'length', 'tracks'],
    machine: ['id', 'initial', 'states', 'transitions'],
    state: ['id', 'timeline', 'mode', 'input', 'speed', 'next', 'event'],
    transition: ['from', 'to', 'input', 'test', 'a', 'b', 'crossfade', 'event'],
};

function known(kind, object, what) {
    for (const k of Object.keys(object)) {
        if (!KEYS[kind].includes(k))
            throw new GrphError(`${what}: ${JSON.stringify(k)} is no key of a ${kind}; ${KEYS[kind].join(', ')}`);
    }
}

const mm = (v) => Math.round(v * 10);
const deg = (v) => Math.round(v * 1000);
const frac = (v) => Math.round(v * 1000);

function enumIndex(name, value, what) {
    const i = ENUMS[name].indexOf(value);

    if (i < 0)
        throw new GrphError(`${what}: ${JSON.stringify(value)} is no ${name} of ${ENUMS[name].filter(Boolean).join(', ')}`);

    return i;
}

/* A document of grph.js from the text form. */
export function compile(text) {
    const src = typeof text === 'string' ? JSON.parse(text) : text;

    if (src.grph !== VERSION)
        throw new GrphError(`"grph" is not ${VERSION}`);

    known('top', src, 'the file');

    const names = new Map();
    const taken = new Set();
    const pending = [];
    let next = 1;

    /* the item's id: the one given, once and whole, else one given later */
    const claim = (item, explicit, what) => {
        if (explicit === undefined) {
            pending.push(item);
            return item;
        }
        if (!Number.isInteger(explicit) || explicit < 1 || explicit > 0xffffffff)
            throw new GrphError(`${what}: id ${JSON.stringify(explicit)} is no whole number from 1 to 2^32 - 1`);
        if (taken.has(explicit))
            throw new GrphError(`${what}: id ${explicit} given twice`);
        taken.add(explicit);
        item.id = explicit;
        return item;
    };

    const declare = (name, kind, item, explicit, source) => {
        if (source && typeof source === 'object' && !Array.isArray(source))
            known(kind, source, `${kind} ${name}`);
        if (!names.has(kind))
            names.set(kind, new Map());
        if (names.get(kind).has(name))
            throw new GrphError(`the ${kind} ${name} given twice`);
        claim(item, explicit, `${kind} ${name}`);
        names.get(kind).set(name, item);
        return item;
    };

    const anonymous = [];
    const point = (ref, what) => {
        if (Array.isArray(ref)) {
            const p = {id: undefined, x: mm(ref[0]), y: mm(ref[1]), z: mm(ref[2] || 0)};
            pending.push(p);
            anonymous.push(p);
            return p;
        }
        return lookup(ref, ['point'], what);
    };

    const lookup = (ref, kinds, what) => {
        if (ref === null || ref === undefined)
            return null;
        const found = kinds.filter((k) => names.get(k)?.has(ref));
        if (found.length === 0)
            throw new GrphError(`${what}: ${JSON.stringify(ref)} is no ${kinds.join(' or ')}`);
        if (found.length > 1)
            throw new GrphError(`${what}: ${JSON.stringify(ref)} is a ${found.join(' and a ')}; rename one`);
        return names.get(found[0]).get(ref);
    };

    const doc = {version: VERSION, points: [], styles: [], textStyles: [], paths: [], groups: [], texts: [],
                 symbols: [], instances: [], tags: [], hits: [], events: [], timelines: [], machines: [], drives: []};

    for (const [name, v] of Object.entries(src.points || {})) {
        const at = Array.isArray(v) ? v : v.at;
        doc.points.push(declare(name, 'point', {x: mm(at[0]), y: mm(at[1]), z: mm(at[2] || 0)},
                                Array.isArray(v) ? undefined : v.id, v));
    }

    for (const [name, v] of Object.entries(src.styles || {}))
        doc.styles.push(declare(name, 'style', {
            width: mm(v.width || 0), stroke: v.stroke || 0, fill: v.fill || 0,
            fillKind: enumIndex('fillKind', v.fillKind || 'none', `style ${name}`),
            line: enumIndex('line', v.line || 'solid', `style ${name}`),
            cap: enumIndex('cap', v.cap || 'butt', `style ${name}`),
            join: enumIndex('join', v.join || 'miter', `style ${name}`),
        }, v.id, v));

    for (const [name, v] of Object.entries(src.textStyles || {}))
        doc.textStyles.push(declare(name, 'textStyle', {
            size: mm(v.size || 4), colour: v.colour || 0, weight: Math.round((v.weight || 400) / 100),
            align: enumIndex('align', v.align || 'left', `text style ${name}`),
        }, v.id, v));

    const paths = Object.entries(src.paths || {}).map(([name, v]) => [name, v, declare(name, 'path', {}, v.id, v)]);
    const groups = Object.entries(src.groups || {}).map(([name, v]) => [name, v, declare(name, 'group', {}, v.id, v)]);
    const texts = Object.entries(src.texts || {}).map(([name, v]) => [name, v, declare(name, 'text', {}, v.id, v)]);
    const symbols = Object.entries(src.symbols || {}).map(([name, v]) => {
        const symbol = declare(name, 'symbol', {name, inputs: []}, v.id, v);
        symbol.inputNames = new Map();
        for (const [input, iv] of Object.entries(v.inputs || {})) {
            const what = `symbol ${name}'s input ${input}`;
            known('input', iv, what);
            const item = claim({name: input, kind: enumIndex('inputKind', iv.kind || 'number', what),
                                min: iv.min || 0, max: iv.max === undefined ? 1 : iv.max, initial: iv.initial || 0},
                               iv.id, what);
            symbol.inputs.push(item);
            symbol.inputNames.set(input, item);
        }
        return [name, v, symbol];
    });
    const instances = Object.entries(src.instances || {}).map(([name, v]) =>
        [name, v, declare(name, 'instance', {}, v.id, v)]);

    for (const [name, v, path] of paths) {
        const what = `path ${name}`;
        Object.assign(path, {
            group: lookup(v.group, ['group'], what), style: lookup(v.style, ['style'], what),
            start: point(v.start, what), flags: v.closed ? FLAGS.PATH_CLOSED : 0, order: v.order || 0,
            segments: (v.segments || []).map((seg) => segment(seg, point, what)),
        });
        doc.paths.push(path);
    }

    for (const [name, v, group] of groups) {
        const what = `group ${name}`;
        const [sx, sy] = Array.isArray(v.scale) ? v.scale : [v.scale ?? 1, v.scale ?? 1];
        Object.assign(group, {
            parent: lookup(v.parent, ['group'], what), origin: v.origin ? point(v.origin, what) : null,
            clip: lookup(v.clip, ['path'], what), rotation: deg(v.rotation || 0), scaleX: frac(sx), scaleY: frac(sy),
            opacity: frac(v.opacity ?? 1), order: v.order || 0, flags: v.symbol ? FLAGS.GROUP_SYMBOL : 0,
        });
        doc.groups.push(group);
    }

    /* a label's input is its symbol's: the symbol whose root its group is in */
    const symbolOf = (group) => {
        for (let g = group, depth = 0; g && depth < 64; g = g.parent, depth++) {
            const s = symbols.find(([, , symbol]) => names.get('group')?.get(src.symbols[symbol.name].root) === g);
            if (s)
                return s[2];
        }
        return null;
    };

    const inputOf = (symbol, name, what) => {
        if (name === null || name === undefined)
            return null;
        const input = symbol && symbol.inputNames.get(name);
        if (!input)
            throw new GrphError(`${what}: ${JSON.stringify(name)} is no input of its symbol`);
        return input;
    };

    for (const [name, v, text] of texts) {
        const what = `text ${name}`;
        const group = lookup(v.group, ['group'], what);
        Object.assign(text, {
            group, style: lookup(v.style, ['textStyle'], what), anchor: point(v.at, what),
            maxWidth: mm(v.maxWidth || 0), text: v.text || '', order: v.order || 0, decimals: v.decimals || 0,
            input: v.input ? inputOf(symbolOf(group), v.input, what) : null, divisor: v.divisor || (v.input ? 1 : 0),
        });
        doc.texts.push(text);
    }

    for (const [name, v, symbol] of symbols) {
        symbol.root = lookup(v.root, ['group'], `symbol ${name}`);
        doc.symbols.push(symbol);
    }

    for (const [name, v, inst] of instances) {
        const what = `instance ${name}`;
        const [sx, sy] = Array.isArray(v.scale) ? v.scale : [v.scale ?? 1, v.scale ?? 1];
        const mirror = v.mirror || '';
        Object.assign(inst, {
            group: lookup(v.group, ['group'], what),
            symbol: v.file ? null : lookup(v.symbol, ['symbol'], what),
            file: v.file || '', symbolName: v.file ? v.symbol || '' : '',
            position: point(v.at, what), rotation: deg(v.rotation || 0), scaleX: frac(sx), scaleY: frac(sy),
            flags: (mirror.includes('x') ? FLAGS.INSTANCE_MIRROR_X : 0) | (mirror.includes('y') ? FLAGS.INSTANCE_MIRROR_Y : 0),
            order: v.order || 0,
        });
        doc.instances.push(inst);
    }

    const anyObject = ['point', 'style', 'textStyle', 'path', 'group', 'text', 'instance'];
    for (const [object, k, v] of src.tags || [])
        doc.tags.push({object: lookup(object, anyObject, 'a tag'), key: k, value: String(v)});

    const eventsByKey = new Map();
    const event = (e, what) => {
        if (!e)
            return null;
        const [name, value = 0, id] = e;
        const k = name + '\u0000' + value + '\u0000' + (id ?? '');
        if (!eventsByKey.has(k)) {
            const item = claim({name, value}, id, what);
            eventsByKey.set(k, item);
            doc.events.push(item);
        }
        return eventsByKey.get(k);
    };

    for (const [name, v, symbol] of symbols) {
        const what = `symbol ${name}`;

        for (const [object, gesture, input] of v.hits || [])
            doc.hits.push({object: lookup(object, ['path', 'group', 'text', 'instance'], `${what}'s hit`),
                           gesture: enumIndex('gesture', gesture, `${what}'s hit`),
                           input: inputOf(symbol, input, `${what}'s hit`)});

        for (const [input, object, property] of v.drives || []) {
            const p = propertyOf(property, `${what}'s drive`);
            doc.drives.push({input: inputOf(symbol, input, `${what}'s drive`),
                             object: lookup(object, kindsOf(p), `${what}'s drive`), property: p[0]});
        }

        const timelines = new Map();
        for (const [tname, tv] of Object.entries(v.timelines || {})) {
            const tl = declare(`${name}/${tname}`, 'timeline', {}, tv.id, tv);
            timelines.set(tname, [tl, tv]);
            doc.timelines.push(tl);
        }

        for (const [tname, [tl, tv]] of timelines) {
            const where = `${what}'s timeline ${tname}`;
            Object.assign(tl, {
                symbol, length: tv.length || 0,
                tracks: (tv.tracks || []).map(([object, property, keys]) => {
                    const p = propertyOf(property, where);
                    return {object: lookup(object, kindsOf(p), where), property: p[0],
                            keys: keys.map((k) => keyOf(k, p, lookup, where))};
                }),
            });
        }

        for (const [mname, mv] of Object.entries(v.machines || {})) {
            const where = `${what}'s machine ${mname}`;
            const machine = declare(`${name}/${mname}`, 'machine', {symbol, states: [], transitions: []}, mv.id, mv);
            const states = new Map();

            for (const [sname, sv] of Object.entries(mv.states || {})) {
                known('state', sv, `${where}'s state ${sname}`);
                const state = claim({}, sv.id, `${where}'s state ${sname}`);
                states.set(sname, [state, sv]);
                machine.states.push(state);
            }

            const stateOf = (s, w) => {
                if (s === null || s === undefined || s === '*')
                    return null;
                if (!states.has(s))
                    throw new GrphError(`${w}: ${JSON.stringify(s)} is no state`);
                return states.get(s)[0];
            };

            for (const [sname, [state, sv]] of states) {
                const w = `${where}'s state ${sname}`;
                const timeline = sv.timeline ? timelines.get(sv.timeline) : null;
                if (sv.timeline && !timeline)
                    throw new GrphError(`${w}: ${JSON.stringify(sv.timeline)} is no timeline of its symbol`);
                Object.assign(state, {
                    timeline: timeline ? timeline[0] : null, mode: enumIndex('mode', sv.mode || 'once', w),
                    input: inputOf(symbol, sv.input, w), speed: sv.speed === undefined ? 0 : frac(sv.speed),
                    next: stateOf(sv.next, w), event: event(sv.event, w),
                });
            }

            machine.initial = stateOf(mv.initial, where);
            if (!machine.initial)
                throw new GrphError(`${where}: no initial state`);

            for (const tv of mv.transitions || []) {
                known('transition', tv, `${where}'s transition`);
                machine.transitions.push({
                    from: stateOf(tv.from, where), to: stateOf(tv.to, where), input: inputOf(symbol, tv.input, where),
                    test: enumIndex('test', tv.test || 'any', where), a: tv.a || 0, b: tv.b || 0,
                    crossfade: tv.crossfade || 0, event: event(tv.event, where),
                });
            }

            doc.machines.push(machine);
        }
    }

    for (const p of anonymous)
        doc.points.push(p);

    for (const item of pending) {
        while (taken.has(next))
            next++;
        item.id = next;
        taken.add(next);
    }

    return resolveIds(doc);
}

function segment(seg, point, what) {
    const [kind, ...args] = seg;

    switch (kind) {
    case 'line':
        return {kind: 1, flags: 0, p1: point(args[0], what), p2: null, p3: null};
    case 'move':
        return {kind: 4, flags: 0, p1: point(args[0], what), p2: null, p3: null};
    case 'arc':
        return {kind: 2, flags: args[2] === 'ccw' ? 0 : FLAGS.ARC_CLOCKWISE, p1: point(args[0], what),
                p2: point(args[1], what), p3: null};
    case 'circle':
        return {kind: 2, flags: FLAGS.ARC_CIRCLE | (args[1] === 'ccw' ? 0 : FLAGS.ARC_CLOCKWISE), p1: null,
                p2: point(args[0], what), p3: null, circle: true};
    case 'cubic':
        return {kind: 3, flags: 0, p1: point(args[0], what), p2: point(args[1], what), p3: point(args[2], what)};
    default:
        throw new GrphError(`${what}: a segment ${JSON.stringify(kind)}, not line, move, arc, circle or cubic`);
    }
}

function propertyOf(name, what) {
    const p = propertyByName(name);

    if (!p)
        throw new GrphError(`${what}: ${JSON.stringify(name)} is no property`);

    return p;
}

function kindsOf(p) {
    if (p[2] === 'any')
        return ['path', 'group', 'text', 'instance'];

    return [p[2]];
}

const TO_FILE = {mm, deg, frac, flag: (v) => Number(v), index: (v) => v};
const FROM_FILE = {mm: (v) => v / 10, deg: (v) => v / 1000, frac: (v) => v / 1000, flag: (v) => v, index: (v) => v};

function keyOf(k, p, lookup, what) {
    const [time, v, easing = 'linear', params = [0, 0, 1, 1]] = k;
    const value = p[3] === 'id' ? lookup(v, [p[1] === 'textStyle' ? 'textStyle' : 'style'], what) : TO_FILE[p[3]](v);
    return {time, value, easing: enumIndex('easing', easing, what), e1: frac(params[0]), e2: frac(params[1]),
            e3: frac(params[2]), e4: frac(params[3])};
}

/* Every reference an id: the compiler holds objects until the ids are given. */
function resolveIds(doc) {
    const id = (o) => (o && typeof o === 'object' ? o.id : o || 0);

    for (const p of doc.paths) {
        p.group = id(p.group);
        p.style = id(p.style);
        p.start = id(p.start);
        for (const s of p.segments) {
            if (s.circle) {
                s.p1 = p.start;
                delete s.circle;
            } else {
                s.p1 = id(s.p1);
            }
            s.p2 = id(s.p2);
            s.p3 = id(s.p3);
        }
    }

    for (const g of doc.groups) {
        g.parent = id(g.parent);
        g.origin = id(g.origin);
        g.clip = id(g.clip);
    }

    for (const t of doc.texts) {
        t.group = id(t.group);
        t.style = id(t.style);
        t.anchor = id(t.anchor);
        t.input = id(t.input);
    }

    for (const s of doc.symbols) {
        s.root = id(s.root);
        delete s.inputNames;
    }

    for (const i of doc.instances) {
        i.group = id(i.group);
        i.symbol = id(i.symbol);
        i.position = id(i.position);
    }

    for (const t of doc.tags)
        t.object = id(t.object);

    for (const h of doc.hits) {
        h.object = id(h.object);
        h.input = id(h.input);
    }

    for (const d of doc.drives) {
        d.input = id(d.input);
        d.object = id(d.object);
    }

    for (const t of doc.timelines) {
        t.symbol = id(t.symbol);
        for (const track of t.tracks) {
            track.object = id(track.object);
            for (const k of track.keys)
                k.value = id(k.value);
        }
    }

    for (const m of doc.machines) {
        m.symbol = id(m.symbol);
        m.initial = id(m.initial);
        for (const s of m.states) {
            s.timeline = id(s.timeline);
            s.input = id(s.input);
            s.next = id(s.next);
            s.event = id(s.event);
        }
        for (const t of m.transitions) {
            t.from = id(t.from);
            t.to = id(t.to);
            t.input = id(t.input);
            t.event = id(t.event);
        }
    }

    return doc;
}

/* The text form of a document, every object named by its kind and id and given its id, so
   compiling it again gives the same ids. */
export function decompile(doc) {
    const prefix = {point: 'p', style: 'st', textStyle: 'ts', path: 'pa', group: 'g', text: 't', instance: 'i',
                    symbol: 'sy', timeline: 'tl', machine: 'm', state: 's'};
    const name = new Map();
    const nameOf = (kind, id) => `${prefix[kind]}${id}`;
    const ref = (id) => (id ? name.get(id) ?? `?${id}` : null);
    const trim = (o) => Object.fromEntries(Object.entries(o).filter(([, v]) => v !== undefined));
    const scale = (sx, sy) => (sx === sy ? (sx === 1000 ? undefined : sx / 1000) : [sx / 1000, sy / 1000]);

    for (const [kind, list] of [['point', doc.points], ['style', doc.styles], ['textStyle', doc.textStyles],
                                ['path', doc.paths], ['group', doc.groups], ['text', doc.texts],
                                ['instance', doc.instances], ['symbol', doc.symbols], ['timeline', doc.timelines],
                                ['machine', doc.machines]]) {
        for (const item of list)
            name.set(item.id, kind === 'symbol' ? item.name : nameOf(kind, item.id));
    }

    const symbolNames = new Map(doc.symbols.map((s) => [s.id, s.name]));
    const inputName = new Map();
    const inputSymbol = new Map();
    for (const s of doc.symbols) {
        for (const i of s.inputs) {
            inputName.set(i.id, i.name);
            inputSymbol.set(i.id, s.id);
        }
    }
    const events = new Map(doc.events.map((e) => [e.id, e]));
    const event = (id) => (id && events.has(id) ? [events.get(id).name, events.get(id).value, id] : undefined);
    const out = {grph: doc.version};

    out.points = Object.fromEntries(doc.points.map((p) => [name.get(p.id), {id: p.id,
        at: p.z ? [p.x / 10, p.y / 10, p.z / 10] : [p.x / 10, p.y / 10]}]));

    out.styles = Object.fromEntries(doc.styles.map((s) => [name.get(s.id), trim({
        id: s.id, width: s.width / 10, stroke: s.stroke, fill: s.fill, fillKind: ENUMS.fillKind[s.fillKind],
        line: ENUMS.line[s.line], cap: ENUMS.cap[s.cap], join: ENUMS.join[s.join],
    })]));

    out.textStyles = Object.fromEntries(doc.textStyles.map((s) => [name.get(s.id), {
        id: s.id, size: s.size / 10, colour: s.colour, weight: s.weight * 100, align: ENUMS.align[s.align],
    }]));

    out.groups = Object.fromEntries(doc.groups.map((g) => [name.get(g.id), trim({
        id: g.id, parent: ref(g.parent) ?? undefined, origin: ref(g.origin) ?? undefined,
        clip: ref(g.clip) ?? undefined, rotation: g.rotation ? g.rotation / 1000 : undefined,
        scale: scale(g.scaleX, g.scaleY), opacity: g.opacity === 1000 ? undefined : g.opacity / 1000,
        order: g.order || undefined, symbol: (g.flags & FLAGS.GROUP_SYMBOL) ? true : undefined,
    })]));

    out.paths = Object.fromEntries(doc.paths.map((p) => [name.get(p.id), trim({
        id: p.id, group: ref(p.group) ?? undefined, style: ref(p.style), closed: (p.flags & FLAGS.PATH_CLOSED) ? true : undefined,
        order: p.order || undefined, start: ref(p.start),
        segments: p.segments.map((s) => {
            const kind = ENUMS.segment[s.kind];
            if (kind === 'line' || kind === 'move')
                return [kind, ref(s.p1)];
            if (kind === 'cubic')
                return ['cubic', ref(s.p1), ref(s.p2), ref(s.p3)];
            if (s.flags & FLAGS.ARC_CIRCLE)
                return (s.flags & FLAGS.ARC_CLOCKWISE) ? ['circle', ref(s.p2)] : ['circle', ref(s.p2), 'ccw'];
            return ['arc', ref(s.p1), ref(s.p2), (s.flags & FLAGS.ARC_CLOCKWISE) ? 'cw' : 'ccw'];
        }),
    })]));

    out.texts = Object.fromEntries(doc.texts.map((t) => [name.get(t.id), trim({
        id: t.id, group: ref(t.group) ?? undefined, style: ref(t.style), at: ref(t.anchor),
        maxWidth: t.maxWidth ? t.maxWidth / 10 : undefined, text: t.text || '', order: t.order || undefined,
        input: t.input ? inputName.get(t.input) : undefined, divisor: t.input ? t.divisor : undefined,
        decimals: t.decimals || undefined,
    })]));

    out.instances = Object.fromEntries(doc.instances.map((i) => [name.get(i.id), trim({
        id: i.id, group: ref(i.group) ?? undefined, file: i.file || undefined,
        symbol: i.file ? i.symbolName || undefined : symbolNames.get(i.symbol), at: ref(i.position),
        rotation: i.rotation ? i.rotation / 1000 : undefined, scale: scale(i.scaleX, i.scaleY),
        mirror: ((i.flags & FLAGS.INSTANCE_MIRROR_X) ? 'x' : '') + ((i.flags & FLAGS.INSTANCE_MIRROR_Y) ? 'y' : '') || undefined,
        order: i.order || undefined,
    })]));

    out.tags = doc.tags.map((t) => [ref(t.object), t.key, t.value]);

    const stateName = new Map();
    for (const m of doc.machines) {
        for (const s of m.states)
            stateName.set(s.id, nameOf('state', s.id));
    }

    out.symbols = Object.fromEntries(doc.symbols.map((s) => {
        const mine = (inputId) => inputSymbol.get(inputId) === s.id;
        const timelines = doc.timelines.filter((t) => t.symbol === s.id);
        const timelineName = (id) => (id ? name.get(id) : undefined);

        return [s.name, trim({
            id: s.id, root: ref(s.root),
            inputs: Object.fromEntries(s.inputs.map((i) => [i.name, {id: i.id, kind: ENUMS.inputKind[i.kind],
                                                                     min: i.min, max: i.max, initial: i.initial}])),
            hits: doc.hits.filter((h) => mine(h.input)).map((h) => [ref(h.object), ENUMS.gesture[h.gesture],
                                                                     inputName.get(h.input)]),
            drives: doc.drives.filter((d) => mine(d.input)).map((d) => [inputName.get(d.input), ref(d.object),
                                                                         propertyByCode(d.property)[1]]),
            timelines: Object.fromEntries(timelines.map((t) => [name.get(t.id), {
                id: t.id, length: t.length,
                tracks: t.tracks.map((track) => {
                    const p = propertyByCode(track.property);
                    return [ref(track.object), p[1], track.keys.map((k) => {
                        const v = p[3] === 'id' ? ref(k.value) : FROM_FILE[p[3]](k.value);
                        const easing = ENUMS.easing[k.easing];
                        return easing === 'cubic' ? [k.time, v, easing, [k.e1 / 1000, k.e2 / 1000, k.e3 / 1000, k.e4 / 1000]] :
                            [k.time, v, easing];
                    })];
                }),
            }])),
            machines: Object.fromEntries(doc.machines.filter((m) => m.symbol === s.id).map((m) => [name.get(m.id), {
                id: m.id, initial: stateName.get(m.initial),
                states: Object.fromEntries(m.states.map((st) => [stateName.get(st.id), trim({
                    id: st.id, timeline: timelineName(st.timeline), mode: ENUMS.mode[st.mode],
                    input: st.input ? inputName.get(st.input) : undefined,
                    speed: st.speed ? st.speed / 1000 : undefined, next: st.next ? stateName.get(st.next) : undefined,
                    event: event(st.event),
                })])),
                transitions: m.transitions.map((t) => trim({
                    from: t.from ? stateName.get(t.from) : '*', to: stateName.get(t.to), input: inputName.get(t.input),
                    test: ENUMS.test[t.test], a: t.a, b: t.b, crossfade: t.crossfade || undefined, event: event(t.event),
                })),
            }])),
        })];
    }));

    return out;
}
