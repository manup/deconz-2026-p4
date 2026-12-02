/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Plan page's rooms beside the plan: a row a room, all of them first, each its room
   drawn small as the plan stands and its name. A press on a row asks for its room to be
   shown; the room most in view is marked current. */

import {h, keyed, setText} from '../dom.js';

export function create({onPick}) {
    const list = h('ul', {class: 'plan-rooms', 'aria-label': 'Rooms'});
    let current = null;

    function drawCurrent() {
        for (const button of list.querySelectorAll('.plan-room')) {
            if (button.dataset.key === current)
                button.setAttribute('aria-current', 'true');
            else
                button.removeAttribute('aria-current');
        }
    }

    return {
        element: list,

        /* The rows, [{key, name}], each room's picture painted by paintThumb(key, canvas). */
        draw(rooms, paintThumb) {
            keyed(list, rooms, () => {
                const thumb = h('canvas', {class: 'plan-room-thumb', 'aria-hidden': 'true'});
                const button = h('button', {type: 'button', class: 'plan-room'}, thumb, h('span', {class: 'plan-room-name'}));
                button.addEventListener('click', () => onPick(button.dataset.key));
                return h('li', {}, button);
            }, (li, room) => {
                const button = li.firstChild;
                const [thumb, name] = button.children;
                button.dataset.key = room.key;
                setText(name, room.name);
                paintThumb(room.key, thumb);
            });
            drawCurrent();
        },

        /* The room most in view, by its key. */
        setCurrent(key) {
            if (key === current)
                return;
            current = key;
            drawCurrent();
        },
    };
}
