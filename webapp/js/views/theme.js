/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The masthead's switch between light and dark: a moon while light, a sun while dark, the
   icon of the theme a press switches to. Until it is pressed the page follows the system's
   setting, and the icon follows it too. */

import {h} from '../dom.js';
import {otherTheme, THEME_STORAGE, themeOf} from '../theme.js';

/* the icons of index.html's templates, drawn on a 24 grid in one stroke */
const icon = (name) => document.getElementById('icon-' + name).content.firstElementChild.cloneNode(true);

export function create(masthead, {storage, matchMedia}) {
    const root = document.documentElement;
    const system = matchMedia ? matchMedia('(prefers-color-scheme: dark)') : null;
    const button = h('button', {type: 'button', class: 'theme-switch'});

    const chosen = () => root.dataset.theme || null;
    const shown = () => themeOf(chosen(), Boolean(system && system.matches));

    function draw() {
        const next = otherTheme(shown());

        button.replaceChildren(icon(next === 'dark' ? 'moon' : 'sun'));
        button.setAttribute('aria-label', 'Switch to ' + next + ' mode');
        button.title = 'Switch to ' + next + ' mode';
    }

    button.addEventListener('click', () => {
        const next = otherTheme(shown());

        root.dataset.theme = next;

        try {
            storage.setItem(THEME_STORAGE, next);
        } catch {
            /* this page alone */
        }

        draw();
    });

    if (system && system.addEventListener)
        system.addEventListener('change', draw);

    masthead.append(button);
    draw();
}
