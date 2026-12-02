/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A pose painted on a 2D canvas, and a point hit-tested on what was painted. A file names
   its colours by number; the theme says what each looks like. `view` maps the file's
   tenths of a millimetre to the canvas's pixels. */

import {IDENTITY, lengthOf, multiply} from './grph-pose.js';

/* The colours a file's numbers name, the page's own tokens (css/app.css): 0 and 1 ink, 2
   muted, 3 a hairline, 4 the page, 5 the amber, 6 ok, 7 ochre, 8 err, 9 the well. A ramp
   from its first stop to its last: 1 a temperature's, cold to warm; 2 humidity's, dry to
   wet; 3 light's, dark to bright. The page reads its tokens from its stylesheet; these are
   for a picture made without one, the CLI's. A line of width 0 is a hairline, the theme's
   `hairline` of the canvas's pixels wide, 1 when it names none. */
export const THEME_LIGHT = {
    colours: ['#161719', '#161719', '#45474c', '#c4c2bb', '#f2f1ed', '#f8c448', '#1b7340', '#8a5a00', '#b3261e',
              '#e4e3de'],
    ramps: [null, ['#3b6fb6', '#5fb0c9', '#e9c25a', '#d9572b'], ['#d8c9a3', '#7fb2c9', '#2f6f9f'],
            ['#57554f', '#c8b25a', '#ffe36e']],
    font: 'system-ui, sans-serif',
};

export const THEME_DARK = {
    colours: ['#f4f4f2', '#f4f4f2', '#a8aaae', '#3a3c42', '#161719', '#f8c448', '#4eca7a', '#f8c448', '#ff6b6b',
              '#26272b'],
    ramps: THEME_LIGHT.ramps,
    font: THEME_LIGHT.font,
};

/* The theme a device that does not answer is drawn in: every ink, the amber, ok, ochre and
   err its faint ink, a ramp its faint ink alone; the page, the hairline and the well kept,
   so its face still covers what is under it. `faint` the page's, the theme's muted ink
   when it names none. */
export function mutedTheme(theme) {
    const faint = theme.faint || theme.colours[2];
    const kept = new Set([3, 4, 9]);
    return {...theme, colours: theme.colours.map((c, i) => (kept.has(i) ? c : faint)), ramps: theme.ramps.map((r) => r && [faint])};
}

/* Items in their order cut where predicate's answer changes: [{is, items}], each run's
   answer and its items; none for none. */
export function runsBy(items, predicate) {
    const runs = [];

    for (const item of items) {
        const is = Boolean(predicate(item));
        if (runs.length === 0 || runs[runs.length - 1].is !== is)
            runs.push({is, items: []});
        runs[runs.length - 1].items.push(item);
    }

    return runs;
}

function hex(rgb) {
    return '#' + rgb.map((c) => Math.round(c).toString(16).padStart(2, '0')).join('');
}

function parse(colour) {
    return [1, 3, 5].map((i) => parseInt(colour.slice(i, i + 2), 16));
}

function toLinear(c) {
    const v = c / 255;
    return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
}

function fromLinear(v) {
    const c = v <= 0.0031308 ? 12.92 * v : 1.055 * Math.pow(v, 1 / 2.4) - 0.055;
    return Math.min(255, Math.max(0, c * 255));
}

/* sRGB to OKLab and back, so a ramp's middle is as bright and as clear as its ends. */
function oklab(rgb) {
    const [r, g, b] = rgb.map(toLinear);
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return [0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s];
}

function rgbOf(lab) {
    const l = Math.pow(lab[0] + 0.3963377774 * lab[1] + 0.2158037573 * lab[2], 3);
    const m = Math.pow(lab[0] - 0.1055613458 * lab[1] - 0.0638541728 * lab[2], 3);
    const s = Math.pow(lab[0] - 0.0894841775 * lab[1] - 1.2914855480 * lab[2], 3);
    return [4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s].map(fromLinear);
}

