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
#include "net_db_sync.h"

/* the jobs, on the store's thread: they touch only the buffer lent and the network's number */
static DcStatus netDbSyncLoadRun(SqlDb *db, void *context)
{
    NetDbSync *dbSync = (NetDbSync *)context;

    return NetStateDb_Read(db, dbSync->net, &dbSync->loaded);
}

static DcStatus netDbSyncSaveRun(SqlDb *db, void *context)
{
    NetDbSync *dbSync = (NetDbSync *)context;

    return NetStateDb_Write(db, dbSync->net, &dbSync->lent);
}

static DcStatus netDbSyncSubmitSave(NetDbSync *dbSync, NetDbSyncSave saving)
{
    DcStatus status;

    dbSync->lent = dbSync->current;
    status = dbSync->calls.submit(dbSync->calls.context, NET_DB_SYNC_TAG_SAVE, &dbSync->saveJob);

    if (status == DC_OK)
        dbSync->save = saving;

    return status;
}

void NetDbSync_Init(NetDbSync *dbSync, const NetDbSyncCalls *calls, uint32_t net)
{
    Dc_memset(dbSync, 0, sizeof(*dbSync));
    dbSync->calls = *calls;
    dbSync->net = net;
    dbSync->save = NET_DB_SYNC_IDLE;
    dbSync->loadJob.run = netDbSyncLoadRun;
    dbSync->loadJob.context = dbSync;
    dbSync->saveJob.run = netDbSyncSaveRun;
    dbSync->saveJob.context = dbSync;
}

DcStatus NetDbSync_Load(NetDbSync *dbSync)
{
    /* a run of its own: nothing an earlier start of the process left counts */
    dbSync->save = NET_DB_SYNC_IDLE;
    dbSync->isDueNow = 0;
    dbSync->isFailing = 0;
    dbSync->hasWritten = 0;
    dbSync->isWatching = 0;
    dbSync->isPassedTold = 0;
    dbSync->writtenAtMs = 0;
    dbSync->capturedAtMs = 0;
    dbSync->savingSinceMs = 0;
    dbSync->told = 0;
    return dbSync->calls.submit(dbSync->calls.context, NET_DB_SYNC_TAG_LOAD, &dbSync->loadJob);
}

const NetSaved *NetDbSync_Loaded(const NetDbSync *dbSync)
{
    return &dbSync->loaded;
}

void NetDbSync_SaveSoon(NetDbSync *dbSync)
{
    dbSync->isDueNow = 1;
}

/* A network key's counter captured past the restart point of what was written, told
   once until a save is written. */
static void netDbSyncWatch(NetDbSync *dbSync, uint32_t nowMs)
{
    if (dbSync->save == NET_DB_SYNC_SAVING && (uint32_t)(nowMs - dbSync->savingSinceMs) >= NET_DB_SYNC_SAVE_LATE_MS)
        dbSync->isWatching = 1;

    if (!dbSync->isWatching || dbSync->isPassedTold)
        return;

    if (!NetSave_HasPassed(&dbSync->written.state, &dbSync->current.state))
        return;

    dbSync->isPassedTold = 1;
    dbSync->told |= NET_DB_SYNC_TELL_PASSED;
}

/* 1 when the network is to be captured: every NET_SAVE_CAPTURE_MS, and at once when it is
   to be written now and no save is under way. */
static int netDbSyncIsCaptureDue(const NetDbSync *dbSync, uint32_t nowMs)
{
    if (dbSync->isDueNow && dbSync->save == NET_DB_SYNC_IDLE)
        return 1;

    return (uint32_t)(nowMs - dbSync->capturedAtMs) >= NET_SAVE_CAPTURE_MS;
}

void NetDbSync_Tick(NetDbSync *dbSync, uint32_t nowMs)
{
    /* the stop's last save captures its own */
    if (dbSync->save != NET_DB_SYNC_IDLE && dbSync->save != NET_DB_SYNC_SAVING)
        return;

    if (!netDbSyncIsCaptureDue(dbSync, nowMs))
        return;

    dbSync->capturedAtMs = nowMs;

    if (dbSync->calls.capture(dbSync->calls.context, &dbSync->current) != DC_OK)
        return;

    dbSync->stats.captures++;
    netDbSyncWatch(dbSync, nowMs);

    if (dbSync->save != NET_DB_SYNC_IDLE)
        return;

    if (!dbSync->isDueNow &&
        !NetSave_IsDue(&dbSync->written, dbSync->hasWritten, &dbSync->current, nowMs - dbSync->writtenAtMs))
        return;

    if (netDbSyncSubmitSave(dbSync, NET_DB_SYNC_SAVING) == DC_OK)
    {
        dbSync->isDueNow = 0;
        dbSync->savingSinceMs = nowMs;
    }
}

