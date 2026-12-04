/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readdirSync, readFileSync} from 'node:fs';
import {join} from 'node:path';
import {CHUNKS, GrphError, checkReferences, checkStructure, problemsOf, read, recordSize, write} from '../js/grph.js';
import {createRunner, labelText, lengthOf, lightColour, pose, segmentsOf, symbolAt, trackValue} from '../js/grph-pose.js';
import {boundsOf, colourOf, fit, mutedTheme, paint, rampColour, runsBy, THEME_DARK, THEME_LIGHT} from '../js/grph-paint.js';
import {lastEvents, preset} from '../js/grph-figures.js';

const GRAPHICS = new URL('../../graphics/', import.meta.url).pathname;
const CONFORMANCE = new URL('../../docs/formats/graphics/conformance/', import.meta.url).pathname;

/* A conformance file's cases: [name, the file's octets], a line each, # lines left out. */
function conformance(name) {
    return readFileSync(join(CONFORMANCE, name), 'utf8').split('\n').filter((l) => l && !l.startsWith('#'))
        .map((l) => l.split(' ')).map(([n, hex]) => [n, new Uint8Array(Buffer.from(hex, 'hex'))]);
}

function libraryFiles() {
    const out = [];
    const kinds = readdirSync(GRAPHICS, {withFileTypes: true}).filter((e) => e.isDirectory() && e.name !== 'styles');
    for (const kind of kinds.map((e) => e.name)) {
        for (const f of readdirSync(join(GRAPHICS, kind)).filter((n) => n.endsWith('.grph')))
            out.push(join(GRAPHICS, kind, f));
    }
    return out;
}

/* A switch of two keys: a press flashes its key and sends its button, a second press of
   the same button too; a click sends toggle. */
function switchDoc() {
    return {
        version: 0,
        points: [{id: 1, x: 0, y: 0, z: 0}, {id: 2, x: 100, y: 0, z: 0}, {id: 3, x: 100, y: 100, z: 0}],
        styles: [{id: 4, width: 9, stroke: 1, fill: 4, fillKind: 1, line: 0, cap: 1, join: 1}],
        textStyles: [{id: 5, size: 40, colour: 2, weight: 5, align: 1}],
        paths: [{id: 6, group: 7, style: 4, start: 1, flags: 1, order: 0,
                 segments: [{kind: 1, flags: 0, p1: 2, p2: 0, p3: 0}, {kind: 1, flags: 0, p1: 3, p2: 0, p3: 0}]}],
        groups: [{id: 7, parent: 0, origin: 0, clip: 0, rotation: 0, scaleX: 1000, scaleY: 1000, opacity: 1000,
                  order: 0, flags: 1}],
        texts: [{id: 8, group: 7, style: 5, anchor: 1, maxWidth: 0, text: 'B{}', order: 1, decimals: 0, input: 10,
                 divisor: 1000}],
        symbols: [{id: 9, name: 'switch', root: 7, inputs: [
            {id: 10, name: 'state/buttonevent', kind: 2, min: 0, max: 9999, initial: 0},
            {id: 11, name: 'pressed', kind: 3, min: 0, max: 1, initial: 0}]}],
        instances: [],
        tags: [{object: 6, key: 'button', value: '1'}],
        hits: [{object: 6, gesture: 3, input: 11}],
        events: [{id: 12, name: 'button', value: 1002}, {id: 13, name: 'toggle', value: 0}],
        timelines: [{id: 14, symbol: 9, length: 300, tracks: [
            {object: 7, property: 19, keys: [{time: 0, value: 400, easing: 1, e1: 0, e2: 0, e3: 0, e4: 0},
                                              {time: 300, value: 1000, easing: 1, e1: 0, e2: 0, e3: 0, e4: 0}]}]}],
        machines: [{id: 15, symbol: 9, initial: 16,
                    states: [{id: 16, timeline: 0, mode: 0, input: 0, speed: 0, next: 0, event: 0},
                             {id: 17, timeline: 14, mode: 0, input: 0, speed: 0, next: 16, event: 0}],
                    transitions: [{from: 0, to: 17, input: 10, test: 5, a: 1000, b: 1999, crossfade: 0, event: 12},
                                  {from: 0, to: 16, input: 11, test: 6, a: 0, b: 0, crossfade: 0, event: 13}]}],
        drives: [],
    };
}

test('a document written and read again is the same, its runs nested', () => {
    const doc = switchDoc();
    const back = read(write(doc));
    delete back.problems;
    assert.deepEqual(back, doc);
    assert.deepEqual(checkReferences(back), []);
});

