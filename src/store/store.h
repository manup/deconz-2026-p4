/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef STORE_H
#define STORE_H

/* The store actor: the only owner of the database connection (docs/plan.md A5).

   It knows no table. An actor that keeps data lends the store a job, a function and
   its context, which runs on the store's thread against the connection; each actor's
   tables are its own code (net_state_db.c for a network's). The requester owns the
   job and its context and must not touch them until STORE_M_JOB_DONE comes back.

   The jobs that arrive together run in one transaction, each in a savepoint of its
   own: a job that fails takes back only its own writes. STORE_M_JOB_DONE is sent
   after the commit, so DC_OK means written; when the commit fails, every job of the
   batch answers DC_ERR_IO. The store is the supervisor's first component, so it
   starts before and stops after every actor that lends it jobs. */

#include <stdint.h>
#include "actor/plugin.h"
#include "dc_status.h"
#include "sql.h"

#define STORE_QUEUE_CAPACITY 32

/* requester to store: u16 tag, u64 job (a StoreJob's address) */
#define STORE_M_JOB         AM_MESSAGE_ID_SPECIFIC_NOTIFY(1)
/* store to requester: u16 tag, u8 status (DcStatus) */
#define STORE_M_JOB_DONE    AM_MESSAGE_ID_SPECIFIC_NOTIFY(2)

typedef DcStatus (*StoreJobRun)(SqlDb *db, void *context);

typedef struct StoreJob
{
    StoreJobRun run;
    void *context;
} StoreJob;

typedef struct StoreStats
{
    uint32_t jobsRun;
    uint32_t jobsFailed;
    uint32_t batches;
    uint32_t commitsFailed;
} StoreStats;

/* Creates the store's queue, actor and thread; the database at path opens on the
   supervisor's LIFECYCLE_M_START. path must outlive the store. */
DcStatus Store_Init(const char *path);

/* Lends job to the store; STORE_M_JOB_DONE with tag answers it. */
DcStatus Store_Submit(am_actor_id requester, uint16_t tag, StoreJob *job);
/* Reads a STORE_M_JOB_DONE; 0 when msg is not one. */
int Store_IsJobDone(struct am_message *msg, uint16_t *tag, DcStatus *status);

/* Read on the store's thread or after Rt_Shutdown. */
void Store_GetStats(StoreStats *stats);

#endif /* STORE_H */
