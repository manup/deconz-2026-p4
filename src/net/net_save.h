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
   captured now, and what a restart from what was written comes back to.

   A restore moves every outgoing counter forward by the stack's bank
   (ZB_STATE_COUNTER_BANK), so no counter may run that far past what was written:
   a write is due once one moved by NET_SAVE_COUNTER_MARGIN, a quarter of the bank.
   Before it, every start moves each network key's counter on by NET_START_COUNTER_JUMP
   (NetSave_Jump), for the frames a run whose saves failed sent past what was written;
   a restart comes back at the restart point, the jump and the bank past it. Link keys'
   counters, moved only by joins and key exchanges, a few frames each, take the bank
   alone.
   A change to what the network is (its keys, link keys, children, addresses) is due
   at once. Anything else that changed, the incoming frame-counter windows and the
   one-octet sequence numbers, waits for NET_SAVE_IDLE_MS, which keeps a small card
   from being written every second.

   While saves fail, or the store hangs, the counters run on into the jump; past the
   restart point a restart would go back behind frames sent. */

#include <stdint.h>
#include "net.h"

/* covers the frames a run sends while its saves fail: some two hours at the 65 a minute
   a network sent when another program held its database */
#define NET_START_COUNTER_JUMP 8192
#define NET_SAVE_COUNTER_MARGIN (ZB_STATE_COUNTER_BANK / 4)
#define NET_SAVE_IDLE_MS 600000
#define NET_SAVE_CAPTURE_MS 1000    /* how often the network is captured to be looked at */

/* 1 when now is to be written; written is ignored while hasWritten is 0. */
int NetSave_IsDue(const NetSaved *written, int hasWritten, const NetSaved *now, uint32_t msSinceWritten);

/* The outgoing counter a restart from a network key's counter written comes back to. */
uint32_t NetSave_RestartPoint(uint32_t written);
/* 1 when a network key's counter captured now ran past the restart point of what was
   written: a restart from it would send counters already sent. Keys are matched by
   sequence number; one never written has not passed. A counter written within the jump
   and the bank of the last is not judged here: its restart is refused. */
int NetSave_HasPassed(const Zb_State *written, const Zb_State *now);
/* Moves every network key's counter of a kept state on by the jump, at its start;
   DC_ERR_NO_SPACE, the state unchanged, when one lies within the jump and the bank of
   the last counter, which the stack would refuse to carry past: its network key must be
   switched. */
DcStatus NetSave_Jump(Zb_State *state);

#endif /* NET_SAVE_H */
