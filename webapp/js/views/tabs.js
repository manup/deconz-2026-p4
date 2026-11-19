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
   a bookmark work as for any page. The page shown is marked aria-current; a page's
   badge, its count, is drawn beside its title, and in ochre with a mark when it asks
   to be looked at. */

import {h, setText, setClass} from '../dom.js';
import {hashOf} from '../route.js';

export function create(root, pages) {
    const tabs = pages.map((page, i) => {
        const count = h('span', {class: 'tab-count num'});
        const note = h('span', {class: 'visually-hidden'});
        const link = h('a', {class: 'tab', href: hashOf(page.id), 'aria-keyshortcuts': i < 9 ? String(i + 1) : null},
                       h('span', {class: 'tab-title'}, page.title), h('span', {class: 'visually-hidden'}, ' '), count, note);
        return {page, link, count, note};
    });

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

        update(state) {
            for (const tab of tabs) {
                const badge = tab.page.badge ? tab.page.badge(state) : null;

                tab.count.hidden = !badge;
                setText(tab.count, badge ? badge.text : '');
                setText(tab.note, badge && badge.note ? ', ' + badge.note : '');
                setClass(tab.count, 'is-attention', Boolean(badge && badge.attention));
                tab.link.title = badge && badge.note ? badge.note : '';
            }
        },
    };
}
