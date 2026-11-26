/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The tool bar's Join: pressed while devices may join, with the time left as the snapshot
   says it; a press opens the network for 254 s or closes it, through the REST API's PUT
   /config (webapp-plan.md §5). With a key only; say(text) tells what went wrong. */

import {h, setText} from '../dom.js';
import {clockOf} from '../controls.js';

export const PERMIT_SECONDS = 254;      /* one Mgmt_Permit_Joining_req's longest */

export function create(root, api, say) {
    const word = h('span', {}, 'Join');
    const clock = h('span', {class: 'tool-clock'});
    const toggle = h('button', {type: 'button', class: 'tool', 'aria-pressed': 'false'},
                     h('span', {class: 'tool-mark', 'aria-hidden': 'true'}), word, clock);
    let isOpen = false;
    let isUp = false;
    let busy = false;

    root.append(toggle);

    function draw(left) {
        toggle.hidden = !api.hasKey();
        toggle.disabled = busy || !isUp;
        toggle.setAttribute('aria-pressed', String(isOpen));
        setText(word, isOpen ? 'Joining' : 'Join');
        setText(clock, isOpen ? clockOf(left) : '');
        toggle.title = !isUp ? 'The network is not up' : isOpen ? 'Close the network for joining'
                                                                : 'Let devices join for ' + clockOf(PERMIT_SECONDS);
    }

    toggle.addEventListener('click', async () => {
        busy = true;
        say('');
        toggle.disabled = true;

        try {
            await api.permitJoin(isOpen ? 0 : PERMIT_SECONDS);
        } catch (failed) {
            say('Join: ' + failed.message);
        }

        busy = false;
        toggle.disabled = !isUp;
    });

    return {
        update(state) {
            const network = (state.status && state.status.network) || {};
            const left = Number.isFinite(network.permitjoin) ? network.permitjoin : 0;

            isUp = network.state === 'up';
            isOpen = isUp && left > 0;
            draw(left);
        },
    };
}
