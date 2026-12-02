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

static DcStatus netKeeperSubmitSave(NetKeeper *keeper, NetKeeperSave saving)
{
    DcStatus status;

    keeper->lent = keeper->current;
    status = keeper->calls.submit(keeper->calls.context, NET_KEEPER_TAG_SAVE, &keeper->saveJob);

    if (status == DC_OK)
        keeper->save = saving;

    return status;
}

void NetKeeper_Init(NetKeeper *keeper, const NetKeeperCalls *calls, uint32_t net)
{
    Dc_memset(keeper, 0, sizeof(*keeper));
    keeper->calls = *calls;
    keeper->net = net;
    keeper->save = NET_KEEPER_IDLE;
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

void NetKeeper_SaveSoon(NetKeeper *keeper)
{
    keeper->isDueNow = 1;
}

/* A network key's counter past the restart point of what was written, told once a run.
   Not watched until the run's first save is answered: the run starts at that point of
   what was loaded, and its frames pass it until a save is written. */
static void netKeeperWatch(NetKeeper *keeper)
{
    Security_KeyState live;

    if (keeper->isPassedTold || !keeper->hasWritten || (!keeper->hasSaved && !keeper->isFailing))
        return;

    keeper->calls.counters(keeper->calls.context, &live);

    if (!NetSave_HasPassed(&keeper->written.state, &live))
        return;

    keeper->isPassedTold = 1;
    keeper->told |= NET_KEEPER_TELL_PASSED;
}

void NetKeeper_Tick(NetKeeper *keeper, uint32_t nowMs)
{
    netKeeperWatch(keeper);

    if (keeper->save != NET_KEEPER_IDLE)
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

    if (netKeeperSubmitSave(keeper, NET_KEEPER_SAVING) == DC_OK)
        keeper->isDueNow = 0;
}

DcStatus NetKeeper_SaveFinal(NetKeeper *keeper)
{
    DcStatus status;

    /* the save under way is answered first; the final one follows it */
    if (keeper->save == NET_KEEPER_SAVING)
    {
        keeper->save = NET_KEEPER_SAVING_THEN_FINAL;
        return DC_OK;
    }

    if (keeper->save == NET_KEEPER_SAVING_THEN_FINAL || keeper->save == NET_KEEPER_FINAL_SAVING)
        return DC_OK;

    if (keeper->save == NET_KEEPER_DONE)
        return DC_ERR_STATE;

    keeper->save = NET_KEEPER_DONE;
    status = keeper->calls.capture(keeper->calls.context, &keeper->current);

    if (status == DC_OK)
        status = netKeeperSubmitSave(keeper, NET_KEEPER_FINAL_SAVING);

    if (status != DC_OK)
        keeper->told |= NET_KEEPER_TELL_FINAL_FAILED;

    return status;
}

/* What was loaded is what the store holds, and what a restart would go back to; the
   network starts from it jumped. */
static NetKeeperResult netKeeperOnLoaded(NetKeeper *keeper, DcStatus status, uint32_t nowMs)
{
    if (status == DC_OK)
    {
        keeper->written = keeper->loaded;
        keeper->hasWritten = 1;
        keeper->writtenAtMs = nowMs;

        if (NetSave_Jump(&keeper->loaded.state) != DC_OK)
            return NET_KEEPER_COUNTER_FULL;

        return NET_KEEPER_LOADED;
    }

    if (status == DC_ERR_NOT_FOUND)
        return NET_KEEPER_NOTHING_SAVED;

    return NET_KEEPER_UNREADABLE;
}

static NetKeeperResult netKeeperOnSaved(NetKeeper *keeper, DcStatus status, uint32_t nowMs)
{
    NetKeeperSave was = keeper->save;

    keeper->save = NET_KEEPER_IDLE;

    if (status == DC_OK)
    {
        keeper->written = keeper->lent;
        keeper->hasWritten = 1;
        keeper->hasSaved = 1;
        keeper->writtenAtMs = nowMs;
        keeper->stats.saves++;

        if (keeper->isFailing)
            keeper->told |= NET_KEEPER_TELL_SAVED_AGAIN;

        keeper->isFailing = 0;
    }
    else
    {
        keeper->stats.savesFailed++;

        if (!keeper->isFailing)
            keeper->told |= NET_KEEPER_TELL_SAVE_FAILED;

        keeper->isFailing = 1;
    }

    if (was == NET_KEEPER_FINAL_SAVING)
    {
        keeper->save = NET_KEEPER_DONE;

        if (status != DC_OK)
            keeper->told |= NET_KEEPER_TELL_FINAL_FAILED;

        return NET_KEEPER_FINAL_SAVED;
    }

    /* a final save was asked while this one was under way */
    if (was == NET_KEEPER_SAVING_THEN_FINAL && NetKeeper_SaveFinal(keeper) != DC_OK)
        return NET_KEEPER_FINAL_SAVED;

    return NET_KEEPER_NOTHING;
}

NetKeeperResult NetKeeper_OnJobDone(NetKeeper *keeper, uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == NET_KEEPER_TAG_LOAD)
        return netKeeperOnLoaded(keeper, status, nowMs);

    if (tag == NET_KEEPER_TAG_SAVE &&
        (keeper->save == NET_KEEPER_SAVING || keeper->save == NET_KEEPER_SAVING_THEN_FINAL ||
         keeper->save == NET_KEEPER_FINAL_SAVING))
        return netKeeperOnSaved(keeper, status, nowMs);

    return NET_KEEPER_NOTHING;
}

uint32_t NetKeeper_TakeTold(NetKeeper *keeper)
{
    uint32_t told = keeper->told;

    keeper->told = 0;
    return told;
}
