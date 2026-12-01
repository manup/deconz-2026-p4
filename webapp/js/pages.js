/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The pages, in the order of their tabs and their keys; the first is the one an
   address without a page opens. A page is

     {id, title, create(root, context) → {update(state, now)}}

   its root the element of index.html whose data-page is its id, context what the pages
   share: {api}, the REST API's client (api.js). A page is made the
   first time it is shown, and brought up to date only while it is. It may have
   show() and hide(), called as it is shown and hidden. Adding one is an
   entry here and its root; the tabs, the addresses and the keys follow. */

import {page as stats} from './pages/stats.js';
import {page as devices} from './pages/devices.js';
import {page as network} from './pages/network.js';
import {page as plan} from './pages/plan.js';

export const PAGES = [network, plan, devices, stats];
