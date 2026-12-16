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
#include "u_threads.h"
#include "dc_log.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "lifecycle.h"
#include "net_msg.h"
#include "net_save.h"
#include "net_db_sync.h"
#include "net_actor.h"
#include "stats.h"
#include "u_sstream_ex.h"

/* What the supervisor asked last, so a network state answers it once. */
typedef enum NetActorPhase
{
    NET_ACTOR_IDLE = 0,
    NET_ACTOR_LOADING = 1,      /* LIFECYCLE_M_START taken, the kept network asked of the store */
    NET_ACTOR_STARTING = 2,     /* the network not up yet */
    NET_ACTOR_RUNNING = 3,
    NET_ACTOR_SAVING = 4,       /* LIFECYCLE_M_STOP taken, the last save under way */
    NET_ACTOR_STOPPING = 5      /* the network not stopped yet */
} NetActorPhase;

typedef struct NetActor
{
    struct am_actor actor;
    struct am_message_queue *queue;
    NetActorConfig config;
    NetActorPhase phase;
    uint16_t commandTag;        /* the supervisor's last command's, which the report carries back */
    int isJumped;               /* started from its kept state, the counter jumped: told once up */
    uint32_t sendsFailed;
    /* confirms not yet sent to the client, the oldest first: one whose message could
       not be made waits for the next turn, as the client counts its requests out until
       each one's confirm */
    NetDataConfirm pending[NET_FLOW_CAPACITY];
    uint32_t pendingFirst;
    uint32_t pendingCount;
    int isPendingFailing;       /* the first pending one's send failed, counted once in sendsFailed */
    uint32_t confirmsLost;      /* one more while every slot was pending: dropped */
    NetDbSync dbSync;
    Net net;
} NetActor;

static NetActor s_netActor;

static uint32_t netActorNowMs(void)
{
    return (uint32_t)Pl_MonotonicMs();
}

/* the radio's version, or that its firmware's text names none, which /config then shows as zeros */
static void netActorPutFirmware(U_SStream *ss, const NetVersion *firmware)
{
    if (firmware->major == 0 && firmware->minor == 0 && firmware->patch == 0)
    {
        U_sstream_put_str(ss, ", no phoscon-rcp version in the firmware's text");
        return;
    }

    U_sstream_put_str(ss, ", phoscon-rcp ");
    U_sstream_put_ulonglong(ss, firmware->major);
    U_sstream_put_char(ss, '.');
    U_sstream_put_ulonglong(ss, firmware->minor);
    U_sstream_put_char(ss, '.');
    U_sstream_put_ulonglong(ss, firmware->patch);
}

static void netActorLogState(const NetInfo *info)
{
    static const char *const names[] = { "idle", "starting", "up", "lost", "stopping", "stopped", "failed", "scanning" };
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    if (info->state == NET_STATE_LOST || info->state == NET_STATE_FAILED)
        level = DC_LOG_LEVEL_WARN;

    if (!DcLog_Enabled(level))
        return;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_NET);
    U_sstream_put_str(&line.ss, "network 0 ");
    U_sstream_put_str(&line.ss, names[info->state]);

    if (info->state == NET_STATE_UP)
    {
        U_sstream_put_str(&line.ss, ", channel ");
        U_sstream_put_ulonglong(&line.ss, info->channel);
        U_sstream_put_str(&line.ss, ", PAN 0x");
        U_sstream_put_hex_u64(&line.ss, info->panId, 4, 1);
        netActorPutFirmware(&line.ss, &info->firmware);
    }

    if (info->stackStatus != 0)
    {
        U_sstream_put_str(&line.ss, ", stack status ");
        U_sstream_put_ulonglong(&line.ss, info->stackStatus);
    }

    DcLog_LineEnd(&line);
}

/* The levels a new network's energy scan measured and the channel it takes, for the log only. */
static void netActorLogScan(const NetScan *scan)
{
    DcLogLine line;
    uint32_t i;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_NET);
    U_sstream_put_str(&line.ss, "energy scan:");

    for (i = 0; i < scan->count; i++)
    {
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_longlong(&line.ss, scan->levels[i].channel);
        U_sstream_put_str(&line.ss, "=");

        if (scan->levels[i].isMeasured)
            U_sstream_put_longlong(&line.ss, scan->levels[i].dbm);
        else
            U_sstream_put_str(&line.ss, "?");
    }

    if (scan->count == 0)
        U_sstream_put_str(&line.ss, " nothing measured");

    U_sstream_put_str(&line.ss, ", new network on channel ");
    U_sstream_put_longlong(&line.ss, scan->chosenChannel);
    DcLog_LineEnd(&line);
}

