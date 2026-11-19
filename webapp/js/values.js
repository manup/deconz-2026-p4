/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* How the device table shows a device's values, by its items' names. Pure.

   p4 picks the items (stats_json.c) and sends each sub-device's apart; this says how
   each reads, in the order a user looks: the light, the climate, the energy, what was
   detected, the battery last. Units as the generic items' descriptions give them:
   temperatures in hundredths of a degree, humidity and moisture in hundredths of a
   percent, colour temperature in mired. An alarm that went off asks to be looked at.
   An item not named here is shown by its name and value, so nothing p4 sends is lost. */

import {count} from './format.js';

const minus = (text) => text.replace('-', '−');
const fixed = (value, scale, digits) => minus((value / scale).toFixed(digits));
const word = (yes, no) => (value) => (value ? yes : no);

const SHOWN = [
    ['state/on', word('on', 'off')],
    ['state/bri', (v) => 'brightness ' + (v > 0 ? Math.max(Math.round((v / 254) * 100), 1) : 0) + ' %'],
    ['state/ct', (v) => (v > 0 ? count(Math.round(1e6 / v / 10) * 10) + ' K' : null)],
    ['state/lift', (v) => 'lift ' + v + ' %'],
    ['state/tilt', (v) => 'tilt ' + v + ' %'],
    ['state/temperature', (v) => fixed(v, 100, 1) + ' °C'],
    ['config/heatsetpoint', (v) => 'set to ' + fixed(v, 100, 1) + ' °C'],
    ['state/valve', (v) => 'valve ' + v + ' %'],
    ['state/heating', word('heating', 'not heating')],
    ['state/humidity', (v) => 'humidity ' + fixed(v, 100, 0) + ' %'],
    ['state/moisture', (v) => 'moisture ' + fixed(v, 100, 0) + ' %'],
    ['state/pressure', (v) => minus(count(v)) + ' hPa'],
    ['state/airqualityppb', (v) => 'tVOC ' + count(v) + ' ppb'],
    ['state/pm2_5', (v) => 'PM2.5 ' + count(v) + ' µg/m³'],
    ['state/lux', (v) => count(v) + ' lx'],
    ['state/power', (v) => minus(count(v)) + ' W'],
    ['state/voltage', (v) => count(v) + ' V'],
    ['state/current', (v) => count(v) + ' mA'],
    ['state/consumption', (v) => fixed(v, 1000, 2) + ' kWh'],
    ['state/presence', word('presence', 'no presence')],
    ['state/open', word('open', 'closed')],
    ['state/buttonevent', (v) => 'button ' + v],
    ['state/vibration', word('vibration', 'still'), true],
    ['state/water', word('water', 'dry'), true],
    ['state/fire', word('fire', 'no fire'), true],
    ['state/carbonmonoxide', word('CO', 'no CO'), true],
    ['state/alarm', word('alarm', 'no alarm'), true],
    ['state/tampered', word('tampered', null), true],
    ['state/lowbattery', word('battery low', null), true],
    ['config/battery', (v) => 'battery ' + v + ' %'],
];

const ORDER = new Map(SHOWN.map(([name], i) => [name, i]));
const BY_NAME = new Map(SHOWN.map(([name, text, isAlarm]) => [name, {text, isAlarm: Boolean(isAlarm)}]));

function valueOf(name, value) {
    const known = BY_NAME.get(name);

    if (!known)
        return {name, text: name.slice(name.indexOf('/') + 1) + ' ' + String(value), attention: false};

    const text = known.text(value);
    return text === null ? null : {name, text, attention: known.isAlarm && value === true};
}

/* A device's values as p4 sends them, an array of [name, value] pairs per sub-device,
   as the table shows them: in the order above, one that reads the same as another
   already there left out (a battery each sub-device reports). */
export function deviceValues(subDevices) {
    const shown = [];
    const seen = new Set();

    for (const pairs of Array.isArray(subDevices) ? subDevices : []) {
        for (const pair of Array.isArray(pairs) ? pairs : []) {
            if (!Array.isArray(pair) || typeof pair[0] !== 'string')
                continue;

            const value = valueOf(pair[0], pair[1]);

            if (value && !seen.has(value.name + '\u0000' + value.text)) {
                seen.add(value.name + '\u0000' + value.text);
                shown.push(value);
            }
        }
    }

    return shown
        .map((value, i) => ({...value, at: i}))
        .sort((a, b) => (ORDER.get(a.name) ?? ORDER.size) - (ORDER.get(b.name) ?? ORDER.size) || a.at - b.at)
        .map(({name, text, attention}) => ({name, text, attention}));
}
