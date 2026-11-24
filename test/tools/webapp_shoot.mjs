// Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
// All rights reserved.
//
// The software in this package is published under the terms of the BSD
// style license a copy of which has been included with this distribution in
// the LICENSE.txt file.

/* Shots of the web app's page in headless Chrome, in real time, so the page's own
   socket and timers run as in a browser (docs/internals/webapp-plan.md §7).

     node test/tools/webapp_shoot.mjs <url> <out-dir> [seconds] [page,page...]

   Writes wide-light.png, wide-dark.png and narrow-light.png (375 px), for each page
   named its address's hash (#/devices) and the file names after it (devices-wide-light.png). With
   P4_KEY set, the page holds that REST key, as one pasted would be; with P4_EVAL set, that
   script runs in the page once it is up, P4_EVAL_WAIT ms (1200) before each shot, to show a
   control in use. Chrome is driven over its DevTools protocol with Node's own WebSocket: no
   package. */

import {spawn} from 'node:child_process';
import {mkdtempSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';

const [url, out, seconds = '5', named = ''] = process.argv.slice(2);
const chrome = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const profile = mkdtempSync(join(tmpdir(), 'webapp-shoot-'));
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

    const kinds = [['wide-light', 1440, 'light'], ['wide-dark', 1440, 'dark'], ['narrow-light', 375, 'light']];
    const pages = named ? named.split(',') : [''];
    const shots = pages.flatMap((page) => kinds.map(([kind, width, scheme]) => [page ? page + '-' + kind : kind, width, scheme,
                                                                               page ? url.split('#')[0] + '#/' + page : url]));

    if (process.env.P4_KEY) {
        await send('Page.navigate', {url: url.split('#')[0]});
        await sleep(500);
        await send('Runtime.evaluate', {expression: `localStorage.setItem('p4.apikey', ${JSON.stringify(process.env.P4_KEY)})`});
    }

    for (const [name, width, scheme, address] of shots) {
        await send('Emulation.setDeviceMetricsOverride', {width, height: 900, deviceScaleFactor: 1, mobile: width < 500});
        await send('Emulation.setEmulatedMedia', {features: [{name: 'prefers-color-scheme', value: scheme}]});
        await send('Page.navigate', {url: 'about:blank'});
        await send('Page.navigate', {url: address});
        await sleep(Number(seconds) * 1000);

        if (process.env.P4_EVAL) {
            await send('Runtime.evaluate', {expression: process.env.P4_EVAL});
            await sleep(Number(process.env.P4_EVAL_WAIT || 1200));
        }

        const {result} = await send('Runtime.evaluate', {expression: 'document.documentElement.scrollHeight', returnByValue: true});
        await send('Emulation.setDeviceMetricsOverride', {width, height: result.value, deviceScaleFactor: 1, mobile: width < 500});
        const shot = await send('Page.captureScreenshot', {format: 'png', captureBeyondViewport: true});
        writeFileSync(join(out, name + '.png'), Buffer.from(shot.result.data, 'base64'));
        console.log(join(out, name + '.png'));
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