static void netActorLogJump(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_NET);
    U_sstream_put_str(&line.ss, "network 0's frame counter moved on by ");
    U_sstream_put_ulonglong(&line.ss, NET_START_COUNTER_JUMP);
    U_sstream_put_str(&line.ss, " at its start");
    DcLog_LineEnd(&line);
}

static void netActorLogSaveFailed(DcStatus status)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_NET);
    U_sstream_put_str(&line.ss, "a save of network 0 failed (status ");
    U_sstream_put_ulonglong(&line.ss, status);
    U_sstream_put_str(&line.ss, "); it is tried again");
    DcLog_LineEnd(&line);
}

static void netActorLogPermit(const NetPermitBroadcast *permit)
{
    DcLogLine line;

    if (permit->outcome == NET_PERMIT_OUTCOME_REFUSED)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_NET);
        U_sstream_put_str(&line.ss, "the stack refused network 0's broadcast telling its routers of joining (status ");
        U_sstream_put_ulonglong(&line.ss, permit->stackStatus);
        U_sstream_put_str(&line.ss, ")");
        DcLog_LineEnd(&line);
        return;
    }

    if (permit->outcome == NET_PERMIT_OUTCOME_FAILED)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_NET);
        U_sstream_put_str(&line.ss, "network 0's broadcast telling its routers of joining failed (status ");
        U_sstream_put_ulonglong(&line.ss, permit->stackStatus);
        U_sstream_put_str(&line.ss, ", APS status ");
        U_sstream_put_ulonglong(&line.ss, permit->apsStatus);
        U_sstream_put_str(&line.ss, ")");
        DcLog_LineEnd(&line);
        return;
    }

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_NET);

    if (permit->seconds == 0)
    {
        U_sstream_put_str(&line.ss, "network 0 told its routers to close joining");
    }
    else
    {
        U_sstream_put_str(&line.ss, "network 0 told its routers to permit joining for ");
        U_sstream_put_ulonglong(&line.ss, permit->seconds);
        U_sstream_put_str(&line.ss, " s");
    }

    DcLog_LineEnd(&line);
}

/* What the db sync has to tell, logged. */
static void netActorTellDbSync(void)
{
    uint32_t told = NetDbSync_TakeTold(&s_netActor.dbSync);

    if (told & NET_DB_SYNC_TELL_SAVE_FAILED)
        netActorLogSaveFailed(s_netActor.dbSync.failedStatus);

    if (told & NET_DB_SYNC_TELL_PASSED)
        DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_NET, "network 0's frame counter passed what a restart comes back to");

    if (told & NET_DB_SYNC_TELL_SAVED_AGAIN)
        DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_NET, "network 0 is saved again");

    if (told & NET_DB_SYNC_TELL_FINAL_FAILED)
        DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_NET, "the last save of network 0 before its stop failed");
}

/* the db sync's calls on the store and on network 0 */
static DcStatus netActorDbSyncSubmit(void *context, uint16_t tag, StoreJob *job)
{
    (void)context;
    return Store_Submit(RT_ACTOR_NET0, tag, job);
}

static DcStatus netActorDbSyncCapture(void *context, NetSaved *out)
{
    (void)context;
    return Net_Capture(&s_netActor.net, out);
}

static const NetDbSyncCalls s_dbSyncCalls = { 0, netActorDbSyncSubmit, netActorDbSyncCapture };

/* 0 when there is no client to tell, or no message to tell it with. */
static struct am_message *netActorNewMessage(am_msg_id id)
{
    struct am_message *msg;

    if (s_netActor.config.client == 0)
        return 0;

    msg = Rt_NewMessage(RT_ACTOR_NET0, s_netActor.config.client, id);

    if (!msg)
        s_netActor.sendsFailed++;

    return msg;
}

static void netActorSend(struct am_message *msg)
{
    if (Rt_Send(msg) != DC_OK)
        s_netActor.sendsFailed++;
}

/* A pending confirm's send failed: counted once, not again on each turn that retries it. */
static void netActorPendingFailed(void)
{
    if (!s_netActor.isPendingFailing)
        s_netActor.sendsFailed++;

    s_netActor.isPendingFailing = 1;
}