/* The colour at `place` of 0 to 1 along a ramp's stops, mixed in OKLab. */
export function rampColour(stops, place) {
    if (!stops || stops.length === 0)
        return null;

    if (stops.length === 1)
        return stops[0];

    const at = Math.min(1, Math.max(0, place)) * (stops.length - 1);
    const i = Math.min(stops.length - 2, Math.floor(at));
    const f = at - i;
    const a = oklab(parse(stops[i]));
    const b = oklab(parse(stops[i + 1]));
    return hex(rgbOf(a.map((c, k) => c + (b[k] - c) * f)));
}

export function colourOf(colour, theme) {
    if (!colour)
        return null;

    if (colour.rgb)
        return hex(colour.rgb);

    if (colour.ramp !== undefined)
        return rampColour(theme.ramps[colour.ramp], colour.place);

    return theme.colours[colour.index] || theme.colours[0];
}

/* A canvas path of segments, in their frame; a closed path's every outline closed. */
export function pathOf(segments, closed) {
    const p = new Path2D();
    let started = false;

    for (const s of segments) {
        if (s.type === 'M') {
            if (closed && started)
                p.closePath();
            p.moveTo(s.x, s.y);
            started = true;
        } else if (s.type === 'L')
            p.lineTo(s.x, s.y);
        else if (s.type === 'A')
            p.arc(s.cx, s.cy, s.r, s.a0, s.a1, !s.cw);
        else if (s.type === 'C')
            p.bezierCurveTo(s.x1, s.y1, s.x2, s.y2, s.x, s.y);
    }

    if (closed)
        p.closePath();

    return p;
}

function scaleOf(m) {
    return Math.sqrt(Math.abs(m[0] * m[3] - m[1] * m[2])) || 1;
}

const hatches = new Map();

function hatch(ctx, colour) {
    if (!hatches.has(colour)) {
        const tile = new OffscreenCanvas(8, 8);
        const t = tile.getContext('2d');
        t.strokeStyle = colour;
        t.lineWidth = 1;
        t.beginPath();
        t.moveTo(-2, 10);
        t.lineTo(10, -2);
        t.moveTo(-2, 2);
        t.lineTo(2, -2);
        t.moveTo(6, 10);
        t.lineTo(10, 6);
        t.stroke();
        hatches.set(colour, tile);
    }

    return ctx.createPattern(hatches.get(colour), 'repeat');
}

/* A glow fades from its colour at the middle of its path's box to nothing at its edge. */
function fillStyle(ctx, op, kind, colour) {
    if (kind === 'hatched')
        return hatch(ctx, colour);

    if (kind !== 'glow')
        return colour;

    const box = boundsOf([{...op, matrix: IDENTITY, clips: [], style: {...op.style, width: 0}}]);
    const cx = (box[0] + box[2]) / 2;
    const cy = (box[1] + box[3]) / 2;
    const r = Math.max(box[2] - box[0], box[3] - box[1]) / 2;
    const gradient = ctx.createRadialGradient(cx, cy, 0, cx, cy, Math.max(r, 1));
    gradient.addColorStop(0, colour);
    gradient.addColorStop(0.55, colour + 'aa');
    gradient.addColorStop(1, colour + '00');
    return gradient;
}

function clip(ctx, view, clips) {
    for (const c of clips) {
        const m = multiply(view, c.matrix);
        ctx.setTransform(m[0], m[1], m[2], m[3], m[4], m[5]);
        ctx.clip(pathOf(c.segments, true));
    }
}

/* The lines of a label broken at its max width, in its frame. */
function lines(ctx, text, maxWidth) {
    if (!(maxWidth > 0))
        return text.split('\n');

    const out = [];

    for (const paragraph of text.split('\n')) {
        let line = '';
        for (const word of paragraph.split(' ')) {
            const next = line ? line + ' ' + word : word;
            if (line && ctx.measureText(next).width > maxWidth) {
                out.push(line);
                line = word;
            } else {
                line = next;
            }
        }
        out.push(line);
    }

    return out;
}

