// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {readdirSync, readFileSync} from 'node:fs';
import {join} from 'node:path';
import {GrphError, checkReferences, read, write} from '../../../webapp/js/grph.js';
import {compile, decompile} from '../text.mjs';
import {isName, nested, parseValue} from '../grph.mjs';

const GRAPHICS = new URL('../../../graphics/', import.meta.url).pathname;

function library() {
    const out = [];
    for (const kind of readdirSync(GRAPHICS)) {
        for (const f of readdirSync(join(GRAPHICS, kind)).filter((n) => n.endsWith('.json')))
            out.push(join(GRAPHICS, kind, f.slice(0, -5)));
    }
    return out;
}

test('each of the library\'s texts compiles to its file, octet for octet, and its references resolve', () => {
    const files = library();
    assert.ok(files.length >= 9);

    for (const f of files) {
        const bytes = write(compile(readFileSync(f + '.json', 'utf8')));
        assert.deepEqual(bytes, new Uint8Array(readFileSync(f + '.grph')), `${f}.grph is its text's`);
        assert.deepEqual(checkReferences(read(bytes)), [], f);
    }
});

test('a file decompiled and compiled again is the same file', () => {
    for (const f of library()) {
        const bytes = new Uint8Array(readFileSync(f + '.grph'));
        const text = JSON.stringify(decompile(read(bytes)));
        assert.deepEqual(write(compile(text)), bytes, f);
    }
});

const minimal = (extra) => ({
    grph: 0,
    points: {o: [0, 0], a: [10, 0]},
    styles: {line: {width: 1, stroke: 1}},
    groups: {g: {symbol: true}},
    paths: {p: {group: 'g', style: 'line', start: 'o', segments: [['line', 'a']]}},
    symbols: {s: {root: 'g', inputs: {'state/on': {kind: 'bool'}}}},
    ...extra,
});

test('a name is one kind\'s; ids are given where none is, the lowest free in the sections\' order', () => {
    const doc = compile(minimal({points: {o: [0, 0], a: {id: 1, at: [10, 0]}}, styles: {o: {width: 1, stroke: 1}},
                                 paths: {o: {group: 'g', style: 'o', start: 'o', segments: [['line', 'a']]}}}));
    assert.equal(doc.points[1].id, 1, 'an id given is kept');
    assert.equal(doc.points[0].id, 2, 'the lowest free after it');
    assert.equal(doc.paths[0].style, doc.styles[0].id, 'a point, a style and a path all named o');
    assert.equal(doc.symbols[0].inputs[0].name, 'state/on');

    const inline = compile(minimal({paths: {p: {group: 'g', style: 'line', start: [5, 5], segments: [['line', [6, 6]]]}}}));
    assert.equal(inline.points.length, 4, 'a point written in place is one more point');
    assert.deepEqual(inline.points.slice(2).map((p) => [p.x, p.y]), [[50, 50], [60, 60]], 'in tenths of a millimetre');
});

