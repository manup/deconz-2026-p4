/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The model's devices, the table as wide as the page. */

import * as devices from '../views/devices.js';

export const page = {
    id: 'devices',
    title: 'Devices',

    create(root, context) {
        return devices.create(root.querySelector('#devices'), context ? context.api : null);
    },
};
