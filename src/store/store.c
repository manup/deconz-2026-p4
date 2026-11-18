/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/service.h"
#include "dc_log.h"
#include "rt.h"
#include "rt_ids.h"
#include "lifecycle.h"
#include "stats.h"
#include "store.h"

/* the answers of one batch, sent once it is committed */
typedef struct StoreReply
{
    am_actor_id requester;
    uint16_t tag;
    DcStatus status;
} StoreReply;

typedef struct Store
{
    struct am_actor actor;
    struct am_message_queue *queue;
    const char *path;
    SqlDb *db;
    int inTransaction;
    int isStopAsked;            /* the database closes once the batch it came in is done */
    uint16_t stopTag;
    uint32_t replyCount;
    StoreReply replies[STORE_QUEUE_CAPACITY];
    StoreStats stats;
} Store;

static Store s_store;

static void storeSendReplies(void)
{
    struct am_message *msg;
    uint32_t i;

    for (i = 0; i < s_store.replyCount; i++)
    {
        msg = Rt_NewMessage(RT_ACTOR_STORE, s_store.replies[i].requester, STORE_M_JOB_DONE);

        if (!msg)
            continue;

        Rt_Api()->msg_put_u16(msg, s_store.replies[i].tag);
        Rt_Api()->msg_put_u8(msg, (unsigned char)s_store.replies[i].status);
        Rt_Send(msg);
    }

    s_store.replyCount = 0;
}

/* Commits the batch and answers it: DC_ERR_IO for every job when the commit fails. */
static void storeEndBatch(void)
{
    uint32_t i;

    if (s_store.inTransaction)
    {
        s_store.inTransaction = 0;

        if (Sql_Exec(s_store.db, "COMMIT") != DC_OK)
        {
            Sql_Exec(s_store.db, "ROLLBACK");
            s_store.stats.commitsFailed++;
            DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_STORE, "a batch did not commit, its jobs failed");

            for (i = 0; i < s_store.replyCount; i++)
                s_store.replies[i].status = DC_ERR_IO;
        }
    }

    storeSendReplies();
}

static void storeLogHeap(void)
{
    DcLogLine line;
    SqlStats stats;

    Sql_GetStats(&stats);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_STORE);
    U_sstream_put_str(&line.ss, "database heap peak ");
    U_sstream_put_ulonglong(&line.ss, stats.heapPeak);
    U_sstream_put_str(&line.ss, " of ");
    U_sstream_put_ulonglong(&line.ss, SQL_HEAP_BYTES);
    U_sstream_put_str(&line.ss, " bytes");
    DcLog_LineEnd(&line);
}

static void storeClose(void)
{
    storeEndBatch();

    if (!s_store.db)
        return;

    Sql_Close(s_store.db);
    s_store.db = 0;
    storeLogHeap();
}

static void storeReply(am_actor_id requester, uint16_t tag, DcStatus status)
{
    StoreReply *reply;

    /* a batch never outgrows its table: it ends early instead */
    if (s_store.replyCount == STORE_QUEUE_CAPACITY)
        storeEndBatch();

    reply = &s_store.replies[s_store.replyCount];
    reply->requester = requester;
    reply->tag = tag;
    reply->status = status;
    s_store.replyCount++;
}

/* The job in a savepoint of its own, inside the batch's transaction. */
static DcStatus storeRun(const StoreJob *job)
{
    DcStatus status;

    if (!s_store.inTransaction)
    {
        if (Sql_Exec(s_store.db, "BEGIN IMMEDIATE") != DC_OK)
            return DC_ERR_IO;

        s_store.inTransaction = 1;
        s_store.stats.batches++;
    }

    if (Sql_Exec(s_store.db, "SAVEPOINT job") != DC_OK)
        return DC_ERR_IO;

    status = job->run(s_store.db, job->context);

    if (status != DC_OK)
        Sql_Exec(s_store.db, "ROLLBACK TO job");

    if (Sql_Exec(s_store.db, "RELEASE job") != DC_OK && status == DC_OK)
        status = DC_ERR_IO;

    return status;
}

static int storeOnJob(struct am_message *msg)
{
    struct am_api_functions *am = Rt_Api();
    const StoreJob *job;
    DcStatus status;
    uint16_t tag;
    uint64_t address;

    tag = am->msg_get_u16(msg);
    address = am->msg_get_u64(msg);

    if (msg->status != AM_MSG_STATUS_OK || msg->pos != msg->size || address == 0)
        return AM_CB_STATUS_INVALID;

    job = (const StoreJob *)(uintptr_t)address;

    if (!s_store.db)
    {
        status = DC_ERR_STATE;
    }
    else
    {
        status = storeRun(job);
        s_store.stats.jobsRun++;
    }

    if (status != DC_OK)
        s_store.stats.jobsFailed++;

    storeReply(msg->src, tag, status);
    return AM_CB_STATUS_OK;
}

