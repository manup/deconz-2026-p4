// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

/* Frames of a documentation figure in motion, each at a time of its loop, in headless Chrome.

     node test/tools/figure_frames.mjs <page-url> <out-dir> <figure> <seconds,seconds...> [dark] [reduce]

   <figure> counts the page's figures from 1. Every animation in the figure is paused and set to
   each time, and the figure alone is shot: <out-dir>/<figure>-<seconds>s.png. With dark, the page
   is in its dark theme; with reduce, it is asked for less motion, and each frame must be the
   still. The site is served, not opened from the disk: python3 -m http.server -d _site. Chrome is
   driven over its DevTools protocol with Node's own WebSocket: no package. */

import {spawn} from 'node:child_process';
import {mkdtempSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

const [url, out, figure, times, ...flags] = process.argv.slice(2);
const chrome = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const profile = mkdtempSync(join(tmpdir(), 'figure-frames-'));
const port = 9300 + Math.floor(Math.random() * 500);
const browser = spawn(chrome, ['--headless=new', '--disable-gpu', '--hide-scrollbars', `--remote-debugging-port=${port}`,
                               `--user-data-dir=${profile}`, 'about:blank'], {stdio: 'ignore'});
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

async function target() {
    for (let i = 0; i < 50; i++) {
        try {
            const list = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
            const page = list.find((t) => t.type === 'page');
            if (page)
                return page.webSocketDebuggerUrl;
        } catch (error) {
            /* not up yet */
        }
        await sleep(100);
    }
    throw new Error('Chrome did not start');
}

async function main() {
    if (!times)
        throw new Error('usage: figure_frames.mjs <page-url> <out-dir> <figure> <seconds,...> [dark] [reduce]');

    const socket = new WebSocket(await target());
    await new Promise((resolve) => socket.addEventListener('open', resolve, {once: true}));
    let id = 0;
    const waiting = new Map();
    socket.addEventListener('message', (event) => {
        const message = JSON.parse(event.data);
        if (waiting.has(message.id)) {
            waiting.get(message.id)(message);
            waiting.delete(message.id);
        }
    });
    const send = (method, params = {}) => new Promise((resolve) => {
        waiting.set(++id, resolve);
        socket.send(JSON.stringify({id, method, params}));
    });
    const evaluate = async (expression) => (await send('Runtime.evaluate', {expression, returnByValue: true})).result.result.value;

    await send('Emulation.setDeviceMetricsOverride', {width: 1440, height: 900, deviceScaleFactor: 1.5, mobile: false});
    await send('Emulation.setEmulatedMedia', {features: [
        {name: 'prefers-color-scheme', value: flags.includes('dark') ? 'dark' : 'light'},
        {name: 'prefers-reduced-motion', value: flags.includes('reduce') ? 'reduce' : 'no-preference'}]});
    await send('Page.navigate', {url});
    await sleep(1200);

    const n = Number(figure) - 1;
    const found = await evaluate(`(() => {
        const fig = document.querySelectorAll('figure.diagram')[${n}];
        if (!fig) return 'no figure ${figure}: the page has ' + document.querySelectorAll('figure.diagram').length;
        fig.scrollIntoView();
        return fig.getAnimations({subtree: true}).length + ' animations';
    })()`);
    console.log(`figure ${figure}: ${found}`);
    if (found.startsWith('no figure'))
        throw new Error(found);

    for (const t of times.split(',').map(Number)) {
        const box = await evaluate(`(() => {
            const fig = document.querySelectorAll('figure.diagram')[${n}];
            for (const a of fig.getAnimations({subtree: true})) { a.pause(); a.currentTime = ${t * 1000}; }
            const r = fig.getBoundingClientRect();
            return {x: r.left + scrollX, y: r.top + scrollY, width: r.width, height: r.height};
        })()`);
        await sleep(100);
        const shot = await send('Page.captureScreenshot', {format: 'png', captureBeyondViewport: true,
                                                           clip: {...box, scale: 1}});
        const file = join(out, `${figure}-${t}s.png`);
        writeFileSync(file, Buffer.from(shot.result.data, 'base64'));
        console.log(file);
    }

    socket.close();
}

main()
    .catch((error) => {
        console.error(error.message);
        process.exitCode = 1;
    })
    .finally(() => {
        browser.kill();
        setTimeout(() => rmSync(profile, {recursive: true, force: true}), 500);
    });
