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

   The network's hold is always armed against the state last written, the one loaded
   until a save of the run is written (Net_Hold): our requests wait once a counter
   reaches the hold point. The keeper watches the counters itself, so a hold is seen
   with no request waiting too, as when the store hangs; it is told once a save failed,
   it lasted NET_SAVE_HOLD_TELL_MS or a request left held, and its end with the save
   written that ends it. A start's hold, until its first save, and one a burst of
   traffic within a capture brings, are not told.

   The keeper reaches the store and the network through calls the actor gives, and
   says what is to be logged as NET_KEEPER_TELL_* bits, so a suite turns it alone. */

#include <stdint.h>
#include "store.h"
#include "net.h"

#define NET_KEEPER_TAG_LOAD 1
#define NET_KEEPER_TAG_SAVE 2

/* What there is to tell, for the actor's log. */
#define NET_KEEPER_TELL_SAVE_FAILED 0x01    /* a save failed: told once until one is written */
#define NET_KEEPER_TELL_SAVED_AGAIN 0x02
#define NET_KEEPER_TELL_HOLDING 0x04        /* our requests wait for a save */
#define NET_KEEPER_TELL_SENDING 0x08        /* a save written, they go on */
#define NET_KEEPER_TELL_PASSED 0x10         /* a counter ran past what a restart comes back to */
#define NET_KEEPER_TELL_FINAL_FAILED 0x20   /* the last save before the stop */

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
   Store_Submit and to Net (submit, Net_Capture, Net_Hold, Net_IsHolding,
   Net_Counters); a suite's are its own. */
typedef struct NetKeeperCalls
{
    void *context;
    DcStatus (*submit)(void *context, uint16_t tag, StoreJob *job);
    DcStatus (*capture)(void *context, NetSaved *out);
    void (*hold)(void *context, const NetSaved *written);
    int (*isHolding)(void *context);
    void (*counters)(void *context, Security_KeyState *live);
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

/* Where the telling of a hold stands. */
typedef enum NetKeeperHold
{
    NET_KEEPER_HOLD_NONE = 0,
    NET_KEEPER_HOLD_SEEN = 1,       /* since holdSinceMs, not told */
    NET_KEEPER_HOLD_TOLD = 2
} NetKeeperHold;

typedef struct NetKeeperStats
{
    uint32_t saves;
    uint32_t savesFailed;
    uint32_t captures;
    uint32_t holds;                 /* holds told: once an outage */
} NetKeeperStats;

typedef struct NetKeeper
{
    NetKeeperCalls calls;
    uint32_t net;
    StoreJob loadJob;
    StoreJob saveJob;
    NetKeeperSave save;         /* lent is with the store while saving */
    NetKeeperHold hold;
    int isDueNow;               /* the network just came up: written at once */
    int isFailing;              /* the last save failed, which was told */
    int hasWritten;
    int isPassedTold;
    uint32_t writtenAtMs;
    uint32_t capturedAtMs;
    uint32_t holdSinceMs;
    uint32_t told;              /* NET_KEEPER_TELL_* not yet taken */
    NetKeeperStats stats;
    NetSaved loaded;            /* as read, then as the network starts from it: jumped */
    NetSaved lent;
    NetSaved written;           /* the last state the store confirmed, or loaded as read */
    NetSaved current;
} NetKeeper;

void NetKeeper_Init(NetKeeper *keeper, const NetKeeperCalls *calls, uint32_t net);

/* Asks the store for the kept network; NET_KEEPER_LOADED or another result follows. */
DcStatus NetKeeper_Load(NetKeeper *keeper);
const NetSaved *NetKeeper_Loaded(const NetKeeper *keeper);
/* The network started: its hold armed against the state loaded, when one was; a new
   network's is armed by its first save written. */
void NetKeeper_Started(NetKeeper *keeper);

/* The network came up: it is written at the next tick, whatever the policy says. */
void NetKeeper_SaveSoon(NetKeeper *keeper);
/* Watches the hold, captures the running network every NET_SAVE_CAPTURE_MS and saves it when due. */
void NetKeeper_Tick(NetKeeper *keeper, uint32_t nowMs);
/* Saves the network now, for the stop: DC_OK and NET_KEEPER_FINAL_SAVED follows;
   anything else when it cannot be captured or the store refuses it, told, and the stop
   goes on at once. */
DcStatus NetKeeper_SaveFinal(NetKeeper *keeper);
/* A request left the network held: its hold is told now if it was not, before the
   request's confirm goes on. */
void NetKeeper_HeldOut(NetKeeper *keeper);

/* An answered job of the keeper's; NET_KEEPER_NOTHING for one that is not. */
NetKeeperResult NetKeeper_OnJobDone(NetKeeper *keeper, uint16_t tag, DcStatus status, uint32_t nowMs);

/* What there is to tell since it was last taken, NET_KEEPER_TELL_* bits. */
uint32_t NetKeeper_TakeTold(NetKeeper *keeper);

#endif /* NET_KEEPER_H */
