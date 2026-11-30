/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef STATS_ACTOR_H
#define STATS_ACTOR_H

/* The web app's stats actor, on the core queue beside the model: the
   http actor's handler for GET /stats. A request asks the store, network 0 and the http
   actor for their reports (stats.h), each answering on its own thread, and reads on core
   what core owns: the model, its scratch, the atoms, the DDFs and the runtime. Once all
   have answered, or STATS_ACTOR_WAIT_MS have passed, every request waiting gets the
   snapshot (stats_json.h); a source that has not answered is shown with its last report,
   as not answered. Nothing is asked while nobody asks it.

   The page's WebSocket on /stats is taken with a 101. While one is open the http actor
   lends a slot for the sockets' next frame, and the snapshot goes into it a
   STATS_ACTOR_PUSH_MS after the last one, or with a GET's round under way. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "dc_str.h"
#include "dc_atom.h"
#include "arena.h"
#include "ddf_index.h"
#include "ddf_load.h"

#define STATS_ACTOR_WAIT_MS 250u
#define STATS_ACTOR_PUSH_MS 1000u

typedef struct StatsActorConfig
{
    DcStr version;                  /* must outlive the actor */
    int hasNetwork;                 /* network 0 runs, and is asked */
    int hasHttp;
    const Arena *ddfArena;          /* the core thread's, as the actor's; 0: none */
    const DdfIndex *ddf;
    const DdfLoad *ddfLoad;         /* 0: none */
    DcAtoms *atoms;
    uint64_t startMs;               /* Pl_MonotonicMs() at the start, from which t counts */
} StatsActorConfig;

/* Registers the actor on the core queue, which main.c creates and serves. */
DcStatus StatsActor_Init(const StatsActorConfig *config);

#endif /* STATS_ACTOR_H */
