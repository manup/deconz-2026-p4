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
   shown; the room most in view is marked current.

   Above the rooms, in a list of their own, the devices not on the plan, a row each, its
   name alone; the list takes no room while there are none. A row pressed and dragged past
   DRAG_PX, by a mouse, a pen or a finger, takes a ghost of the device with it, a ring where
   its mark would go and its name; let go, the row's device is handed to onDrop with the
   point of the window it was let go at, and wherever that is the drag is no click. Escape,
   or the browser taking the gesture for a scroll, ends it with nothing handed on. A press
   with no drag, or Enter on the row, hands its device to onPlace; the focus then goes to
   the row beside it, or, with none left, to onLeave. canDrop(x, y) says whether a point of
   the window takes a drop, the ghost in full while it does. */

import {h, keyed, setClass, setText} from '../dom.js';

const DRAG_PX = 6;                      /* a press that moves less is a click */
const HINT_ID = 'plan-unplaced-hint';

export function create({onPick, onDrop, onPlace, onLeave, canDrop}) {
    const list = h('ul', {class: 'plan-rooms', 'aria-label': 'Rooms'});
    const unplaced = h('ul', {class: 'plan-unplaced', 'aria-label': 'Not on the plan', hidden: true});
    const hint = h('p', {id: HINT_ID, hidden: true},
                   'Drag it onto the plan to place it there, or press Enter to place it in the middle of the view.');
    let current = null;
    let drag = null;                    /* {key, name, id, x, y, ghost}: a row pressed, ghost null until it moves */
    let isAfterDrag = false;            /* the click a drag's release makes is none */

    function drawCurrent() {
        for (const button of list.querySelectorAll('.plan-room')) {
            if (button.dataset.key === current)
                button.setAttribute('aria-current', 'true');
            else
                button.removeAttribute('aria-current');
        }
    }

    /* The ghost where the pointer is, in full over a point that takes a drop. */
    function follow(x, y) {
        drag.ghost.style.transform = `translate(${x}px, ${y}px)`;
        setClass(drag.ghost, 'is-over', canDrop(x, y));
    }

    function onMove(event) {
        if (!drag || event.pointerId !== drag.id)
            return;

        if (!drag.ghost) {
            if (Math.hypot(event.clientX - drag.x, event.clientY - drag.y) < DRAG_PX)
                return;
            drag.ghost = h('div', {class: 'plan-ghost', 'aria-hidden': 'true'},
                           h('span', {class: 'plan-ghost-ring'}), h('span', {class: 'plan-ghost-name'}, drag.name));
            document.body.append(drag.ghost);
            document.body.classList.add('is-placing');
        }

        event.preventDefault();
        follow(event.clientX, event.clientY);
    }

    function onUp(event) {
        if (!drag || event.pointerId !== drag.id)
            return;

        const {key, ghost} = drag;
        end();
        if (ghost) {
            isAfterDrag = true;
            setTimeout(() => {
                isAfterDrag = false;
            }, 0);
            onDrop(key, event.clientX, event.clientY);
        }
    }

    function onCancel(event) {
        if (drag && event.pointerId === drag.id)
            end();
    }

    function onKey(event) {
        if (event.key === 'Escape' && drag) {
            event.preventDefault();
            end();
        }
    }

    /* The drag over: its ghost and its listeners gone. */
    function end() {
        if (drag && drag.ghost) {
            drag.ghost.remove();
            document.body.classList.remove('is-placing');
        }
        drag = null;
        window.removeEventListener('pointermove', onMove);
        window.removeEventListener('pointerup', onUp);
        window.removeEventListener('pointercancel', onCancel);
        window.removeEventListener('keydown', onKey, true);
    }

    /* A device's row: pressed, a drag begins; clicked, or Enter on it, it is placed. */
    function unplacedRow() {
        const button = h('button', {type: 'button', class: 'plan-unplaced-row', 'aria-describedby': HINT_ID},
                         h('span', {class: 'plan-room-name'}));

        button.addEventListener('pointerdown', (event) => {
            if (event.button !== 0 || drag)
                return;
            drag = {key: button.dataset.key, name: button.textContent, id: event.pointerId,
                    x: event.clientX, y: event.clientY, ghost: null};
            try {
                button.setPointerCapture(event.pointerId);
            } catch {
                /* a pointer the browser does not know: the window's listeners follow it all the same */
            }
            window.addEventListener('pointermove', onMove);
            window.addEventListener('pointerup', onUp);
            window.addEventListener('pointercancel', onCancel);
            window.addEventListener('keydown', onKey, true);
        });

        button.addEventListener('click', () => {
            if (isAfterDrag)
                return;

            const li = button.parentElement;
            const beside = li.nextElementSibling || li.previousElementSibling;
            onPlace(button.dataset.key);

            if (!button.isConnected) {
                if (beside && beside.isConnected)
                    beside.firstChild.focus();
                else
                    onLeave();
            }
        });

        return h('li', {}, button);
    }

    return {
        elements: [unplaced, list, hint],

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

        /* The devices not on the plan, [{key, name}]; a drag of one whose row goes is ended. */
        drawUnplaced(rows) {
            keyed(unplaced, rows, unplacedRow, (li, row) => {
                li.firstChild.dataset.key = row.key;
                setText(li.firstChild.firstChild, row.name);
            });
            unplaced.hidden = rows.length === 0;

            if (drag && !rows.some((row) => row.key === drag.key))
                end();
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
