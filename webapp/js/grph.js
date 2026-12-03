/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A graphic file: a RIFF of form GRPH, read into a document and written from one. This
   module is the format's one reader: the page draws with it, the CLI makes files with it,
   and p4 checks what checkStructure checks.

   Little-endian as RIFF is, each chunk padded to an even size, HEAD first. Every chunk but
   HEAD and STRS is a count u32, a record size u32, then its records: a reader takes the
   fields it knows of each record and skips the rest, so a later version adds fields at a
   record's end. A field it does not find, in a record shorter than it knows, is 0.

   Ids are u32, unique within a file across every kind, 0 none. Lengths in tenths of a
   millimetre, x to the right and y down; angles in millidegrees, clockwise; fractions in
   thousandths; times in milliseconds. A text is an index into STRS from 1, 0 none.

   The document holds a record's runs nested: a path its segments, a symbol its inputs, a
   timeline its tracks and their keys, a machine its states and transitions; a text field
   holds its string. Pure: no DOM, no clock. */

export const VERSION = 0;
export const CHUNKS_MAX = 64;           /* p4's check keeps each chunk's tag, so many at most */

/* fault: the conformance cases' name of why a reader refused, for a refusal of the reader. */
export class GrphError extends Error {
    constructor(message, fault) {
        super(message);
        this.fault = fault;
    }
}

/* Each chunk's fields in their order: [name, type]; a name of null a reserved field,
   written 0. 'str' is a u32 index into STRS, read as its string. */
export const CHUNKS = {
    PNTS: {key: 'points', fields: [['id', 'u32'], ['x', 'i32'], ['y', 'i32'], ['z', 'i32']]},
    STYL: {key: 'styles', fields: [['id', 'u32'], ['width', 'i32'], ['stroke', 'u16'], ['fill', 'u16'],
                                   ['fillKind', 'u8'], ['line', 'u8'], ['cap', 'u8'], ['join', 'u8']]},
    TSTY: {key: 'textStyles', fields: [['id', 'u32'], ['size', 'i32'], ['colour', 'u16'], ['weight', 'u8'],
                                       ['align', 'u8']]},
    PATH: {key: 'paths', fields: [['id', 'u32'], ['group', 'u32'], ['style', 'u32'], ['start', 'u32'],
                                  ['flags', 'u16'], ['order', 'i16'], ['first', 'u32'], ['count', 'u32']],
           run: {chunk: 'SEGS', key: 'segments'}},
    SEGS: {fields: [['kind', 'u8'], ['flags', 'u8'], [null, 'u16'], ['p1', 'u32'], ['p2', 'u32'], ['p3', 'u32']]},
    GRUP: {key: 'groups', fields: [['id', 'u32'], ['parent', 'u32'], ['origin', 'u32'], ['clip', 'u32'],
                                   ['rotation', 'i32'], ['scaleX', 'i32'], ['scaleY', 'i32'], ['opacity', 'i32'],
                                   ['order', 'i16'], ['flags', 'u16']]},
    TEXT: {key: 'texts', fields: [['id', 'u32'], ['group', 'u32'], ['style', 'u32'], ['anchor', 'u32'],
                                  ['maxWidth', 'i32'], ['text', 'str'], ['order', 'i16'], ['decimals', 'u8'],
                                  [null, 'u8'], ['input', 'u32'], ['divisor', 'i32']]},
    SYMB: {key: 'symbols', fields: [['id', 'u32'], ['name', 'str'], ['root', 'u32'], ['first', 'u32'],
                                    ['count', 'u32']],
           run: {chunk: 'INPT', key: 'inputs'}},
    INPT: {fields: [['id', 'u32'], ['name', 'str'], ['kind', 'u8'], [null, 'u8'], [null, 'u16'], ['min', 'i32'],
                    ['max', 'i32'], ['initial', 'i32']]},
    INST: {key: 'instances', fields: [['id', 'u32'], ['group', 'u32'], ['symbol', 'u32'], ['file', 'str'],
                                      ['symbolName', 'str'], ['position', 'u32'], ['rotation', 'i32'],
                                      ['scaleX', 'i32'], ['scaleY', 'i32'], ['flags', 'u16'], ['order', 'i16']]},
    TAGS: {key: 'tags', fields: [['object', 'u32'], ['key', 'str'], ['value', 'str']]},
    HITS: {key: 'hits', fields: [['object', 'u32'], ['gesture', 'u8'], [null, 'u8'], [null, 'u16'],
                                 ['input', 'u32']]},
    EMIT: {key: 'events', fields: [['id', 'u32'], ['name', 'str'], ['value', 'i32']]},
    TIME: {key: 'timelines', fields: [['id', 'u32'], ['symbol', 'u32'], ['length', 'u32'], ['first', 'u32'],
                                      ['count', 'u32']],
           run: {chunk: 'TRAK', key: 'tracks'}},
    TRAK: {fields: [['object', 'u32'], ['property', 'u16'], [null, 'u16'], ['first', 'u32'], ['count', 'u32']],
           run: {chunk: 'KEYS', key: 'keys'}},
    KEYS: {fields: [['time', 'u32'], ['value', 'i32'], ['easing', 'u8'], [null, 'u8'], [null, 'u16'],
                    ['e1', 'i16'], ['e2', 'i16'], ['e3', 'i16'], ['e4', 'i16']]},
    STMC: {key: 'machines', fields: [['id', 'u32'], ['symbol', 'u32'], ['initial', 'u32'], ['first', 'u32'],
                                     ['count', 'u32'], ['firstTransition', 'u32'], ['transitionCount', 'u32']],
           run: {chunk: 'STAT', key: 'states'},
           run2: {chunk: 'TRAN', key: 'transitions', first: 'firstTransition', count: 'transitionCount'}},
    STAT: {fields: [['id', 'u32'], ['timeline', 'u32'], ['mode', 'u8'], [null, 'u8'], [null, 'u16'],
                    ['input', 'u32'], ['speed', 'i32'], ['next', 'u32'], ['event', 'u32']]},
    TRAN: {fields: [['from', 'u32'], ['to', 'u32'], ['input', 'u32'], ['test', 'u8'], [null, 'u8'], [null, 'u16'],
                    ['a', 'i32'], ['b', 'i32'], ['crossfade', 'u32'], ['event', 'u32']]},
    DRIV: {key: 'drives', fields: [['input', 'u32'], ['object', 'u32'], ['property', 'u16'], [null, 'u16']]},
};

