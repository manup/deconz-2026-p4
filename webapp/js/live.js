/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The page's one source of data: a WebSocket to /stats. One that closes after it
   opened is opened again a second later; while sockets do not open, the wait grows to
   2, then 5 s. Once two in a row have not opened, a GET of /stats tells why: if it is
   answered, p4 is up and the upgrade is not passed (a proxy), so the page polls each
   second from then on; if not, p4 is down and the sockets go on. Its world is passed
   in (the socket, fetch, the timers), so the suites run it without a browser. */

export const BACKOFF_MS = [1000, 2000, 5000];
export const POLL_MS = 1000;
export const FAILURES_BEFORE_POLLING = 2;

export class Live {
    constructor({url, pollUrl, WebSocket, fetch, setTimeout, clearTimeout, onFrame, onLink}) {
        this.url = url;
        this.pollUrl = pollUrl;
        this.WebSocket = WebSocket;
        this.fetch = fetch;
        this.setTimeout = setTimeout;
        this.clearTimeout = clearTimeout;
        this.onFrame = onFrame;
        this.onLink = onLink;
        this.socket = null;
        this.timer = null;
        this.failures = 0;         /* sockets in a row that never opened */
        this.stopped = true;
    }

    start() {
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
            socket.close();
        }
    }

    connect() {
        if (this.stopped)
            return;

        let opened = false;
        const socket = new this.WebSocket(this.url);
        this.socket = socket;
        this.onLink('connecting');

        socket.onopen = () => {
            if (this.socket !== socket)
                return;

            opened = true;
            this.failures = 0;
            this.onLink('open');
        };

        socket.onmessage = (event) => {
            if (this.socket === socket)
                this.deliver(event.data);
        };

        socket.onclose = () => {
            if (this.socket !== socket)
                return;

            this.socket = null;
            this.onLink('closed');

            if (!opened)
                this.failures++;

            if (this.failures >= FAILURES_BEFORE_POLLING)
                this.probe();
            else
                this.reconnect();
        };
    }

    reconnect() {
        this.later(() => this.connect(), BACKOFF_MS[Math.min(this.failures, BACKOFF_MS.length - 1)]);
    }

    /* A GET after sockets that did not open: answered, the page polls; not, p4 is down. */
    probe() {
        this.get().then((text) => {
            if (this.stopped)
                return;

            if (text === null) {
                this.reconnect();
                return;
            }

            this.deliver(text);
            this.later(() => this.poll(), POLL_MS);
            this.onLink('polling');
        });
    }

    get() {
        return this.fetch(this.pollUrl, {cache: 'no-store'})
            .then((response) => (response.ok ? response.text() : null))
            .catch(() => null);
    }

    poll() {
        if (this.stopped)
            return;

        this.get().then((text) => {
            if (text !== null && !this.stopped)
                this.deliver(text);

            this.later(() => this.poll(), POLL_MS);
        });
    }

    later(run, ms) {
        if (this.stopped)
            return;

        this.clearTimeout(this.timer);
        this.timer = this.setTimeout(() => {
            this.timer = null;
            run();
        }, ms);
    }

    deliver(text) {
        let frame;

        try {
            frame = JSON.parse(text);
        } catch (error) {
            return;
        }

        this.onFrame(frame);
    }
}
