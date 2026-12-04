/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Pure: a colour, written '#rrggbb', in OKLab and back, so a colour mixed or made darker
   keeps its hue and looks as bright as its lightness says. */

export function hex(rgb) {
    return '#' + rgb.map((c) => Math.round(c).toString(16).padStart(2, '0')).join('');
}

export function parse(colour) {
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

/* sRGB of 0 to 255 to OKLab, [L, a, b]. */
export function oklab(rgb) {
    const [r, g, b] = rgb.map(toLinear);
    const l = Math.cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const m = Math.cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const s = Math.cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return [0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s];
}

/* OKLab to sRGB of 0 to 255, each channel held to its range. */
export function rgbOf(lab) {
    const l = Math.pow(lab[0] + 0.3963377774 * lab[1] + 0.2158037573 * lab[2], 3);
    const m = Math.pow(lab[0] - 0.1055613458 * lab[1] - 0.0638541728 * lab[2], 3);
    const s = Math.pow(lab[0] - 0.0894841775 * lab[1] - 1.2914855480 * lab[2], 3);
    return [4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s].map(fromLinear);
}

/* A colour's lightness, chroma and hue in radians: OKLab in polar form. */
export function lchOf(colour) {
    const [l, a, b] = oklab(parse(colour));
    return [l, Math.hypot(a, b), Math.atan2(b, a)];
}

export function colourOfLch([l, c, h]) {
    return hex(rgbOf([l, c * Math.cos(h), c * Math.sin(h)]));
}

/* How far apart two colours look: their distance in OKLab, about 0.02 the least an eye
   tells apart side by side. */
export function distance(a, b) {
    const p = oklab(parse(a));
    const q = oklab(parse(b));
    return Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
}
