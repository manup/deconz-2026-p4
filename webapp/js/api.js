/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The REST API on the page's own host, with a key pasted once and kept in the browser:
   the controls' writes and what they need to know. Without a key it asks nothing. A key
   the API refuses (403) is forgotten, so the page asks for another.
   A GET answered 503, the gateway busy for the moment, is asked again a second later, as
   its Retry-After says, RETRIES times; a write is not, as it may have been done.

   fetch, storage and wait are given, so the suite runs it on fakes. */

export const KEY_STORAGE = 'p4.apikey';
export const RETRIES = 2;
export const RETRY_MS = 1000;

/* letters and digits, as legacy's keys are; any length its auth table holds, 12345 among them */
const KEY_PATTERN = /^[0-9A-Za-z]{1,40}$/;

export function isKey(text) {
    return KEY_PATTERN.test(text);
}

/* "0x000b57fffe265680" as REST's uniqueid of the device, "00:0b:57:ff:fe:26:56:80" */
export function macOf(ieee) {
    const hex = String(ieee || '').replace(/^0x/, '').padStart(16, '0');
    return hex.match(/../g).join(':');
}

export function createApi({fetch, storage, onKey, wait = (ms) => new Promise((done) => setTimeout(done, ms))}) {
    let key = null;
    let version = 0;                    /* counted up when the key changes: what was asked with one is asked again */

    try {
        key = storage.getItem(KEY_STORAGE);
    } catch {
        key = null;
    }

    if (key !== null && !isKey(key))
        key = null;

    function setKey(text) {
        key = isKey(text) ? text : null;
        version++;

        try {
            if (key)
                storage.setItem(KEY_STORAGE, key);
            else
                storage.removeItem(KEY_STORAGE);
        } catch {
            /* kept for this page alone */
        }

        if (onKey)
            onKey(key);

        return key !== null;
    }

    /* The answer to a request of path; a GET answered 503 asked again. */
    async function send(path, options) {
        const url = '/api/' + key + path;
        const isGet = !options || options.method === 'GET';
        let answer = await fetch(url, options);

        for (let tries = 0; isGet && answer.status === 503 && tries < RETRIES; tries++) {
            await wait(RETRY_MS);
            answer = await fetch(url, options);
        }

        return answer;
    }

    /* The answer's JSON, or an Error with its status and legacy's description. */
    async function call(method, path, body) {
        if (!key)
            throw Object.assign(new Error('no API key'), {status: 0});

        const answer = await send(path, {
            method,
            headers: body === undefined ? {} : {'Content-Type': 'application/json'},
            body: body === undefined ? undefined : JSON.stringify(body),
        });
        let json = null;

        try {
            json = await answer.json();
        } catch {
            json = null;
        }

        if (answer.status === 403)
            setKey(null);

        if (!answer.ok) {
            const error = Array.isArray(json) && json[0] && json[0].error;
            throw Object.assign(new Error(error ? error.description : 'HTTP ' + answer.status), {status: answer.status});
        }

        return json;
    }

    /* The answer's octets, a graphic's file, or an Error with its status. */
    async function octets(path) {
        if (!key)
            throw Object.assign(new Error('no API key'), {status: 0});

        const answer = await send(path);

        if (answer.status === 403)
            setKey(null);

        if (!answer.ok)
            throw Object.assign(new Error('HTTP ' + answer.status), {status: answer.status});

        return new Uint8Array(await answer.arrayBuffer());
    }

    return {
        hasKey: () => key !== null,
        version: () => version,
        setKey,
        forgetKey: () => setKey(null),
        permitJoin: (seconds) => call('PUT', '/config', {permitjoin: seconds}),
        unlock: (seconds) => call('PUT', '/config', {unlock: seconds}),
        device: (ieee) => call('GET', '/devices/' + macOf(ieee)),
        deleteDevice: (ieee) => call('DELETE', '/devices/' + macOf(ieee)),
        config: () => call('GET', '/config'),
        neighbors: (ieee) => call('GET', '/devices/' + macOf(ieee) + '/neighbors'),
        position: (ieee) => call('GET', '/devices/' + macOf(ieee) + '/position'),
        pin: (ieee, x, y) => call('PUT', '/devices/' + macOf(ieee) + '/position', {x, y}),
        commands: (ieee, sub) => call('GET', '/devices/' + macOf(ieee) + '/subdevices/' + sub + '/commands'),
        command: (ieee, sub, name, params) =>
            call('POST', '/devices/' + macOf(ieee) + '/subdevices/' + sub + '/commands', [{command: name, params: params || {}}]),
        /* a graphic's file, a drawing style's own where it has one */
        graphic: (name, style) => octets('/graphics/' + name + (style ? '?style=' + encodeURIComponent(style) : '')),
        lights: () => call('GET', '/lights'),
        sensors: () => call('GET', '/sensors'),
        resourceLinks: () => call('GET', '/resourcelinks'),
        put: (path, body) => call('PUT', path, body),
    };
}