test('the structure p4 checks: each fault refused, by a GrphError', () => {
    const good = write(switchDoc());
    const bad = (mutate, why) => {
        const b = new Uint8Array(good);
        const v = new DataView(b.buffer);
        const out = mutate(b, v) || b;
        assert.throws(() => checkStructure(out), GrphError, why);
    };

    assert.doesNotThrow(() => checkStructure(good));
    bad((b) => { b[8] = 0x58; }, 'a form not GRPH');
    bad((b, v) => { v.setUint32(4, v.getUint32(4, true) + 2, true); }, 'the RIFF\'s size not the file\'s');
    bad((b) => b.slice(0, b.length - 2), 'cut short');
    bad((b, v) => { v.setUint16(20, 1, true); }, 'a version not known');
    bad((b) => { b.set([0x58, 0x58, 0x58, 0x58], 12); }, 'HEAD not first');

    /* PNTS follows STRS: find it and break its count, its record size, its length */
    const chunks = checkStructure(good);
    const pnts = chunks.find((c) => c.tag === 'PNTS');
    bad((b, v) => { v.setUint32(pnts.at, 99, true); }, 'a count not its size');
    bad((b, v) => { v.setUint32(pnts.at + 4, recordSize('PNTS') - 4, true); }, 'a record shorter than this version\'s');
    const strs = chunks.find((c) => c.tag === 'STRS');
    bad((b, v) => { v.setUint32(strs.at, 9, true); }, 'STRS past its size');
});

const FAULTS = ['not-riff', 'riff-size', 'chunk-head-past-end', 'chunk-past-end', 'head-not-first', 'chunk-twice',
                'chunks-too-many', 'head-too-short', 'version-unknown', 'strs-too-short', 'strs-past-size',
                'strs-not-size', 'chunk-too-short', 'record-too-short', 'chunk-not-count', 'padding-past-end', 'no-head',
                'text-not-utf8', 'text-past-strs'];
const PROBLEMS = ['run-past-chunk', 'id-zero', 'id-twice', 'reference-none', 'reference-wrong-kind', 'segment-kind',
                  'property-unknown', 'instance-empty', 'group-cycle', 'symbol-places-itself'];

test('the format\'s conformance cases: each refused file by its fault, each problem found alone, each taken back alike', () => {
    const refused = conformance('refused.txt');
    const problems = conformance('problems.txt');
    const accepted = conformance('accepted.txt');
    assert.deepEqual([...new Set(refused.map(([n]) => n))].sort(), [...FAULTS].sort(), 'a case for every fault');
    assert.deepEqual(problems.map(([n]) => n).sort(), [...PROBLEMS].sort(), 'one case for every problem');
    assert.ok(accepted.length > 0);

    for (const [fault, bytes] of refused)
        assert.throws(() => read(bytes), (e) => e instanceof GrphError && e.fault === fault, fault);

    for (const [kind, bytes] of problems)
        assert.deepEqual(problemsOf(read(bytes)).map((p) => p.kind), [kind], kind);

    for (const [name, bytes] of accepted) {
        const doc = read(bytes);
        assert.deepEqual(problemsOf(doc), [], name);
        assert.deepEqual(write(doc), bytes, name);
    }
});

/* An input's value as a conformance case writes it: true, false, xy:x,y, ct:mired, hs:hue,sat or a number. */
function caseValue(text) {
    if (text === 'true' || text === 'false')
        return text === 'true';

    const [kind, rest] = text.split(':');
    const n = rest === undefined ? [] : rest.split(',').map(Number);

    if (kind === 'xy')
        return {xy: n};
    if (kind === 'ct')
        return {ct: n[0]};
    if (kind === 'hs')
        return {hs: n};
    return Number(text);
}

test('the format\'s conformance poses: each file\'s draw ops at its inputs and time, as they were made', () => {
    const tree = new URL('../../', import.meta.url).pathname;
    const lines = readFileSync(join(CONFORMANCE, 'poses.txt'), 'utf8').split('\n').filter((l) => l && !l.startsWith('#'));
    const drawsItself = (doc) => doc.paths.some((p) => !p.group) || doc.texts.some((t) => !t.group) ||
        doc.instances.some((i) => !i.group) || doc.groups.some((g) => !g.parent && !(g.flags & 1));
    const docs = new Map();
    const resolve = (name) => {
        if (!docs.has(name))
            docs.set(name, read(new Uint8Array(readFileSync(join(GRAPHICS, name + '.grph')))));
        return docs.get(name);
    };
    assert.ok(lines.length >= 40);

    for (const line of lines) {
        const [name, file, given, time, expected] = line.split('\t');
        const doc = read(new Uint8Array(readFileSync(join(tree, file))));
        const inputs = given === '-' ? [] : given.split(' ').map((pair) => {
            const at = pair.indexOf('=');
            const left = pair.slice(0, at);
            const [chain, input] = left.includes(':') ? left.split(':') : [null, left];
            return [chain, input, caseValue(pair.slice(at + 1))];
        });
        const prepare = (runner, chain) => {
            for (const [c, n, v] of inputs) {
                if (c === null || c === chain)
                    runner.setInput(n, v, 0);
            }
            runner.tick(Number(time));
            return runner;
        };
        const runners = new Map();
        const options = {resolve, runnerFor: (chain, inst, d, s) => {
            const k = chain.join('/');
            if (!runners.has(k))
                runners.set(k, prepare(createRunner(d, s, 0), k));
            return runners.get(k);
        }};
        const symbol = drawsItself(doc) ? null : doc.symbols[0];
        const ops = symbol ? pose(doc, {symbol}, prepare(createRunner(doc, symbol, 0), ''), Number(time), options) :
            pose(doc, {drawing: true}, null, Number(time), options);
        assert.deepEqual(JSON.parse(JSON.stringify(ops)), JSON.parse(expected), name);
    }
});

