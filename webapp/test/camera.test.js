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
import {WHEEL_BURST_MS, ZOOM_MAX, ZOOM_MIN, between, boxWith, clampCamera, fitCamera, mostSeen, panBy, planPointAt, seenBox, viewOf,
        wheelKind, wheelPixels, zoomAt, zoomFactor} from '../js/camera.js';

const near = (a, b, what) => assert.ok(Math.abs(a - b) < 1e-9, `${what}: ${a} is not ${b}`);
const onCanvas = (view, p) => [view[0] * p[0] + view[4], view[3] * p[1] + view[5]];

test('a box fitted whole, centred, its padding kept on its tighter side', () => {
    const camera = fitCamera([0, 0, 1000, 500], 600, 600, 50);
    assert.deepEqual(camera, {s: 0.5, cx: 500, cy: 250});
    const view = viewOf(camera, 600, 600);
    assert.deepEqual(onCanvas(view, [0, 0]), [50, 175], 'the left edge at the padding');
    assert.deepEqual(onCanvas(view, [1000, 500]), [550, 425]);
});

test('the plan\'s point under a point of the canvas, as the painter places it there', () => {
    const camera = {s: 0.25, cx: 3000, cy: 1200};
    const view = viewOf(camera, 800, 500);
    const p = planPointAt(camera, 130, 420, 800, 500);
    const back = onCanvas(view, p);
    near(back[0], 130, 'x');
    near(back[1], 420, 'y');
    assert.deepEqual(planPointAt(camera, 400, 250, 800, 500), [3000, 1200], 'the canvas\'s middle the camera\'s centre');
});

test('a zoom about a point keeps the plan\'s point under it', () => {
    const camera = {s: 0.5, cx: 500, cy: 250};
    const before = viewOf(camera, 600, 400);
    const p = [(120 - before[4]) / before[0], (80 - before[5]) / before[3]];
    const after = viewOf(zoomAt(camera, 3, 120, 80, 600, 400), 600, 400);
    const [x, y] = onCanvas(after, p);
    near(x, 120, 'x');
    near(y, 80, 'y');
    near(after[0], 1.5, 'the scale');
});

test('a drag moves the plan with the pointer', () => {
    const camera = panBy({s: 2, cx: 100, cy: 100}, 40, -20);
    assert.deepEqual(camera, {s: 2, cx: 80, cy: 110});
});

test('the camera held to its limits: the scale within those of the fit, the centre on the plan', () => {
    const box = [0, 0, 1000, 800];
    assert.equal(clampCamera({s: 100, cx: 10, cy: 10}, box, 1).s, ZOOM_MAX);
    assert.equal(clampCamera({s: 0.01, cx: 10, cy: 10}, box, 1).s, ZOOM_MIN);
    assert.deepEqual(clampCamera({s: 1, cx: -50, cy: 900}, box, 1), {s: 1, cx: 0, cy: 800}, 'never off the plan');
    assert.deepEqual(clampCamera({s: 2, cx: 400, cy: 300}, box, 1), {s: 2, cx: 400, cy: 300}, 'within, as it was');
});

test('between two cameras the scale goes by its ratio, the centre straight', () => {
    const a = {s: 1, cx: 0, cy: 0};
    const b = {s: 4, cx: 100, cy: -100};
    assert.deepEqual(between(a, b, 0), a);
    assert.deepEqual(between(a, b, 1), b);
    assert.deepEqual(between(a, b, 0.5), {s: 2, cx: 50, cy: -50});
});

test('what the camera sees, and the room most of which it shows', () => {
    const seen = seenBox({s: 2, cx: 500, cy: 500}, 400, 200);
    assert.deepEqual(seen, [400, 450, 600, 550]);
    const rooms = [[0, 0, 450, 1000], [450, 0, 2000, 1000], [3000, 0, 4000, 1000]];
    assert.equal(mostSeen(rooms, seen), 1, 'the larger share');
    assert.equal(mostSeen([[3000, 0, 4000, 1000]], seen), -1, 'none in sight');
});

