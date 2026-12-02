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
   name and a faint grip; the list takes no room while there are none. A row is dragged as
   row-drag.js steps it, by a mouse, a pen or a finger: a ghost of the device follows, a ring
   where its mark would go and its name, in full where canDrop(x, y) says a point of the
   window takes a drop. Let go there, the device is handed to onDrop with that point; Enter
   on a row hands its device to onPlace. A click or a tap places nothing. Once a device is
   placed its row goes, and the focus goes to the row beside it, or, with none left, to
   onLeave; what was placed is said to a screen reader (announce). */

import {h, keyed, setClass, setText, svg} from '../dom.js';
import {dragStep} from '../row-drag.js';

const HINT_ID = 'plan-unplaced-hint';
const HINT = 'Drag it onto the plan to place it there, or press Enter to place it in the middle of the view.';
const GRIP = 'M3 3h.01M7 3h.01M3 8h.01M7 8h.01M3 13h.01M7 13h.01';

export function create({onPick, onDrop, onPlace, onLeave, canDrop}) {
    const list = h('ul', {class: 'plan-rooms', 'aria-label': 'Rooms'});
    const unplaced = h('ul', {class: 'plan-unplaced', 'aria-label': 'Not on the plan', hidden: true});
    const hint = h('p', {id: HINT_ID, hidden: true}, HINT);
    const status = h('p', {class: 'visually-hidden', role: 'status'});
    let current = null;
    let drag = null;                    /* the drag as row-drag.js steps it */
    let pressed = null;                 /* the row's button it began on */
    let ghost = null;

    function drawCurrent() {
        for (const button of list.querySelectorAll('.plan-room')) {
            if (button.dataset.key === current)
                button.setAttribute('aria-current', 'true');
            else
                button.removeAttribute('aria-current');
        }
    }

    /* Where the focus goes once button's device is placed and its row gone: to the row
       beside it, or with none left to onLeave. Found before, as the row goes. */
    function focusAfter(button) {
        const li = button.parentElement;
        const beside = li && (li.nextElementSibling || li.previousElementSibling);

        return () => {
            if (button.isConnected)
                return;
            if (beside && beside.isConnected)
                beside.firstChild.focus();
            else
                onLeave();
        };
    }

    const onMove = (event) => step({type: 'move', id: event.pointerId, x: event.clientX, y: event.clientY,
                                     buttons: event.buttons}, event);
    const onUp = (event) => step({type: 'up', id: event.pointerId, x: event.clientX, y: event.clientY}, event);
    const onCancel = (event) => step({type: 'cancel', id: event.pointerId}, event);
    const onBlur = (event) => step({type: 'blur'}, event);
    const onKey = (event) => {
        if (event.key === 'Escape' && drag) {
            event.preventDefault();
            step({type: 'escape'}, event);
        }
    };

    /* A step of the drag, and what it asks done. */
    function step(event, domEvent) {
        const before = drag;
        const next = dragStep(drag, event);
        drag = next.drag;

        for (const todo of next.todo) {
            switch (todo.do) {
            case 'arm':
                try {
                    pressed.setPointerCapture(todo.id);
                } catch {
                    /* a pointer the browser does not know: the window's listeners follow it all the same */
                }
                window.addEventListener('pointermove', onMove);
                window.addEventListener('pointerup', onUp);
                window.addEventListener('pointercancel', onCancel);
                window.addEventListener('blur', onBlur);
                window.addEventListener('keydown', onKey, true);
                break;
            case 'ghost':
                if (!ghost) {
                    ghost = h('div', {class: 'plan-ghost', 'aria-hidden': 'true'},
                              h('span', {class: 'plan-ghost-ring'}), h('span', {class: 'plan-ghost-name'}, before.name));
                    document.body.append(ghost);
                    document.body.classList.add('is-placing');
                }
                ghost.style.transform = `translate(${todo.x}px, ${todo.y}px)`;
                setClass(ghost, 'is-over', canDrop(todo.x, todo.y));
                domEvent.preventDefault();
                break;
            case 'end':
                if (ghost) {
                    ghost.remove();
                    ghost = null;
                    document.body.classList.remove('is-placing');
                }
                try {
                    if (pressed && pressed.hasPointerCapture && pressed.hasPointerCapture(todo.id))
                        pressed.releasePointerCapture(todo.id);
                } catch {
                    /* let go already */
                }
                window.removeEventListener('pointermove', onMove);
                window.removeEventListener('pointerup', onUp);
                window.removeEventListener('pointercancel', onCancel);
                window.removeEventListener('blur', onBlur);
                window.removeEventListener('keydown', onKey, true);
                break;
            case 'drop': {
                const refocus = focusAfter(pressed);
                if (onDrop(todo.key, todo.x, todo.y))
                    refocus();
                break;
            }
            }
        }

        if (!drag)
            pressed = null;
    }

    /* A device's row: pressed, a drag is armed; Enter places it. */
    function unplacedRow() {
        const grip = svg('svg', {class: 'plan-unplaced-grip', viewBox: '0 0 10 16', 'aria-hidden': 'true'}, svg('path', {d: GRIP}));
        const button = h('button', {type: 'button', class: 'plan-unplaced-row', 'aria-describedby': HINT_ID, title: HINT},
                         h('span', {class: 'plan-room-name'}), grip);

        button.addEventListener('pointerdown', (event) => {
            if (drag)
                return;
            pressed = button;
            step({type: 'down', key: button.dataset.key, name: button.firstChild.textContent, id: event.pointerId,
                  x: event.clientX, y: event.clientY, button: event.button}, event);
            if (!drag)
                pressed = null;
        });

        button.addEventListener('keydown', (event) => {
            if (event.key !== 'Enter' || event.altKey || event.ctrlKey || event.metaKey || event.shiftKey)
                return;
            event.preventDefault();
            const refocus = focusAfter(button);
            onPlace(button.dataset.key);
            refocus();
        });

        return h('li', {}, button);
    }

    return {
        elements: [unplaced, list, hint, status],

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
                step({type: 'cancel', id: drag.id}, null);
        },

        /* Words for a screen reader, as a placement's. */
        announce(text) {
            setText(status, '');
            setText(status, text);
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
