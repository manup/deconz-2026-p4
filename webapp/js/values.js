/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* How a device's values read, by their items' names, in the device table, under their
   labels in the map's panel, and in a few words under its name on the map. Pure.

   p4 picks the items (stats_json.c) and sends each sub-device's apart; this says how
   each reads, in the order a user looks: the light, the climate, the energy, what was
   detected, the battery last. Units as the generic items' descriptions give them:
   temperatures in hundredths of a degree, humidity and moisture in hundredths of a
   percent, colour temperature in mired. An alarm that went off asks to be looked at.
   An item not named here is shown by its name and value, so nothing p4 sends is lost. */

import {percentOf} from './controls.js';
import {count} from './format.js';

const minus = (text) => text.replace('-', '−');
const fixed = (value, scale, digits) => minus((value / scale).toFixed(digits));
const word = (yes, no) => (value) => (value ? yes : no);

/* [name, label, value, table, isAlarm]: value how it reads under its label; table how
   the device table writes it, the label's word before the value when a string, the value
   alone when not given. */
const SHOWN = [
    ['state/on', 'State', word('on', 'off')],
    ['state/bri', 'Brightness', (v) => percentOf(v) + ' %', 'brightness'],
    ['state/ct', 'Colour', (v) => (v > 0 ? count(Math.round(1e6 / v / 10) * 10) + ' K' : null)],
    ['state/lift', 'Lift', (v) => v + ' %', 'lift'],
    ['state/tilt', 'Tilt', (v) => v + ' %', 'tilt'],
    ['state/temperature', 'Temperature', (v) => fixed(v, 100, 1) + ' °C'],
    ['config/heatsetpoint', 'Set to', (v) => fixed(v, 100, 1) + ' °C', 'set to'],
    ['state/valve', 'Valve', (v) => v + ' %', 'valve'],
    ['state/heating', 'Heating', word('yes', 'no'), word('heating', 'not heating')],
    ['state/humidity', 'Humidity', (v) => fixed(v, 100, 0) + ' %', 'humidity'],
    ['state/moisture', 'Moisture', (v) => fixed(v, 100, 0) + ' %', 'moisture'],
    ['state/pressure', 'Pressure', (v) => minus(count(v)) + ' hPa'],
    ['state/airqualityppb', 'tVOC', (v) => count(v) + ' ppb', 'tVOC'],
    ['state/pm2_5', 'PM2.5', (v) => count(v) + ' µg/m³', 'PM2.5'],
    ['state/lux', 'Light', (v) => count(v) + ' lx'],
    ['state/power', 'Power', (v) => minus(count(v)) + ' W'],
    ['state/voltage', 'Voltage', (v) => count(v) + ' V'],
    ['state/current', 'Current', (v) => count(v) + ' mA'],
    ['state/consumption', 'Energy', (v) => fixed(v, 1000, 2) + ' kWh'],
    ['state/presence', 'Presence', word('yes', 'no'), word('presence', 'no presence')],
    ['state/open', 'Contact', word('open', 'closed')],
    ['state/buttonevent', 'Button', (v) => String(v), 'button'],
    ['state/vibration', 'Vibration', word('yes', 'no'), word('vibration', 'still'), true],
    ['state/water', 'Water', word('yes', 'no'), word('water', 'dry'), true],
    ['state/fire', 'Fire', word('yes', 'no'), word('fire', 'no fire'), true],
    ['state/carbonmonoxide', 'CO', word('yes', 'no'), word('CO', 'no CO'), true],
    ['state/alarm', 'Alarm', word('yes', 'no'), word('alarm', 'no alarm'), true],
    ['state/tampered', 'Tampered', word('yes', null), word('tampered', null), true],
    ['state/lowbattery', 'Battery low', word('yes', null), word('battery low', null), true],
    ['config/battery', 'Battery', (v) => v + ' %', 'battery'],
];

const ORDER = new Map(SHOWN.map(([name], i) => [name, i]));
const BY_NAME = new Map(SHOWN.map(([name, label, value, table, isAlarm]) => [name, {label, value, table, isAlarm: Boolean(isAlarm)}]));

/* 1 for a value of a name this module reads, rather than one shown as it came. */
export function isReading(name) {
    return BY_NAME.has(name);
}

/* {name, label, text, table, attention}, or null when the value says nothing */
function readingOf(name, value) {
    const known = BY_NAME.get(name);

    if (!known) {
        const label = name.slice(name.indexOf('/') + 1);
        return {name, label, text: String(value), table: label + ' ' + String(value), attention: false};
    }

    const text = known.value(value);
    const table = typeof known.table === 'function' ? known.table(value)
        : text === null ? null : known.table ? known.table + ' ' + text : text;

    if (text === null || table === null)
        return null;

    return {name, label: known.label, text, table, attention: known.isAlarm && value === true};
}

/* A device's values as p4 sends them, an array of [name, value] pairs per sub-device,
   in the order above, one that reads the same as another already there left out (a
   battery each sub-device reports): {name, label, text, attention}, as a device's panel
   shows them, a label and its value. */
export function deviceReadings(subDevices) {
    const shown = [];
    const seen = new Set();

    for (const pairs of Array.isArray(subDevices) ? subDevices : []) {
        for (const pair of Array.isArray(pairs) ? pairs : []) {
            if (!Array.isArray(pair) || typeof pair[0] !== 'string')
                continue;

            const reading = readingOf(pair[0], pair[1]);

            if (reading && !seen.has(reading.name + '\u0000' + reading.text)) {
                seen.add(reading.name + '\u0000' + reading.text);
                shown.push(reading);
            }
        }
    }

    return shown
        .map((reading, i) => ({...reading, at: i}))
        .sort((a, b) => (ORDER.get(a.name) ?? ORDER.size) - (ORDER.get(b.name) ?? ORDER.size) || a.at - b.at)
        .map(({name, label, text, table, attention}) => ({name, label, text, table, attention}));
}

/* The same as the device table shows them: {name, text, attention}, text the table's. */
export function deviceValues(subDevices) {
    return deviceReadings(subDevices).map(({name, table, attention}) => ({name, text: table, attention}));
}

/* A device's state in a few words, under its name on the map: at most two values, in the
   order above, a measure by its value and a yes or no by its word ("22.3 °C · 61 %",
   "on · 80 %", "closed"); a light that is off only "off"; its colour and its battery
   left out unless nothing else is there. With isOnDrawn, for words under a picture that
   shows on and off, "on" is left out where another of the two remains ("80 %"). {text,
   attention}, or null for a device that gives no value. */
export function deviceSummary(subDevices, isOnDrawn = false) {
    const readings = deviceReadings(subDevices);
    const on = readings.find((reading) => reading.name === 'state/on');
    const asWords = (reading) => (reading.text === 'yes' || reading.text === 'no' ? reading.table : reading.text);
    let shown = readings.filter((reading) => reading.name !== 'config/battery' && reading.name !== 'state/ct');

    if (on && on.text === 'off')
        shown = [on];

    if (shown.length === 0)
        shown = readings.slice(0, 1);

    shown = shown.slice(0, 2);

    if (isOnDrawn && on && on.text === 'on' && shown.length > 1)
        shown = shown.filter((reading) => reading !== on);

    if (shown.length === 0)
        return null;

    return {text: shown.map(asWords).join(' · '), attention: shown.some((reading) => reading.attention)};
}
