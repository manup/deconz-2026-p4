/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The model's devices, the table as wide as the page. Its tab counts them, and marks
   when one has frames the network confirmed failed. */

import * as devices from '../views/devices.js';
import {count} from '../format.js';
import {deviceSummary} from '../state.js';

export const page = {
    id: 'devices',
    title: 'Devices',

    create(root) {
        return devices.create(root.querySelector('#devices'));
    },

    badge(state) {
        const summary = deviceSummary(state);

        if (!summary)
            return null;

        return {
            text: count(summary.count),
            attention: summary.failing > 0,
            note: summary.failing > 0 ? count(summary.failing) + ' with failed frames' : '',
        };
    },
};
