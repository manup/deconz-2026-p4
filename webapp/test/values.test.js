/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {deviceReadings, deviceSummary, deviceValues, isReading} from '../js/values.js';

const G = '\u202f';
const texts = (subDevices) => deviceValues(subDevices).map((value) => value.text);

test('a light: on, its brightness as a share, its colour temperature in kelvin', () => {
    assert.deepEqual(texts([[['state/ct', 370], ['state/bri', 254], ['state/on', true]]]), ['on', 'brightness 100 %', '2' + G + '700 K']);
    assert.deepEqual(texts([[['state/on', false], ['state/bri', 1], ['state/ct', 0]]]), ['off', 'brightness 1 %'],
                     'the least brightness not 0, a mired of 0 says nothing');
});

test('units as the generic items give them', () => {
    assert.deepEqual(texts([[['state/temperature', -1250], ['state/humidity', 4520], ['state/pressure', 1013]]]),
                     ['−12.5 °C', 'humidity 45 %', '1' + G + '013 hPa']);
    assert.deepEqual(texts([[['state/power', 1840], ['state/voltage', 231], ['state/current', 8010], ['state/consumption', 123456]]]),
                     ['1' + G + '840 W', '231 V', '8' + G + '010 mA', '123.46 kWh']);
    assert.deepEqual(texts([[['config/battery', 87], ['state/lux', 12000]]]), ['12' + G + '000 lx', 'battery 87 %'], 'the battery last');
});

test('an alarm that went off asks to be looked at; one that says nothing is left out', () => {
    const values = deviceValues([[['state/water', true], ['state/tampered', false], ['state/lowbattery', true], ['state/fire', false]]]);

    assert.deepEqual(values.map((value) => [value.text, value.attention]),
                     [['water', true], ['no fire', false], ['battery low', true]]);
});

test('sub-devices: a battery each reports shown once, two switches both kept', () => {
    assert.deepEqual(texts([[['state/temperature', 2150], ['config/battery', 90]], [['state/humidity', 5000], ['config/battery', 90]]]),
                     ['21.5 °C', 'humidity 50 %', 'battery 90 %']);
    assert.deepEqual(texts([[['state/on', true]], [['state/on', false]]]), ['on', 'off']);
});

test('a name not known is shown by its name, and what is not a pair is passed over', () => {
    assert.deepEqual(texts([[['state/speed', 3]]]), ['speed 3']);
    assert.deepEqual(texts(undefined), []);
    assert.deepEqual(texts([null, [null, [1, 2], ['state/on', true]]]), ['on']);
});

test('the panel\'s readings: a label and its value, alarms as yes, one that says nothing left out', () => {
    const readings = deviceReadings([[['state/temperature', 2150], ['state/presence', false], ['state/tampered', false],
                                      ['state/water', true], ['config/battery', 90], ['state/speed', 3]]]);

    assert.deepEqual(readings.map((r) => [r.label, r.text, r.attention]),
                     [['Temperature', '21.5 °C', false], ['Presence', 'no', false], ['Water', 'yes', true],
                      ['Battery', '90 %', false], ['speed', '3', false]]);
});

test('a device in a few words: two values, a light off only off, the battery only alone', () => {
    assert.deepEqual(deviceSummary([[['state/temperature', 2234], ['config/battery', 100]], [['state/humidity', 6120]]]),
                     {text: '22.3 °C · 61 %', attention: false});
    assert.equal(deviceSummary([[['state/on', true], ['state/bri', 203], ['state/ct', 370]]]).text, 'on · 80 %');
    assert.equal(deviceSummary([[['state/on', false], ['state/bri', 203]]]).text, 'off');
    assert.equal(deviceSummary([[['state/open', false], ['config/battery', 90]]]).text, 'closed');
    assert.equal(deviceSummary([[['state/presence', false]]]).text, 'no presence');
    assert.equal(deviceSummary([[['config/battery', 87]]]).text, '87 %');
    assert.deepEqual(deviceSummary([[['state/water', true]]]), {text: 'water', attention: true});
    assert.equal(deviceSummary([]), null);
    assert.equal(deviceSummary(undefined), null);
});

test('words under a picture that shows on and off: "on" only alone, "off" always', () => {
    assert.equal(deviceSummary([[['state/on', true], ['state/bri', 203], ['state/ct', 370]]], true).text, '80 %');
    assert.equal(deviceSummary([[['state/on', true]], [['state/power', 64], ['state/voltage', 231]]], true).text, '64 W');
    assert.equal(deviceSummary([[['state/on', true], ['config/battery', 50]]], true).text, 'on');
    assert.equal(deviceSummary([[['state/on', false], ['state/bri', 203]]], true).text, 'off');
    assert.equal(deviceSummary([[['state/temperature', 2234]], [['state/humidity', 6120]]], true).text, '22.3 °C · 61 %');
});

test('a name this module reads, told from one it would show as it came', () => {
    assert.equal(isReading('state/lux'), true);
    assert.equal(isReading('state/dark'), false);
    assert.equal(isReading('state/reachable'), false);
});
