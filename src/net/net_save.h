/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_SAVE_H
#define NET_SAVE_H

/* When a network's state is to be written again (docs/plan.md A5), as a pure
   decision between the state last written, confirmed by the store, and the one
   captured now.

   A restore moves every outgoing counter forward by the stack's bank
   (ZB_STATE_COUNTER_BANK), so no counter may run that far past what was written:
   a write is due once one moved by NET_SAVE_COUNTER_MARGIN, a quarter of the bank.
   A change to what the network is (its keys, link keys, children, addresses) is due
   at once. Anything else that changed, the incoming frame-counter windows and the
   one-octet sequence numbers, waits for NET_SAVE_IDLE_MS, which keeps a small card
   from being written every second. */

#include <stdint.h>
#include "net.h"

#define NET_SAVE_COUNTER_MARGIN (ZB_STATE_COUNTER_BANK / 4)
#define NET_SAVE_IDLE_MS 600000
#define NET_SAVE_CAPTURE_MS 1000    /* how often the network is captured to be looked at */

/* 1 when now is to be written; written is ignored while hasWritten is 0. */
int NetSave_IsDue(const NetSaved *written, int hasWritten, const NetSaved *now, uint32_t msSinceWritten);

#endif /* NET_SAVE_H */