test('a later version\'s longer records and its chunk of its own are read, their tails skipped', () => {
    const doc = switchDoc();
    const plain = write(doc);
    const chunks = checkStructure(plain);
    const parts = [plain.slice(12, chunks[0].at + chunks[0].size)];

    /* every PNTS record 4 octets longer, and a chunk XTRA no reader knows */
    for (const c of chunks.slice(1)) {
        const head = plain.slice(c.at - 8, c.at);
        let body = plain.slice(c.at, c.at + c.size);
        if (c.tag === 'PNTS') {
            const v = new DataView(body.buffer);
            const count = v.getUint32(0, true);
            const size = recordSize('PNTS');
            const wide = new Uint8Array(8 + count * (size + 4));
            const w = new DataView(wide.buffer);
            w.setUint32(0, count, true);
            w.setUint32(4, size + 4, true);
            for (let i = 0; i < count; i++)
                wide.set(body.slice(8 + i * size, 8 + (i + 1) * size), 8 + i * (size + 4));
            body = wide;
            new DataView(head.buffer).setUint32(4, body.length, true);
        }
        parts.push(head, body, new Uint8Array(body.length & 1));
    }
    parts.push(new Uint8Array([0x58, 0x54, 0x52, 0x41, 2, 0, 0, 0, 7, 7]));

    const total = parts.reduce((n, p) => n + p.length, 0);
    const file = new Uint8Array(12 + total);
    file.set(plain.slice(0, 12));
    new DataView(file.buffer).setUint32(4, 4 + total, true);
    let at = 12;
    for (const p of parts) {
        file.set(p, at);
        at += p.length;
    }

    const back = read(file);
    assert.deepEqual(back.points, doc.points);
    assert.deepEqual(back.paths, doc.paths);
});

test('references that do not resolve are listed, a run past its chunk read as empty', () => {
    const doc = switchDoc();
    doc.paths[0].style = 99;
    doc.texts[0].input = 6;
    doc.groups.push({...doc.groups[0]});
    const problems = checkReferences(doc);
    assert.ok(problems.some((p) => p.includes('style: 99')));
    assert.ok(problems.some((p) => p.includes('input: 6 is no input')));
    assert.ok(problems.some((p) => p.includes('id 7 given twice')));

    const file = write(switchDoc());
    const path = checkStructure(file).find((c) => c.tag === 'PATH');
    new DataView(file.buffer).setUint32(path.at + 8 + 24, 50, true);
    const broken = read(file);
    assert.deepEqual(broken.paths[0].segments, []);
    assert.equal(broken.problems.length, 1);
});

test('the library\'s files, cut and flipped at random, are read or refused, never more', () => {
    let seed = 12345;
    const random = () => {
        seed = (seed * 1103515245 + 12345) & 0x7fffffff;
        return seed / 0x7fffffff;
    };
    const files = libraryFiles().map((f) => new Uint8Array(readFileSync(f)));
    assert.ok(files.length >= 9);

    for (let i = 0; i < 4000; i++) {
        const file = new Uint8Array(files[i % files.length]);
        const n = 1 + Math.floor(random() * 4);
        let bytes = file;
        for (let k = 0; k < n; k++)
            bytes[Math.floor(random() * bytes.length)] = Math.floor(random() * 256);
        if (random() < 0.2)
            bytes = bytes.slice(0, Math.floor(random() * bytes.length));

        try {
            const doc = read(bytes);
            checkReferences(doc);
            for (const symbol of doc.symbols) {
                const runner = createRunner(doc, symbol, 0);
                runner.setInput(symbol.inputs[0]?.name, 1, 0);
                runner.tick(500);
                pose(doc, {symbol}, runner, 500);
            }
        } catch (error) {
            if (!(error instanceof GrphError))
                throw error;
        }
    }
});

test('a transition is taken on each value given, a second press of one button too; a once state goes on', () => {
    const doc = switchDoc();
    const runner = createRunner(doc, doc.symbols[0], 0);

    assert.deepEqual(runner.setInput('state/buttonevent', 1002, 0).map((e) => e.name), ['button']);
    assert.deepEqual(runner.setInput('state/buttonevent', 1002, 100).map((e) => e.value), [1002]);
    assert.deepEqual(runner.setInput('state/buttonevent', 2002, 150), [], 'button 2 is not within 1000 and 1999');
    assert.ok(runner.isMoving());
    assert.equal(runner.values(250).get('7:19'), 700, 'half way from 400 to 1000 after 150 of 300 ms');

    runner.tick(450);
    assert.ok(!runner.isMoving(), 'its timeline ended, the flash goes back to rest');
    assert.equal(runner.values(450).get('7:19'), undefined);
    assert.deepEqual(runner.setInput('pressed', 1, 500).map((e) => e.name), ['toggle']);
    assert.deepEqual(runner.setInput('nothing', 1, 500), []);
});

