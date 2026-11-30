/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The tool bar's Key: the REST API key the page holds (api.js), which the controls, Join,
   Unlock and the map's links need. A press opens a small form below it: without a key the
   field that takes one, with a key the button that forgets it. Escape, or a press outside,
   closes it; say(text) tells what went wrong. */

import {h, setText} from '../dom.js';

export function create(root, api, say) {
    const toggle = h('button', {type: 'button', class: 'tool', 'aria-expanded': 'false', 'aria-controls': 'key-pop'}, 'API key');
    const field = h('input', {type: 'password', class: 'field mono', placeholder: 'API key', autocomplete: 'off',
                              'aria-label': 'API key', spellcheck: 'false'});
    const use = h('button', {type: 'button', class: 'button'}, 'Use API key');
    const forget = h('button', {type: 'button', class: 'button'}, 'Forget API key');
    const form = h('span', {class: 'key-form'}, field, use);
    const pop = h('div', {class: 'key-pop', id: 'key-pop', hidden: ''}, form, forget);
    const element = h('div', {class: 'tool-key'}, toggle, pop);

    root.append(element);

    function draw() {
        const hasKey = api.hasKey();

        setText(toggle, hasKey ? 'Key' : 'API key');
        toggle.title = hasKey ? 'This browser holds an API key' : 'Enter a REST API key';
        form.hidden = hasKey;
        forget.hidden = !hasKey;
    }

    function open(isOpen) {
        pop.hidden = !isOpen;
        toggle.setAttribute('aria-expanded', String(isOpen));
        draw();

        if (isOpen)
            (api.hasKey() ? forget : field).focus();
    }

    function useKey() {
        if (api.setKey(field.value.trim())) {
            say('');
            open(false);
            toggle.focus();
        } else {
            say('Not an API key');
        }

        field.value = '';
    }

    toggle.addEventListener('click', () => open(pop.hidden));
    use.addEventListener('click', useKey);
    field.addEventListener('keydown', (event) => {
        if (event.key === 'Enter')
            useKey();
    });
    forget.addEventListener('click', () => {
        api.forgetKey();
        open(false);
        toggle.focus();
    });
    element.addEventListener('keydown', (event) => {
        if (event.key === 'Escape' && !pop.hidden) {
            open(false);
            toggle.focus();
        }
    });
    document.addEventListener('pointerdown', (event) => {
        if (!pop.hidden && !element.contains(event.target))
            open(false);
    });

    draw();

    return {
        update() {
            draw();
        },
    };
}
