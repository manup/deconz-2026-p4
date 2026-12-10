/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Pure: the page's theme, the system's setting until the page is switched, then the one
   switched to, kept under THEME_STORAGE, which theme-early.js reads before the page is
   drawn. */

export const THEME_STORAGE = 'p4.theme';

export function themeOf(chosen, isSystemDark) {
    if (chosen === 'light' || chosen === 'dark')
        return chosen;

    return isSystemDark ? 'dark' : 'light';
}

export function otherTheme(theme) {
    return theme === 'dark' ? 'light' : 'dark';
}
