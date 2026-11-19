/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Which page the address names, and which a key opens. Pure: the hash and the pages'
   ids in, a page out; main.js reads the address and the keyboard.

   A page's address is "#/" and its id; what follows another "/" is the page's own,
   as "#/devices/0x000b57fffe265680" will be a device's. An address that names no page
   is the first page's, so an old link or a typo still opens the page. */

export function hashOf(id, ...rest) {
    return '#/' + [id, ...rest].map(encodeURIComponent).join('/');
}

export function routeOf(hash, ids) {
    const parts = String(hash || '').replace(/^#\/?/, '').split('/').filter((part) => part !== '');
    let names;

    try {
        names = parts.map(decodeURIComponent);
    } catch (error) {
        names = [];
    }

    if (names.length > 0 && ids.includes(names[0]))
        return {page: names[0], rest: names.slice(1)};

    return {page: ids[0] ?? null, rest: []};
}

/* The digits 1 to 9 open the pages in their order. A key held with a modifier is the
   browser's (Cmd+1 picks its tab), and one typed into a field is the field's: null. */
export function pageOfKey({key, altKey, ctrlKey, metaKey, isTyping}, ids) {
    if (altKey || ctrlKey || metaKey || isTyping || typeof key !== 'string' || !/^[1-9]$/.test(key))
        return null;

    return ids[Number(key) - 1] ?? null;
}
