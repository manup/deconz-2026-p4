/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The status line's Joining figure: whether devices may join now and for how long, as
   the snapshot says, and the control that opens it for 254 s or closes it, through the
   REST API's PUT /config (webapp-plan.md §5). Without a key, the field that takes one. */

import {h, setText} from '../dom.js';
import {clockOf} from '../controls.js';

export const PERMIT_SECONDS = 254;      /* one Mgmt_Permit_Joining_req's longest */

export function create(status, api) {
    const value = h('span', {class: 'figure-value'}, '–');
    const note = h('span', {class: 'figure-note'});
    const toggle = h('button', {type: 'button', class: 'button'}, 'Open');
    const keyField = h('input', {type: 'password', class: 'field mono', placeholder: 'API key', autocomplete: 'off',
                                 'aria-label': 'API key', spellcheck: 'false'});
    const keySave = h('button', {type: 'button', class: 'button'}, 'Use key');
    const keyForm = h('span', {class: 'key-form'}, keyField, keySave);
    const forget = h('button', {type: 'button', class: 'button-link'}, 'forget key');
    const actions = h('span', {class: 'figure-actions'}, toggle, keyForm, forget);
    const element = h('div', {class: 'figure figure-joining'}, h('span', {class: 'label'}, 'Joining'),
                      h('span', {class: 'figure-line'}, value), note, actions);
    let isOpen = false;
    let isUp = false;
    let error = '';
    let busy = false;

    status.append(element);

    function draw() {
        const hasKey = api.hasKey();

        toggle.hidden = !hasKey;
        forget.hidden = !hasKey;
        keyForm.hidden = hasKey;
        toggle.disabled = busy || !isUp;
        setText(toggle, isOpen ? 'Close' : 'Open for ' + clockOf(PERMIT_SECONDS));

        if (error)
            setText(note, error);
    }

    toggle.addEventListener('click', async () => {
        busy = true;
        error = '';
        draw();

        try {
            await api.permitJoin(isOpen ? 0 : PERMIT_SECONDS);
        } catch (failed) {
            error = failed.message;
        }

        busy = false;
        draw();
    });

    function useKey() {
        error = api.setKey(keyField.value.trim()) ? '' : 'not a key';
        keyField.value = '';
        draw();
    }

    keySave.addEventListener('click', useKey);
    keyField.addEventListener('keydown', (event) => {
        if (event.key === 'Enter')
            useKey();
    });
    forget.addEventListener('click', () => {
        api.forgetKey();
        draw();
    });

    return {
        update(state) {
            const network = (state.status && state.status.network) || {};
            const left = Number.isFinite(network.permitjoin) ? network.permitjoin : 0;

            isUp = network.state === 'up';
            isOpen = isUp && left > 0;
            setText(value, !isUp ? '–' : isOpen ? 'open' : 'closed');

            if (!error)
                setText(note, isOpen ? clockOf(left) + ' left' : api.hasKey() ? '' : 'a key opens it');

            draw();
        },
    };
}
