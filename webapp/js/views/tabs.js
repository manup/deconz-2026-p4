/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* A tab a page, plain links to their addresses, so the browser's back and forward and
   a bookmark work as for any page. The page shown is marked aria-current. */

import {h} from '../dom.js';
import {hashOf} from '../route.js';

export function create(root, pages) {
    const tabs = pages.map((page, i) => ({
        page,
        link: h('a', {class: 'tab', href: hashOf(page.id), 'aria-keyshortcuts': i < 9 ? String(i + 1) : null}, page.title),
    }));

    root.append(...tabs.map((tab) => tab.link));

    return {
        select(id) {
            for (const tab of tabs) {
                if (tab.page.id === id)
                    tab.link.setAttribute('aria-current', 'page');
                else
                    tab.link.removeAttribute('aria-current');
            }
        },
    };
}
