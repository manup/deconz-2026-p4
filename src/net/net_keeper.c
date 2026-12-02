/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_log.h"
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

static DcStatus netKeeperSubmitSave(NetKeeper *keeper)
{
    DcStatus status;

    keeper->lent = keeper->current;
    status = Store_Submit(keeper->owner, NET_KEEPER_TAG_SAVE, &keeper->saveJob);

    if (status == DC_OK)
        keeper->isSaving = 1;

    return status;
}

void NetKeeper_Init(NetKeeper *keeper, am_actor_id owner, uint32_t net)
{
    keeper->owner = owner;
    keeper->net = net;
    keeper->loadJob.run = netKeeperLoadRun;
    keeper->loadJob.context = keeper;
    keeper->saveJob.run = netKeeperSaveRun;
    keeper->saveJob.context = keeper;
    keeper->isSaving = 0;
    keeper->isFinalAsked = 0;
    keeper->isFinalSaving = 0;
    keeper->isDueNow = 0;
    keeper->isFailing = 0;
    keeper->hasWritten = 0;
    keeper->writtenAtMs = 0;
    keeper->capturedAtMs = 0;
    keeper->stats.saves = 0;
    keeper->stats.savesFailed = 0;
    keeper->stats.captures = 0;
}

DcStatus NetKeeper_Load(NetKeeper *keeper)
{
    return Store_Submit(keeper->owner, NET_KEEPER_TAG_LOAD, &keeper->loadJob);
}

const NetSaved *NetKeeper_Loaded(const NetKeeper *keeper)
{
    return &keeper->loaded;
}

void NetKeeper_SaveSoon(NetKeeper *keeper)
{
    keeper->isDueNow = 1;
}

void NetKeeper_Tick(NetKeeper *keeper, Net *net, uint32_t nowMs)
{
    if (keeper->isSaving || keeper->isFinalAsked)
        return;

    if (!keeper->isDueNow && (uint32_t)(nowMs - keeper->capturedAtMs) < NET_SAVE_CAPTURE_MS)
        return;

    keeper->capturedAtMs = nowMs;

    if (Net_Capture(net, &keeper->current) != DC_OK)
        return;

    keeper->stats.captures++;

    if (!keeper->isDueNow &&
        !NetSave_IsDue(&keeper->written, keeper->hasWritten, &keeper->current, nowMs - keeper->writtenAtMs))
        return;

    if (netKeeperSubmitSave(keeper) == DC_OK)
        keeper->isDueNow = 0;
}

DcStatus NetKeeper_SaveFinal(NetKeeper *keeper, Net *net)
{
    keeper->isFinalAsked = 1;

    /* the save under way is answered first; the final one follows it */
    if (keeper->isSaving)
        return DC_OK;

    if (Net_Capture(net, &keeper->current) != DC_OK)
        return DC_ERR_STATE;

    keeper->isFinalSaving = 1;
    return netKeeperSubmitSave(keeper);
}

/* What was loaded is what the store holds: a hold before the first save of the run is
   against it, as a restart would go back to it. */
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

static NetKeeperResult netKeeperOnSaved(NetKeeper *keeper, Net *net, DcStatus status, uint32_t nowMs)
{
    keeper->isSaving = 0;

    if (status == DC_OK)
    {
        keeper->written = keeper->lent;
        keeper->hasWritten = 1;
        keeper->writtenAtMs = nowMs;
        keeper->stats.saves++;
        Net_Hold(net, 0);

        if (keeper->isFailing)
            DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_NET, "network 0 is saved again");

        keeper->isFailing = 0;
    }
    else
    {
        keeper->stats.savesFailed++;

        if (!keeper->isFailing)
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_NET,
                       "a save of network 0 failed; it is tried again, told once until one is written");

        keeper->isFailing = 1;

        /* a network never written is not kept: a restart forms another, which replays none of its frames */
        if (keeper->hasWritten)
            Net_Hold(net, &keeper->written);
    }

    if (keeper->isFinalSaving)
    {
        keeper->isFinalSaving = 0;

        if (status != DC_OK)
            DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_NET, "the last save of network 0 before its stop failed");

        return NET_KEEPER_FINAL_SAVED;
    }

    /* a final save was asked while this one was under way */
    if (keeper->isFinalAsked && NetKeeper_SaveFinal(keeper, net) != DC_OK)
        return NET_KEEPER_FINAL_SAVED;

    return NET_KEEPER_NOTHING;
}

NetKeeperResult NetKeeper_OnJobDone(NetKeeper *keeper, Net *net, uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == NET_KEEPER_TAG_LOAD)
        return netKeeperOnLoaded(keeper, status, nowMs);

    if (tag == NET_KEEPER_TAG_SAVE && keeper->isSaving)
        return netKeeperOnSaved(keeper, net, status, nowMs);

    return NET_KEEPER_NOTHING;
}
