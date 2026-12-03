// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

/* vgor, the graphic tools in C, run from the tree's Node tools: the program the tree's
   build makes, or the one VGOR names. */

import {spawnSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {dirname, join, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';

const tree = resolve(dirname(fileURLToPath(import.meta.url)), '../..');

export const VGOR = process.env.VGOR || join(tree, 'build/tools/vgor/vgor');

/* A still picture of a file, vgor render given args after the command; an Error with
   vgor's words when it refuses. */
export function renderPicture(args) {
    const result = spawnSync(VGOR, ['render', ...args], {encoding: 'utf8'});

    if (result.status !== 0)
        throw new Error(`vgor render: ${result.stderr || result.error}`);
}

/* The octets a text form compiles to; an Error with vgor's words when it refuses. */
export function compileText(text) {
    const scratch = mkdtempSync(join(tmpdir(), 'vgor-'));
    const source = join(scratch, 'text.json');
    const file = join(scratch, 'file.grph');

    try {
        writeFileSync(source, text);
        const result = spawnSync(VGOR, ['compile', source, file], {encoding: 'utf8'});
        if (result.status !== 0)
            throw new Error(`vgor compile: ${result.stderr || result.error}`);
        return new Uint8Array(readFileSync(file));
    } finally {
        rmSync(scratch, {recursive: true, force: true});
    }
}
