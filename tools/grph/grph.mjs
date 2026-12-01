#!/usr/bin/env node
// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

/* The graphic files' CLI.

     node tools/grph/grph.mjs compile <text.json> <file.grph>
     node tools/grph/grph.mjs decompile <file.grph> <text.json>
     node tools/grph/grph.mjs check <file.grph>...
     node tools/grph/grph.mjs render <file.grph> <out.png> [--symbol <name>] [--input <name>=<value>]...
                                     [--time <ms>] [--size <w>x<h>] [--dark] [--root <dir>]
     node tools/grph/grph.mjs put <file.grph> <name> --host <host:port> --key-file <file>
     node tools/grph/grph.mjs get <name> <file.grph> --host <host:port> --key-file <file>

   An input's value is a number, true or false, xy:<x>,<y>, ct:<mired> or hs:<hue>,<sat>.
   render paints with the web app's own painter in headless Chrome (CHROME names it), so
   the picture is what the page shows; --root is where another file an instance names is
   found, the tree's graphics/ when not given. A key is read from its file, never from the
   command line, and never written out. */

import {spawnSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync, existsSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {dirname, join, resolve} from 'node:path';
import {fileURLToPath, pathToFileURL} from 'node:url';
import {checkReferences, read, write} from '../../webapp/js/grph.js';
import {compile, decompile} from './text.mjs';

const here = dirname(fileURLToPath(import.meta.url));
const tree = resolve(here, '..', '..');
const NAME = /^[a-z0-9-]+\/[a-z0-9-]+$/;

function fail(message) {
    process.stderr.write(`grph: ${message}\n`);
    process.exit(1);
}

function options(args) {
    const out = {inputs: [], rest: []};

    for (let i = 0; i < args.length; i++) {
        const a = args[i];
        if (a === '--input')
            out.inputs.push(args[++i]);
        else if (a === '--dark')
            out.dark = true;
        else if (a.startsWith('--'))
            out[a.slice(2)] = args[++i];
        else
            out.rest.push(a);
    }

    return out;
}

export function parseValue(text) {
    if (text === 'true' || text === 'false')
        return text === 'true';

    const [kind, rest] = text.split(':');

    if (rest !== undefined) {
        const n = rest.split(',').map(Number);
        if (kind === 'xy')
            return {xy: n};
        if (kind === 'ct')
            return {ct: n[0]};
        if (kind === 'hs')
            return {hs: n};
    }

    const n = Number(text);

    if (!Number.isFinite(n))
        throw new Error(`the value ${text} is no number, true, false, xy:, ct: or hs:`);

    return n;
}

function readFile(path) {
    return read(new Uint8Array(readFileSync(path)));
}

function render(file, out, opts) {
    const root = resolve(opts.root || join(tree, 'graphics'));
    const [w, h] = (opts.size || '480x480').split('x').map(Number);
    const inputs = opts.inputs.map((pair) => {
        const at = pair.indexOf('=');
        return [pair.slice(0, at), parseValue(pair.slice(at + 1))];
    });
    const files = {};
    const doc = readFile(file);

    for (const inst of doc.instances) {
        const path = join(root, inst.file + '.grph');
        if (inst.file && NAME.test(inst.file) && existsSync(path))
            files[inst.file] = readFileSync(path).toString('base64');
    }

    const page = `<!doctype html><meta charset="utf-8"><style>html,body{margin:0;overflow:hidden}</style>
<canvas id="c" width="${w}" height="${h}"></canvas>
<script type="module">
import {read} from ${JSON.stringify(pathToFileURL(join(tree, 'webapp/js/grph.js')).href)};
import {createRunner, pose} from ${JSON.stringify(pathToFileURL(join(tree, 'webapp/js/grph-pose.js')).href)};
import {THEME_DARK, THEME_LIGHT, boundsOf, fit, paint} from ${JSON.stringify(pathToFileURL(join(tree, 'webapp/js/grph-paint.js')).href)};
const bytes = (b64) => Uint8Array.from(atob(b64), (c) => c.charCodeAt(0));
const doc = read(bytes(${JSON.stringify(readFileSync(file).toString('base64'))}));
const files = ${JSON.stringify(files)};
const docs = new Map(Object.entries(files).map(([k, v]) => [k, read(bytes(v))]));
const inputs = ${JSON.stringify(inputs)};
const time = ${Number(opts.time || 0)};
const theme = ${opts.dark ? 'THEME_DARK' : 'THEME_LIGHT'};
const symbolName = ${JSON.stringify(opts.symbol || null)};
const prepare = (runner) => { for (const [n, v] of inputs) runner.setInput(n, v, 0); runner.tick(time); return runner; };
const runners = new Map();
const options = {resolve: (name) => docs.get(name),
                 runnerFor: (inst, d, s) => { if (!runners.has(inst.id)) runners.set(inst.id, prepare(createRunner(d, s, 0))); return runners.get(inst.id); }};
const hasDrawing = doc.paths.some((p) => !p.group) || doc.groups.some((g) => !g.parent && !(g.flags & 1)) ||
                   doc.instances.some((i) => !i.group) || doc.texts.some((t) => !t.group);
const symbol = symbolName ? doc.symbols.find((s) => s.name === symbolName) : (hasDrawing ? null : doc.symbols[0]);
const ops = symbol ? pose(doc, {symbol}, prepare(createRunner(doc, symbol, 0)), time, options) :
                     pose(doc, {drawing: true}, null, time, options);
const canvas = document.getElementById('c');
const ctx = canvas.getContext('2d');
ctx.fillStyle = theme.colours[4];
ctx.fillRect(0, 0, canvas.width, canvas.height);
const box = boundsOf(ops);
if (box) paint(ctx, ops, fit(box, canvas.width, canvas.height, 16), theme);
document.title = 'done';
</script>`;
    const dir = mkdtempSync(join(tmpdir(), 'grph-render-'));
    const html = join(dir, 'render.html');
    writeFileSync(html, page);

    const chrome = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
    const result = spawnSync(chrome, ['--headless=new', '--disable-gpu', '--hide-scrollbars', '--allow-file-access-from-files',
                                      `--user-data-dir=${join(dir, 'profile')}`, `--window-size=${w},${h}`,
                                      '--virtual-time-budget=3000', `--screenshot=${resolve(out)}`,
                                      pathToFileURL(html).href], {encoding: 'utf8'});
    rmSync(dir, {recursive: true, force: true});

    if (result.status !== 0 || !existsSync(out))
        fail(`Chrome painted nothing: ${result.stderr || result.error}`);
}

async function transfer(command, opts) {
    if (!opts.host || !opts['key-file'])
        fail('--host and --key-file are needed');

    const key = readFileSync(opts['key-file'], 'utf8').trim();
    const [a, b] = opts.rest;
    const name = command === 'put' ? b : a;

    if (!NAME.test(name))
        fail(`${name} is no name of <kind>/<name>`);

    const url = `http://${opts.host}/api/${key}/graphics/${name}`;
    const response = command === 'put' ?
        await fetch(url, {method: 'PUT', body: readFileSync(a), headers: {'Content-Type': 'application/octet-stream'}}) :
        await fetch(url);

    if (!response.ok)
        fail(`${command} ${name}: ${response.status}`);

    if (command === 'get')
        writeFileSync(b, new Uint8Array(await response.arrayBuffer()));
}

async function main(argv) {
    const [command, ...args] = argv;
    const opts = options(args);
    const [a, b] = opts.rest;

    try {
        switch (command) {
        case 'compile':
            writeFileSync(b, write(compile(readFileSync(a, 'utf8'))));
            break;
        case 'decompile':
            writeFileSync(b, JSON.stringify(decompile(readFile(a)), null, 2) + '\n');
            break;
        case 'check': {
            let bad = 0;
            for (const path of opts.rest) {
                const problems = checkReferences(readFile(path));
                for (const p of problems)
                    process.stderr.write(`${path}: ${p}\n`);
                bad += problems.length;
            }
            if (bad > 0)
                process.exit(1);
            break;
        }
        case 'render':
            render(a, b, opts);
            break;
        case 'put':
        case 'get':
            await transfer(command, opts);
            break;
        default:
            fail('compile, decompile, check, render, put or get');
        }
    } catch (error) {
        fail(error.message);
    }
}

if (process.argv[1] && resolve(process.argv[1]) === fileURLToPath(import.meta.url))
    await main(process.argv.slice(2));
