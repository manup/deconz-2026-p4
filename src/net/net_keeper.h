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

   The state loaded is taken as written, as it is on disk; the one the network starts
   from has its network keys' counters moved on by the jump (NetSave_Jump), and a
   start whose counter has no room for it fails.

   A save that fails is told once, and once more when one is written again. A network
   key's counter that ran past what a restart from the state written comes back to is
   told once until a save is written, from each capture, whatever waits to be sent. It
   is watched once the run's first save is answered or out NET_KEEPER_SAVE_LATE_MS: a
   start runs from that very point of what was loaded until then.

   The keeper reaches the store and the network through calls the actor gives, and
   says what is to be logged as NET_KEEPER_TELL_* bits, so a suite turns it alone. */

#include <stdint.h>
#include "store.h"
#include "net.h"

#define NET_KEEPER_TAG_LOAD 1
#define NET_KEEPER_TAG_SAVE 2
/* a save out this long opens the counter's watch as an answer would: a first save that
   hangs is not waited for */
#define NET_KEEPER_SAVE_LATE_MS 10000

/* What there is to tell, for the actor's log. */
#define NET_KEEPER_TELL_SAVE_FAILED 0x01    /* a save failed, failedStatus: told once until one is written */
#define NET_KEEPER_TELL_SAVED_AGAIN 0x02
#define NET_KEEPER_TELL_PASSED 0x04         /* a counter ran past what a restart comes back to */
#define NET_KEEPER_TELL_FINAL_FAILED 0x08   /* the last save before the stop */

/* What an answered job means for the actor. */
typedef enum NetKeeperResult
{
    NET_KEEPER_NOTHING = 0,         /* a save that went on as before */
    NET_KEEPER_LOADED = 1,          /* NetKeeper_Loaded holds the network to come back */
    NET_KEEPER_NOTHING_SAVED = 2,   /* no network is kept: a new one is formed */
    NET_KEEPER_UNREADABLE = 3,      /* one is kept but cannot be read: none may be formed over it */
    NET_KEEPER_FINAL_SAVED = 4,     /* the last save before the stop is done, or failed and told */
    NET_KEEPER_COUNTER_FULL = 5     /* one is kept but a network key's counter has no room for the
                                       jump: it cannot start, and none may be formed over it */
} NetKeeperResult;

/* The keeper's calls on the store and the network: the actor's give them to
   Store_Submit and to Net_Capture; a suite's are its own. */
typedef struct NetKeeperCalls
{
    void *context;
    DcStatus (*submit)(void *context, uint16_t tag, StoreJob *job);
    DcStatus (*capture)(void *context, NetSaved *out);
} NetKeeperCalls;

/* Where the keeper's saves stand. */
typedef enum NetKeeperSave
{
    NET_KEEPER_IDLE = 0,            /* none with the store */
    NET_KEEPER_SAVING = 1,          /* one with the store */
    NET_KEEPER_SAVING_THEN_FINAL = 2, /* one with the store, the stop's last to follow */
    NET_KEEPER_FINAL_SAVING = 3,    /* the stop's last with the store */
    NET_KEEPER_DONE = 4             /* the last done, or not to be: none more */
} NetKeeperSave;

typedef struct NetKeeperStats
{
    uint32_t saves;
    uint32_t savesFailed;
    uint32_t captures;
} NetKeeperStats;

typedef struct NetKeeper
{
    NetKeeperCalls calls;
    uint32_t net;
    StoreJob loadJob;
    StoreJob saveJob;
    NetKeeperSave save;         /* lent is with the store while saving */
    int isDueNow;               /* the network just came up: written at once */
    int isFailing;              /* the last save failed, which was told */
    DcStatus failedStatus;      /* the store's answer to the save told failed */
    int hasWritten;
    int isWatching;             /* a save of this run answered, or out too long */
    int isPassedTold;           /* told since the last save written */
    uint32_t writtenAtMs;
    uint32_t capturedAtMs;
    uint32_t savingSinceMs;
    uint32_t told;              /* NET_KEEPER_TELL_* not yet taken */
    NetKeeperStats stats;
    NetSaved loaded;            /* as read, then as the network starts from it: jumped */
    NetSaved lent;
    NetSaved written;           /* the last state the store confirmed, or loaded as read */
    NetSaved current;
} NetKeeper;

void NetKeeper_Init(NetKeeper *keeper, const NetKeeperCalls *calls, uint32_t net);

/* Asks the store for the kept network, a run begun afresh; NET_KEEPER_LOADED or another
   result follows. */
DcStatus NetKeeper_Load(NetKeeper *keeper);
const NetSaved *NetKeeper_Loaded(const NetKeeper *keeper);

/* The network came up: it is written at the next tick, whatever the policy says. */
void NetKeeper_SaveSoon(NetKeeper *keeper);
/* Captures the running network every NET_SAVE_CAPTURE_MS, a save under way or not, watches
   its counter and saves it when due. */
void NetKeeper_Tick(NetKeeper *keeper, uint32_t nowMs);
/* Saves the network now, for the stop: DC_OK and NET_KEEPER_FINAL_SAVED follows;
   anything else when it cannot be captured or the store refuses it, told, and the stop
   goes on at once. */
DcStatus NetKeeper_SaveFinal(NetKeeper *keeper);
/* An answered job of the keeper's; NET_KEEPER_NOTHING for one that is not. */
NetKeeperResult NetKeeper_OnJobDone(NetKeeper *keeper, uint16_t tag, DcStatus status, uint32_t nowMs);

/* What there is to tell since it was last taken, NET_KEEPER_TELL_* bits. */
uint32_t NetKeeper_TakeTold(NetKeeper *keeper);

#endif /* NET_KEEPER_H */