function paintPath(ctx, op, m, theme) {
    const style = op.style;
    const path = pathOf(op.segments, op.closed);
    const fill = style.fillKind === 'none' ? null : colourOf(style.fill, theme);

    if (fill) {
        ctx.fillStyle = fillStyle(ctx, op, style.fillKind, fill);
        ctx.fill(path);
    }

    const stroke = colourOf(style.stroke, theme);

    if (!stroke || style.line === 'none')
        return;

    const scale = scaleOf(m);
    const width = style.width > 0 ? style.width : (theme.hairline || 1) / scale;
    ctx.lineWidth = width;
    ctx.strokeStyle = stroke;
    ctx.lineCap = style.cap;
    ctx.lineJoin = style.join;

    const [from, to] = op.trim;
    const pattern = style.line === 'dashed' ? [width * 4, width * 3] : style.line === 'dotted' ? [0, width * 2] : null;

    if (style.line === 'dotted')
        ctx.lineCap = 'round';

    if (from > 0 || to < 1) {
        if (to <= from)
            return;
        const length = lengthOf(op.segments, op.closed);
        ctx.setLineDash(trimmed(pattern, (to - from) * length, length));
        ctx.lineDashOffset = -from * length;
    } else if (pattern) {
        ctx.setLineDash(pattern);
    }

    ctx.stroke(path);
    ctx.setLineDash([]);
    ctx.lineDashOffset = 0;
}

/* A dash array that draws `pattern` along `shown` of a path's `length` and nothing after:
   a dashed swing still dashed while its trim grows. Solid past 1000 dashes. */
function trimmed(pattern, shown, length) {
    const period = pattern ? pattern[0] + pattern[1] : 0;

    if (!pattern || period <= 0 || shown / period > 1000)
        return [shown, length * 2];

    const out = [];
    let at = 0;

    while (at + period < shown) {
        out.push(pattern[0], pattern[1]);
        at += period;
    }

    out.push(Math.min(pattern[0], shown - at), length * 2);
    return out;
}

function paintText(ctx, op, theme) {
    ctx.fillStyle = colourOf(op.colour, theme);
    ctx.font = `${op.weight || 400} ${op.size}px ${theme.font}`;
    ctx.textBaseline = 'top';
    ctx.textAlign = op.align === 'centre' ? 'center' : op.align;

    lines(ctx, op.text, op.maxWidth).forEach((line, i) => ctx.fillText(line, op.x, op.y + i * op.size * 1.25));
}

/* Paints `ops` on `ctx`; `view` the file's frame to the canvas's pixels. */
export function paint(ctx, ops, view, theme) {
    for (const op of ops) {
        if (op.opacity <= 0)
            continue;

        ctx.save();
        clip(ctx, view, op.clips);

        const m = multiply(view, op.matrix);
        ctx.setTransform(m[0], m[1], m[2], m[3], m[4], m[5]);
        ctx.globalAlpha = Math.min(1, op.opacity);

        if (op.kind === 'path')
            paintPath(ctx, op, m, theme);
        else if (op.kind === 'text')
            paintText(ctx, op, theme);

        ctx.restore();
    }
}

function inClips(ctx, view, clips, x, y) {
    return clips.every((c) => {
        const m = multiply(view, c.matrix);
        ctx.setTransform(m[0], m[1], m[2], m[3], m[4], m[5]);
        return ctx.isPointInPath(pathOf(c.segments, true), x, y);
    });
}

/* Whether the canvas's point (x, y) is on what `op` painted: a path's fill or its stroke,
   widened to 8 pixels; a label's box of its lines. */
function isOn(ctx, op, view, x, y, theme) {
    const m = multiply(view, op.matrix);
    ctx.setTransform(m[0], m[1], m[2], m[3], m[4], m[5]);

    if (op.kind === 'path') {
        const path = pathOf(op.segments, op.closed);
        ctx.lineWidth = Math.max(op.style.width, 8 / scaleOf(m));
        return (op.style.fillKind !== 'none' && ctx.isPointInPath(path, x, y)) || ctx.isPointInStroke(path, x, y);
    }

    ctx.font = `${op.weight || 400} ${op.size}px ${theme.font}`;
    const rows = lines(ctx, op.text, op.maxWidth);
    const w = Math.max(...rows.map((r) => ctx.measureText(r).width));
    const x0 = op.align === 'centre' ? op.x - w / 2 : op.align === 'right' ? op.x - w : op.x;
    const box = new Path2D();
    box.rect(x0, op.y, w, rows.length * op.size * 1.25);
    return ctx.isPointInPath(box, x, y);
}

