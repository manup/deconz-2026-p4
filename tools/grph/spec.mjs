#!/usr/bin/env node
// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

/* The format's page, docs/formats/graphics.md, kept to grph.js.

     node tools/grph/spec.mjs tables [--check]
     node tools/grph/spec.mjs stills

   tables writes what grph.js says of the format into the page, between its markers
   `<!-- grph:<part> -->` and `<!-- /grph:<part> -->`: each chunk's record, the
   enumerations, the flags, the properties, and a small file laid out octet by octet;
   --check writes nothing and fails when the page is not what it would write. stills
   renders each figure the page's settings name, its graphic at the inputs they give, as the
   PNG the page shows where no script runs; a file a graphic names is the page's own under
   example/, else the library's. */

import {spawnSync} from 'node:child_process';
import {readFileSync, writeFileSync} from 'node:fs';
import {dirname, join, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {CHUNKS, ENUMS, FLAGS, PROPERTIES, recordSize, write} from '../../webapp/js/grph.js';

const here = dirname(fileURLToPath(import.meta.url));
const tree = resolve(here, '..', '..');
export const PAGE = join(tree, 'docs/formats/graphics.md');
const OWN = join(tree, 'docs/formats/graphics');
const LIBRARY = join(tree, 'graphics');

const SIZES = {u8: 1, u16: 2, i16: 2, u32: 4, i32: 4, str: 4};
const TYPES = {u8: 'u8', u16: 'u16', i16: 'i16', u32: 'u32', i32: 'i32', str: 'u32, a text'};

/* A chunk's record as a table: its fields at their offsets. */
function recordTable(tag) {
    const rows = ['| Offset | Field | Type |', '| ---: | --- | --- |'];
    let at = 0;

    for (const [name, type] of CHUNKS[tag].fields) {
        rows.push(`| ${at} | ${name === null ? '*reserved, 0*' : '`' + name + '`'} | ${TYPES[type]} |`);
        at += SIZES[type];
    }

    rows.push('', `${recordSize(tag)} octets.`);
    return rows.join('\n');
}

/* The field each enumeration is of, by chunk and field. */
const ENUM_OF = {'STYL.fillKind': 'fillKind', 'STYL.line': 'line', 'STYL.cap': 'cap', 'STYL.join': 'join',
                 'TSTY.align': 'align', 'SEGS.kind': 'segment', 'INPT.kind': 'inputKind', 'HITS.gesture': 'gesture',
                 'KEYS.easing': 'easing', 'STAT.mode': 'mode', 'TRAN.test': 'test'};

function enumTable() {
    const rows = ['| Field | Values |', '| --- | --- |'];

    for (const [name, values] of Object.entries(ENUMS)) {
        const field = Object.keys(ENUM_OF).find((f) => ENUM_OF[f] === name);
        if (!field)
            throw new Error(`the enumeration ${name} is of no field the page knows`);
        const [tag, key] = field.split('.');
        const listed = values.map((v, i) => (v === null ? null : `${i} \`${v}\``)).filter(Boolean).join(', ');
        rows.push(`| \`${tag}\` \`${key}\` | ${listed} |`);
    }

    return rows.join('\n');
}

const FLAG_FIELDS = {
    PATH_CLOSED: ['`PATH` `flags`', 'the path is closed: each outline ends where it began'],
    ARC_CLOCKWISE: ['`SEGS` `flags` of an arc', 'clockwise; counter-clockwise without it'],
    ARC_CIRCLE: ['`SEGS` `flags` of an arc', 'a whole circle about `p2` back to where it starts, `p1` that point'],
    GROUP_SYMBOL: ['`GRUP` `flags`', 'a symbol\'s root: drawn only where an instance places it'],
    INSTANCE_MIRROR_X: ['`INST` `flags`', 'mirrored across its y axis, x negated'],
    INSTANCE_MIRROR_Y: ['`INST` `flags`', 'mirrored across its x axis, y negated'],
};

function flagTable() {
    const rows = ['| Field | Bit | Means |', '| --- | ---: | --- |'];

    for (const [name, bit] of Object.entries(FLAGS)) {
        if (!FLAG_FIELDS[name])
            throw new Error(`the flag ${name} is of no field the page knows`);
        rows.push(`| ${FLAG_FIELDS[name][0]} | ${bit} | ${FLAG_FIELDS[name][1]} |`);
    }

    return rows.join('\n');
}

const UNITS = {mm: 'tenths of a mm', deg: 'millidegrees', frac: 'thousandths', id: 'a style\'s id',
               index: 'a colour\'s number', flag: '0 or 1'};

function propertyTable() {
    const rows = ['| Code | Property | Of | Unit |', '| ---: | --- | --- | --- |'];

    for (const [code, name, kind, unit] of PROPERTIES) {
        const of = {any: 'a path, a group, a label or an instance', placed: 'a group or an instance', text: 'a label'}[kind] ||
            `a ${kind}`;
        const shown = name === 'textStyle' ? 'a text style\'s id' : UNITS[unit];
        rows.push(`| ${code} | \`${name}\` | ${of} | ${shown} |`);
    }

    return rows.join('\n');
}

/* The smallest file that draws something: a line of 10 mm. */
export function smallDoc() {
    return {
        version: 0,
        points: [{id: 1, x: 0, y: 0, z: 0}, {id: 2, x: 100, y: 0, z: 0}],
        styles: [{id: 3, width: 0, stroke: 1, fill: 0, fillKind: 0, line: 0, cap: 1, join: 1}],
        paths: [{id: 4, group: 0, style: 3, start: 1, flags: 0, order: 0,
                 segments: [{kind: 1, flags: 0, p1: 2, p2: 0, p3: 0}]}],
    };
}

const hex = (bytes) => [...bytes].map((b) => b.toString(16).padStart(2, '0')).join(' ');

/* A file laid out: each line its octets and what they are. */
function hexDump(bytes) {
    const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const lines = [];
    const tag = (at) => String.fromCharCode(...bytes.slice(at, at + 4));
    const line = (from, to, what) => lines.push(`${String(from).padStart(4)}  ${hex(bytes.slice(from, to)).padEnd(36)}${what}`);

    line(0, 4, 'RIFF');
    line(4, 8, `its size, ${view.getUint32(4, true)}: the octets after it`);
    line(8, 12, 'GRPH, the form');

    let at = 12;
    while (at < bytes.length) {
        const name = tag(at);
        const size = view.getUint32(at + 4, true);
        const body = at + 8;
        line(at, at + 4, name);
        line(at + 4, at + 8, `its size, ${size}`);

        if (name === 'HEAD') {
            line(body, body + 2, `version ${view.getUint16(body, true)}`);
            line(body + 2, body + 4, 'flags, 0');
        } else if (name === 'STRS') {
            line(body, body + 4, `${view.getUint32(body, true)} texts`);
        } else {
            const count = view.getUint32(body, true);
            const record = view.getUint32(body + 4, true);
            line(body, body + 4, `${count} record${count === 1 ? '' : 's'}`);
            line(body + 4, body + 8, `of ${record} octets each`);

            for (let i = 0; i < count; i++) {
                let f = body + 8 + i * record;
                for (const [field, type] of CHUNKS[name].fields) {
                    const n = SIZES[type];
                    const v = {u8: () => view.getUint8(f), u16: () => view.getUint16(f, true), i16: () => view.getInt16(f, true),
                               i32: () => view.getInt32(f, true)}[type]?.() ?? view.getUint32(f, true);
                    const named = ENUMS[ENUM_OF[`${name}.${field}`]]?.[v];
                    line(f, f + n, field === null ? 'reserved' : `${field} ${v}${named ? ', ' + named : ''}`);
                    f += n;
                }
            }
        }

        at = body + size + (size & 1);
    }

    return ['```text', ...lines, '```'].join('\n');
}

export function parts() {
    const out = {enums: enumTable(), flags: flagTable(), properties: propertyTable(), hex: hexDump(write(smallDoc()))};

    for (const tag of Object.keys(CHUNKS))
        out[tag] = recordTable(tag);

    return out;
}

/* The page with every part written between its markers; a marker the page lacks is an
   error, as is a part it names that is not made. */
export function written(page) {
    const made = parts();
    const seen = new Set();

    const out = page.replace(/<!-- grph:([A-Za-z]+) -->\n[\s\S]*?<!-- \/grph:\1 -->/g, (all, name) => {
        if (!(name in made))
            throw new Error(`the page names a part ${name} that is not made`);
        seen.add(name);
        return `<!-- grph:${name} -->\n\n${made[name]}\n\n<!-- /grph:${name} -->`;
    });

    const missing = Object.keys(made).filter((name) => !seen.has(name));
    if (missing.length > 0)
        throw new Error(`the page has no place for ${missing.join(', ')}`);

    return out;
}

/* The page's figures, from its settings block. */
export function figures(page) {
    const m = page.match(/<script type="application\/json" id="grph-figures">\n([\s\S]*?)\n<\/script>/);
    if (!m)
        throw new Error('the page has no settings of its figures');
    return JSON.parse(m[1]);
}

/* Where a graphic of a figure is: the page's own under example/, else the library's. */
export function fileOf(name) {
    return name.startsWith('example/') ? join(OWN, name + '.grph') : join(LIBRARY, name + '.grph');
}

function asArgument(value) {
    if (value && typeof value === 'object') {
        if (value.xy)
            return `xy:${value.xy.join(',')}`;
        if (value.ct)
            return `ct:${value.ct}`;
        return `hs:${value.hs.join(',')}`;
    }
    return String(value);
}

function stills(page) {
    for (const [name, figure] of Object.entries(figures(page))) {
        const inputs = Object.entries(figure.inputs || {});
        for (const [chain, given] of Object.entries(figure.instances || {}))
            inputs.push(...Object.entries(given).map(([input, value]) => [`${chain}:${input}`, value]));
        const args = [join(here, 'grph.mjs'), 'render', fileOf(figure.file), join(OWN, name + '.png'),
                      '--size', figure.size.join('x'), '--time', String(figure.time || 0),
                      '--root', OWN, '--root', LIBRARY];
        if (figure.symbol)
            args.push('--symbol', figure.symbol);
        for (const [input, value] of inputs)
            args.push('--input', `${input}=${asArgument(value)}`);
        const result = spawnSync(process.execPath, args, {encoding: 'utf8'});
        if (result.status !== 0)
            throw new Error(`${name}: ${result.stderr}`);
        process.stdout.write(`${name}.png\n`);
    }
}

function main(argv) {
    const page = readFileSync(PAGE, 'utf8');

    if (argv[0] === 'tables') {
        const out = written(page);
        if (argv[1] === '--check') {
            if (out !== page) {
                process.stderr.write('spec: docs/formats/graphics.md is not current: node tools/grph/spec.mjs tables\n');
                process.exit(1);
            }
        } else if (out !== page) {
            writeFileSync(PAGE, out);
        }
    } else if (argv[0] === 'stills') {
        stills(page);
    } else {
        process.stderr.write('spec: tables [--check] or stills\n');
        process.exit(1);
    }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
    try {
        main(process.argv.slice(2));
    } catch (error) {
        process.stderr.write(`spec: ${error.message}\n`);
        process.exit(1);
    }
}
