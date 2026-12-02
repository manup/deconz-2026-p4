/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Where a plan is seen from: a camera, {s, cx, cy}, its scale in canvas pixels to a unit of
   the plan and the plan's point at the canvas's centre; what a pinch, a wheel, a drag or a
   key does to it, and what it sees. Pure: no DOM, no clock.

   The scale is held between ZOOM_MIN and ZOOM_MAX times the one that fits the whole plan,
   and the centre within the plan's box, so the plan is never lost off the canvas. */

export const ZOOM_MIN = 0.5;
export const ZOOM_MAX = 12;
export const WHEEL_BURST_MS = 300;      /* wheel events closer than this are one gesture */
const LINE_PX = 40;                     /* a wheel's line, as a browser that counts lines gives it */

/* The camera that shows box, [x0, y0, x1, y1], whole on a canvas w by h, pad pixels free
   around it. */
export function fitCamera(box, w, h, pad) {
    const bw = Math.max(1, box[2] - box[0]);
    const bh = Math.max(1, box[3] - box[1]);
    return {s: Math.max(1e-9, Math.min((w - 2 * pad) / bw, (h - 2 * pad) / bh)),
            cx: (box[0] + box[2]) / 2, cy: (box[1] + box[3]) / 2};
}

/* The plan's frame to the canvas's, as the painter takes it. */
export function viewOf(camera, w, h) {
    return [camera.s, 0, 0, camera.s, w / 2 - camera.cx * camera.s, h / 2 - camera.cy * camera.s];
}

/* The camera held to its limits: its scale within those of fitScale, the scale that shows
   the whole plan, its centre within box. */
export function clampCamera(camera, box, fitScale) {
    const s = Math.min(fitScale * ZOOM_MAX, Math.max(fitScale * ZOOM_MIN, camera.s));
    return {s, cx: Math.min(box[2], Math.max(box[0], camera.cx)), cy: Math.min(box[3], Math.max(box[1], camera.cy))};
}

/* box, [x0, y0, x1, y1], grown to hold each of points, [x, y]. */
export function boxWith(box, points) {
    const out = [...box];
    for (const [x, y] of points) {
        out[0] = Math.min(out[0], x);
        out[1] = Math.min(out[1], y);
        out[2] = Math.max(out[2], x);
        out[3] = Math.max(out[3], y);
    }
    return out;
}

/* The plan's point under the canvas's point (x, y), on a canvas w by h. */
export function planPointAt(camera, x, y, w, h) {
    return [camera.cx + (x - w / 2) / camera.s, camera.cy + (y - h / 2) / camera.s];
}

/* Scaled by factor about the canvas's point (x, y), which keeps the plan's point under it. */
export function zoomAt(camera, factor, x, y, w, h) {
    const s = camera.s * factor;
    const px = camera.cx + (x - w / 2) / camera.s;
    const py = camera.cy + (y - h / 2) / camera.s;
    return {s, cx: px - (x - w / 2) / s, cy: py - (y - h / 2) / s};
}

/* Moved with a drag of (dx, dy) canvas pixels: the plan follows the pointer. */
export function panBy(camera, dx, dy) {
    return {s: camera.s, cx: camera.cx - dx / camera.s, cy: camera.cy - dy / camera.s};
}

/* A camera k of the way from a to b, k from 0 to 1 and eased by the caller: the scale by its
   ratio, so a zoom feels even, the centre straight. */
export function between(a, b, k) {
    return {s: a.s * Math.pow(b.s / a.s, k), cx: a.cx + (b.cx - a.cx) * k, cy: a.cy + (b.cy - a.cy) * k};
}

/* The plan's box the camera sees on a canvas w by h. */
export function seenBox(camera, w, h) {
    const hw = w / 2 / camera.s;
    const hh = h / 2 / camera.s;
    return [camera.cx - hw, camera.cy - hh, camera.cx + hw, camera.cy + hh];
}

/* Of boxes, the index of the one most of which the seen box shows, by area; -1 when it
   shows none. */
export function mostSeen(boxes, seen) {
    let best = -1;
    let bestArea = 0;

    boxes.forEach((b, i) => {
        const w = Math.min(b[2], seen[2]) - Math.max(b[0], seen[0]);
        const h = Math.min(b[3], seen[3]) - Math.max(b[1], seen[1]);
        if (w > 0 && h > 0 && w * h > bestArea) {
            best = i;
            bestArea = w * h;
        }
    });

    return best;
}

/* A wheel event's vertical and horizontal travel in pixels, however the browser counts. */
export function wheelPixels(event, pageHeight) {
    const unit = event.deltaMode === 1 ? LINE_PX : event.deltaMode === 2 ? pageHeight : 1;
    return {dx: event.deltaX * unit, dy: event.deltaY * unit};
}

/* What a wheel event is: 'pinch', a trackpad's pinch, which browsers send as a wheel with
   Ctrl held; 'pan', two fingers on a trackpad; 'wheel', a mouse's wheel, with Ctrl or Cmd
   held or not. A trackpad and a wheel are told apart as well as browsers allow: a wheel
   counted in lines or pages is a mouse's; travel across is a trackpad's; where the browser
   gives the old wheelDeltaY, a trackpad's is three times its travel, a wheel's is not; else
   a whole step of 50 pixels or more is a wheel's, as is one with Ctrl held, a pinch's steps
   being fine. An event within WHEEL_BURST_MS of the last, last {kind, at}, is of its
   gesture, so a trackpad's glide is never taken for a wheel. */
export function wheelKind(event, last) {
    const isStep = event.deltaMode !== 0 || (Number.isInteger(event.deltaY) && Math.abs(event.deltaY) >= 50);

    if (event.ctrlKey || event.metaKey)
        return isStep ? 'wheel' : 'pinch';

    if (last && last.kind !== 'pinch' && event.timeStamp - last.at < WHEEL_BURST_MS)
        return last.kind;

    if (event.deltaMode !== 0)
        return 'wheel';

    if (event.deltaX !== 0)
        return 'pan';

    if (typeof event.wheelDeltaY === 'number' && event.wheelDeltaY !== 0)
        return event.wheelDeltaY === -3 * event.deltaY ? 'pan' : 'wheel';

    return isStep ? 'wheel' : 'pan';
}

/* The factor a zoom by wheel travel dy pixels scales by, a pinch's finer than a wheel's. */
export function zoomFactor(kind, dy) {
    return Math.exp(-dy * (kind === 'pinch' ? 0.01 : 0.002));
}