/* The topmost op painted at the canvas's point (x, y), inside its clips and not
   transparent: {id, kind, groups, instance}, so a gesture on a group or an instance is
   found by the groups around the op and the instances it was drawn through; null when
   none. */
export function hitTest(ctx, ops, view, x, y, theme) {
    for (let i = ops.length - 1; i >= 0; i--) {
        const op = ops[i];

        if (op.opacity <= 0)
            continue;

        ctx.save();
        const hit = inClips(ctx, view, op.clips, x, y) && isOn(ctx, op, view, x, y, theme);
        ctx.restore();

        if (hit)
            return {id: op.id, kind: op.kind, groups: op.groups, instance: op.instance};
    }

    return null;
}

/* The angles an arc's box is made of: its ends and 16 steps a quarter between them,
   placed one by one, so its box holds under any turn or skew of its frame. */
function arcAngles(s) {
    let to = s.a1;

    if (s.cw && to < s.a0)
        to += 2 * Math.PI;
    if (!s.cw && to > s.a0)
        to -= 2 * Math.PI;

    const steps = Math.max(1, Math.ceil(Math.abs(to - s.a0) / (Math.PI / 32)));
    return Array.from({length: steps + 1}, (_, i) => s.a0 + (to - s.a0) * (i / steps));
}

/* The box of segments placed by `m`, widened by `pad`: [x0, y0, x1, y1]. */
function boxOf(m, segments, pad) {
    let box = null;

    const add = (x, y) => {
        const px = m[0] * x + m[2] * y + m[4];
        const py = m[1] * x + m[3] * y + m[5];
        box = box ? [Math.min(box[0], px), Math.min(box[1], py), Math.max(box[2], px), Math.max(box[3], py)] :
            [px, py, px, py];
    };

    for (const s of segments) {
        if (s.type === 'A') {
            for (const a of arcAngles(s)) {
                add(s.cx + (s.r + pad) * Math.cos(a), s.cy + (s.r + pad) * Math.sin(a));
                add(s.cx + Math.max(0, s.r - pad) * Math.cos(a), s.cy + Math.max(0, s.r - pad) * Math.sin(a));
            }
        } else {
            add(s.x - pad, s.y - pad);
            add(s.x + pad, s.y + pad);
            if (s.type === 'C') {
                add(s.x1, s.y1);
                add(s.x2, s.y2);
            }
        }
    }

    return box;
}

/* The box of `ops` in the file's frame: [x0, y0, x1, y1], each op's within its clips;
   null when they paint nothing. A label's width is guessed at 0.6 of its size a letter. */
export function boundsOf(ops) {
    let box = null;

    for (const op of ops) {
        let b = null;

        if (op.kind === 'text') {
            const w = op.maxWidth > 0 ? op.maxWidth : op.text.length * op.size * 0.6;
            const x0 = op.align === 'centre' ? op.x - w / 2 : op.align === 'right' ? op.x - w : op.x;
            b = boxOf(op.matrix, [{type: 'M', x: x0, y: op.y}, {type: 'L', x: x0 + w, y: op.y + op.size * 1.25}], 0);
        } else {
            b = boxOf(op.matrix, op.segments, op.style.width / 2);
        }

        for (const c of op.clips) {
            const cb = boxOf(c.matrix, c.segments, 0);
            if (b && cb)
                b = [Math.max(b[0], cb[0]), Math.max(b[1], cb[1]), Math.min(b[2], cb[2]), Math.min(b[3], cb[3])];
        }

        if (b && b[0] <= b[2] && b[1] <= b[3])
            box = box ? [Math.min(box[0], b[0]), Math.min(box[1], b[1]), Math.max(box[2], b[2]), Math.max(box[3], b[3])] : b;
    }

    return box;
}

/* The view that fits `box` into a canvas of w × h pixels with a margin of `pad` pixels. */
export function fit(box, w, h, pad) {
    const bw = Math.max(1, box[2] - box[0]);
    const bh = Math.max(1, box[3] - box[1]);
    const s = Math.min((w - 2 * pad) / bw, (h - 2 * pad) / bh);
    return [s, 0, 0, s, (w - bw * s) / 2 - box[0] * s, (h - bh * s) / 2 - box[1] * s];
}