/* The chunks in the order a file holds them: those a run points into after those that
   point, so a writer lays out each run as it goes. */
export const ORDER = ['PNTS', 'STYL', 'TSTY', 'PATH', 'SEGS', 'GRUP', 'TEXT', 'SYMB', 'INPT', 'INST', 'TAGS', 'HITS',
                      'EMIT', 'TIME', 'TRAK', 'KEYS', 'STMC', 'STAT', 'TRAN', 'DRIV'];

const SIZES = {u8: 1, u16: 2, i16: 2, u32: 4, i32: 4, str: 4};
const RANGES = {u8: [0, 0xff], u16: [0, 0xffff], i16: [-0x8000, 0x7fff], u32: [0, 0xffffffff],
                i32: [-0x80000000, 0x7fffffff]};

export function recordSize(tag) {
    return CHUNKS[tag].fields.reduce((sum, [, type]) => sum + SIZES[type], 0);
}

/* The enumerations, by the names the CLI's text form uses. */
export const ENUMS = {
    fillKind: ['none', 'solid', 'hatched', 'ramp', 'glow'],
    line: ['solid', 'dashed', 'dotted', 'none'],
    cap: ['butt', 'round', 'square'],
    join: ['miter', 'round', 'bevel'],
    align: ['left', 'centre', 'right'],
    segment: [null, 'line', 'arc', 'cubic', 'move'],
    inputKind: [null, 'bool', 'number', 'trigger', 'colour'],
    gesture: [null, 'press', 'release', 'click', 'enter', 'leave'],
    easing: ['step', 'linear', 'cubic'],
    mode: ['once', 'loop', 'scrub'],
    test: [null, 'equal', 'unequal', 'below', 'above', 'within', 'any'],
};

export const FLAGS = {
    PATH_CLOSED: 1,
    ARC_CLOCKWISE: 1,
    ARC_CIRCLE: 2,
    GROUP_SYMBOL: 1,
    INSTANCE_MIRROR_X: 1,
    INSTANCE_MIRROR_Y: 2,
};

