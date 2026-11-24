/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The theme switched to last, set before the page is drawn, so one kept dark is not drawn
   light first (views/theme.js keeps it). A classic script of its own: the page's policy
   runs no inline one. */
(function () {
    try {
        var theme = window.localStorage.getItem('p4.theme');

        if (theme === 'light' || theme === 'dark')
            document.documentElement.dataset.theme = theme;
    } catch (e) {
        /* none kept: the system's */
    }
})();
