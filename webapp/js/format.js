/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Numbers as the page writes them: digits grouped by threes with a narrow no-break
   space, so a value never wraps inside itself; bytes in binary units; spans of time.
   Pure: no DOM, no clock. */

const GROUP = ' ';

export function count(value) {
    if (!Number.isFinite(value))
        return '–';

    const sign = value < 0 ? '-' : '';
    const digits = String(Math.trunc(Math.abs(value)));
    let out = '';

    for (let i = 0; i < digits.length; i++) {
        if (i > 0 && (digits.length - i) % 3 === 0)
            out += GROUP;
        out += digits[i];
    }

    return sign + out;
}

/* 1023 B, 1.0 KiB, 921.8 KiB, 32.0 MiB: one decimal from KiB on. */
export function bytes(value) {
    if (!Number.isFinite(value))
        return '–';

    const units = ['B', 'KiB', 'MiB', 'GiB'];
    let unit = 0;
    let scaled = value;

    while (Math.abs(scaled) >= 1024 && unit < units.length - 1) {
        scaled /= 1024;
        unit++;
    }

    if (unit === 0)
        return count(scaled) + ' B';

    const fixed = scaled.toFixed(1);
    const dot = fixed.indexOf('.');
    return count(Number(fixed.slice(0, dot))) + fixed.slice(dot) + ' ' + units[unit];
}

/* A span in milliseconds, its two largest units: 45 s, 3 min 20 s, 2 h 14 min, 3 d 4 h. */
export function span(ms) {
    if (!Number.isFinite(ms) || ms < 0)
        return '–';

    const s = Math.floor(ms / 1000);

    if (s < 60)
        return s + ' s';

    const parts = [[Math.floor(s / 86400), 'd'], [Math.floor(s / 3600) % 24, 'h'], [Math.floor(s / 60) % 60, 'min'],
                   [s % 60, 's']];
    const first = parts.findIndex(([n]) => n > 0);
    const [a, b] = [parts[first], parts[first + 1]];
    return a[0] + ' ' + a[1] + (b[0] > 0 ? ' ' + b[0] + ' ' + b[1] : '');
}

/* A share as a whole percent, never 100 % unless it is all, never 0 % unless it is none. */
export function percent(part, whole) {
    if (!(whole > 0) || !Number.isFinite(part))
        return '–';

    const exact = (part / whole) * 100;
    let shown = Math.round(exact);

    if (shown === 100 && part < whole)
        shown = 99;
    else if (shown === 0 && part > 0)
        shown = 1;

    return shown + ' %';
}