test('a scrub follows its input, a loop turns at the input\'s rate, a drive sets its property', () => {
    const files = Object.fromEntries(libraryFiles().map((f) => [f.slice(GRAPHICS.length, -5), read(new Uint8Array(readFileSync(f)))]));
    const light = files['light/light'];
    const root = light.symbols[0].root;
    const lamp = light.groups.find((g) => g.parent === root).id;
    const edge = light.points.find((p) => p.x === 80 && p.y === 0).id;
    const shown = createRunner(light, light.symbols[0], 0);

    shown.setInput('state/bri', 254, 0);
    assert.equal(shown.values(0).get(`${edge}:1`), 195, 'full brightness: the disc at its widest');
    shown.setInput('state/bri', 1, 0);
    assert.equal(shown.values(0).get(`${edge}:1`), 80);
    shown.setInput('state/on', true, 0);
    assert.equal(shown.values(0).get(`${lamp}:17`), 1000, 'the first value is shown at once');
    assert.ok(!shown.isMoving());
    shown.setInput('state/colormode', {ct: 370}, 0);
    assert.ok([...shown.values(0).values()].some((v) => v && v.ct === 370), 'the colour drives the disc\'s fill');

    const switched = createRunner(light, light.symbols[0], 0);
    switched.setInput('state/on', false, 0);
    switched.setInput('state/on', true, 0);
    assert.ok(switched.isMoving(), 'a value after the first is eased to');
    assert.equal(switched.values(40).get(`${lamp}:17`), 200, 'from the small ring');
    assert.equal(switched.values(420).get(`${lamp}:17`), 1000);

    const plug = files['plug/eu-meter'];
    const meter = createRunner(plug, plug.symbols[0], 0);
    const dashes = plug.paths.find((p) => plug.styles.find((s) => s.id === p.style).line === 1).id;
    meter.tick(1000);
    assert.equal(meter.values(1000).get(`${dashes}:32`), 0, 'no power, the current stands');
    assert.ok(!meter.isMoving());
    meter.setInput('state/power', 1150, 1000);
    meter.tick(1100);
    assert.equal(meter.values(1100).get(`${dashes}:32`), 34,
                 'half of 2300 W at seven times the pace: in 100 ms the dashes move 0.35 of their period, 0.097 of the cable');
    assert.ok(meter.isMoving());
});

test('the remade devices: the plug lights eased, the valve lifts, the air quality follows the reading it has', () => {
    const files = Object.fromEntries(libraryFiles().map((f) => [f.slice(GRAPHICS.length, -5), read(new Uint8Array(readFileSync(f)))]));
    const tracksOf = (doc) => doc.timelines.flatMap((t) => t.tracks);

    const plug = files['plug/eu-meter'];
    const lit = tracksOf(plug).find((t) => t.property === 19).object;
    const meter = createRunner(plug, plug.symbols[0], 0, 450);
    meter.setInput('state/on', true, 0);
    const lighting = meter.values(225).get(`${lit}:19`);
    assert.ok(lighting > 0 && lighting < 1000, 'on: the ring lights eased, a scrub of state/on');
    assert.equal(meter.values(500).get(`${lit}:19`), 1000);
    meter.setInput('state/on', false, 500);
    const fading = meter.values(725).get(`${lit}:19`);
    assert.ok(fading > 0 && fading < 1000, 'off: it fades');
    assert.equal(meter.values(1000).get(`${lit}:19`), 0);

    const trv = files['thermostat/radiator-valve'];
    const lift = tracksOf(trv).find((t) => t.property === 2 && t.keys.at(-1).value === -40).object;
    const valve = createRunner(trv, trv.symbols[0], 0);
    valve.setInput('state/valve', 50, 0);
    assert.equal(valve.values(0).get(`${lift}:2`), -20, 'half open: the plug lifted 2 mm off its seat');

    const air = files['sensor/air-quality'];
    const roll = tracksOf(air).find((t) => t.property === 2 && t.keys.at(-1).value === -260).object;
    const voc = createRunner(air, air.symbols[0], 0);
    voc.setInput('state/airqualityppb', 660, 0);
    assert.equal(voc.values(0).get(`${roll}:2`), -130, '660 ppb is still moderate, as deCONZ v2 says');
    voc.setInput('state/airqualityppb', 661, 0);
    assert.equal(voc.values(0).get(`${roll}:2`), -195, 'past it, poor');
    const pm = createRunner(air, air.symbols[0], 0);
    pm.setInput('state/pm2_5', 38, 0);
    assert.equal(pm.values(0).get(`${roll}:2`), -195, 'PM2.5 alone: its own levels, 38 µg/m³ poor');
    pm.setInput('state/airqualityppb', 150, 0);
    assert.equal(pm.values(0).get(`${roll}:2`), -65, 'a tVOC above 0 leads: 150 ppb good');
});

test('a key eases as it says; a colour never', () => {
    const track = {keys: [{time: 0, value: 0, easing: 2, e1: 420, e2: 0, e3: 580, e4: 1000},
                          {time: 100, value: 1000, easing: 0, e1: 0, e2: 0, e3: 0, e4: 0},
                          {time: 200, value: 0, easing: 1}]};
    assert.equal(trackValue(track, -5), 0);
    assert.equal(trackValue(track, 50), 500, 'a symmetric curve is half way at half time');
    assert.ok(trackValue(track, 20) < 200, 'and slow at its start');
    assert.equal(trackValue(track, 150), 1000, 'a step holds');
    assert.equal(trackValue(track, 250), 0);
    assert.equal(trackValue({keys: [{time: 0, value: 3, easing: 1}, {time: 10, value: 5}]}, 5, true), 3);
});