/* The pending confirms sent in order, until one's message cannot be made or sent; a
   message whose send fails is the runtime's to free. */
static void netActorSendPending(void)
{
    struct am_message *msg;

    while (s_netActor.pendingCount > 0)
    {
        if (s_netActor.config.client == 0)
        {
            s_netActor.pendingCount = 0;
            return;
        }

        msg = Rt_NewMessage(RT_ACTOR_NET0, s_netActor.config.client, NET_M_DATA_CONFIRM);

        if (!msg)
        {
            netActorPendingFailed();
            return;
        }

        NetMsg_PutDataConfirm(msg, &s_netActor.pending[s_netActor.pendingFirst]);

        if (Rt_Send(msg) != DC_OK)
        {
            netActorPendingFailed();
            return;
        }

        s_netActor.isPendingFailing = 0;
        s_netActor.pendingFirst = (s_netActor.pendingFirst + 1) % NET_FLOW_CAPACITY;
        s_netActor.pendingCount--;
    }
}

static void netActorSendConfirm(const NetDataConfirm *confirm)
{
    if (s_netActor.pendingCount == NET_FLOW_CAPACITY)
    {
        s_netActor.confirmsLost++;
        return;
    }

    s_netActor.pending[(s_netActor.pendingFirst + s_netActor.pendingCount) % NET_FLOW_CAPACITY] = *confirm;
    s_netActor.pendingCount++;
    netActorSendPending();
}

/* What the network's state means for the supervisor's last command. */
static void netActorReportState(NetState state)
{
    if (s_netActor.phase == NET_ACTOR_STARTING && state == NET_STATE_UP)
    {
        s_netActor.phase = NET_ACTOR_RUNNING;
        Lifecycle_Report(RT_ACTOR_NET0, s_netActor.commandTag, LIFECYCLE_STARTED);

        if (s_netActor.isJumped)
            netActorLogJump();

        if (s_netActor.config.hasStore)
            NetDbSync_SaveSoon(&s_netActor.dbSync);
    }
    else if (s_netActor.phase == NET_ACTOR_STARTING && state == NET_STATE_FAILED)
    {
        s_netActor.phase = NET_ACTOR_IDLE;
        Lifecycle_Report(RT_ACTOR_NET0, s_netActor.commandTag, LIFECYCLE_FAILED);
    }
    else if (s_netActor.phase == NET_ACTOR_STOPPING && state == NET_STATE_STOPPED)
    {
        s_netActor.phase = NET_ACTOR_IDLE;
        Lifecycle_Report(RT_ACTOR_NET0, s_netActor.commandTag, LIFECYCLE_STOPPED);
    }
}

/* Net's sink: events go to the client as messages, a scan and a permit broadcast to the log. */
static void netActorOnEvent(void *context, const NetEvent *event)
{
    struct am_message *msg;

    (void)context;

    if (event->type == NET_EVENT_CONFIRM)
    {
        netActorSendConfirm(&event->confirm);
        return;
    }

    /* the client is told before the supervisor: once a stop is reported the process may end */
    if (event->type == NET_EVENT_STATE)
    {
        netActorLogState(&event->info);
        msg = netActorNewMessage(NET_M_STATE);

        if (msg)
        {
            NetMsg_PutState(msg, &event->info);
            netActorSend(msg);
        }

        netActorReportState(event->info.state);
        return;
    }
    if (event->type == NET_EVENT_INDICATION)
    {
        msg = netActorNewMessage(NET_M_DATA_INDICATION);

        if (msg)
            NetMsg_PutDataIndication(msg, &event->indication);
    }
    else if (event->type == NET_EVENT_JOINED)
    {
        msg = netActorNewMessage(NET_M_JOINED);

        if (msg)
            NetMsg_PutJoined(msg, &event->joined);
    }
    else if (event->type == NET_EVENT_LEFT)
    {
        msg = netActorNewMessage(NET_M_LEFT);

        if (msg)
            NetMsg_PutLeft(msg, &event->left);
    }
    else if (event->type == NET_EVENT_ADDRESS)
    {
        msg = netActorNewMessage(NET_M_ADDRESS);

        if (msg)
            NetMsg_PutAddress(msg, &event->address);
    }
    else if (event->type == NET_EVENT_POLLED)
    {
        msg = netActorNewMessage(NET_M_POLLED);

        if (msg)
            NetMsg_PutPolled(msg, &event->polled);
    }
    else if (event->type == NET_EVENT_JOINING)
    {
        msg = netActorNewMessage(NET_M_JOINING);

        if (msg)
            NetMsg_PutJoining(msg, &event->joining);
    }
    else if (event->type == NET_EVENT_PERMIT)
    {
        netActorLogPermit(&event->permit);
        return;
    }
    else
    {
        netActorLogScan(&event->scan);
        return;
    }

    if (msg)
        netActorSend(msg);
}

