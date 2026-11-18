/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Each source's counters, a column of name and value. */

import {h, keyed, setText, setClass} from '../dom.js';
import {count} from '../format.js';
import {counterGroups} from '../state.js';

function createGroup() {
    const title = h('h3', {class: 'label'});
    const list = h('dl', {class: 'counter-list'});
    const element = h('div', {class: 'counter-group'}, title, list);
    element.parts_ = {title, list};
    return element;
}

function createCounter() {
    const name = h('dt', {});
    const value = h('dd', {class: 'num'});
    const element = h('div', {class: 'counter'}, name, value);
    element.parts_ = {name, value};
    return element;
}

function updateCounter(element, counter) {
    setText(element.parts_.name, counter.name);
    setText(element.parts_.value, count(counter.value));
    setClass(element, 'is-zero', counter.value === 0);
}

function updateGroup(element, group) {
    setText(element.parts_.title, group.source + (group.thread ? ' · ' + group.thread : '') + (group.answered ? '' : ' · not answered'));
    setClass(element, 'is-unanswered', !group.answered);
    keyed(element.parts_.list, group.counters.map((counter) => ({...counter, key: counter.name})), createCounter, updateCounter);
}

export function create(root) {
    const groups = root.querySelector('.counter-groups');
    const empty = root.querySelector('.empty');

    return {
        update(state) {
            const rows = counterGroups(state);
            keyed(groups, rows, createGroup, updateGroup);
            empty.hidden = rows.length > 0;
        },
    };
}
