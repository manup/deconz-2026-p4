/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_DB_SYNC_H
#define NET_DB_SYNC_H

/* What keeps a network between runs, on the net actor's side: its load at start, its
   saves while it runs, and the last one before it stops. The jobs run on the store's
   thread on buffers the db sync lends; a buffer lent is not touched until its job is
   answered. The db sync reaches the store and the network through calls the actor gives,
   and says what is to be logged as NET_DB_SYNC_TELL_* bits, so a suite turns it alone. */

#include <stdint.h>
#include "store.h"
#include "net.h"

#define NET_DB_SYNC_TAG_LOAD 1
#define NET_DB_SYNC_TAG_SAVE 2
/* a save out this long opens the counter's watch as an answer would: a first save that
   hangs is not waited for */
#define NET_DB_SYNC_SAVE_LATE_MS 10000

#define NET_DB_SYNC_TELL_SAVE_FAILED 0x01    /* a save failed, failedStatus: told once until one is written */
#define NET_DB_SYNC_TELL_SAVED_AGAIN 0x02
#define NET_DB_SYNC_TELL_PASSED 0x04         /* a counter ran past what a restart comes back to */
#define NET_DB_SYNC_TELL_FINAL_FAILED 0x08   /* the last save before the stop */

typedef enum NetDbSyncResult
{
    NET_DB_SYNC_NOTHING = 0,         /* nothing for the actor to do */
    NET_DB_SYNC_LOADED = 1,          /* NetDbSync_Loaded holds the network to come back */
    NET_DB_SYNC_NOTHING_SAVED = 2,   /* no network is kept: a new one is formed */
    NET_DB_SYNC_UNREADABLE = 3,      /* one is kept but cannot be read: none may be formed over it */
    NET_DB_SYNC_FINAL_SAVED = 4,     /* the last save before the stop is done, or failed and told */
    NET_DB_SYNC_COUNTER_FULL = 5     /* one is kept but a network key's counter has no room for the
                                        jump: it cannot start, and none may be formed over it */
} NetDbSyncResult;

typedef struct NetDbSyncCalls
{
    void *context;
    DcStatus (*submit)(void *context, uint16_t tag, StoreJob *job);
    DcStatus (*capture)(void *context, NetSaved *out);
} NetDbSyncCalls;

typedef enum NetDbSyncSave
{
    NET_DB_SYNC_IDLE = 0,            /* none with the store */
    NET_DB_SYNC_SAVING = 1,          /* one with the store */
    NET_DB_SYNC_SAVING_THEN_FINAL = 2, /* one with the store, the stop's last to follow */
    NET_DB_SYNC_FINAL_SAVING = 3,    /* the stop's last with the store */
    NET_DB_SYNC_DONE = 4             /* the last done, or not to be: none more */
} NetDbSyncSave;

typedef struct NetDbSyncStats
{
    uint32_t saves;
    uint32_t savesFailed;
    uint32_t captures;
} NetDbSyncStats;

typedef struct NetDbSync
{
    NetDbSyncCalls calls;
    uint32_t net;
    StoreJob loadJob;
    StoreJob saveJob;
    NetDbSyncSave save;         /* lent is with the store while saving */
    int isDueNow;               /* the network just came up: written at once */
    int isFailing;              /* the last save failed, which was told */
    DcStatus failedStatus;      /* the store's answer to the save told failed */
    int hasWritten;
    int isWatching;             /* a save of this run answered, or out too long */
    int isPassedTold;           /* told since the last save written */
    uint32_t writtenAtMs;
    uint32_t capturedAtMs;
    uint32_t savingSinceMs;
    uint32_t told;              /* NET_DB_SYNC_TELL_* not yet taken */
    NetDbSyncStats stats;
    NetSaved loaded;            /* as read, then as the network starts from it: jumped */
    NetSaved lent;
    NetSaved written;           /* the last state the store confirmed, or loaded as read */
    NetSaved current;
} NetDbSync;

void NetDbSync_Init(NetDbSync *dbSync, const NetDbSyncCalls *calls, uint32_t net);

/* Asks the store for the kept network, a run begun afresh; NET_DB_SYNC_LOADED or another
   result follows. */
DcStatus NetDbSync_Load(NetDbSync *dbSync);
const NetSaved *NetDbSync_Loaded(const NetDbSync *dbSync);

/* The network came up: it is written at the next tick, whatever the policy says. */
void NetDbSync_SaveSoon(NetDbSync *dbSync);
/* Captures the running network every NET_SAVE_CAPTURE_MS, a save under way or not, watches
   its counter and saves it when due. */
void NetDbSync_Tick(NetDbSync *dbSync, uint32_t nowMs);
/* Saves the network now, for the stop: DC_OK and NET_DB_SYNC_FINAL_SAVED follows;
   anything else when it cannot be captured or the store refuses it, told, and the stop
   goes on at once. */
DcStatus NetDbSync_SaveFinal(NetDbSync *dbSync);
/* What an answered job means for the actor; NET_DB_SYNC_NOTHING too for one not the db sync's. */
NetDbSyncResult NetDbSync_OnJobDone(NetDbSync *dbSync, uint16_t tag, DcStatus status, uint32_t nowMs);

/* NET_DB_SYNC_TELL_* bits since they were last taken. */
uint32_t NetDbSync_TakeTold(NetDbSync *dbSync);

#endif /* NET_DB_SYNC_H */