test('a label, a light\'s colour, a ramp, the view', () => {
    assert.equal(labelText({text: '{} °C', input: 1, divisor: 100, decimals: 1}, 2154), '21.5 °C');
    assert.equal(labelText({text: '{} W', input: 1, divisor: 1, decimals: 0}, null), '{} W');
    assert.equal(labelText({text: 'plain', input: 0}, 5), 'plain');

    assert.deepEqual(lightColour({xy: [0.3127, 0.329]}), [255, 255, 255], 'D65 is white');
    const warm = lightColour({ct: 454});
    assert.ok(warm[0] === 255 && warm[2] < warm[1], '2200 K is warm');
    assert.deepEqual(lightColour({hs: [0, 254]}), [255, 0, 0]);
    assert.equal(lightColour({xy: [0.3, 0]}), null);

    assert.equal(rampColour(['#000000', '#ffffff'], 0), '#000000');
    assert.equal(rampColour(['#000000', '#ffffff'], 1), '#ffffff');
    assert.equal(colourOf({index: 5}, THEME_LIGHT), THEME_LIGHT.colours[5]);
    assert.equal(colourOf({index: 77}, THEME_LIGHT), THEME_LIGHT.colours[0]);
    assert.equal(colourOf({rgb: [255, 0, 16]}, THEME_LIGHT), '#ff0010');

    const doc = switchDoc();
    const runner = createRunner(doc, doc.symbols[0], 0);
    runner.setInput('state/buttonevent', 1002, 0);
    const ops = pose(doc, {symbol: doc.symbols[0]}, runner, 0);
    assert.deepEqual(ops.map((o) => o.kind), ['path', 'text']);
    assert.equal(ops[1].text, 'B1');
    const box = boundsOf(ops);
    assert.deepEqual(box.map((v) => Math.round(v * 2) / 2), [-24, -4.5, 104.5, 104.5],
                     'the square and half its stroke; the label\'s two letters guessed at 0.6 of its size each');
    const view = fit(box, 257, 257, 0);
    assert.equal(view[0], 2);
});

test('a group\'s clip, an instance\'s frame and a file it names', () => {
    const doc = switchDoc();
    doc.groups.push({id: 20, parent: 0, origin: 0, clip: 6, rotation: 90000, scaleX: 1000, scaleY: 1000, opacity: 500,
                     order: 0, flags: 0});
    doc.paths.push({...doc.paths[0], id: 21, group: 20});
    doc.instances.push({id: 22, group: 0, symbol: 9, file: '', symbolName: '', position: 2, rotation: 0,
                        scaleX: 2000, scaleY: 2000, flags: 1, order: 1});
    doc.instances.push({id: 23, group: 0, symbol: 0, file: 'other/thing', symbolName: 'switch', position: 3,
                        rotation: 0, scaleX: 1000, scaleY: 1000, flags: 0, order: 2});
    const ops = pose(doc, {drawing: true}, null, 0, {resolve: (name) => (name === 'other/thing' ? switchDoc() : null)});

    const clipped = ops.find((o) => o.id === 21);
    assert.equal(clipped.clips.length, 1);
    assert.deepEqual(clipped.clips[0].matrix, [1, 0, 0, 1, 0, 0], 'the clip in the frame the group is placed in');
    assert.deepEqual(clipped.groups, [20]);
    assert.equal(clipped.opacity, 0.5);
    assert.ok(Math.abs(clipped.matrix[1] - 1) < 1e-9, 'turned a quarter clockwise');
    const placed = ops.filter((o) => o.instance[0] === 22 && o.kind === 'path')[0];
    assert.deepEqual(placed.matrix.map((v) => Math.round(v)), [-2, 0, 0, 2, 100, 0], 'mirrored, doubled, at its point');
    assert.deepEqual(placed.groups, [7]);
    assert.ok(ops.some((o) => o.instance[0] === 23), 'a symbol of another file by its name');
    assert.ok(!ops.some((o) => o.id === 6 && o.instance.length === 0), 'a symbol\'s group is drawn only where placed');
});

test('an instance placed where its caller says, at its scale, the others as their file says', () => {
    const doc = switchDoc();
    doc.instances.push({id: 22, group: 0, symbol: 9, file: '', symbolName: '', position: 2, rotation: 0,
                        scaleX: 2000, scaleY: 2000, flags: 1, order: 1});
    doc.instances.push({id: 24, group: 0, symbol: 9, file: '', symbolName: '', position: 2, rotation: 0,
                        scaleX: 2000, scaleY: 2000, flags: 0, order: 2});
    const asked = [];
    const place = (chain, item) => {
        asked.push(chain.join('/'));
        return item.id === 22 ? {at: [7, 9], scale: 0.5} : null;
    };
    const ops = pose(doc, {drawing: true}, null, 0, {place});
    const moved = ops.find((o) => o.instance[0] === 22 && o.kind === 'path');
    const kept = ops.find((o) => o.instance[0] === 24 && o.kind === 'path');
    assert.deepEqual(moved.matrix, [-0.5, 0, 0, 0.5, 7, 9], 'at its caller\'s point and scale, still mirrored');
    assert.deepEqual(kept.matrix.map((v) => Math.round(v)), [2, 0, 0, 2, 100, 0], 'the other at its file\'s');
    assert.deepEqual(asked, ['22', '24']);
});

