/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A device's Delete (docs/internal/delete-plan.md), in the map's panel and the Devices
   table: a press asks once more, in place, before DELETE /devices/<uniqueid>, which asks
   the device to leave, lets it go and forgets its link key, so that it joins again once
   reset. Without a key it is not shown. */

import {h, setText} from '../dom.js';

export function createDelete(api) {
    const open = h('button', {type: 'button', class: 'link-button device-delete-open'}, 'Delete…');
    const question = h('span', {class: 'device-delete-question'}, 'Leave, and forget its key?');
    const yes = h('button', {type: 'button', class: 'button device-delete-yes'}, 'Delete');
    const no = h('button', {type: 'button', class: 'button'}, 'Cancel');
    const note = h('span', {class: 'device-delete-note', role: 'status'});
    const ask = h('span', {class: 'device-delete-ask', hidden: ''}, question, yes, no);
    const element = h('span', {class: 'device-delete'}, open, ask, note);
    let ieee = null;
    let busy = false;

    function asking(isAsking) {
        open.hidden = isAsking;
        ask.hidden = !isAsking;

        if (isAsking)
            no.focus();
    }

    open.addEventListener('click', () => {
        setText(note, '');
        asking(true);
    });
    no.addEventListener('click', () => {
        asking(false);
        open.focus();
    });
    yes.addEventListener('click', async () => {
        if (busy || !ieee)
            return;

        busy = true;
        yes.disabled = true;

        try {
            await api.deleteDevice(ieee);
            setText(note, 'Deleted: reset it to pair it again');
        } catch (failed) {
            setText(note, 'Not deleted: ' + failed.message);
        }

        busy = false;
        yes.disabled = false;
        asking(false);
    });

    return {
        element,

        /* the device it deletes: its IEEE address as the snapshot has it */
        set(next) {
            if (next !== ieee) {
                ieee = next;
                setText(note, '');
                asking(false);
            }

            element.hidden = !api.hasKey() || !ieee;
        },
    };
}
