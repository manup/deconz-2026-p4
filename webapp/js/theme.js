/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Pure: the page's theme. The system's setting until the page is switched; then the theme
   switched to, kept in the browser under THEME_STORAGE (js/theme-early.js reads it before
   the page is drawn). */

export const THEME_STORAGE = 'p4.theme';

/* The theme shown: the one chosen, else the system's. */
export function themeOf(chosen, isSystemDark) {
    if (chosen === 'light' || chosen === 'dark')
        return chosen;

    return isSystemDark ? 'dark' : 'light';
}

/* The theme a press switches to. */
export function otherTheme(theme) {
    return theme === 'dark' ? 'light' : 'dark';
}