static void netActorFail(const char *why)
{
    DcLog_Text(DC_LOG_LEVEL_ERROR, DC_LOG_COMP_NET, why);
    s_netActor.phase = NET_ACTOR_IDLE;
    Lifecycle_Report(RT_ACTOR_NET0, s_netActor.commandTag, LIFECYCLE_FAILED);
}

/* A new network's link-key seed is drawn once and kept with it, never left to the stack. */
static DcStatus netActorDrawSeed(NetConfig *config)
{
    uint32_t i;

    for (i = 0; i < NET_KEY_OCTETS; i++)
    {
        if (config->linkKeySeed[i] != 0)
            return DC_OK;
    }

    if (!config->entropy)
        return DC_ERR_STATE;

    return config->entropy(config->entropyContext, config->linkKeySeed, NET_KEY_OCTETS);
}

/* Starts the network from saved, or a new one without. */
static void netActorStartNet(const NetSaved *saved)
{
    NetConfig config;

    if (!saved && netActorDrawSeed(&s_netActor.config.net) != DC_OK)
    {
        netActorFail("network 0 has no entropy for a new network's link-key seed");
        return;
    }

    config = s_netActor.config.net;
    config.saved = saved;

    if (Net_State(&s_netActor.net) == NET_STATE_STOPPED)
        Net_Init(&s_netActor.net, netActorOnEvent, 0);

    s_netActor.phase = NET_ACTOR_STARTING;
    s_netActor.isJumped = saved != 0;

    if (Net_Start(&s_netActor.net, &config, netActorNowMs()) != DC_OK)
        netActorFail("network 0 cannot start from its config");
}

static void netActorOnStart(void)
{
    if (s_netActor.phase != NET_ACTOR_IDLE)
        return;

    if (!s_netActor.config.hasStore)
    {
        netActorStartNet(0);
        return;
    }

    s_netActor.phase = NET_ACTOR_LOADING;

    if (NetDbSync_Load(&s_netActor.dbSync) != DC_OK)
        netActorFail("network 0 cannot ask the store for its saved state");
}

static void netActorStopNet(void)
{
    NetState state = Net_State(&s_netActor.net);

    if (state == NET_STATE_IDLE || state == NET_STATE_STOPPED)
    {
        s_netActor.phase = NET_ACTOR_IDLE;
        Lifecycle_Report(RT_ACTOR_NET0, s_netActor.commandTag, LIFECYCLE_STOPPED);
        return;
    }

    s_netActor.phase = NET_ACTOR_STOPPING;
    Net_Stop(&s_netActor.net);
}

/* A running network is saved a last time before it stops. */
static void netActorOnStop(void)
{
    DcStatus status;

    if (s_netActor.phase == NET_ACTOR_SAVING || s_netActor.phase == NET_ACTOR_STOPPING)
        return;

    if (s_netActor.config.hasStore && s_netActor.phase == NET_ACTOR_RUNNING)
    {
        s_netActor.phase = NET_ACTOR_SAVING;

        status = NetDbSync_SaveFinal(&s_netActor.dbSync);
        netActorTellDbSync();

        if (status == DC_OK)
            return;
    }

    netActorStopNet();
}

static void netActorOnJobDone(uint16_t tag, DcStatus status)
{
    NetDbSyncResult result;

    result = NetDbSync_OnJobDone(&s_netActor.dbSync, tag, status, netActorNowMs());
    netActorTellDbSync();

    /* a load answered after a stop is too late to act on */
    if (result == NET_DB_SYNC_LOADED && s_netActor.phase == NET_ACTOR_LOADING)
        netActorStartNet(NetDbSync_Loaded(&s_netActor.dbSync));
    else if (result == NET_DB_SYNC_NOTHING_SAVED && s_netActor.phase == NET_ACTOR_LOADING)
        netActorStartNet(0);
    else if (result == NET_DB_SYNC_UNREADABLE && s_netActor.phase == NET_ACTOR_LOADING)
        netActorFail("network 0's saved state cannot be read; no new network is formed over it");
    else if (result == NET_DB_SYNC_COUNTER_FULL && s_netActor.phase == NET_ACTOR_LOADING)
        netActorFail("network 0's frame counter has no room left to move on at its start; its network key must "
                     "be switched");
    else if (result == NET_DB_SYNC_FINAL_SAVED && s_netActor.phase == NET_ACTOR_SAVING)
        netActorStopNet();
}

