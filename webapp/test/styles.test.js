/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A drawing style's files, graphics/styles/<style>/<kind>/<name>.grph: each stands in for the
   library's file of its name, so it keeps what a binding and a motion hold on to, its
   symbols and their inputs, its machines' states, transitions and events, its timelines'
   lengths, a hit on a gesture, and in a plan every door, window and mark by its id. */

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {existsSync, readdirSync, readFileSync} from 'node:fs';
import {join} from 'node:path';
import {checkReferences, read} from '../js/grph.js';

const GRAPHICS = new URL('../../graphics/', import.meta.url).pathname;
const STYLES = join(GRAPHICS, 'styles');

const dirs = (dir) => (existsSync(dir) ? readdirSync(dir, {withFileTypes: true}).filter((e) => e.isDirectory())
    .map((e) => e.name) : []);
const docAt = (path) => read(new Uint8Array(readFileSync(path)));

/* Each style's files: [style, 'kind/name']. */
function styleFiles() {
    return dirs(STYLES).flatMap((style) => dirs(join(STYLES, style)).flatMap((kind) =>
        readdirSync(join(STYLES, style, kind)).filter((n) => n.endsWith('.grph'))
            .map((n) => [style, kind + '/' + n.slice(0, -5)])));
}

/* What of a file a binding or a motion holds on to, ids aside but an instance's. */
function behaviour(doc) {
    const byId = new Map([...doc.symbols.flatMap((s) => s.inputs), ...doc.events].map((x) => [x.id, x.name]));
    const states = new Map(doc.machines.flatMap((m) => m.states.map((st, i) => [st.id, i])));
    const timelines = new Map(doc.timelines.map((t) => [t.id, t.length]));

    return doc.symbols.map((symbol) => ({
        name: symbol.name,
        inputs: symbol.inputs.map(({name, kind, min, max, initial}) => ({name, kind, min, max, initial})),
        machines: doc.machines.filter((m) => m.symbol === symbol.id).map((m) => ({
            initial: states.get(m.initial),
            states: m.states.map((st) => ({mode: st.mode, input: byId.get(st.input) || '', length: timelines.get(st.timeline),
                                           next: states.has(st.next) ? states.get(st.next) : -1,
                                           event: byId.get(st.event) || ''})),
            transitions: m.transitions.map((t) => ({from: states.has(t.from) ? states.get(t.from) : -1, to: states.get(t.to),
                                                    input: byId.get(t.input), test: t.test, a: t.a, b: t.b,
                                                    event: byId.get(t.event) || ''})),
        })),
        hits: doc.hits.filter((h) => symbol.inputs.some((i) => i.id === h.input))
            .map((h) => ({gesture: h.gesture, input: byId.get(h.input)})),
        drives: doc.drives.filter((d) => symbol.inputs.some((i) => i.id === d.input)).map((d) => byId.get(d.input)),
    }));
}

/* A plan's doors, windows and marks: what a resource link binds, by its id. */
function bound(doc) {
    return doc.instances.filter((i) => /^(mark|opening)\//.test(i.file || ''))
        .map((i) => `${i.id} ${i.file} ${i.symbolName}`).sort();
}

test('graphics/styles holds styles, each of kinds, never a kind of its own', () => {
    for (const style of dirs(STYLES)) {
        assert.match(style, /^[a-z0-9-]{1,32}$/);
        assert.deepEqual(readdirSync(join(STYLES, style)).filter((n) => n.endsWith('.grph')), [], `${style} holds kinds only`);
    }
});

test('each style\'s file stands in for the library\'s of its name, keeping its bindings and motion', () => {
    for (const [style, name] of styleFiles()) {
        const own = docAt(join(STYLES, style, name + '.grph'));
        const library = join(GRAPHICS, name + '.grph');

        assert.ok(existsSync(library), `${style}/${name} has the library's file to stand in for`);
        const theirs = docAt(library);
        assert.deepEqual(checkReferences(own), [], `${style}/${name}`);
        assert.deepEqual(behaviour(own), behaviour(theirs), `${style}/${name} keeps its symbols, inputs and machines`);
        assert.deepEqual(bound(own), bound(theirs), `${style}/${name} keeps its doors, windows and marks by their ids`);

        for (const inst of own.instances.filter((i) => i.file)) {
            assert.ok(existsSync(join(STYLES, style, inst.file + '.grph')) || existsSync(join(GRAPHICS, inst.file + '.grph')),
                      `${style}/${name} names ${inst.file}, in the style or the library`);
        }
    }
});