DcStatus NetDbSync_SaveFinal(NetDbSync *dbSync)
{
    DcStatus status;

    /* the save under way is answered first; the final one follows it */
    if (dbSync->save == NET_DB_SYNC_SAVING)
    {
        dbSync->save = NET_DB_SYNC_SAVING_THEN_FINAL;
        return DC_OK;
    }

    if (dbSync->save == NET_DB_SYNC_SAVING_THEN_FINAL || dbSync->save == NET_DB_SYNC_FINAL_SAVING)
        return DC_OK;

    if (dbSync->save == NET_DB_SYNC_DONE)
        return DC_ERR_STATE;

    dbSync->save = NET_DB_SYNC_DONE;
    status = dbSync->calls.capture(dbSync->calls.context, &dbSync->current);

    if (status == DC_OK)
        status = netDbSyncSubmitSave(dbSync, NET_DB_SYNC_FINAL_SAVING);

    if (status != DC_OK)
        dbSync->told |= NET_DB_SYNC_TELL_FINAL_FAILED;

    return status;
}

/* What was loaded is what the store holds, and what a restart would go back to; the
   network starts from it jumped. */
static NetDbSyncResult netDbSyncOnLoaded(NetDbSync *dbSync, DcStatus status, uint32_t nowMs)
{
    if (status == DC_OK)
    {
        dbSync->written = dbSync->loaded;
        dbSync->hasWritten = 1;
        dbSync->writtenAtMs = nowMs;

        if (NetSave_Jump(&dbSync->loaded.state) != DC_OK)
            return NET_DB_SYNC_COUNTER_FULL;

        return NET_DB_SYNC_LOADED;
    }

    if (status == DC_ERR_NOT_FOUND)
        return NET_DB_SYNC_NOTHING_SAVED;

    return NET_DB_SYNC_UNREADABLE;
}

static NetDbSyncResult netDbSyncOnSaved(NetDbSync *dbSync, DcStatus status, uint32_t nowMs)
{
    NetDbSyncSave was = dbSync->save;

    dbSync->save = NET_DB_SYNC_IDLE;
    dbSync->isWatching = 1;

    if (status == DC_OK)
    {
        dbSync->written = dbSync->lent;
        dbSync->hasWritten = 1;
        dbSync->writtenAtMs = nowMs;
        dbSync->stats.saves++;

        if (dbSync->isFailing)
            dbSync->told |= NET_DB_SYNC_TELL_SAVED_AGAIN;

        dbSync->isFailing = 0;
        dbSync->isPassedTold = 0;
    }
    else
    {
        dbSync->stats.savesFailed++;

        /* the stop's last save is not tried again: its failure is told as the last */
        if (!dbSync->isFailing && was != NET_DB_SYNC_FINAL_SAVING)
        {
            dbSync->told |= NET_DB_SYNC_TELL_SAVE_FAILED;
            dbSync->failedStatus = status;
        }

        dbSync->isFailing = 1;
    }

    if (was == NET_DB_SYNC_FINAL_SAVING)
    {
        dbSync->save = NET_DB_SYNC_DONE;

        if (status != DC_OK)
            dbSync->told |= NET_DB_SYNC_TELL_FINAL_FAILED;

        return NET_DB_SYNC_FINAL_SAVED;
    }

    /* a final save was asked while this one was under way */
    if (was == NET_DB_SYNC_SAVING_THEN_FINAL && NetDbSync_SaveFinal(dbSync) != DC_OK)
        return NET_DB_SYNC_FINAL_SAVED;

    return NET_DB_SYNC_NOTHING;
}

NetDbSyncResult NetDbSync_OnJobDone(NetDbSync *dbSync, uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == NET_DB_SYNC_TAG_LOAD)
        return netDbSyncOnLoaded(dbSync, status, nowMs);

    if (tag == NET_DB_SYNC_TAG_SAVE &&
        (dbSync->save == NET_DB_SYNC_SAVING || dbSync->save == NET_DB_SYNC_SAVING_THEN_FINAL ||
         dbSync->save == NET_DB_SYNC_FINAL_SAVING))
        return netDbSyncOnSaved(dbSync, status, nowMs);

    return NET_DB_SYNC_NOTHING;
}

uint32_t NetDbSync_TakeTold(NetDbSync *dbSync)
{
    uint32_t told = dbSync->told;

    dbSync->told = 0;
    return told;
}