/* A request that is not taken is confirmed at once, so every request gets one confirm. */
static void netActorOnDataRequest(struct am_message *msg)
{
    NetDataRequest request;
    NetDataConfirm confirm;
    DcStatus status;

    status = NetMsg_GetDataRequest(msg, &request);

    if (status == DC_OK)
        status = Net_Request(&s_netActor.net, &request);

    if (status == DC_OK)
        return;

    confirm.tag = request.tag;
    confirm.apsStatus = 0;
    confirm.stackStatus = 0;
    confirm.dstAddrMode = request.dstAddrMode;
    confirm.dstAddress = request.dstAddress;
    confirm.dstEndpoint = request.dstEndpoint;
    confirm.srcEndpoint = request.srcEndpoint;

    if (status == DC_ERR_NO_SPACE)
        confirm.status = NET_CONFIRM_NO_SPACE;
    else if (status == DC_ERR_STATE)
        confirm.status = NET_CONFIRM_NOT_UP;
    else
        confirm.status = NET_CONFIRM_INVALID;

    netActorSendConfirm(&confirm);
}

static int netActorOnClient(struct am_message *msg)
{
    NetPermitJoin permit;
    NetForget forget;
    DcStatus status;

    if (msg->id == NET_M_DATA_REQUEST)
    {
        netActorOnDataRequest(msg);
        return AM_CB_STATUS_OK;
    }

    if (msg->id == NET_M_PERMIT_JOIN)
    {
        if (NetMsg_GetPermitJoin(msg, &permit) != DC_OK)
            return AM_CB_STATUS_INVALID;

        if (Net_PermitJoin(&s_netActor.net, permit.seconds) != DC_OK)
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_NET, "network 0 cannot open joining now");

        return AM_CB_STATUS_OK;
    }

    /* a device deleted: its own link key forgotten, and the state saved soon with it */
    if (msg->id == NET_M_FORGET)
    {
        if (NetMsg_GetForget(msg, &forget) != DC_OK)
            return AM_CB_STATUS_INVALID;

        status = Net_Forget(&s_netActor.net, forget.ieee);

        if (status == DC_OK)
        {
            DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_NET, "network 0 forgot a device's own link key");

            if (s_netActor.config.hasStore)
                NetDbSync_SaveSoon(&s_netActor.dbSync);
        }
        else if (status == DC_ERR_NOT_FOUND)
            DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_NET, "network 0 holds no link key of the device's own");
        else
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_NET, "network 0 cannot forget a device now");

        return AM_CB_STATUS_OK;
    }

    return AM_CB_STATUS_UNSUPPORTED;
}

