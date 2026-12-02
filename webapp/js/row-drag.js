/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A row of the devices not on the plan dragged onto it, as steps without a browser: each
   step takes the drag as it stands, null for none, and an event, and gives the drag after
   it and what to do, in order. Pure.

   Events: {type: 'down', key, name, id, x, y, button}, a press on a row; {type: 'move', id,
   x, y, buttons}; {type: 'up', id, x, y}; {type: 'cancel', id}, the browser taking the
   gesture; {type: 'escape'}; {type: 'blur'}, the window losing the focus; {type: 'click'}.
   Things to do: {do: 'arm', id}, the pointer followed; {do: 'ghost', x, y}, a ghost shown
   where the pointer is; {do: 'end', id}, the ghost and the pointer let go; {do: 'drop', key,
   x, y}, the row's device handed on where it was let go.

   A press of the main button arms a drag; one that moves DRAG_PX or more shows its ghost and
   it follows. Let go after it moved, the device is dropped there; before, nothing is.
   Escape, a cancel, the window's blur, or a move with no button held, a release the window
   never heard, ends it with nothing dropped. A click places nothing: a row is placed by a
   drag, or by Enter, which is not a step of a drag. */

export const DRAG_PX = 6;               /* a press that moves less is no drag */

export function dragStep(drag, event) {
    const same = drag && event.id === drag.id;

    switch (event.type) {
    case 'down':
        if (drag || event.button !== 0)
            return {drag, todo: []};
        return {drag: {key: event.key, name: event.name, id: event.id, x: event.x, y: event.y, isMoving: false},
                todo: [{do: 'arm', id: event.id}]};

    case 'move':
        if (!same)
            return {drag, todo: []};
        if (event.buttons === 0)
            return {drag: null, todo: [{do: 'end', id: drag.id}]};
        if (!drag.isMoving && Math.hypot(event.x - drag.x, event.y - drag.y) < DRAG_PX)
            return {drag, todo: []};
        return {drag: {...drag, isMoving: true}, todo: [{do: 'ghost', x: event.x, y: event.y}]};

    case 'up':
        if (!same)
            return {drag, todo: []};
        return {drag: null, todo: [{do: 'end', id: drag.id},
                                   ...(drag.isMoving ? [{do: 'drop', key: drag.key, x: event.x, y: event.y}] : [])]};

    case 'cancel':
        return same ? {drag: null, todo: [{do: 'end', id: drag.id}]} : {drag, todo: []};

    case 'escape':
    case 'blur':
        return drag ? {drag: null, todo: [{do: 'end', id: drag.id}]} : {drag, todo: []};

    default:
        return {drag, todo: []};
    }
}
