/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The masthead's choice of colour theme, beside the switch between light and dark: the
   themes of webapp/themes/, Clear until another is chosen, the choice kept in the browser.
   A theme chosen is set on the page at once as a stylesheet of its tokens, light and dark,
   each over Clear's where it names none; the root's data-graphic-style names its drawing
   style, which the Plan page reads its files in, and then data-colour-theme names the theme,
   which is what the pages' graphics watch to read the tokens again. Its stylesheet and
   style are kept too, so js/theme-early.js sets them before the page is drawn. Roles the theme makes too alike
   are said on the console, never refused. */

import {h} from '../dom.js';
import {COLOUR_THEMES, COLOUR_THEME_CSS_STORAGE, COLOUR_THEME_STORAGE, COLOUR_THEME_STYLE_STORAGE, closePairs, cssOf,
        resolveTheme} from '../colour-themes.js';

const DEFAULT = COLOUR_THEMES[0];

export function create(masthead, {storage, fetchJson}) {
    const root = document.documentElement;
    const select = h('select', {class: 'tool colour-theme', 'aria-label': 'Colour theme', title: 'Colour theme'});
    const files = new Map();            /* a theme's name → its file, once read */
    let sheet = document.adoptedStyleSheets.find((s) => s.isColourTheme) || null;   /* js/theme-early.js's */

    const stored = () => {
        try {
            const name = storage.getItem(COLOUR_THEME_STORAGE);
            return COLOUR_THEMES.includes(name) ? name : DEFAULT;
        } catch {
            return DEFAULT;
        }
    };

    function keep(name, css, style) {
        try {
            storage.setItem(COLOUR_THEME_STORAGE, name);
            storage.setItem(COLOUR_THEME_CSS_STORAGE, css);
            storage.setItem(COLOUR_THEME_STYLE_STORAGE, style);
        } catch {
            /* this page alone */
        }
    }

    function apply(name) {
        const base = resolveTheme(files.get(DEFAULT));
        const theme = name === DEFAULT ? base : resolveTheme(files.get(name), base);
        const css = cssOf(theme);

        for (const w of closePairs(theme))
            console.warn(`colour theme ${theme.name}, ${w.mode}: ${w.a} and ${w.b} look alike (${w.distance})`);

        if (!sheet) {
            sheet = new CSSStyleSheet();
            sheet.isColourTheme = true;
            document.adoptedStyleSheets = [...document.adoptedStyleSheets, sheet];
        }
        sheet.replaceSync(css);
        if (theme.style)
            root.dataset.graphicStyle = theme.style;
        else
            delete root.dataset.graphicStyle;
        root.dataset.colourTheme = name;
        keep(name, css, theme.style);
    }

    select.addEventListener('change', () => {
        if (files.has(select.value))
            apply(select.value);
    });

    Promise.all(COLOUR_THEMES.map((name) => fetchJson(`themes/${name}.json`).then((file) => files.set(name, file))))
        .then(() => {
            select.replaceChildren(...COLOUR_THEMES.map((name) => h('option', {value: name}, files.get(name).name || name)));
            select.value = stored();
            masthead.prepend(select);
            apply(select.value);
        })
        .catch((error) => console.warn('colour themes not read:', error.message));
}