static int netActorOnLifecycle(struct am_message *msg)
{
    if (Lifecycle_ReadCommand(msg, &s_netActor.commandTag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    if (msg->id == LIFECYCLE_M_START)
        netActorOnStart();
    else
        netActorOnStop();

    return AM_CB_STATUS_OK;
}

/* Network 0's part of the overview, on its own thread: the network itself, the stack
   within it, is of a fixed size. */
static void netActorReport(am_actor_id asker, uint16_t tag)
{
    const NetStats *stats = Net_Stats(&s_netActor.net);
    StatsReport report;

    Stats_Begin(&report, DC_STR("net"), DC_STR("net0"));
    Stats_Region(&report, DC_STR("network 0"), STATS_REGION_FIXED, sizeof(s_netActor.net), 0, 0, 0);
    Stats_Region(&report, DC_STR("requests"), STATS_REGION_ENTRIES, NET_FLOW_CAPACITY,
                 NetFlow_Count(&s_netActor.net.flow), NetFlow_Count(&s_netActor.net.flow), s_netActor.net.flow.refused);
    Stats_Counter(&report, DC_STR("apsReceived"), stats->apsReceived);
    Stats_Counter(&report, DC_STR("apsSent"), stats->apsSent);
    Stats_Counter(&report, DC_STR("apsDelivered"), stats->apsDelivered);
    Stats_Counter(&report, DC_STR("apsFailed"), stats->apsFailed);
    Stats_Counter(&report, DC_STR("requestsTaken"), stats->requestsTaken);
    Stats_Counter(&report, DC_STR("requestsRefused"), stats->requestsRefused);
    Stats_Counter(&report, DC_STR("requestsExpired"), stats->requestsExpired);
    Stats_Counter(&report, DC_STR("confirmsUnknown"), stats->confirmsUnknown);
    Stats_Counter(&report, DC_STR("stackRefusals"), stats->stackRefusals);
    Stats_Counter(&report, DC_STR("eventsIgnored"), stats->eventsIgnored);
    Stats_Counter(&report, DC_STR("permitsSent"), stats->permitsSent);
    Stats_Counter(&report, DC_STR("permitsRefused"), stats->permitsRefused);
    Stats_Counter(&report, DC_STR("permitsFailed"), stats->permitsFailed);
    Stats_Counter(&report, DC_STR("saves"), s_netActor.dbSync.stats.saves);
    Stats_Counter(&report, DC_STR("savesFailed"), s_netActor.dbSync.stats.savesFailed);
    Stats_Counter(&report, DC_STR("sendsFailed"), s_netActor.sendsFailed);
    Stats_Counter(&report, DC_STR("confirmsPending"), s_netActor.pendingCount);
    Stats_Counter(&report, DC_STR("confirmsLost"), s_netActor.confirmsLost);
    Stats_Send(RT_ACTOR_NET0, asker, tag, &report);
}

static int netActorOnMessage(struct am_message *msg)
{
    DcStatus status;
    uint16_t tag;

    if (Stats_IsAsk(msg, &tag))
    {
        netActorReport(msg->src, tag);
        return AM_CB_STATUS_OK;
    }

    if (Store_IsJobDone(msg, &tag, &status))
    {
        netActorOnJobDone(tag, status);
        return AM_CB_STATUS_OK;
    }

    if (msg->src == RT_ACTOR_SUPERVISOR && (msg->id == LIFECYCLE_M_START || msg->id == LIFECYCLE_M_STOP))
        return netActorOnLifecycle(msg);

    if (msg->src == s_netActor.config.client)
        return netActorOnClient(msg);

    return AM_CB_STATUS_UNSUPPORTED;
}

static void netActorMain(void *arg)
{
    (void)arg;

    while (Rt_IsRunning())
    {
        if (AM_Tick(s_netActor.queue) == 0)
            break;

        netActorSendPending();
        Net_Turn(&s_netActor.net, netActorNowMs(), NET_ACTOR_TURN_MS);

        if (s_netActor.config.hasStore && s_netActor.phase == NET_ACTOR_RUNNING)
        {
            NetDbSync_Tick(&s_netActor.dbSync, netActorNowMs());
            netActorTellDbSync();
        }

        if (!Net_WaitsOnRcp(&s_netActor.net))
            U_thread_msleep(NET_ACTOR_TURN_MS);
    }
}

DcStatus NetActor_Init(const NetActorConfig *config)
{
    DcStatus status;

    s_netActor.config = *config;
    s_netActor.phase = NET_ACTOR_IDLE;
    s_netActor.isJumped = 0;
    s_netActor.sendsFailed = 0;
    s_netActor.pendingFirst = 0;
    s_netActor.pendingCount = 0;
    s_netActor.isPendingFailing = 0;
    s_netActor.confirmsLost = 0;
    NetDbSync_Init(&s_netActor.dbSync, &s_dbSyncCalls, 0);
    Net_Init(&s_netActor.net, netActorOnEvent, 0);
    s_netActor.queue = Rt_CreateQueue(RT_QUEUE_NET0, NET_ACTOR_QUEUE_CAPACITY);

    if (!s_netActor.queue)
        return DC_ERR_NO_SPACE;

    AM_INIT_ACTOR(&s_netActor.actor, RT_ACTOR_NET0, netActorOnMessage);
    status = Rt_RegisterActor(&s_netActor.actor, RT_QUEUE_NET0);

    if (status != DC_OK)
        return status;

    return Rt_StartThread("net0", netActorMain, 0);
}

DcStatus NetActor_Entropy(void *context, uint8_t *out, uint32_t len)
{
    (void)context;
    return Pl_Entropy(out, len);
}
