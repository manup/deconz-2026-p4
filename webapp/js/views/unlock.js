/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The tool bar's Unlock: the gateway unlocked for a minute, as the Phoscon App's "unlock
   gateway" does, so a client on another host can make a key (POST /api), through the REST
   API's PUT /config unlock (webapp-plan.md §5); pressed while unlocked, a press locks it
   again. The time left is the page's own count from the answer: the gateway tells none.
   With a key only; say(text) tells what went wrong. */

import {h, setText} from '../dom.js';
import {clockOf} from '../controls.js';

export const UNLOCK_SECONDS = 60;       /* the Phoscon App's */

export function create(root, api, say, now = () => Date.now(), every = (fn, ms) => setInterval(fn, ms)) {
    const word = h('span', {}, 'Unlock');
    const clock = h('span', {class: 'tool-clock'});
    const toggle = h('button', {type: 'button', class: 'tool', 'aria-pressed': 'false'},
                     h('span', {class: 'tool-mark', 'aria-hidden': 'true'}), word, clock);
    let untilMs = 0;
    let busy = false;

    root.append(toggle);

    function left() {
        return Math.max(0, Math.ceil((untilMs - now()) / 1000));
    }

    function draw() {
        const seconds = left();

        toggle.hidden = !api.hasKey();
        toggle.disabled = busy;
        toggle.setAttribute('aria-pressed', String(seconds > 0));
        setText(word, seconds > 0 ? 'Unlocked' : 'Unlock');
        setText(clock, seconds > 0 ? clockOf(seconds) : '');
        toggle.title = seconds > 0 ? 'Lock the gateway again'
                                   : 'Unlock the gateway for ' + clockOf(UNLOCK_SECONDS) + ', so an app can make a key';
    }

    toggle.addEventListener('click', async () => {
        const opening = left() === 0;

        busy = true;
        say('');
        draw();

        try {
            await api.unlock(opening ? UNLOCK_SECONDS : 0);
            untilMs = opening ? now() + UNLOCK_SECONDS * 1000 : 0;
        } catch (failed) {
            say('Unlock: ' + failed.message);
        }

        busy = false;
        draw();
    });

    every(draw, 1000);
    draw();

    return {
        update() {
            draw();
        },
    };
}
