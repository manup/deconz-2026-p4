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
import {BACKOFF_MS, Live, POLL_MS} from '../js/live.js';

/* A world for Live: sockets it can open, close and feed; a clock run by hand; a fetch
   that answers from a list. */
function world(answers = []) {
    const w = {sockets: [], timers: [], frames: [], links: [], fetched: 0};

    class FakeSocket {
        constructor(url) {
            this.url = url;
            this.closed = false;
            w.sockets.push(this);
        }

        close() {
            this.closed = true;
        }
    }

    w.live = new Live({
        url: 'ws://p4/stats',
        pollUrl: '/stats',
        WebSocket: FakeSocket,
        fetch: () => {
            w.fetched++;
            const answer = answers.shift();
            return answer === undefined ? Promise.reject(new Error('down'))
                                        : Promise.resolve({ok: true, text: () => Promise.resolve(answer)});
        },
        setTimeout: (run, ms) => {
            w.timers.push({run, ms});
            return w.timers.length;
        },
        clearTimeout: () => {},
        onFrame: (frame) => w.frames.push(frame),
        onLink: (link) => w.links.push(link),
    });

    w.fire = () => w.timers.shift().run();
    w.socket = () => w.sockets[w.sockets.length - 1];
    return w;
}

const settle = () => new Promise((resolve) => setTimeout(resolve, 0));

test('frames from an open socket are parsed and passed on, text that is no JSON dropped', () => {
    const w = world();
    w.live.start();
    w.socket().onopen();
    w.socket().onmessage({data: '{"kind":"snapshot","t":1}'});
    w.socket().onmessage({data: 'not json'});

    assert.deepEqual(w.frames, [{kind: 'snapshot', t: 1}]);
    assert.deepEqual(w.links, ['connecting', 'open']);
});

test('a socket that closed after opening is opened again a second later, each time', () => {
    const w = world();
    w.live.start();

    for (let i = 0; i < 3; i++) {
        w.socket().onopen();
        w.socket().onclose();
        assert.equal(w.timers.at(-1).ms, BACKOFF_MS[0]);
        w.fire();
    }

    assert.equal(w.sockets.length, 4);
});

test('while p4 is down, sockets that do not open wait 2, then 5 s', async () => {
    const w = world();
    w.live.start();
    const waits = [];

    for (let i = 0; i < 5; i++) {
        w.socket().onclose();
        await settle();
        waits.push(w.timers.at(-1).ms);
        w.fire();
    }

    assert.deepEqual(waits, [BACKOFF_MS[1], BACKOFF_MS[2], BACKOFF_MS[2], BACKOFF_MS[2], BACKOFF_MS[2]]);
    assert.ok(w.fetched >= 4, 'each time, a GET asked whether p4 is up');
    assert.ok(!w.links.includes('polling'));
});

test('sockets that do not open while a GET is answered: the page polls each second', async () => {
    const w = world(['{"kind":"snapshot","t":7}', '{"kind":"snapshot","t":8}']);
    w.live.start();

    w.socket().onclose();
    assert.equal(w.fetched, 0, 'one socket that did not open is not yet a reason');
    w.fire();

    w.socket().onclose();
    await settle();
    assert.equal(w.links.at(-1), 'polling');
    assert.deepEqual(w.frames, [{kind: 'snapshot', t: 7}]);
    assert.equal(w.timers.at(-1).ms, POLL_MS);

    w.fire();
    await settle();
    assert.deepEqual(w.frames.at(-1), {kind: 'snapshot', t: 8});

    w.fire();
    await settle();
    assert.equal(w.fetched, 3, 'a failed GET is retried a second later all the same');
    assert.equal(w.timers.at(-1).ms, POLL_MS);
    assert.equal(w.sockets.length, 2);
});

test('stop closes the socket, and a late event of it is ignored', () => {
    const w = world();
    w.live.start();
    const socket = w.socket();
    socket.onopen();
    w.live.stop();

    assert.equal(socket.closed, true);
    socket.onmessage({data: '{"kind":"snapshot"}'});
    socket.onclose();
    assert.deepEqual(w.frames, []);
    assert.equal(w.timers.length, 0, 'nothing is scheduled after a stop');
});