/* What a track keys, a drive sets: [code, name, the kind of object, its unit]. A kind of
   'placed' is a group or an instance, 'any' anything drawn. A unit of 'mm' is tenths of a
   millimetre in a file, 'deg' millidegrees, 'frac' thousandths, 'id' an object's id, 'index'
   a colour's index, 'flag' 0 or 1. */
export const PROPERTIES = [
    [1, 'x', 'point', 'mm'], [2, 'y', 'point', 'mm'], [3, 'z', 'point', 'mm'],
    [16, 'rotation', 'placed', 'deg'], [17, 'scaleX', 'placed', 'frac'], [18, 'scaleY', 'placed', 'frac'],
    [19, 'opacity', 'group', 'frac'],
    [32, 'trimStart', 'path', 'frac'], [33, 'trimEnd', 'path', 'frac'], [34, 'style', 'path', 'id'],
    [48, 'textStyle', 'text', 'id'],
    [64, 'visible', 'any', 'flag'],
    [80, 'stroke', 'style', 'index'], [81, 'fill', 'style', 'index'], [82, 'width', 'style', 'mm'],
    [83, 'place', 'style', 'frac'],
];

export function propertyByCode(code) {
    return PROPERTIES.find((p) => p[0] === code);
}

export function propertyByName(name) {
    return PROPERTIES.find((p) => p[1] === name);
}

/* The kinds of object a property may be of. */
export function propertyKinds(property) {
    if (property[2] === 'any')
        return ['path', 'group', 'text', 'instance'];

    if (property[2] === 'placed')
        return ['group', 'instance'];

    return [property[2]];
}

function fourcc(view, at) {
    return String.fromCharCode(view.getUint8(at), view.getUint8(at + 1), view.getUint8(at + 2), view.getUint8(at + 3));
}

/* The chunks of a GRPH file, each {tag, at, size}, its body at `at`; the structure p4
   checks as a body streams: a RIFF of form GRPH filling the octets exactly, every chunk
   inside it, HEAD first and of a version known, no chunk twice nor more than CHUNKS_MAX,
   every chunk known `8 + count × size` long with a record no shorter than this version's,
   STRS walked to exactly its size. */
export function checkStructure(bytes) {
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);

    if (bytes.byteLength < 12 || fourcc(view, 0) !== 'RIFF' || fourcc(view, 8) !== 'GRPH')
        throw new GrphError('not a RIFF of form GRPH', 'not-riff');

    if (view.getUint32(4, true) + 8 !== bytes.byteLength)
        throw new GrphError('the RIFF\'s size is not the file\'s', 'riff-size');

    const chunks = [];
    const seen = new Set();
    let at = 12;

    while (at < bytes.byteLength) {
        if (at + 8 > bytes.byteLength)
            throw new GrphError('a chunk\'s head past the end', 'chunk-head-past-end');

        const tag = fourcc(view, at);
        const size = view.getUint32(at + 4, true);
        const body = at + 8;

        if (size > bytes.byteLength - body)
            throw new GrphError(`${tag} past the end`, 'chunk-past-end');

        if (chunks.length === 0 && tag !== 'HEAD')
            throw new GrphError('HEAD is not first', 'head-not-first');

        if (seen.has(tag))
            throw new GrphError(`${tag} twice`, 'chunk-twice');
        if (seen.size === CHUNKS_MAX)
            throw new GrphError(`more than ${CHUNKS_MAX} chunks`, 'chunks-too-many');
        seen.add(tag);

        checkChunk(view, tag, body, size);
        chunks.push({tag, at: body, size});
        at = body + size + (size & 1);
    }

    if (at !== bytes.byteLength)
        throw new GrphError('the last chunk\'s padding past the end', 'padding-past-end');

    if (chunks.length === 0)
        throw new GrphError('no HEAD', 'no-head');

    return chunks;
}