static void storeOnStart(uint16_t tag)
{
    DcLogLine line;

    if (s_store.db || Sql_Open(s_store.path, &s_store.db) == DC_OK)
    {
        Lifecycle_Report(RT_ACTOR_STORE, tag, LIFECYCLE_STARTED);
        return;
    }

    DcLog_LineBegin(&line, DC_LOG_LEVEL_ERROR, DC_LOG_COMP_STORE);
    U_sstream_put_str(&line.ss, "the database does not open: ");
    U_sstream_put_str(&line.ss, s_store.path);
    DcLog_LineEnd(&line);
    Lifecycle_Report(RT_ACTOR_STORE, tag, LIFECYCLE_FAILED);
}

/* The store's part of the overview, on its own thread (stats.h). */
static void storeReport(am_actor_id asker, uint16_t tag)
{
    StatsReport report;
    SqlStats sql;

    Sql_GetStats(&sql);
    Stats_Begin(&report, DC_STR("store"), DC_STR("store"));
    Stats_Region(&report, DC_STR("sqlite heap"), STATS_REGION_BYTES, SQL_HEAP_BYTES, sql.heapUsed, sql.heapPeak, 0);
    Stats_Counter(&report, DC_STR("jobsRun"), s_store.stats.jobsRun);
    Stats_Counter(&report, DC_STR("jobsFailed"), s_store.stats.jobsFailed);
    Stats_Counter(&report, DC_STR("batches"), s_store.stats.batches);
    Stats_Counter(&report, DC_STR("commitsFailed"), s_store.stats.commitsFailed);
    Stats_Send(RT_ACTOR_STORE, asker, tag, &report);
}

static int storeOnMessage(struct am_message *msg)
{
    uint16_t tag;

    if (msg->id == STORE_M_JOB)
        return storeOnJob(msg);

    if (Stats_IsAsk(msg, &tag))
    {
        storeReport(msg->src, tag);
        return AM_CB_STATUS_OK;
    }

    if (msg->src != RT_ACTOR_SUPERVISOR || (msg->id != LIFECYCLE_M_START && msg->id != LIFECYCLE_M_STOP))
        return AM_CB_STATUS_UNSUPPORTED;

    if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    if (msg->id == LIFECYCLE_M_START)
    {
        storeOnStart(tag);
    }
    else
    {
        s_store.isStopAsked = 1;
        s_store.stopTag = tag;
    }

    return AM_CB_STATUS_OK;
}

/* One batch per wake: every job in the queue then, committed together. */
static void storeMain(void *arg)
{
    int isRunning = 1;

    (void)arg;

    while (isRunning)
    {
        AM_WaitMessageQueue(s_store.queue);
        isRunning = AM_Tick(s_store.queue) != 0;
        storeEndBatch();

        if (s_store.isStopAsked)
        {
            s_store.isStopAsked = 0;
            storeClose();
            Lifecycle_Report(RT_ACTOR_STORE, s_store.stopTag, LIFECYCLE_STOPPED);
        }
    }

    storeClose();
}

DcStatus Store_Init(const char *path)
{
    DcStatus status;

    s_store.path = path;
    s_store.db = 0;
    s_store.inTransaction = 0;
    s_store.isStopAsked = 0;
    s_store.replyCount = 0;
    status = Sql_Init();

    if (status != DC_OK)
        return status;

    s_store.queue = Rt_CreateQueue(RT_QUEUE_STORE, STORE_QUEUE_CAPACITY);

    if (!s_store.queue)
        return DC_ERR_NO_SPACE;

    AM_INIT_ACTOR(&s_store.actor, RT_ACTOR_STORE, storeOnMessage);
    status = Rt_RegisterActor(&s_store.actor, RT_QUEUE_STORE);

    if (status != DC_OK)
        return status;

    return Rt_StartThread("store", storeMain, 0);
}

DcStatus Store_Submit(am_actor_id requester, uint16_t tag, StoreJob *job)
{
    struct am_message *msg;

    msg = Rt_NewMessage(requester, RT_ACTOR_STORE, STORE_M_JOB);

    if (!msg)
        return DC_ERR_NO_SPACE;

    Rt_Api()->msg_put_u16(msg, tag);
    Rt_Api()->msg_put_u64(msg, (uint64_t)(uintptr_t)job);
    return Rt_Send(msg);
}

int Store_IsJobDone(struct am_message *msg, uint16_t *tag, DcStatus *status)
{
    uint8_t value;

    if (msg->src != RT_ACTOR_STORE || msg->id != STORE_M_JOB_DONE)
        return 0;

    *tag = Rt_Api()->msg_get_u16(msg);
    value = Rt_Api()->msg_get_u8(msg);

    if (msg->status != AM_MSG_STATUS_OK)
        return 0;

    *status = (DcStatus)value;
    return 1;
}

void Store_GetStats(StoreStats *stats)
{
    *stats = s_store.stats;
}