test('a wheel\'s travel in pixels, by lines or pages as a browser counts them', () => {
    assert.deepEqual(wheelPixels({deltaMode: 0, deltaX: 3, deltaY: -7}, 800), {dx: 3, dy: -7});
    assert.deepEqual(wheelPixels({deltaMode: 1, deltaX: 0, deltaY: 3}, 800), {dx: 0, dy: 120});
    assert.deepEqual(wheelPixels({deltaMode: 2, deltaX: 0, deltaY: 1}, 800), {dx: 0, dy: 800});
});

test('a pinch, two fingers and a mouse\'s wheel told apart', () => {
    const at = 1000;
    const wheel = (fields) => Object.assign({deltaMode: 0, deltaX: 0, deltaY: 0, ctrlKey: false, metaKey: false, timeStamp: at}, fields);

    assert.equal(wheelKind(wheel({ctrlKey: true, deltaY: 2.5}), null), 'pinch', 'a pinch comes with Ctrl');
    assert.equal(wheelKind(wheel({ctrlKey: true, deltaY: 100}), null), 'wheel', 'Ctrl and a wheel\'s notch: a wheel\'s zoom');
    assert.equal(wheelKind(wheel({metaKey: true, deltaMode: 1, deltaY: 3}), null), 'wheel', 'Cmd and a wheel by lines');
    assert.equal(wheelKind(wheel({deltaMode: 1, deltaY: 3}), null), 'wheel', 'lines: a mouse');
    assert.equal(wheelKind(wheel({deltaX: 1.5, deltaY: 4}), null), 'pan', 'travel across: a trackpad');
    assert.equal(wheelKind(wheel({deltaY: 4, wheelDeltaY: -12}), null), 'pan', 'three times its travel: a trackpad');
    assert.equal(wheelKind(wheel({deltaY: 100, wheelDeltaY: -120}), null), 'wheel', 'a notch: a wheel');
    assert.equal(wheelKind(wheel({deltaY: 100}), null), 'wheel', 'no old field: a whole step');
    assert.equal(wheelKind(wheel({deltaY: 7.25}), null), 'pan', 'no old field: a fine one');

    const last = {kind: 'pan', at: at - WHEEL_BURST_MS / 2};
    assert.equal(wheelKind(wheel({deltaY: 100}), last), 'pan', 'a glide of the same gesture');
    assert.equal(wheelKind(wheel({deltaY: 100}), {kind: 'pan', at: at - WHEEL_BURST_MS}), 'wheel', 'a gesture of its own');
    assert.equal(wheelKind(wheel({deltaY: 7.25}), {kind: 'pinch', at}), 'pan', 'Ctrl let go: no longer a pinch');
});

test('a pinch zooms finer than a wheel, and both ways', () => {
    assert.ok(zoomFactor('pinch', -10) > 1, 'fingers apart: closer');
    assert.ok(zoomFactor('wheel', 100) < 1, 'wheel towards the user: further');
    near(zoomFactor('pinch', 10) * zoomFactor('pinch', -10), 1, 'undone');
    assert.ok(zoomFactor('pinch', -10) > zoomFactor('wheel', -10));
});

test('a pin far off the plan stays in reach: the centre held to the plan and the marks\' places, the zoom to the plan', () => {
    const plan = [2000, 2000, 60000, 77000];
    const far = [95000, 30000];
    const reach = boxWith(plan, [[30000, 40000], far]);
    assert.deepEqual(reach, [2000, 2000, 95000, 77000]);
    assert.deepEqual(boxWith(plan, []), plan, 'no marks: the plan');
    assert.equal(clampCamera({s: 0.02, cx: far[0], cy: far[1]}, plan, 0.02).cx, 60000, 'held to the plan alone, never there');
    const there = clampCamera({s: 0.02, cx: far[0], cy: far[1]}, reach, 0.02);
    assert.deepEqual([there.cx, there.cy], far, 'held to the reach, the camera looks at it');
    assert.equal(clampCamera({s: 1, cx: 0, cy: 0}, reach, 0.02).s, 0.02 * ZOOM_MAX, 'its zoom still the plan\'s fit\'s');
});
