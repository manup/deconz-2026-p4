/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The status line's Gateway figure: the control that unlocks the gateway for a minute, as
   the Phoscon App's "unlock gateway" does, so a client on another host can make a key
   (POST /api), through the REST API's PUT /config unlock (webapp-plan.md §5). The time left
   is the page's own count from the answer: the gateway tells none. With a key only. */

import {h, setText} from '../dom.js';
import {clockOf} from '../controls.js';

export const UNLOCK_SECONDS = 60;       /* the Phoscon App's */

export function create(status, api, now = () => Date.now(), every = (fn, ms) => setInterval(fn, ms)) {
    const value = h('span', {class: 'figure-value'}, 'locked');
    const note = h('span', {class: 'figure-note'});
    const toggle = h('button', {type: 'button', class: 'button'}, 'Unlock');
    const element = h('div', {class: 'figure figure-gateway'}, h('span', {class: 'label'}, 'Gateway'),
                      h('span', {class: 'figure-line'}, value), note,
                      h('span', {class: 'figure-actions'}, toggle));
    let untilMs = 0;
    let busy = false;
    let error = '';

    status.append(element);

    function left() {
        return Math.max(0, Math.ceil((untilMs - now()) / 1000));
    }

    function draw() {
        const seconds = left();

        element.hidden = !api.hasKey();
        toggle.disabled = busy;
        setText(value, seconds > 0 ? 'unlocked' : 'locked');
        setText(toggle, seconds > 0 ? 'Lock' : 'Unlock for ' + clockOf(UNLOCK_SECONDS));
        setText(note, error || (seconds > 0 ? clockOf(seconds) + ' left to make a key' : ''));
    }

    toggle.addEventListener('click', async () => {
        const opening = left() === 0;

        busy = true;
        error = '';
        draw();

        try {
            await api.unlock(opening ? UNLOCK_SECONDS : 0);
            untilMs = opening ? now() + UNLOCK_SECONDS * 1000 : 0;
        } catch (failed) {
            error = failed.message;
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
