/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef NET_KEEPER_H
#define NET_KEEPER_H

/* What keeps a network between runs, on the net actor's side: its load at start,
   its saves while it runs (net_save.h decides when), and the last one before it
   stops. The jobs run on the store's thread (store.h) on buffers the keeper lends:
   one being written, and the last one the store confirmed, which the policy compares
   with; a buffer lent is not touched until its job is answered.

   From a save that fails until one is written the network's requests are held against
   the state last written (Net_Hold), the one loaded until a save of this run is. */

#include <stdint.h>
#include "actor/plugin.h"
#include "store.h"
#include "net.h"

#define NET_KEEPER_TAG_LOAD 1
#define NET_KEEPER_TAG_SAVE 2

/* What an answered job means for the actor. */
typedef enum NetKeeperResult
{
    NET_KEEPER_NOTHING = 0,         /* a save that went on as before */
    NET_KEEPER_LOADED = 1,          /* NetKeeper_Loaded holds the network to come back */
    NET_KEEPER_NOTHING_SAVED = 2,   /* no network is kept: a new one is formed */
    NET_KEEPER_UNREADABLE = 3,      /* one is kept but cannot be read: none may be formed over it */
    NET_KEEPER_FINAL_SAVED = 4      /* the last save before the stop is done, or failed and logged */
} NetKeeperResult;

typedef struct NetKeeperStats
{
    uint32_t saves;
    uint32_t savesFailed;
    uint32_t captures;
} NetKeeperStats;

typedef struct NetKeeper
{
    am_actor_id owner;
    uint32_t net;
    StoreJob loadJob;
    StoreJob saveJob;
    int isSaving;               /* lent is with the store */
    int isFinalAsked;
    int isFinalSaving;
    int isDueNow;               /* the network just came up: written at once */
    int isFailing;              /* the last save failed, which was told */
    int hasWritten;
    uint32_t writtenAtMs;
    uint32_t capturedAtMs;
    NetKeeperStats stats;
    NetSaved loaded;
    NetSaved lent;
    NetSaved written;           /* the last state the store confirmed, or loaded */
    NetSaved current;
} NetKeeper;

void NetKeeper_Init(NetKeeper *keeper, am_actor_id owner, uint32_t net);

/* Asks the store for the kept network; NET_KEEPER_LOADED or another result follows. */
DcStatus NetKeeper_Load(NetKeeper *keeper);
const NetSaved *NetKeeper_Loaded(const NetKeeper *keeper);

/* The network came up: it is written at the next tick, whatever the policy says. */
void NetKeeper_SaveSoon(NetKeeper *keeper);
/* Captures the running network every NET_SAVE_CAPTURE_MS and saves it when due. */
void NetKeeper_Tick(NetKeeper *keeper, Net *net, uint32_t nowMs);
/* Saves the network now, for the stop: DC_OK and NET_KEEPER_FINAL_SAVED follows;
   anything else when there is nothing to save, and the stop goes on at once. */
DcStatus NetKeeper_SaveFinal(NetKeeper *keeper, Net *net);

/* An answered job of the keeper's; NET_KEEPER_NOTHING for one that is not. */
NetKeeperResult NetKeeper_OnJobDone(NetKeeper *keeper, Net *net, uint16_t tag, DcStatus status, uint32_t nowMs);

#endif /* NET_KEEPER_H */
