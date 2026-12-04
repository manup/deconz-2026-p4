/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Pure: a colour theme, the look a home's plans and the page take, light and dark. A theme
   file (webapp/themes/) names the page's tokens for each mode, the ramps' stops for each,
   and its materials, each by one colour: a material's edge and shade are made from it in
   OKLab, and its dark colour by keeping its hue and lowering its lightness, unless the file
   gives them. Any token the file names stands over what is made. Resolved, a theme is the
   tokens of each mode as a stylesheet sets them on the page, and as a graphic's colour
   numbers name them. A theme may name a drawing style, the graphics it is drawn with; none
   is the library's own. Nothing is refused: closePairs says which roles look too alike. */

import {colourOfLch, distance, lchOf} from './colour.js';

export const COLOUR_THEMES = ['clear', 'homely', 'playful'];
export const COLOUR_THEME_STORAGE = 'p4.colourTheme';
export const COLOUR_THEME_CSS_STORAGE = 'p4.colourTheme.css';
export const COLOUR_THEME_STYLE_STORAGE = 'p4.colourTheme.style';

/* The page's own tokens, css/app.css's. */
export const PAGE_TOKENS = ['page', 'well', 'hair', 'hair-strong', 'line', 'rule', 'ink', 'muted', 'faint', 'fill', 'amber',
                            'amber-edge', 'ochre', 'ok', 'err'];

export const MATERIALS = ['furniture', 'furniture-second', 'textile', 'floor', 'tile', 'stone', 'wall', 'foliage', 'pot', 'metal',
                          'glass', 'ceramic'];

const PHYSICAL = ['info', 'cool', 'warm', 'water'];
const CATEGORIES = [1, 2, 3, 4, 5, 6, 7, 8].map((n) => 'category-' + n);
const PARTS = ['', '-edge', '-shade'];

/* Each colour number a graphic names and the token that colours it: the page's ten, the
   physical roles from 10, the categories from 20, and the materials from 40, three each. */
export const COLOUR_NUMBERS = new Map([
    ...['ink', 'ink', 'muted', 'hair-strong', 'page', 'amber', 'ok', 'ochre', 'err', 'well'].map((t, i) => [i, t]),
    ...PHYSICAL.map((t, i) => [10 + i, t]),
    ...CATEGORIES.map((t, i) => [20 + i, t]),
    ...MATERIALS.flatMap((m, i) => PARTS.map((part, k) => [40 + 3 * i + k, m + part])),
]);

/* A ramp's number and its token's name, 'ramp-' and it. */
export const RAMPS = [null, 'temperature', 'humidity', 'light'];

const EDGE_STEP = 0.2;           /* an edge's lightness from its surface's, towards the ink */
const SHADE_STEP = 0.06;
const EDGE_CHROMA = 0.85;
const SHADE_CHROMA = 0.92;
const DARK_FLOOR = 0.12;         /* a dark surface's lightness: DARK_FLOOR + DARK_SCALE × the light one's */
const DARK_SCALE = 0.45;
const DARK_CHROMA = 0.8;
const CLOSE = 0.06;              /* two roles nearer than this in OKLab are hard to tell apart */

const clampL = (l) => Math.min(0.98, Math.max(0.1, l));

function step(colour, by, chroma) {
    const [l, c, h] = lchOf(colour);
    return colourOfLch([clampL(l + by), c * chroma, h]);
}

/* A light surface's colour on a dark page: its hue kept, its lightness lowered. */
export function darkOf(colour) {
    const [l, c, h] = lchOf(colour);
    return colourOfLch([DARK_FLOOR + DARK_SCALE * l, c * DARK_CHROMA, h]);
}

/* A material's three colours in a mode from its surface: the edge and the shade towards
   the ink, darker on a light page and lighter on a dark one, a little less chroma. */
export function materialOf(surface, mode) {
    const toInk = mode === 'dark' ? 1 : -1;
    return {surface, edge: step(surface, toInk * EDGE_STEP, EDGE_CHROMA), shade: step(surface, toInk * SHADE_STEP, SHADE_CHROMA)};
}

