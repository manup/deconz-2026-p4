/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The page's only way to make elements. Text from p4, a device's model among it, is
   only ever set as text: nothing here parses markup. */

export function h(tag, attrs, ...children) {
    const element = document.createElement(tag);

    for (const [name, value] of Object.entries(attrs || {})) {
        if (value === null || value === undefined || value === false)
            continue;

        if (name === 'class')
            element.className = value;
        else
            element.setAttribute(name, value === true ? '' : String(value));
    }

    for (const child of children.flat()) {
        if (child === null || child === undefined || child === false)
            continue;

        element.append(child instanceof Node ? child : document.createTextNode(String(child)));
    }

    return element;
}

/* h's twin for SVG's elements, which live in their own namespace. */
const SVG_NS = 'http://www.w3.org/2000/svg';

export function svg(tag, attrs, ...children) {
    const element = document.createElementNS(SVG_NS, tag);

    for (const [name, value] of Object.entries(attrs || {})) {
        if (value !== null && value !== undefined && value !== false)
            element.setAttribute(name, value === true ? '' : String(value));
    }

    for (const child of children.flat()) {
        if (child !== null && child !== undefined && child !== false)
            element.append(child instanceof Node ? child : document.createTextNode(String(child)));
    }

    return element;
}

/* Sets an element's text, touching the DOM only when it changes. */
export function setText(element, text) {
    const value = String(text);

    if (element.textContent !== value)
        element.textContent = value;
}

export function setClass(element, name, on) {
    if (element.classList.contains(name) !== Boolean(on))
        element.classList.toggle(name, Boolean(on));
}

/* Keeps parent's children one per row, by row.key, in the rows' order: a row's element
   is made once by create(row), and update(element, row) brings it up to date. */
const keyedChildren = new WeakMap();

export function keyed(parent, rows, create, update) {
    const before = keyedChildren.get(parent) || new Map();
    const after = new Map();
    let at = parent.firstChild;

    for (const row of rows) {
        let element = before.get(row.key);

        if (!element)
            element = create(row);

        update(element, row);
        after.set(row.key, element);

        if (element === at)
            at = at.nextSibling;
        else
            parent.insertBefore(element, at);
    }

    for (const [key, element] of before) {
        if (!after.has(key))
            element.remove();
    }

    keyedChildren.set(parent, after);
}
