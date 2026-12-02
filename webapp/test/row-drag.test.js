/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {DRAG_PX, dragStep} from '../js/row-drag.js';

/* The steps of events from no drag: every thing to do, in order, and the drag after them. */
function run(events) {
    let drag = null;
    const todo = [];
    for (const event of events) {
        const next = dragStep(drag, event);
        drag = next.drag;
        todo.push(...next.todo);
    }
    return {drag, todo};
}

const down = {type: 'down', key: 'f0d1b8be240ad56a', name: 'Garden plug', id: 3, x: 100, y: 50, button: 0};
const move = (x, y, buttons = 1) => ({type: 'move', id: 3, x, y, buttons});

test('a row pressed and dragged onto the plan drops its device where it is let go', () => {
    const {drag, todo} = run([down, move(102, 51), move(300, 200), {type: 'up', id: 3, x: 310, y: 205}]);
    assert.equal(drag, null);
    assert.deepEqual(todo, [{do: 'arm', id: 3}, {do: 'ghost', x: 300, y: 200}, {do: 'end', id: 3},
                            {do: 'drop', key: 'f0d1b8be240ad56a', x: 310, y: 205}],
                     'a move under DRAG_PX shows nothing; the ghost let go before the drop');
    assert.ok(Math.hypot(2, 1) < DRAG_PX);
});

test('a press let go where it began, and a click, place nothing', () => {
    const {todo} = run([down, move(101, 50), {type: 'up', id: 3, x: 101, y: 50}, {type: 'click'}]);
    assert.deepEqual(todo, [{do: 'arm', id: 3}, {do: 'end', id: 3}]);
    assert.deepEqual(run([{type: 'click'}]).todo, [], 'a tap on a row is no placing');
});

test('Escape, a cancel, the window\'s blur or a move with no button end a drag with nothing dropped', () => {
    const up = {type: 'up', id: 3, x: 300, y: 200};
    for (const ending of [{type: 'escape'}, {type: 'cancel', id: 3}, {type: 'blur'}, move(305, 205, 0)]) {
        const {drag, todo} = run([down, move(300, 200), ending, up, {type: 'click'}]);
        assert.equal(drag, null, ending.type);
        assert.deepEqual(todo, [{do: 'arm', id: 3}, {do: 'ghost', x: 300, y: 200}, {do: 'end', id: 3}],
                         ending.type + ': the release after it drops nothing');
    }
});

test('another pointer, another button or a second press leave the drag as it is', () => {
    assert.deepEqual(run([{...down, button: 2}]), {drag: null, todo: []}, 'a context click arms nothing');
    const {drag, todo} = run([down, {...down, id: 4}, {type: 'move', id: 4, x: 400, y: 400, buttons: 1},
                              {type: 'up', id: 4, x: 400, y: 400}, {type: 'cancel', id: 4}]);
    assert.equal(drag.id, 3);
    assert.deepEqual(todo, [{do: 'arm', id: 3}]);
});
