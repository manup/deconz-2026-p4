/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "net_save.h"

DC_STATIC_ASSERT(net_save_margin_within_bank, NET_SAVE_COUNTER_MARGIN < ZB_STATE_COUNTER_BANK);
/* a save is due at the margin; the hold point lies past it by every request the stack
   may have of ours and room for frames sent while the save is written, so only a burst
   of more than that within one capture reaches it while saves are written */
DC_STATIC_ASSERT(net_save_hold_past_margin, NET_SAVE_COUNTER_MARGIN + ZB_LIMIT_APS_TX * NET_SAVE_REQUEST_FRAMES <
                                                ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE);

/* 1 when counter moved forward by the margin or more since written */
static int netSaveMoved(uint32_t written, uint32_t now)
{
    return (uint32_t)(now - written) >= NET_SAVE_COUNTER_MARGIN;
}

/* 1 when what the network is differs: everything but the counters and the windows */
static int netSaveIdentityChanged(const NetSaved *a, const NetSaved *b)
{
    const Zb_State *x = &a->state;
    const Zb_State *y = &b->state;
    uint32_t i;

    if (a->channel != b->channel || Dc_memcmp(a->linkKeySeed, b->linkKeySeed, NET_KEY_OCTETS) != 0)
        return 1;

    if (x->version != y->version || x->ownIeee != y->ownIeee || x->deviceType != y->deviceType ||
        x->trustCenterIeee != y->trustCenterIeee || x->panId != y->panId || x->extendedPanId != y->extendedPanId ||
        x->networkAddress != y->networkAddress || x->nwkUpdateId != y->nwkUpdateId || x->channel != y->channel ||
        x->parentInformation != y->parentInformation || x->parentShort != y->parentShort ||
        x->parentIeee != y->parentIeee || x->stackProfile != y->stackProfile ||
        x->nwkSecurityLevel != y->nwkSecurityLevel || x->nwkActiveKeySeqNumber != y->nwkActiveKeySeqNumber ||
        x->authenticated != y->authenticated || x->nwkAllFresh != y->nwkAllFresh)
        return 1;

    if (x->keyCount != y->keyCount || x->pairCount != y->pairCount || x->childCount != y->childCount)
        return 1;

    for (i = 0; i < x->keyCount; i++)
    {
        if (x->keys[i].keySeqNumber != y->keys[i].keySeqNumber || x->keys[i].keyPresent != y->keys[i].keyPresent ||
            Dc_memcmp(x->keys[i].key, y->keys[i].key, NET_KEY_OCTETS) != 0)
            return 1;
    }

    for (i = 0; i < x->pairCount; i++)
    {
        if (x->pairs[i].deviceIeee != y->pairs[i].deviceIeee || x->pairs[i].shortAddress != y->pairs[i].shortAddress ||
            x->pairs[i].shortKnown != y->pairs[i].shortKnown || x->pairs[i].keyAttributes != y->pairs[i].keyAttributes ||
            x->pairs[i].linkKeyType != y->pairs[i].linkKeyType ||
            x->pairs[i].featuresCapabilities != y->pairs[i].featuresCapabilities ||
            x->pairs[i].keyPresent != y->pairs[i].keyPresent ||
            Dc_memcmp(x->pairs[i].linkKey, y->pairs[i].linkKey, NET_KEY_OCTETS) != 0)
            return 1;
    }

    return Dc_memcmp(x->children, y->children, x->childCount * (uint32_t)sizeof(x->children[0])) != 0;
}

/* 1 when an outgoing counter ran the margin past the one written; with the same
   identity, keys and pairs are in the same order */
static int netSaveCountersMoved(const Zb_State *written, const Zb_State *now)
{
    uint32_t i;

    if (netSaveMoved(written->nwkRoutingSequenceNumber, now->nwkRoutingSequenceNumber))
        return 1;

    for (i = 0; i < now->keyCount; i++)
    {
        if (netSaveMoved(written->keys[i].outgoingFrameCounter, now->keys[i].outgoingFrameCounter))
            return 1;
    }

    for (i = 0; i < now->pairCount; i++)
    {
        if (netSaveMoved(written->pairs[i].outgoingFrameCounter, now->pairs[i].outgoingFrameCounter))
            return 1;
    }

    return 0;
}

int NetSave_IsDue(const NetSaved *written, int hasWritten, const NetSaved *now, uint32_t msSinceWritten)
{
    if (!hasWritten || netSaveIdentityChanged(written, now))
        return 1;

    if (netSaveCountersMoved(&written->state, &now->state))
        return 1;

    if (msSinceWritten < NET_SAVE_IDLE_MS)
        return 0;

    return Dc_memcmp(&written->state, &now->state, sizeof(now->state)) != 0;
}

uint32_t NetSave_HoldPoint(uint32_t written)
{
    return written + ZB_STATE_COUNTER_BANK - NET_SAVE_STACK_RESERVE;
}

/* 1 when counter reached point, read as a distance across the wrap: one behind is not */
static int netSaveReached(uint32_t counter, uint32_t point)
{
    return (uint32_t)(counter - point) < 0x80000000;
}

/* The counter written for the key of keySeqNumber: 0 when none was written. */
static int netSaveWrittenKey(const Zb_State *written, uint8_t keySeqNumber, uint32_t *counter)
{
    uint32_t i;

    for (i = 0; i < written->keyCount; i++)
    {
        if (written->keys[i].keySeqNumber == keySeqNumber)
        {
            *counter = written->keys[i].outgoingFrameCounter;
            return 1;
        }
    }

    return 0;
}

int NetSave_IsHeld(const Zb_State *written, const Security_KeyState *live, uint32_t inFlight)
{
    uint32_t ahead = inFlight * NET_SAVE_REQUEST_FRAMES;
    uint32_t counter;
    uint32_t i;

    for (i = 0; i < live->keyCount; i++)
    {
        if (netSaveWrittenKey(written, live->keySeqNumber[i], &counter) &&
            netSaveReached(live->outgoingFrameCounter[i] + ahead, NetSave_HoldPoint(counter)))
            return 1;
    }

    return 0;
}

uint32_t NetSave_RestartPoint(uint32_t written)
{
    return written + NET_START_COUNTER_JUMP + ZB_STATE_COUNTER_BANK;
}

int NetSave_HasPassed(const Zb_State *written, const Security_KeyState *live)
{
    uint32_t counter;
    uint32_t i;

    /* the next counter to be sent is live's: past the restart point once it is beyond it */
    for (i = 0; i < live->keyCount; i++)
    {
        if (netSaveWrittenKey(written, live->keySeqNumber[i], &counter) &&
            netSaveReached(live->outgoingFrameCounter[i], NetSave_RestartPoint(counter) + 1))
            return 1;
    }

    return 0;
}

DcStatus NetSave_Jump(Zb_State *state)
{
    uint32_t i;

    /* every key judged before any is moved, as the stack judges its bank */
    for (i = 0; i < state->keyCount; i++)
    {
        if (state->keys[i].outgoingFrameCounter >
            SECURITY_FRAME_COUNTER_LAST - ZB_STATE_COUNTER_BANK - NET_START_COUNTER_JUMP)
            return DC_ERR_NO_SPACE;
    }

    for (i = 0; i < state->keyCount; i++)
        state->keys[i].outgoingFrameCounter += NET_START_COUNTER_JUMP;

    return DC_OK;
}

int NetSave_IsHoldTold(int isFailing, uint32_t heldMs)
{
    return isFailing || heldMs >= NET_SAVE_HOLD_TELL_MS;
}
