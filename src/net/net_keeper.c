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
#include "net_state_db.h"
#include "net_keeper.h"

DC_STATIC_ASSERT(net_keeper_hold_told_before_held_out, NET_SAVE_HOLD_TELL_MS < NET_HELD_TIMEOUT_MS);

/* the jobs, on the store's thread: they touch only the buffer lent and the network's number */
static DcStatus netKeeperLoadRun(SqlDb *db, void *context)
{
    NetKeeper *keeper = (NetKeeper *)context;

    return NetStateDb_Read(db, keeper->net, &keeper->loaded);
}

static DcStatus netKeeperSaveRun(SqlDb *db, void *context)
{
    NetKeeper *keeper = (NetKeeper *)context;

    return NetStateDb_Write(db, keeper->net, &keeper->lent);
}

static DcStatus netKeeperSubmitSave(NetKeeper *keeper)
{
    DcStatus status;

    keeper->lent = keeper->current;
    status = keeper->calls.submit(keeper->calls.context, NET_KEEPER_TAG_SAVE, &keeper->saveJob);

    if (status == DC_OK)
        keeper->isSaving = 1;

    return status;
}

void NetKeeper_Init(NetKeeper *keeper, const NetKeeperCalls *calls, uint32_t net)
{
    Dc_memset(keeper, 0, sizeof(*keeper));
    keeper->calls = *calls;
    keeper->net = net;
    keeper->loadJob.run = netKeeperLoadRun;
    keeper->loadJob.context = keeper;
    keeper->saveJob.run = netKeeperSaveRun;
    keeper->saveJob.context = keeper;
}

DcStatus NetKeeper_Load(NetKeeper *keeper)
{
    return keeper->calls.submit(keeper->calls.context, NET_KEEPER_TAG_LOAD, &keeper->loadJob);
}

const NetSaved *NetKeeper_Loaded(const NetKeeper *keeper)
{
    return &keeper->loaded;
}

void NetKeeper_Started(NetKeeper *keeper)
{
    if (keeper->hasWritten)
        keeper->calls.hold(keeper->calls.context, &keeper->written);
}

void NetKeeper_SaveSoon(NetKeeper *keeper)
{
    keeper->isDueNow = 1;
}

/* A hold is told once a save failed or it lasted long, its end at the save that ends it;
   a counter past the bank once in an outage. */
static void netKeeperWatch(NetKeeper *keeper, uint32_t nowMs)
{
    if (!keeper->calls.isHolding(keeper->calls.context))
    {
        keeper->isHoldSeen = 0;
    }
    else
    {
        if (!keeper->isHoldSeen)
        {
            keeper->isHoldSeen = 1;
            keeper->holdSinceMs = nowMs;
        }

        if (!keeper->isHoldTold && NetSave_IsHoldTold(keeper->isFailing, nowMs - keeper->holdSinceMs))
        {
            keeper->isHoldTold = 1;
            keeper->stats.holds++;
            keeper->told |= NET_KEEPER_TELL_HOLDING;
        }
    }

    if (!keeper->isPassedTold && (keeper->isFailing || keeper->isHoldTold) &&
        keeper->calls.hasPassed(keeper->calls.context))
    {
        keeper->isPassedTold = 1;
        keeper->told |= NET_KEEPER_TELL_PASSED;
    }
}

void NetKeeper_Tick(NetKeeper *keeper, uint32_t nowMs)
{
    netKeeperWatch(keeper, nowMs);

    if (keeper->isSaving || keeper->isFinalAsked)
        return;

    if (!keeper->isDueNow && (uint32_t)(nowMs - keeper->capturedAtMs) < NET_SAVE_CAPTURE_MS)
        return;

    keeper->capturedAtMs = nowMs;

    if (keeper->calls.capture(keeper->calls.context, &keeper->current) != DC_OK)
        return;

    keeper->stats.captures++;

    if (!keeper->isDueNow &&
        !NetSave_IsDue(&keeper->written, keeper->hasWritten, &keeper->current, nowMs - keeper->writtenAtMs))
        return;

    if (netKeeperSubmitSave(keeper) == DC_OK)
        keeper->isDueNow = 0;
}

DcStatus NetKeeper_SaveFinal(NetKeeper *keeper)
{
    keeper->isFinalAsked = 1;

    /* the save under way is answered first; the final one follows it */
    if (keeper->isSaving)
        return DC_OK;

    if (keeper->calls.capture(keeper->calls.context, &keeper->current) != DC_OK)
        return DC_ERR_STATE;

    keeper->isFinalSaving = 1;
    return netKeeperSubmitSave(keeper);
}

/* What was loaded is what the store holds, and what a restart would go back to. */
static NetKeeperResult netKeeperOnLoaded(NetKeeper *keeper, DcStatus status, uint32_t nowMs)
{
    if (status == DC_OK)
    {
        keeper->written = keeper->loaded;
        keeper->hasWritten = 1;
        keeper->writtenAtMs = nowMs;
        return NET_KEEPER_LOADED;
    }

    if (status == DC_ERR_NOT_FOUND)
        return NET_KEEPER_NOTHING_SAVED;

    return NET_KEEPER_UNREADABLE;
}

/* The hold armed again against the state now written, which ends a hold it is short of. */
static void netKeeperWritten(NetKeeper *keeper, uint32_t nowMs)
{
    keeper->written = keeper->lent;
    keeper->hasWritten = 1;
    keeper->writtenAtMs = nowMs;
    keeper->stats.saves++;
    keeper->calls.hold(keeper->calls.context, &keeper->written);

    if (keeper->isFailing)
        keeper->told |= NET_KEEPER_TELL_SAVED_AGAIN;

    keeper->isFailing = 0;
    keeper->isPassedTold = 0;

    if (keeper->calls.isHolding(keeper->calls.context))
        return;

    keeper->isHoldSeen = 0;

    if (keeper->isHoldTold)
    {
        keeper->isHoldTold = 0;
        keeper->told |= NET_KEEPER_TELL_SENDING;
    }
}

static NetKeeperResult netKeeperOnSaved(NetKeeper *keeper, DcStatus status, uint32_t nowMs)
{
    keeper->isSaving = 0;

    if (status == DC_OK)
    {
        netKeeperWritten(keeper, nowMs);
    }
    else
    {
        keeper->stats.savesFailed++;

        if (!keeper->isFailing)
            keeper->told |= NET_KEEPER_TELL_SAVE_FAILED;

        keeper->isFailing = 1;
    }

    if (keeper->isFinalSaving)
    {
        keeper->isFinalSaving = 0;

        if (status != DC_OK)
            keeper->told |= NET_KEEPER_TELL_FINAL_FAILED;

        return NET_KEEPER_FINAL_SAVED;
    }

    /* a final save was asked while this one was under way */
    if (keeper->isFinalAsked && NetKeeper_SaveFinal(keeper) != DC_OK)
        return NET_KEEPER_FINAL_SAVED;

    return NET_KEEPER_NOTHING;
}

NetKeeperResult NetKeeper_OnJobDone(NetKeeper *keeper, uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == NET_KEEPER_TAG_LOAD)
        return netKeeperOnLoaded(keeper, status, nowMs);

    if (tag == NET_KEEPER_TAG_SAVE && keeper->isSaving)
        return netKeeperOnSaved(keeper, status, nowMs);

    return NET_KEEPER_NOTHING;
}

uint32_t NetKeeper_TakeTold(NetKeeper *keeper)
{
    uint32_t told = keeper->told;

    keeper->told = 0;
    return told;
}