test('one floor placed twice: its instances told apart by the ids down to them', () => {
    const floor = switchDoc();
    floor.instances.push({id: 30, group: 0, symbol: 9, file: '', symbolName: '', position: 2, rotation: 0,
                          scaleX: 1000, scaleY: 1000, flags: 0, order: 0});
    const house = switchDoc();
    house.instances = [1, 2].map((n) => ({id: 40 + n, group: 0, symbol: 0, file: 'plan/floor', symbolName: '',
                                          position: n, rotation: 0, scaleX: 1000, scaleY: 1000, flags: 0, order: n}));
    const chains = [];
    const ops = pose(house, {drawing: true}, null, 0, {resolve: () => floor, runnerFor: (chain, inst, d, sym) => {
        chains.push(chain.join('/'));
        return createRunner(d, sym, 0);
    }});
    assert.deepEqual(chains, ['41/30', '42/30']);
    assert.deepEqual([...new Set(ops.map((o) => o.instance.join('/')))], ['41/30', '42/30']);

    const at = symbolAt(house, [42, 30], () => floor);
    assert.equal(at.doc, floor, 'through the floor placed whole, to the instance of its own symbol');
    assert.equal(at.symbol.name, 'switch');
    assert.equal(symbolAt(house, [42], () => floor), null, 'a file placed whole draws no symbol');
    assert.equal(symbolAt(house, [42, 31], () => floor), null);
    assert.equal(symbolAt(house, [41, 30], () => null), null, 'a file not resolved');
});

test('a group inside itself and a symbol placed inside itself: refused by the check, drawn once', () => {
    const doc = switchDoc();
    doc.groups[0].parent = 7;
    assert.ok(checkReferences(doc).some((p) => p.includes('its parents go round')));
    assert.ok(pose(doc, {symbol: doc.symbols[0]}, null, 0).length > 0);

    const self = switchDoc();
    for (let n = 0; n < 6; n++)
        self.instances.push({id: 50 + n, group: 7, symbol: 9, file: '', symbolName: '', position: 2, rotation: 0,
                             scaleX: 1000, scaleY: 1000, flags: 0, order: n});
    assert.ok(checkReferences(self).some((p) => p.includes('it places itself')));
    assert.equal(pose(self, {symbol: self.symbols[0]}, null, 0).length, 2, 'the switch once, none of its copies');

    const loop = switchDoc();
    loop.instances.push({id: 60, group: 0, symbol: 0, file: 'a/b', symbolName: '', position: 1, rotation: 0,
                         scaleX: 1000, scaleY: 1000, flags: 0, order: 0});
    assert.equal(pose(loop, {drawing: true}, null, 0, {resolve: () => loop}).length, 0,
                 'a file that places itself whole is not entered again');
});

test('a closed path of two outlines closes each: its length is both rings\'', () => {
    const doc = switchDoc();
    doc.points.push({id: 70, x: 0, y: 100, z: 0}, {id: 71, x: 20, y: 20, z: 0}, {id: 72, x: 80, y: 20, z: 0});
    const path = {id: 73, group: 0, style: 4, start: 1, flags: 1, order: 0,
                  segments: [{kind: 1, flags: 0, p1: 2, p2: 0, p3: 0}, {kind: 1, flags: 0, p1: 3, p2: 0, p3: 0},
                             {kind: 4, flags: 0, p1: 71, p2: 0, p3: 0}, {kind: 1, flags: 0, p1: 72, p2: 0, p3: 0}]};
    const length = lengthOf(segmentsOf(doc, path, new Map()), true);
    assert.equal(Math.round(length), Math.round(100 + 100 + Math.hypot(100, 100) + 60 + 60));
});

test('the writer refuses what its field cannot hold; a chunk twice, a run shared, an empty text', () => {
    const big = switchDoc();
    big.paths[0].order = 40000;
    assert.throws(() => write(big), (e) => e instanceof GrphError && /PATH order: 40000 is no i16/.test(e.message));
    const negative = switchDoc();
    negative.points[0].id = -1;
    assert.throws(() => write(negative), GrphError);
    const half = switchDoc();
    half.points[0].x = 1.5;
    assert.throws(() => write(half), GrphError);

    const file = write(switchDoc());
    const head = checkStructure(file)[0];
    const twice = new Uint8Array(file.length + 12);
    twice.set(file);
    twice.set(file.slice(head.at - 8, head.at + head.size), file.length);
    new DataView(twice.buffer).setUint32(4, twice.length - 8, true);
    assert.throws(() => checkStructure(twice), /HEAD twice/);

    /* the second timeline's tracks pointed at the first's run */
    const shared = switchDoc();
    shared.timelines.push({...shared.timelines[0], id: 80});
    const sharing = write(shared);
    const time = checkStructure(sharing).find((c) => c.tag === 'TIME');
    new DataView(sharing.buffer).setUint32(time.at + 8 + 20 + 12, 0, true);
    const back = read(sharing);
    assert.equal(back.timelines[0].tracks[0].keys.length, 2);
    assert.equal(back.timelines[1].tracks[0].keys.length, 2, 'both read the run they share');

    const blank = switchDoc();
    blank.texts[0].text = '';
    assert.equal(read(write(blank)).texts[0].text, '');
});