function checkChunk(view, tag, body, size) {
    if (tag === 'HEAD') {
        if (size < 4)
            throw new GrphError('HEAD too short', 'head-too-short');

        if (view.getUint16(body, true) !== VERSION)
            throw new GrphError('a version not known', 'version-unknown');

        return;
    }

    if (tag === 'STRS') {
        if (size < 4)
            throw new GrphError('STRS too short', 'strs-too-short');

        const count = view.getUint32(body, true);
        let at = body + 4;

        for (let i = 0; i < count; i++) {
            if (at + 2 > body + size)
                throw new GrphError('STRS past its size', 'strs-past-size');
            at += 2 + view.getUint16(at, true);
        }

        if (at !== body + size)
            throw new GrphError('STRS not its size', 'strs-not-size');

        return;
    }

    if (!CHUNKS[tag])
        return;

    if (size < 8)
        throw new GrphError(`${tag} too short`, 'chunk-too-short');

    const count = view.getUint32(body, true);
    const record = view.getUint32(body + 4, true);

    if (record < recordSize(tag))
        throw new GrphError(`${tag}'s record shorter than version ${VERSION}'s`, 'record-too-short');

    if (count * record + 8 !== size)
        throw new GrphError(`${tag} not its count of records`, 'chunk-not-count');
}

const decoder = new TextDecoder('utf-8', {fatal: true, ignoreBOM: true}); /* a text's octets kept, a BOM's too */
const encoder = new TextEncoder();

function readStrings(view, chunk) {
    const strings = [''];
    let at = chunk.at + 4;

    for (let i = view.getUint32(chunk.at, true); i > 0; i--) {
        const length = view.getUint16(at, true);
        try {
            strings.push(decoder.decode(new Uint8Array(view.buffer, view.byteOffset + at + 2, length)));
        } catch (error) {
            throw new GrphError('a text not UTF-8', 'text-not-utf8');
        }
        at += 2 + length;
    }

    return strings;
}

function readField(view, at, type) {
    switch (type) {
    case 'u8': return view.getUint8(at);
    case 'u16': return view.getUint16(at, true);
    case 'i16': return view.getInt16(at, true);
    case 'i32': return view.getInt32(at, true);
    default: return view.getUint32(at, true);
    }
}

function readRecords(view, chunk, tag, strings) {
    const count = view.getUint32(chunk.at, true);
    const record = view.getUint32(chunk.at + 4, true);
    const out = [];

    for (let i = 0; i < count; i++) {
        const base = chunk.at + 8 + i * record;
        const item = {};
        let at = 0;

        for (const [name, type] of CHUNKS[tag].fields) {
            if (name !== null) {
                const value = readField(view, base + at, type);
                if (type !== 'str')
                    item[name] = value;
                else if (value < strings.length)
                    item[name] = strings[value];
                else
                    throw new GrphError(`${tag}: a text past STRS`, 'text-past-strs');
            }
            at += SIZES[type];
        }

        out.push(item);
    }

    return out;
}

/* A copy of the run of `records` a parent names by its first and count, so two parents
   may share one; an empty one where the run leaves the chunk, which the renderer draws as
   nothing and checkReferences reports. */
function takeRun(parent, records, first, count, problems, what) {
    const from = parent[first];
    const n = parent[count];

    if (from + n > records.length) {
        problems.push({kind: 'run-past-chunk', text: `${what} ${parent.id || ''}: its run past its chunk`});
        return [];
    }

    return records.slice(from, from + n).map((r) => ({...r}));
}

function without(item, keys) {
    const out = {...item};
    for (const k of keys)
        delete out[k];
    return out;
}

/* The document of a GRPH file: {version, points, styles, ...}, each kind's records with
   their runs nested. Throws a GrphError for any structure checkStructure refuses or a
   text that is not UTF-8; a run past its chunk reads as empty, listed in `problems` as
   problemsOf lists one. */
export function read(bytes) {
    const chunks = checkStructure(bytes);
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const byTag = new Map(chunks.map((c) => [c.tag, c]));
    const strs = byTag.get('STRS');
    const strings = strs ? readStrings(view, strs) : [''];
    const flat = {};

    for (const tag of ORDER)
        flat[tag] = byTag.has(tag) ? readRecords(view, byTag.get(tag), tag, strings) : [];

    const problems = [];
    const doc = {version: view.getUint16(byTag.get('HEAD').at, true), problems};

    for (const tag of ORDER) {
        const spec = CHUNKS[tag];
        if (!spec.key)
            continue;

        doc[spec.key] = flat[tag].map((item) => {
            if (!spec.run)
                return item;
            const out = without(item, ['first', 'count']);
            out[spec.run.key] = takeRun(item, flat[spec.run.chunk], 'first', 'count', problems, tag);
            if (spec.run2) {
                delete out[spec.run2.first];
                delete out[spec.run2.count];
                out[spec.run2.key] = takeRun(item, flat[spec.run2.chunk], spec.run2.first, spec.run2.count,
                                             problems, tag);
            }
            return out;
        });
    }

    for (const timeline of doc.timelines)
        timeline.tracks = timeline.tracks.map((t) => ({...without(t, ['first', 'count']),
                                                      keys: takeRun(t, flat.KEYS, 'first', 'count', problems, 'TRAK')}));

    return doc;
}

