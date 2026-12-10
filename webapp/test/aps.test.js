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
import {ApsStream, BACKOFF_MS, Playback, apsEventOf} from '../js/aps.js';

const ind = (at, src = '0x3b31') => ({at, cluster: '0x0006', dst: '0x0000', e: 'aps_ind', lqi: 200, profile: '0x0104', src,
                                      t: 'event'});
const req = (at, dst = '0x3b31', ok = true) => ({at, cluster: '0x0006', dst, e: 'aps_req', ok, profile: '0x0104',
                                                 src: '0x0000', t: 'event'});

test('the two events read; deCONZ v2\'s and anything else not', () => {
    assert.deepEqual(apsEventOf(ind(5)), {isRequest: false, at: 5, src: 0x3b31, dst: 0, isGroup: false, isOk: true, lqi: 200,
                                          cluster: 6});
    assert.equal(apsEventOf(req(5, '0x0001', false)).isOk, false);
    assert.equal(apsEventOf({...req(5, '0x0001'), group: true}).isGroup, true);
    assert.equal(apsEventOf({e: 'changed', r: 'lights', t: 'event'}), null);
    assert.equal(apsEventOf({...ind(5), src: 'nowhere'}), null);
    assert.equal(apsEventOf(null), null);
});

test('played in the order of at, a delay after the quickest arrival, though the request came after its answer', () => {
    const playback = new Playback(1000);
    const answer = apsEventOf(ind(100));
    const request = apsEventOf(req(60));

    playback.add(answer, 5000);            /* offset 4900 */
    playback.add(request, 5030);           /* its confirm told it later */

    assert.deepEqual(playback.due(5900), []);
    assert.equal(playback.next(), 5960);
    assert.deepEqual(playback.due(6100), [request, answer]);
    assert.equal(playback.next(), null);
});

test('one later than its turn is played at once, after those before it', () => {
    const playback = new Playback(1000);
    const early = apsEventOf(ind(100));
    const failed = apsEventOf(req(50, '0x1ff6', false));

    playback.add(early, 1000);
    playback.add(failed, 4000);            /* a request not delivered, told seconds after */

    assert.deepEqual(playback.due(4000), [failed, early]);
});

test('reset forgets the waiting and the offset', () => {
    const playback = new Playback(1000);
    playback.add(apsEventOf(ind(100)), 1000);
    playback.reset();
    assert.equal(playback.next(), null);
    playback.add(apsEventOf(ind(0)), 5000);
    assert.equal(playback.next(), 6000);
});

function world() {
    const w = {sockets: [], timers: [], events: [], states: [], others: []};

    class FakeSocket {
        constructor(url) {
            this.url = url;
            this.sent = [];
            this.closed = false;
            w.sockets.push(this);
        }

        send(text) {
            this.sent.push(text);
        }

        close() {
            this.closed = true;
        }
    }

    w.stream = new ApsStream({
        url: 'ws://p4/',
        WebSocket: FakeSocket,
        setTimeout: (run, ms) => {
            w.timers.push({run, ms});
            return w.timers.length;
        },
        clearTimeout: () => {},
        onEvent: (event) => w.events.push(event),
        onState: (state) => w.states.push(state),
        onOther: (json) => w.others.push(json),
    });
    w.socket = () => w.sockets[w.sockets.length - 1];
    return w;
}

test('the stream asks for the events on each open and passes on only theirs', () => {
    const w = world();
    w.stream.start();
    w.socket().onopen();

    assert.deepEqual(w.socket().sent, ['{"aps": true}']);
    w.socket().onmessage({data: JSON.stringify(ind(7))});
    w.socket().onmessage({data: '{"e":"changed","r":"lights","t":"event"}'});
    w.socket().onmessage({data: 'not json'});
    assert.equal(w.events.length, 1);
    assert.deepEqual(w.others, [{e: 'changed', r: 'lights', t: 'event'}], 'the stream\'s other events handed on as they came');
    assert.deepEqual(w.states, ['connecting', 'live']);

    w.socket().onclose();
    assert.equal(w.timers[0].ms, BACKOFF_MS[0]);
    w.timers.shift().run();
    w.socket().onopen();
    assert.deepEqual(w.socket().sent, ['{"aps": true}'], 'asked again: a socket\'s kinds do not outlive it');
});

test('stopped, it says so to p4 and closes, and opens nothing more', () => {
    const w = world();
    w.stream.start();
    const socket = w.socket();
    socket.onopen();
    w.stream.stop();

    assert.deepEqual(socket.sent, ['{"aps": true}', '{"aps": false}']);
    assert.ok(socket.closed);
    socket.onclose();
    assert.equal(w.timers.length, 0);
    assert.equal(w.states[w.states.length - 1], 'off');
});

test('sockets that never open wait longer each time', () => {
    const w = world();
    w.stream.start();

    for (const ms of BACKOFF_MS) {
        w.socket().onclose();
        assert.equal(w.timers[w.timers.length - 1].ms, BACKOFF_MS[Math.min(BACKOFF_MS.indexOf(ms) + 1, BACKOFF_MS.length - 1)]);
        w.timers.pop().run();
    }
});
