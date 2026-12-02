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

   Our own requests, secured with the network key, are held against the state last
   written at the hold point: the bank past it, less NET_SAVE_STACK_RESERVE, which is
   left to the frames the stack sends on its own and no hold reaches. A request the
   stack has of ours, and the one about to go, counts as NET_SAVE_REQUEST_FRAMES still
   to come. While saves are written the point is reached only by a burst of traffic
   within one capture, briefly and untold; while they fail, or the store hangs, the
   stack's frames run on into the jump, and past the restart point a restart goes back
   behind frames sent. A run that starts with the state loaded has no room at all until
   its first save is written: it starts at the restart point of what was written. */

#include <stdint.h>
#include "net.h"
#include "nwk_rreqtx.h"

/* covers the frames a run sends while its saves fail: some two hours at the 65 a minute
   a network sent when another program held its database */
#define NET_START_COUNTER_JUMP 8192
#define NET_SAVE_COUNTER_MARGIN (ZB_STATE_COUNTER_BANK / 4)
#define NET_SAVE_IDLE_MS 600000
#define NET_SAVE_CAPTURE_MS 1000    /* how often the network is captured to be looked at */
/* the most counters one request of ours may still take once the stack has it: every
   APS attempt, and the route requests of a discovery */
#define NET_SAVE_REQUEST_FRAMES (1 + APS_MAX_FRAME_RETRIES + NWK_RREQ_TX_COUNT)
/* what the hold point leaves of the bank to the stack's own frames, the jump beyond it:
   a quiet network's link status, four a minute, spends it in 16 minutes; each
   acknowledged frame a device sends costs one more, so minutes in a network of a few
   dozen reporting devices, seconds in a busy one */
#define NET_SAVE_STACK_RESERVE 64
/* a hold not told unless a save failed or it lasted this long: a start's requests wait
   for its first save, which a store busy with the model's jobs on a slow card may take
   a second or two to write */
#define NET_SAVE_HOLD_TELL_MS 3000

/* 1 when now is to be written; written is ignored while hasWritten is 0. */
int NetSave_IsDue(const NetSaved *written, int hasWritten, const NetSaved *now, uint32_t msSinceWritten);

/* The outgoing counter at which our requests are held, for one written as written. */
uint32_t NetSave_HoldPoint(uint32_t written);
/* 1 when our next request is held: a network key's counter, with the frames still to
   come of inFlight requests the stack has of ours, at or past its hold point. Keys are
   matched by sequence number; one never written is not held. */
int NetSave_IsHeld(const Zb_State *written, const Security_KeyState *live, uint32_t inFlight);
/* The outgoing counter a restart from a network key's counter written comes back to. */
uint32_t NetSave_RestartPoint(uint32_t written);
/* 1 when a network key's counter ran past the restart point of what was written: a
   restart from it would send counters already sent. */
int NetSave_HasPassed(const Zb_State *written, const Security_KeyState *live);
/* Moves every network key's counter of a kept state on by the jump, at its start;
   DC_ERR_NO_SPACE, the state unchanged, when one lies within the jump and the bank of
   the last counter, which the stack would refuse to carry past: its network key must be
   switched. */
DcStatus NetSave_Jump(Zb_State *state);
/* 1 when a hold that lasted heldMs is told: a save failed, or the store took too long. */
int NetSave_IsHoldTold(int isFailing, uint32_t heldMs);

#endif /* NET_SAVE_H */