/* A file of a document as read returns it, its runs laid out in their chunks in the
   order they come, its texts in STRS in the order first met. */
export function write(doc) {
    const strings = [];
    const index = new Map();
    const flat = Object.fromEntries(ORDER.map((tag) => [tag, []]));

    const str = (text) => {
        if (text === null || text === undefined || text === '')
            return 0;
        if (!index.has(text)) {
            strings.push(text);
            index.set(text, strings.length);
        }
        return index.get(text);
    };

    const run = (tag, items) => {
        const first = flat[tag].length;
        flat[tag].push(...items);
        return [first, items.length];
    };

    for (const tag of ORDER) {
        const spec = CHUNKS[tag];
        if (!spec.key)
            continue;

        for (const item of doc[spec.key] || []) {
            const out = {...item};

            if (tag === 'TIME') {
                const tracks = (item.tracks || []).map((track) => {
                    const t = {...track};
                    [t.first, t.count] = run('KEYS', track.keys || []);
                    return t;
                });
                [out.first, out.count] = run('TRAK', tracks);
            } else if (spec.run) {
                [out.first, out.count] = run(spec.run.chunk, item[spec.run.key] || []);
            }

            if (spec.run2)
                [out[spec.run2.first], out[spec.run2.count]] = run(spec.run2.chunk, item[spec.run2.key] || []);

            flat[tag].push(out);
        }
    }

    const parts = [];
    const head = new Uint8Array(4);
    new DataView(head.buffer).setUint16(0, doc.version || VERSION, true);
    parts.push(chunk('HEAD', head));

    const records = {};
    for (const tag of ORDER)
        records[tag] = encodeRecords(tag, flat[tag], str);

    parts.push(chunk('STRS', encodeStrings(strings)));

    for (const tag of ORDER) {
        if (flat[tag].length > 0)
            parts.push(chunk(tag, records[tag]));
    }

    const total = parts.reduce((sum, p) => sum + p.length, 0);
    const out = new Uint8Array(12 + total);
    const view = new DataView(out.buffer);
    out.set(encoder.encode('RIFF'), 0);
    view.setUint32(4, 4 + total, true);
    out.set(encoder.encode('GRPH'), 8);

    let at = 12;
    for (const p of parts) {
        out.set(p, at);
        at += p.length;
    }

    return out;
}

function chunk(tag, body) {
    const out = new Uint8Array(8 + body.length + (body.length & 1));
    out.set(encoder.encode(tag), 0);
    new DataView(out.buffer).setUint32(4, body.length, true);
    out.set(body, 8);
    return out;
}

function encodeStrings(strings) {
    const encoded = strings.map((s) => encoder.encode(s));

    for (const e of encoded) {
        if (e.length > 0xffff)
            throw new GrphError('a text past 65535 octets');
    }

    const out = new Uint8Array(4 + encoded.reduce((sum, e) => sum + 2 + e.length, 0));
    const view = new DataView(out.buffer);
    view.setUint32(0, strings.length, true);

    let at = 4;
    for (const e of encoded) {
        view.setUint16(at, e.length, true);
        out.set(e, at + 2);
        at += 2 + e.length;
    }

    return out;
}

function encodeRecords(tag, items, str) {
    const size = recordSize(tag);
    const out = new Uint8Array(8 + items.length * size);
    const view = new DataView(out.buffer);
    view.setUint32(0, items.length, true);
    view.setUint32(4, size, true);

    items.forEach((item, i) => {
        let at = 8 + i * size;

        for (const [name, type] of CHUNKS[tag].fields) {
            const value = name === null ? 0 : item[name] || 0;

            if (type !== 'str' && (!Number.isInteger(value) || value < RANGES[type][0] || value > RANGES[type][1]))
                throw new GrphError(`${tag} ${name}: ${JSON.stringify(item[name])} is no ${type}`);

            switch (type) {
            case 'u8': view.setUint8(at, value); break;
            case 'u16': view.setUint16(at, value, true); break;
            case 'i16': view.setInt16(at, value, true); break;
            case 'i32': view.setInt32(at, value, true); break;
            case 'str': view.setUint32(at, str(name === null ? null : item[name]), true); break;
            default: view.setUint32(at, value, true); break;
            }

            at += SIZES[type];
        }
    });

    return out;
}