test('a once state with a next and no timeline wants a frame until it goes on', () => {
    const doc = switchDoc();
    doc.machines[0].states[1].timeline = 0;
    const runner = createRunner(doc, doc.symbols[0], 0);
    runner.setInput('state/buttonevent', 1002, 0);
    assert.ok(runner.isMoving());
    runner.tick(16);
    assert.ok(!runner.isMoving());
});

test('every chunk\'s record has a size that is its fields\'', () => {
    for (const tag of Object.keys(CHUNKS))
        assert.ok(recordSize(tag) % 2 === 0, `${tag} keeps its fields aligned`);
});

test('an eased input moves a scrub smoothly, its transition tested at once on the value given', () => {
    const doc = {
        version: 0, points: [], styles: [], textStyles: [], paths: [], groups: [{id: 1, parent: 0, origin: 0, clip: 0,
            rotation: 0, scaleX: 1000, scaleY: 1000, opacity: 1000, order: 0, flags: 1}], texts: [],
        symbols: [{id: 2, name: 'door', root: 1, inputs: [{id: 3, name: 'state/open', kind: 1, min: 0, max: 1, initial: 0}]}],
        instances: [], tags: [], hits: [], events: [{id: 9, name: 'opened', value: 0}],
        timelines: [{id: 4, symbol: 2, length: 1000, tracks: [{object: 1, property: 16, keys: [
            {time: 0, value: 0, easing: 1}, {time: 1000, value: -90000, easing: 1}]}]}],
        machines: [{id: 5, symbol: 2, initial: 6, states: [{id: 6, timeline: 4, mode: 2, input: 3, speed: 0, next: 0, event: 0}],
                    transitions: [{from: 0, to: 6, input: 3, test: 1, a: 1, b: 0, crossfade: 0, event: 9}]}],
        drives: [{input: 3, object: 1, property: 64}],
    };
    const runner = createRunner(doc, doc.symbols[0], 0, 400);

    assert.deepEqual(runner.setInput('state/open', true, 0).map((e) => e.name), ['opened'], 'tested as given');
    assert.equal(runner.values(0).get('1:64'), 1, 'a drive sets the value as given');
    const half = runner.values(200).get('1:16');
    assert.ok(half < -45000 && half > -90000, 'half the time, more than half the way: eased out');
    assert.ok(runner.isMoving());
    assert.equal(runner.values(400).get('1:16'), -90000);
    runner.tick(400);
    assert.ok(!runner.isMoving(), 'eased, nothing moves');
});

test('an input a drive alone reads is not eased, one a scrub reads is; a loop asks fewer frames', () => {
    const files = Object.fromEntries(libraryFiles().map((f) => [f.slice(GRAPHICS.length, -5), read(new Uint8Array(readFileSync(f)))]));
    const light = files['mark/light'];
    const runner = createRunner(light, light.symbols[0], 0, 450);
    runner.setInput('state/colormode', {ct: 300}, 0);
    runner.tick(16);
    assert.equal(runner.motion(), 'none', 'state/colormode drives the disc\'s colour: nothing eases');
    runner.setInput('state/on', true, 16);
    runner.tick(32);
    assert.equal(runner.motion(), 'none', 'the first state/on is shown at once');
    runner.setInput('state/on', false, 32);
    runner.tick(48);
    assert.equal(runner.motion(), 'busy', 'a light switched after it is seen to go off');
    runner.tick(500);
    assert.equal(runner.motion(), 'none', 'played, it stops by time alone');
    runner.setInput('state/bri', 100, 600);
    runner.tick(616);
    assert.equal(runner.motion(), 'busy', 'state/bri scrubs the disc\'s size: eased');
    runner.tick(1100);
    runner.setInput('state/bri', 100, 1200);
    assert.equal(runner.motion(), 'none', 'the same value again eases nothing');

    const plug = files['plug/eu-meter'];
    const meter = createRunner(plug, plug.symbols[0], 0, 0);
    meter.setInput('state/power', 100, 0);
    meter.tick(16);
    assert.equal(meter.motion(), 'loop');
});

test('settled, a once state is at its end and gone on', () => {
    const files = Object.fromEntries(libraryFiles().map((f) => [f.slice(GRAPHICS.length, -5), read(new Uint8Array(readFileSync(f)))]));
    const motion = files['sensor/motion'];
    const runner = createRunner(motion, motion.symbols[0], 0, 0);
    runner.setInput('state/presence', true, 0);
    assert.equal(runner.motion(), 'busy', 'the pulse plays');
    runner.settle(0);
    runner.tick(0);
    assert.equal(runner.motion(), 'loop', 'settled: in the present state, its loop the only motion');
});

