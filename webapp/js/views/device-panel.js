/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A chosen device's panel, the map's and the plan's: the device first as its user sees it,
   its name, what it is, whether it does not answer, as the page says, when it was last
   heard, its controls and its values; its name to change; its Delete; and below them what
   the page adds, the map its network part. A pencil renames it, a cross closes it.

   The name is changed by its device's first sub-device, a light's or a sensor's, whose name
   is the device's (PUT /lights/<uniqueid> or /sensors/<uniqueid>), 1 to 32 characters;
   onRenamed is told the new name once the REST API took it. */

import {h, setText, svg} from '../dom.js';
import {span} from '../format.js';
import {deviceReadings} from '../values.js';
import {drawControls} from './device-controls.js';
import {createDelete} from './device-delete.js';

const NAME_MAX = 32;

/* "Seen 5 s ago" of a device of the snapshot. */
export function seenText(device, state) {
    if (!device || !Number.isFinite(device.lastheard) || !state || state.t === null)
        return 'Not seen since p4 started';

    return 'Seen ' + span(Math.max(state.t - device.lastheard, 0)) + ' ago';
}

/* The rename call of a device by what GET /devices/<uniqueid> says of it: {path, body} of its
   first sub-device, a light's unless its type is a sensor's (ZHA…, ZLL…, CLIP…); null for none. */
export function renameCall(described, name) {
    const sub = described && Array.isArray(described.subdevices) ? described.subdevices[0] : null;

    if (!sub || typeof sub.uniqueid !== 'string')
        return null;

    const isSensor = /^(ZHA|ZLL|CLIP)/.test(sub.type || '');
    return {path: (isSensor ? '/sensors/' : '/lights/') + sub.uniqueid, body: {name}};
}

/* A button of an icon alone, its label said and shown on hover. */
function iconButton(label, d) {
    return h('button', {type: 'button', class: 'net-icon', 'aria-label': label, title: label},
             svg('svg', {viewBox: '0 0 16 16', 'aria-hidden': 'true'}, svg('path', {d})));
}

/* The panel of one device: {elements, draw(now, device, state), setUnreachable(is), setName(name)}.
   model: {name, sub, device, isCoordinator, extra}, extra the elements below the rest;
   loader the page's command loader (device-controls.js). */
export function devicePanel({api, loader, model, onClose, onRenamed}) {
    const device = model.device;
    const title = h('h3', {class: 'net-panel-title'}, model.name);
    const close = iconButton('Close', 'M4 4l8 8M12 4l-8 8');
    const renameButton = iconButton('Rename', 'M10.5 2.75l2.75 2.75L6 12.75 2.75 13.25 3.25 10zM9 4.25l2.75 2.75');
    const input = h('input', {type: 'text', class: 'net-name-input', maxlength: String(NAME_MAX), 'aria-label': 'Name',
                              spellcheck: 'false', autocomplete: 'off'});
    const save = h('button', {type: 'submit', class: 'button'}, 'Save');
    const cancel = h('button', {type: 'button', class: 'button'}, 'Cancel');
    const note = h('p', {class: 'net-name-note', role: 'status'});
    const form = h('form', {class: 'net-name-form', hidden: true}, input, save, cancel);
    const parts = {
        unreachable: h('p', {class: 'net-unreachable', hidden: true}, 'Unreachable'),
        seen: h('p', {class: 'net-seen'}),
        interview: h('p', {class: 'net-interview'}),
        controls: h('div', {class: 'net-controls'}),
        readings: h('dl', {class: 'net-readings'}),
    };
    const remove = device && api ? createDelete(api) : null;
    const canRename = Boolean(device && api && !model.isCoordinator);
    let name = model.name;

    renameButton.hidden = !canRename;
    note.hidden = true;
    parts.seen.hidden = Boolean(model.isCoordinator);
    parts.controls.hidden = true;
    parts.readings.hidden = true;

    if (remove)
        remove.set(device.ieee);

    close.addEventListener('click', () => onClose && onClose());

    function editing(isOn) {
        form.hidden = !isOn;
        title.hidden = isOn;
        renameButton.hidden = isOn || !canRename;

        if (isOn) {
            input.value = name;
            input.focus();
            input.select();
        }
    }

    renameButton.addEventListener('click', () => editing(true));
    cancel.addEventListener('click', () => editing(false));
    input.addEventListener('keydown', (event) => {
        if (event.key === 'Escape') {
            event.stopPropagation();
            editing(false);
        }
    });

    form.addEventListener('submit', async (event) => {
        event.preventDefault();
        const next = input.value.trim();

        if (next === '' || next.length > NAME_MAX) {
            setText(note, 'A name is 1 to ' + NAME_MAX + ' characters.');
            note.hidden = false;
            return;
        }

        save.disabled = true;

        try {
            const call = renameCall(await api.device(device.ieee), next);
            if (!call)
                throw new Error('this device has no sub-device to name');
            await api.put(call.path, call.body);
            name = next;
            setText(title, next);
            note.hidden = true;
            editing(false);
            if (onRenamed)
                onRenamed(next);
        } catch (failed) {
            setText(note, 'Not renamed: ' + failed.message);
            note.hidden = false;
        } finally {
            save.disabled = false;
        }
    });

    return {
        elements: [h('div', {class: 'net-panel-head'}, title, form, renameButton, close), note,
                   model.sub ? h('p', {class: 'net-sub'}, model.sub) : null, parts.unreachable, parts.seen, parts.interview,
                   parts.controls,
                   parts.readings, ...(model.extra || []),
                   remove ? h('p', {class: 'net-delete'}, remove.element) : null].filter(Boolean),

        /* The device as the latest snapshot has it: its seen, its interview, its controls and
           the values its controls do not show. */
        draw(now, current, state) {
            const isDone = !current || current.state === 'done' || current.state === 'kept';

            setText(parts.seen, seenText(current, state));
            setText(parts.interview, isDone ? '' : 'Interview: ' + (current.state || '–'));
            parts.interview.hidden = isDone;

            if (!current)
                return;

            const covered = loader ? drawControls(parts.controls, api, current, loader.of(current), now) : new Set();
            const readings = deviceReadings(current.values).filter((reading) => !covered.has(reading.name));
            const drawn = JSON.stringify(readings);

            if (parts.readings.drawn_ !== drawn) {
                parts.readings.drawn_ = drawn;
                parts.readings.replaceChildren(...readings.map((reading) => [
                    h('dt', {}, reading.label),
                    h('dd', {class: reading.attention ? 'mono is-attention' : 'mono'}, reading.text)]).flat());
                parts.readings.hidden = readings.length === 0;
            }
        },

        /* Whether the device does not answer, as the page tells it of its lights' and sensors'
           reachable. */
        setUnreachable(isUnreachable) {
            parts.unreachable.hidden = !isUnreachable;
        },

        /* A name heard since, unless one is being typed. */
        setName(next) {
            if (next && next !== name && form.hidden) {
                name = next;
                setText(title, next);
            }
        },
    };
}