/* A material as a file gives it in a mode: '#rrggbb', or {light, dark}, each a colour or
   {surface, edge, shade}; what it leaves out made. */
function materialIn(given, mode) {
    const byMode = typeof given === 'string' ? {light: given} : given || {};
    const asParts = (v) => (typeof v === 'string' ? {surface: v} : v || {});
    const light = asParts(byMode.light);
    const own = mode === 'dark' ? asParts(byMode.dark) : light;
    const surface = own.surface || (mode === 'dark' && light.surface ? darkOf(light.surface) : null);

    if (!surface)
        return null;

    return {...materialOf(surface, mode), ...own, surface};
}

/* A theme file resolved: {name, style, light, dark}, each mode's tokens by name, a ramp's as
   its stops, `style` its drawing style or ''; `base`, a resolved theme, gives the tokens the
   file leaves out, never its style. */
export function resolveTheme(file, base) {
    const out = {name: file.name || '', style: isStyleName(file.style) ? file.style : '', light: {}, dark: {}};

    for (const mode of ['light', 'dark']) {
        const tokens = {...(base ? base[mode] : {})};

        for (const m of MATERIALS) {
            const made = materialIn((file.materials || {})[m], mode);
            if (made)
                Object.assign(tokens, {[m]: made.surface, [m + '-edge']: made.edge, [m + '-shade']: made.shade});
        }

        for (const [name, stops] of Object.entries(((file.ramps || {})[mode]) || {}))
            tokens['ramp-' + name] = stops;

        Object.assign(tokens, ((file.tokens || {})[mode]) || {});
        out[mode] = tokens;
    }

    return out;
}

/* Whether a drawing style's name is one a graphic's address may carry: lower-case letters,
   digits and '-', as a library name's parts. */
export function isStyleName(name) {
    return typeof name === 'string' && /^[a-z0-9-]{1,32}$/.test(name);
}

function declarations(tokens) {
    return Object.entries(tokens).map(([name, v]) => `--${name}: ${Array.isArray(v) ? v.join(' ') : v};`).join(' ');
}

/* A resolved theme as the stylesheet that sets its tokens on the page: the light mode's on
   the root, the dark mode's where css/app.css sets its own dark ones. */
export function cssOf(theme) {
    const dark = declarations(theme.dark);
    return `:root { ${declarations(theme.light)} }\n` +
        `@media (prefers-color-scheme: dark) { :root:not([data-theme="light"]) { ${dark} } }\n` +
        `:root[data-theme="dark"] { ${dark} }\n`;
}

/* The pairs of roles a reader must tell apart: each status colour from the others and from
   every material, category and physical role; the categories from each other. */
function watchedPairs() {
    const status = ['amber', 'ok', 'ochre', 'err'];
    const others = [...MATERIALS, ...CATEGORIES, ...PHYSICAL];
    const pairs = [];

    status.forEach((a, i) => status.slice(i + 1).forEach((b) => pairs.push([a, b])));
    status.forEach((a) => others.forEach((b) => pairs.push([a, b])));
    CATEGORIES.forEach((a, i) => CATEGORIES.slice(i + 1).forEach((b) => pairs.push([a, b])));
    pairs.push(['ink', 'page']);
    return pairs;
}

/* The roles of a resolved theme that look too alike, as warnings: [{mode, a, b, distance}],
   nearest first; none refused. */
export function closePairs(theme, close = CLOSE) {
    const out = [];

    for (const mode of ['light', 'dark']) {
        const tokens = theme[mode];

        for (const [a, b] of watchedPairs()) {
            if (typeof tokens[a] !== 'string' || typeof tokens[b] !== 'string')
                continue;

            const d = distance(tokens[a], tokens[b]);
            if (d < close)
                out.push({mode, a, b, distance: Math.round(d * 1000) / 1000});
        }
    }

    return out.sort((x, y) => x.distance - y.distance);
}