test('an arc\'s box under a turned frame holds the arc', () => {
    const r = 100;
    const arc = {type: 'A', cx: 0, cy: 0, r, a0: 0, a1: Math.PI / 2, cw: true, x: 0, y: r};
    const turn = [Math.cos(Math.PI / 4), Math.sin(Math.PI / 4), -Math.sin(Math.PI / 4), Math.cos(Math.PI / 4), 0, 0];
    const box = boundsOf([{kind: 'path', matrix: turn, clips: [], segments: [{type: 'M', x: r, y: 0}, arc],
                           style: {width: 0}}]);
    assert.ok(box[3] >= r - 1e-6, 'its middle, turned to straight down, is inside');
});

test('a line of no width is the theme\'s hairline wide, a pixel when it names none', () => {
    const doc = switchDoc();
    const ops = pose(doc, {symbol: doc.symbols[0]}, null, 0).filter((o) => o.kind === 'path');
    const op = {...ops[0], style: {...ops[0].style, width: 0, line: 'solid', stroke: {index: 1}, fillKind: 'none'}};
    const widths = [];
    const ctx = new Proxy({}, {
        get: (target, name) => (name in target ? target[name] : () => {}),
        set: (target, name, value) => {
            if (name === 'lineWidth')
                widths.push(value);
            target[name] = value;
            return true;
        },
    });
    const had = globalThis.Path2D;
    globalThis.Path2D = function Path2D() {
        return new Proxy({}, {get: () => () => {}});
    };
    try {
        paint(ctx, [op], [2, 0, 0, 2, 0, 0], {...THEME_LIGHT, hairline: 3});
        paint(ctx, [op], [2, 0, 0, 2, 0, 0], THEME_LIGHT);
    } finally {
        globalThis.Path2D = had;
    }
    assert.deepEqual(widths.map((w) => w * 2 * Math.hypot(op.matrix[0], op.matrix[1])), [3, 1]);
});

test('the thermometer\'s column inside its glass, filled to its top at the warmest it shows', () => {
    const files = Object.fromEntries(libraryFiles().map((f) => [f.slice(GRAPHICS.length, -5), read(new Uint8Array(readFileSync(f)))]));
    const climate = files['mark/climate'];
    const runner = createRunner(climate, climate.symbols[0], 0, 0);
    runner.setInput('state/temperature', 3000, 0);
    const ops = pose(climate, {symbol: climate.symbols[0]}, runner, 0);
    const paths = ops.filter((o) => o.kind === 'path');
    const column = boundsOf(paths.filter((o) => o.style.fillKind === 'ramp' && o.groups.length > 1));
    const glass = boundsOf(paths.filter((o) => o.style.fillKind === 'none' && o.closed));
    assert.ok(column[1] >= glass[1] && column[3] <= glass[3] && column[0] >= glass[0] && column[2] <= glass[2],
              'inside: ' + column + ' in ' + glass);
    assert.ok(column[1] - glass[1] < 30, 'at its top: a tube\'s width from the glass\'s top at most');
});

test('a figure says its last four events, the latest last', () => {
    let said = [];
    for (const [name, value] of [['enter', 1], ['press', 1], ['release', 1], ['click', 1], ['leave', 1]])
        said = lastEvents(said, {name, value});
    assert.deepEqual(said, ['press 1', 'release 1', 'click 1', 'leave 1']);
});

test('a figure\'s value button gives its number to the control\'s input, a preset each input it holds', () => {
    const control = {input: 'state/lightlevel', label: 'Light'};
    assert.deepEqual(preset(control, 3002), {text: '3002', inputs: {'state/lightlevel': 3002}});
    assert.deepEqual(preset(control, {label: '160 lx', inputs: {'state/lightlevel': 22042, 'state/lux': 160}}),
                     {text: '160 lx', inputs: {'state/lightlevel': 22042, 'state/lux': 160}});
});

test('a device that does not answer is drawn in the faint ink, its face still the page', () => {
    const muted = mutedTheme({...THEME_DARK, faint: '#8e9096', hairline: 2});
    assert.deepEqual(muted.colours, ['#8e9096', '#8e9096', '#8e9096', '#3a3c42', '#161719', '#8e9096', '#8e9096', '#8e9096',
                                     '#8e9096', '#26272b']);
    assert.equal(colourOf({ramp: 1, place: 0.9}, muted), '#8e9096', 'a ramp its faint ink alone');
    assert.equal(muted.ramps[0], null);
    assert.equal(muted.hairline, 2, 'the rest of the theme kept');
    assert.equal(mutedTheme(THEME_LIGHT).colours[0], THEME_LIGHT.colours[2], 'with no faint ink named, the muted');
});

test('ops cut into runs of one answer, in their order, so a mark muted is painted where it was', () => {
    const odd = (n) => n % 2 === 1;
    assert.deepEqual(runsBy([2, 4, 1, 3, 6, 5], odd), [{is: false, items: [2, 4]}, {is: true, items: [1, 3]},
                                                       {is: false, items: [6]}, {is: true, items: [5]}]);
    assert.deepEqual(runsBy([1], odd), [{is: true, items: [1]}], 'the first run of either answer');
    assert.deepEqual(runsBy([], odd), []);
});
