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
import {renameCall} from '../js/views/device-panel.js';

test('a device renamed by its first sub-device, a light\'s or a sensor\'s, whose name is the device\'s', () => {
    const light = {subdevices: [{type: 'Color temperature light', uniqueid: '00:0b:57:ff:fe:26:56:80-01'}]};
    const sensor = {subdevices: [{type: 'ZHAPresence', uniqueid: '00:17:88:01:02:00:21:f4-02-0406'},
                                 {type: 'ZHALightLevel', uniqueid: '00:17:88:01:02:00:21:f4-02-0400'}]};
    assert.deepEqual(renameCall(light, 'Desk'), {path: '/lights/00:0b:57:ff:fe:26:56:80-01', body: {name: 'Desk'}});
    assert.deepEqual(renameCall(sensor, 'Hall'), {path: '/sensors/00:17:88:01:02:00:21:f4-02-0406', body: {name: 'Hall'}});
    assert.equal(renameCall({subdevices: []}, 'x'), null);
    assert.equal(renameCall(null, 'x'), null);
});
