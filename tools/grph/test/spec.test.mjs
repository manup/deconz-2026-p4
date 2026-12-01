// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {existsSync, readdirSync, readFileSync} from 'node:fs';
import {join} from 'node:path';
import {checkReferences, checkStructure, read, write} from '../../../webapp/js/grph.js';
import {COLOURS} from '../../../webapp/js/grph-figures.js';
import {symbolAt} from '../../../webapp/js/grph-pose.js';
import {compile} from '../text.mjs';
import {PAGE, figures, fileOf, smallDoc, written} from '../spec.mjs';

const OWN = new URL('../../../docs/formats/graphics/', import.meta.url).pathname;
const page = readFileSync(PAGE, 'utf8');

test('the page\'s tables and its octets are what grph.js says: node tools/grph/spec.mjs tables', () => {
    assert.equal(written(page), page);
});

test('the page\'s small file is a file, and the smallest is a header and HEAD alone', () => {
    const bytes = write(smallDoc());
    assert.deepEqual(checkReferences(read(bytes)), []);
    assert.equal(checkStructure(new Uint8Array([...Buffer.from('RIFF'), 16, 0, 0, 0, ...Buffer.from('GRPHHEAD'),
                                                4, 0, 0, 0, 0, 0, 0, 0])).length, 1);
});

test('each of the page\'s own texts compiles to its file, octet for octet, and its references resolve', () => {
    const own = readdirSync(join(OWN, 'example')).filter((n) => n.endsWith('.json'));
    assert.ok(own.length >= 3);

    for (const f of own) {
        const path = join(OWN, 'example', f.slice(0, -5));
        const bytes = write(compile(readFileSync(path + '.json', 'utf8')));
        assert.deepEqual(bytes, new Uint8Array(readFileSync(path + '.grph')), `${path}.grph is its text's`);
        assert.deepEqual(checkReferences(read(bytes)), [], path);
    }
});

const readAt = (name) => read(new Uint8Array(readFileSync(fileOf(name))));

/* Every file a figure plays and every file those name. */
function played(name, out = new Set()) {
    if (out.has(name))
        return out;
    out.add(name);
    for (const inst of readAt(name).instances) {
        if (inst.file)
            played(inst.file, out);
    }
    return out;
}

test('each figure has its still, each file it plays is linked by the page, and each control and preset an input', () => {
    const linked = new Set([...page.matchAll(/<link rel="preload"[^>]*href="([^"]+)\.grph"/g)]
        .map((m) => m[1].split('/').slice(-2).join('/')));

    for (const [name, figure] of Object.entries(figures(page))) {
        assert.ok(existsSync(join(OWN, name + '.png')), `${name}.png`);
        assert.ok(page.includes(`](graphics/${name}.png)`), `${name}: the page shows its still`);

        for (const file of played(figure.file))
            assert.ok(linked.has(file), `${name}: ${file} is linked`);

        const doc = readAt(figure.file);
        const own = figure.symbol ? doc.symbols.find((s) => s.name === figure.symbol) : doc.symbols[0];
        for (const c of figure.controls || []) {
            const symbol = c.instance ? symbolAt(doc, c.instance.split('/').map(Number), readAt)?.symbol : own;
            assert.ok(symbol, `${name}: a symbol at ${c.instance || 'the figure'}`);
            assert.ok(symbol.inputs.some((i) => i.name === c.input), `${name}: ${c.input}`);
            for (const v of (c.values || []).filter((x) => typeof x === 'object'))
                for (const input of Object.keys(v.inputs))
                    assert.ok(symbol.inputs.some((i) => i.name === input), `${name}: ${v.label}'s ${input}`);
        }
    }
});

test('each colour a figure gives is one its control offers, and the choices hold each colour mode', () => {
    const offered = new Set(COLOURS.map(([, v]) => JSON.stringify(v)));
    const given = (inputs) => Object.values(inputs || {}).filter((v) => v && typeof v === 'object');

    for (const [name, figure] of Object.entries(figures(page))) {
        for (const colour of [given(figure.inputs), ...Object.values(figure.instances || {}).map(given)].flat())
            assert.ok(offered.has(JSON.stringify(colour)), `${name}: ${JSON.stringify(colour)} is a choice`);
    }

    for (const mode of ['ct', 'xy', 'hs'])
        assert.ok(COLOURS.some(([, v]) => mode in v), mode);
});
