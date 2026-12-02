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

/* When a network's state is to be written again, as a pure
   decision between the state last written, confirmed by the store, and the one
   captured now.

   A restore moves every outgoing counter forward by the stack's bank
   (ZB_STATE_COUNTER_BANK), so no counter may run that far past what was written:
   a write is due once one moved by NET_SAVE_COUNTER_MARGIN, a quarter of the bank.
   A change to what the network is (its keys, link keys, children, addresses) is due
   at once. Anything else that changed, the incoming frame-counter windows and the
   one-octet sequence numbers, waits for NET_SAVE_IDLE_MS, which keeps a small card
   from being written every second.

   While saves fail nothing written keeps up with the counters, so the network's own
   sends are held where a counter would come within NET_SAVE_COUNTER_RESERVE of the
   bank past what was written: the reserve is for the frames the stack sends on its
   own, which no hold reaches. */

#include <stdint.h>
#include "net.h"

#define NET_SAVE_COUNTER_MARGIN (ZB_STATE_COUNTER_BANK / 4)
#define NET_SAVE_IDLE_MS 600000
#define NET_SAVE_CAPTURE_MS 1000    /* how often the network is captured to be looked at */
#define NET_SAVE_COUNTER_RESERVE NET_SAVE_COUNTER_MARGIN

/* 1 when now is to be written; written is ignored while hasWritten is 0. */
int NetSave_IsDue(const NetSaved *written, int hasWritten, const NetSaved *now, uint32_t msSinceWritten);

/* The outgoing counter at which a send is held, for one written as written. */
uint32_t NetSave_HoldPoint(uint32_t written);
/* 1 when a send is to be held: a network key's or a link key's counter, ahead frames
   past live, at or past its hold point; keys are matched by sequence number, link keys
   by device, and one never written is not held. */
int NetSave_IsHeld(const Zb_State *written, const Security_KeyState *live, uint32_t ahead);

#endif /* NET_SAVE_H */