/* Every object by its id: {kind, item}. */
export function objects(doc) {
    const out = new Map();
    const add = (kind, list) => {
        for (const item of list || []) {
            if (item.id)
                out.set(item.id, {kind, item});
        }
    };

    add('point', doc.points);
    add('style', doc.styles);
    add('textStyle', doc.textStyles);
    add('path', doc.paths);
    add('group', doc.groups);
    add('text', doc.texts);
    add('symbol', doc.symbols);
    for (const symbol of doc.symbols || [])
        add('input', symbol.inputs);
    add('instance', doc.instances);
    add('event', doc.events);
    add('timeline', doc.timelines);
    add('machine', doc.machines);
    for (const machine of doc.machines || [])
        add('state', machine.states);
    return out;
}

/* The symbol a group belongs to, by its parents up to a symbol's root; null for the
   drawing's own, or where the parents go round. */
function symbolOfGroup(doc, groups, id) {
    const roots = new Map(doc.symbols.map((s) => [s.root, s]));

    for (let g = groups.get(id), n = 0; g && n <= groups.size; g = groups.get(g.parent), n++) {
        if (roots.has(g.id))
            return roots.get(g.id);
    }

    return null;
}

/* Problems of groups whose parents go round, and of symbols that place themselves, at
   once or through others: each would draw for ever. */
function checkCycles(doc, problems) {
    const groups = new Map(doc.groups.map((g) => [g.id, g]));

    for (const group of doc.groups) {
        let g = groups.get(group.parent);
        for (let n = 0; g && n <= groups.size; g = groups.get(g.parent), n++) {
            if (g === group) {
                problems.push({kind: 'group-cycle', text: `group ${group.id}: its parents go round`});
                break;
            }
        }
    }

    const places = new Map();
    for (const inst of doc.instances) {
        const inside = symbolOfGroup(doc, groups, inst.group);
        if (inside && inst.symbol) {
            if (!places.has(inside.id))
                places.set(inside.id, new Set());
            places.get(inside.id).add(inst.symbol);
        }
    }

    for (const symbol of doc.symbols) {
        const seen = new Set();
        const todo = [...(places.get(symbol.id) || [])];
        while (todo.length > 0) {
            const next = todo.pop();
            if (next === symbol.id) {
                problems.push({kind: 'symbol-places-itself', text: `symbol ${symbol.name}: it places itself`});
                break;
            }
            if (!seen.has(next)) {
                seen.add(next);
                todo.push(...(places.get(next) || []));
            }
        }
    }
}

/* What the CLI checks before an upload and p4 does not: every id unique, every reference
   to an object of its kind, every run inside its chunk, no cycle. A list of problems,
   each {kind, text}, the kind the conformance cases' name; empty when none. */
