/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The APS events of deCONZ v2's event stream (docs/api/devices.md, APS events), for the
   Network page: the socket that asks for them, and the order they are played in. The
   stream's other events come on the same socket, and are handed to the page as they are.

   An aps_req's event comes once its confirm does, so after the indications that answer
   it, and a request not delivered seconds later. Each is played at its own time, at, on
   the page's clock: at counts from the REST API's start, so the page learns the offset
   as the least arrival − at seen, the event that came quickest, and plays each event
   PLAY_DELAY_MS after it. One that comes later than that is played at once. Its world,
   the socket and the timers, is passed in, so the suites run it without a browser. */

import {addressOf} from './network.js';

export const PLAY_DELAY_MS = 1000;
export const BACKOFF_MS = [1000, 2000, 5000];

/* An event of the stream as the page plays it; null for any other. */
export function apsEventOf(json) {
    if (!json || typeof json !== 'object' || json.t !== 'event' || (json.e !== 'aps_ind' && json.e !== 'aps_req') ||
        !Number.isFinite(json.at))
        return null;

    const src = addressOf(json.src);
    const dst = addressOf(json.dst);

    if (src === null || dst === null)
        return null;

    const isRequest = json.e === 'aps_req';
    return {
        isRequest,
        at: json.at,
        src,
        dst,
        isGroup: json.group === true,
        isOk: isRequest ? json.ok !== false : true,
        lqi: Number.isFinite(json.lqi) ? json.lqi : null,
        cluster: addressOf(json.cluster),
    };
}

/* The events waiting to be played, in the order of their at. */
export class Playback {
    constructor(delayMs = PLAY_DELAY_MS) {
        this.delayMs = delayMs;
        this.offset = null;            /* the page's clock − at, the least seen */
        this.waiting = [];
    }

    /* The gateway's clock may have started anew: the offset is learnt again. */
    reset() {
        this.offset = null;
        this.waiting = [];
    }

    add(event, now) {
        const offset = now - event.at;

        if (this.offset === null || offset < this.offset)
            this.offset = offset;

        const playAt = event.at + this.offset + this.delayMs;
        const entry = {event, playAt: Math.max(playAt, now)};
        let i = this.waiting.length;

        while (i > 0 && this.waiting[i - 1].event.at > event.at)
            i--;

        this.waiting.splice(i, 0, entry);
    }

    /* The events due by now, oldest first, taken out. They stay in the order of their at:
       a late one waits for those before it, at most PLAY_DELAY_MS. */
    due(now) {
        let n = 0;

        while (n < this.waiting.length && this.waiting[n].playAt <= now)
            n++;

        if (n === 0)
            return [];

        return this.waiting.splice(0, n).map((entry) => entry.event);
    }

    /* When the next is due; null for none. */
    next() {
        return this.waiting.length > 0 ? this.waiting[0].playAt : null;
    }
}

/* A WebSocket on deCONZ v2's stream that asks for the APS events on each open, as a
   socket's kinds do not outlive it; opened again after a close, 1, 2, then 5 s later.
   state: 'off', 'connecting', 'live' or 'closed'; onOther told each other event of the
   stream, as it came. */
export class ApsStream {
    constructor({url, WebSocket, setTimeout, clearTimeout, onEvent, onState, onOther}) {
        this.url = url;
        this.WebSocket = WebSocket;
        this.setTimeout = setTimeout;
        this.clearTimeout = clearTimeout;
        this.onEvent = onEvent;
        this.onState = onState;
        this.onOther = onOther;
        this.socket = null;
        this.timer = null;
        this.failures = 0;
        this.stopped = true;
    }

    start() {
        if (!this.stopped)
            return;

        this.stopped = false;
        this.connect();
    }

    stop() {
        this.stopped = true;
        this.clearTimeout(this.timer);
        this.timer = null;

        if (this.socket) {
            const socket = this.socket;
            this.socket = null;

            try {
                socket.send('{"aps": false}');
            } catch {
                /* closing anyway */
            }

            socket.close();
        }

        this.onState('off');
    }

    connect() {
        if (this.stopped)
            return;

        let opened = false;
        const socket = new this.WebSocket(this.url);
        this.socket = socket;
        this.onState('connecting');

        socket.onopen = () => {
            if (this.socket !== socket)
                return;

            opened = true;
            this.failures = 0;
            socket.send('{"aps": true}');
            this.onState('live');
        };

        socket.onmessage = (message) => {
            if (this.socket !== socket)
                return;

            let json;

            try {
                json = JSON.parse(message.data);
            } catch {
                return;
            }

            const event = apsEventOf(json);

            if (event)
                this.onEvent(event);
            else if (this.onOther)
                this.onOther(json);
        };

        socket.onclose = () => {
            if (this.socket !== socket)
                return;

            this.socket = null;
            this.onState('closed');

            if (!opened)
                this.failures++;

            const wait = BACKOFF_MS[Math.min(this.failures, BACKOFF_MS.length - 1)];
            this.timer = this.setTimeout(() => {
                this.timer = null;
                this.connect();
            }, wait);
        };
    }
}