test('what the compiler refuses, saying where', () => {
    const refused = (src, match) => assert.throws(() => compile(src), (e) => e instanceof GrphError && match.test(e.message));

    refused({...minimal(), grph: 1}, /"grph" is not 0/);
    refused(minimal({paths: {p: {group: 'g', style: 'nothing', start: 'o', segments: []}}}), /path p: "nothing" is no style/);
    refused(minimal({points: {o: [0, 0], a: {id: 7, at: [1, 1]}, b: {id: 7, at: [2, 2]}}}), /id 7 given twice/);
    refused(minimal({styles: {line: {width: 1, line: 'wavy'}}}), /style line: "wavy" is no line/);
    refused(minimal({paths: {p: {group: 'g', style: 'line', start: 'o', segments: [['spiral', 'a']]}}}),
            /a segment "spiral"/);
    refused(minimal({groups: {g: {symbol: true}, p: {parent: 'g'}},
                     symbols: {s: {root: 'g', inputs: {pressed: {kind: 'trigger'}}, hits: [['p', 'click', 'pressed']]}}}),
            /"p" is a path and a group; rename one/);
    refused(minimal({symbols: {s: {root: 'g', drives: [['state/bri', 'p', 'visible']]}}}),
            /"state\/bri" is no input of its symbol/);
    refused(minimal({symbols: {s: {root: 'g', machines: {m: {states: {a: {}}}}}}}), /no initial state/);
    refused(minimal({symbols: {s: {root: 'g', machines: {m: {initial: 'a', states: {a: {timeline: 'none'}}}}}}}),
            /"none" is no timeline of its symbol/);
    refused(minimal({symbols: {s: {root: 'g', timelines: {t: {length: 10, tracks: [['p', 'colour', [[0, 1]]]]}}}}}),
            /"colour" is no property/);
    refused(minimal({paths: {p: {group: 'g', style: 'line', colsed: true, start: 'o', segments: []}}}),
            /path p: "colsed" is no key of a path/);
    refused({...minimal(), extra: 1}, /"extra" is no key/);
    refused(minimal({points: {o: {id: '2', at: [0, 0]}, a: [1, 1]}}), /id "2" is no whole number/);
    refused(minimal({points: {o: {id: 0, at: [0, 0]}, a: [1, 1]}}), /id 0 is no whole number/);
    assert.throws(() => write(compile(minimal({paths: {p: {group: 'g', style: 'line', start: 'o', order: 40000,
                                                          segments: []}}}))), /PATH order: 40000 is no i16/);
});

test('a name of the library: two parts, lower case, 64 characters at most', () => {
    assert.ok(isName('light/bulb-e27'));
    assert.ok(!isName('light'));
    assert.ok(!isName('../etc'));
    assert.ok(!isName('light/bulb.e27'));
    assert.ok(!isName('a/' + 'b'.repeat(63)));
});

test('an input\'s value on the command line', () => {
    assert.equal(parseValue('42'), 42);
    assert.equal(parseValue('-4.5'), -4.5);
    assert.equal(parseValue('true'), true);
    assert.deepEqual(parseValue('xy:0.458,0.41'), {xy: [0.458, 0.41]});
    assert.deepEqual(parseValue('ct:383'), {ct: 383});
    assert.deepEqual(parseValue('hs:1000,200'), {hs: [1000, 200]});
    assert.throws(() => parseValue('warm'));
});

test('a file an instance names is read from the first root that holds it', () => {
    const own = new URL('../../../docs/formats/graphics/', import.meta.url).pathname;
    const house = {instances: [{file: 'example/room'}, {file: 'kind/missing'}, {file: ''}]};
    const files = nested(house, [own, GRAPHICS]);
    assert.deepEqual(Object.keys(files).sort(),
                     ['example/room', 'mark/climate', 'mark/light', 'opening/door', 'opening/window']);
    assert.deepEqual(new Uint8Array(files['example/room']), new Uint8Array(readFileSync(join(own, 'example/room.grph'))));
    assert.deepEqual(Object.keys(nested(house, [GRAPHICS])), [], 'the page\'s own is not the library\'s');
});

test('a track turns and scales an instance as it does a group, and nothing else of those', () => {
    const turning = (object) => minimal({
        groups: {g: {symbol: true}, room: {}},
        instances: {lamp: {group: 'room', symbol: 's', at: 'o'}},
        symbols: {s: {root: 'g', inputs: {'state/on': {kind: 'bool'}}},
                  t: {root: 'room', timelines: {spin: {length: 1000, tracks: [[object, 'rotation', [[0, 0], [1000, 90]]]]}}}},
    });

    assert.deepEqual(checkReferences(read(write(compile(JSON.stringify(turning('lamp')))))), []);
    assert.deepEqual(checkReferences(read(write(compile(JSON.stringify(turning('room')))))), []);
    assert.throws(() => compile(JSON.stringify(turning('p'))), GrphError);
});
