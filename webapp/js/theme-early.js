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
   light first (views/theme.js keeps it), and the colour theme chosen last, its stylesheet
   and drawing style as views/colour-theme.js kept them. A classic script of its own: the page's policy runs no
   inline one. */
(function () {
    try {
        var theme = window.localStorage.getItem('p4.theme');
        var colourTheme = window.localStorage.getItem('p4.colourTheme');
        var css = window.localStorage.getItem('p4.colourTheme.css');
        var style = window.localStorage.getItem('p4.colourTheme.style');
        var sheet;

        if (theme === 'light' || theme === 'dark')
            document.documentElement.dataset.theme = theme;

        if (colourTheme && css && document.adoptedStyleSheets) {
            sheet = new CSSStyleSheet();
            sheet.replaceSync(css);
            sheet.isColourTheme = true;
            document.adoptedStyleSheets = [sheet];
            if (style)
                document.documentElement.dataset.graphicStyle = style;
            document.documentElement.dataset.colourTheme = colourTheme;
        }
    } catch (e) {
        /* none kept: the system's, and Clear */
    }
})();