export function problemsOf(doc) {
    const problems = [...(doc.problems || [])];
    const seen = new Set();
    const all = objects(doc);
    const kinds = [...new Set([...all.values()].map((o) => o.kind))];

    const lists = [doc.points, doc.styles, doc.textStyles, doc.paths, doc.groups, doc.texts, doc.symbols,
                   ...(doc.symbols || []).map((s) => s.inputs), doc.instances, doc.events, doc.timelines,
                   doc.machines, ...(doc.machines || []).map((m) => m.states)];

    for (const list of lists) {
        for (const item of list || []) {
            if (!item.id)
                problems.push({kind: 'id-zero', text: 'an object of id 0'});
            else if (seen.has(item.id))
                problems.push({kind: 'id-twice', text: `id ${item.id} given twice`});
            seen.add(item.id);
        }
    }

    const ref = (id, kinds, what, optional) => {
        if (!id) {
            if (!optional)
                problems.push({kind: 'reference-none', text: `${what}: none`});
            return;
        }
        const found = all.get(id);
        if (!found || !kinds.includes(found.kind))
            problems.push({kind: 'reference-wrong-kind', text: `${what}: ${id} is no ${kinds.join(' or ')}`});
    };

    for (const path of doc.paths || []) {
        const what = `path ${path.id}`;
        ref(path.group, ['group'], `${what}'s group`, true);
        ref(path.style, ['style'], `${what}'s style`);
        ref(path.start, ['point'], `${what}'s start`);
        for (const seg of path.segments) {
            const kind = ENUMS.segment[seg.kind];
            if (!kind)
                problems.push({kind: 'segment-kind', text: `${what}: a segment of kind ${seg.kind}`});
            ref(seg.p1, ['point'], `${what}'s segment`);
            if (kind === 'arc' || kind === 'cubic')
                ref(seg.p2, ['point'], `${what}'s segment`);
            if (kind === 'cubic')
                ref(seg.p3, ['point'], `${what}'s segment`);
        }
    }

    for (const group of doc.groups || []) {
        ref(group.parent, ['group'], `group ${group.id}'s parent`, true);
        ref(group.origin, ['point'], `group ${group.id}'s origin`, true);
        ref(group.clip, ['path'], `group ${group.id}'s clip`, true);
    }

    for (const text of doc.texts || []) {
        ref(text.group, ['group'], `text ${text.id}'s group`, true);
        ref(text.style, ['textStyle'], `text ${text.id}'s style`);
        ref(text.anchor, ['point'], `text ${text.id}'s anchor`);
        ref(text.input, ['input'], `text ${text.id}'s input`, true);
    }

    for (const symbol of doc.symbols || [])
        ref(symbol.root, ['group'], `symbol ${symbol.id}'s root`);

    for (const inst of doc.instances || []) {
        ref(inst.group, ['group'], `instance ${inst.id}'s group`, true);
        ref(inst.symbol, ['symbol'], `instance ${inst.id}'s symbol`, true);
        ref(inst.position, ['point'], `instance ${inst.id}'s position`);
        if (!inst.symbol && !inst.file)
            problems.push({kind: 'instance-empty', text: `instance ${inst.id}: neither a symbol nor a file`});
    }

    for (const tag of doc.tags || [])
        ref(tag.object, kinds, 'a tag\'s object');

    for (const hit of doc.hits || []) {
        ref(hit.object, ['path', 'group', 'text', 'instance'], 'a hit\'s object');
        ref(hit.input, ['input'], 'a hit\'s input');
    }

    for (const timeline of doc.timelines || []) {
        ref(timeline.symbol, ['symbol'], `timeline ${timeline.id}'s symbol`);
        for (const track of timeline.tracks) {
            const property = propertyByCode(track.property);
            if (!property)
                problems.push({kind: 'property-unknown', text: `timeline ${timeline.id}: a property ${track.property}`});
            else
                ref(track.object, propertyKinds(property), `timeline ${timeline.id}'s track`);
        }
    }

    for (const machine of doc.machines || []) {
        const what = `machine ${machine.id}`;
        ref(machine.symbol, ['symbol'], `${what}'s symbol`);
        ref(machine.initial, ['state'], `${what}'s initial state`);
        for (const state of machine.states) {
            ref(state.timeline, ['timeline'], `${what}'s state ${state.id}`, true);
            ref(state.input, ['input'], `${what}'s state ${state.id}`, true);
            ref(state.next, ['state'], `${what}'s state ${state.id}`, true);
            ref(state.event, ['event'], `${what}'s state ${state.id}`, true);
        }
        for (const t of machine.transitions) {
            ref(t.from, ['state'], `${what}'s transition`, true);
            ref(t.to, ['state'], `${what}'s transition`);
            ref(t.input, ['input'], `${what}'s transition`);
            ref(t.event, ['event'], `${what}'s transition`, true);
        }
    }

    for (const drive of doc.drives || []) {
        const property = propertyByCode(drive.property);
        ref(drive.input, ['input'], 'a drive\'s input');
        if (!property)
            problems.push({kind: 'property-unknown', text: `a drive of property ${drive.property}`});
        else
            ref(drive.object, propertyKinds(property), 'a drive\'s object');
    }

    checkCycles(doc, problems);
    return problems;
}

/* problemsOf's texts. */
export function checkReferences(doc) {
    return problemsOf(doc).map((p) => p.text);
}
