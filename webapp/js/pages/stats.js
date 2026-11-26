/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The process's page: its status line and its APS line, its memory, as a block and as a
   table, and each layer's counters. */

import * as status from '../views/status.js';
import * as traffic from '../views/traffic.js';
import * as map from '../views/map.js';
import * as memory from '../views/memory.js';
import * as counters from '../views/counters.js';

export const page = {
    id: 'stats',
    title: 'Stats',

    create(root) {
        const views = [
            status.create(root.querySelector('#status')),
            traffic.create(root.querySelector('#traffic')),
            map.create(root.querySelector('#memory-map')),
            memory.create(root.querySelector('#memory')),
            counters.create(root.querySelector('#counters')),
        ];

        return {
            update(state, now) {
                for (const view of views)
                    view.update(state, now);
            },
        };
    },
};
