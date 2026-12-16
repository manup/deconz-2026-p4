/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_actor.h"
#include "core.h"
#include "crypto.h"
#include "core_log.h"
#include "dc_deadline.h"
#include "dc_log.h"
#include "dc_mem.h"
#include "lifecycle.h"
#include "net_msg.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "store.h"
#include "timer.h"

#define CORE_ACTOR_ALARM_SALT_OCTETS 16u

static const CryptoScryptParameters s_alarmCodeScrypt = { 1024u, 8u, 16u };

typedef struct CoreActor
{
    struct am_actor actor;
    Core core;
    uint32_t timerId;               /* the arming awaited; an expiry of another is late */
    int isArmed;
    uint32_t armedAtMs;
    uint32_t sendsFailed;
    uint16_t startTag;              /* LIFECYCLE_M_START's, for LIFECYCLE_STARTED once the load is answered */
    int isStopping;                 /* LIFECYCLE_STOPPED waits for Core_IsFlushed */
    uint16_t stopTag;
    uint8_t alarmPanelLogged;
    CoreLogRefusals logged;
    CoreActorWatchers watchers;     /* each 0: none */
    int isApsWanted;
    CoreApsRequests apsRequests;    /* the APS requests sent while wanted, their confirms awaited */
} CoreActor;

static CoreActor s_coreActor;

/* --- the core's sink: messages, the store, the platform and the log --- */

static DcStatus coreActorApsDataRequest(void *context, const NetDataRequest *request)
{
    struct am_message *msg;

    (void)context;
    msg = Rt_NewMessage(RT_ACTOR_MODEL, RT_ACTOR_NET0, NET_M_DATA_REQUEST);

    if (!msg)
    {
        s_coreActor.sendsFailed++;
        return DC_ERR_NO_SPACE;
    }

    NetMsg_PutDataRequest(msg, request);

    if (Rt_Send(msg) != DC_OK)
    {
        s_coreActor.sendsFailed++;
        return DC_ERR_NO_SPACE;
    }

    if (s_coreActor.isApsWanted && s_coreActor.watchers.aps)
        CoreAps_Request(&s_coreActor.apsRequests, request, s_coreActor.core.clock.monotonicMs);

    return DC_OK;
}

static DcStatus coreActorPermitJoin(void *context, uint8_t seconds)
{
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_MODEL, RT_ACTOR_NET0, NET_M_PERMIT_JOIN);
    NetPermitJoin permit;

    (void)context;

    if (!msg)
        return DC_ERR_NO_SPACE;

    Dc_memset(&permit, 0, sizeof(permit));
    permit.seconds = seconds;
    NetMsg_PutPermitJoin(msg, &permit);

    if (Rt_Send(msg) != DC_OK)
        return DC_ERR_NO_SPACE;

    CoreLog_PermitJoin(seconds);
    return DC_OK;
}

static void coreActorForgetLinkKey(void *context, uint64_t ieee)
{
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_MODEL, RT_ACTOR_NET0, NET_M_FORGET);
    NetForget forget;

    (void)context;

    if (!msg)
        return;

    Dc_memset(&forget, 0, sizeof(forget));
    forget.ieee = ieee;
    NetMsg_PutForget(msg, &forget);

    if (Rt_Send(msg) != DC_OK)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "network 0 not told to forget a deleted device's link key");
}

static DcStatus coreActorSubmit(void *context, uint16_t tag, StoreJob *job)
{
    (void)context;
    return Store_Submit(RT_ACTOR_MODEL, tag, job);
}

static uint32_t coreActorRandom(void *context)
{
    uint32_t value = 0;

    (void)context;
    (void)Pl_Entropy((uint8_t *)&value, sizeof(value));
    return value;
}

static DcStatus coreActorUtcOffset(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    return Pl_UtcOffset(utcS, offsetS);
}

static uint32_t coreActorAlarmCodeHash(void *context, DcStr code, char *out, uint32_t cap)
{
    uint32_t length = 0;

    (void)context;

    if (Crypto_ScryptPasswordWithRandomSalt(code, CORE_ACTOR_ALARM_SALT_OCTETS, &s_alarmCodeScrypt, out, cap,
                                             &length) != DC_OK)
        return 0;

    return length;
}

static int coreActorAlarmCodeVerify(void *context, DcStr hash, DcStr code)
{
    (void)context;
    return Crypto_ScryptVerify(hash, code);
}

static void coreActorModelEvent(void *context, const ModelEvent *event)
{
    (void)context;

    if (s_coreActor.watchers.model)
        s_coreActor.watchers.model(s_coreActor.watchers.context, event);

    /* a DDF the event's match compiled or refused is logged before the device's line */
    CoreLog_Compiles(s_coreActor.core.devices.ddfLoad, &s_coreActor.logged);
    CoreLog_ModelEvent(&s_coreActor.core.devices, event);
}

static void coreActorDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;

    if (s_coreActor.watchers.device)
        s_coreActor.watchers.device(s_coreActor.watchers.context, event);

    CoreLog_Compiles(s_coreActor.core.devices.ddfLoad, &s_coreActor.logged);
    CoreLog_DeviceEvent(&s_coreActor.core.devices, event);
}

static void coreActorZclServerEvent(void *context, const ZclServerEvent *event)
{
    (void)context;
    CoreLog_DefaultResponse(event);
}

static void coreActorAlarmChanged(void *context, uint8_t parts)
{
    uint8_t panel = Alarm_Panel(&s_coreActor.core.alarm);

    (void)context;

    if (panel != s_coreActor.alarmPanelLogged)
    {
        s_coreActor.alarmPanelLogged = panel;
        CoreLog_AlarmPanel(panel);
    }

    if (s_coreActor.watchers.alarm)
        s_coreActor.watchers.alarm(s_coreActor.watchers.context, parts);
}

static void coreActorDeviceDeleting(void *context, const ModelDevice *device, uint64_t ieee)
{
    (void)context;
    CoreLog_Deleted(device, ieee);
}

static void coreActorAlarmRefused(void *context, AlarmRefusal refusal)
{
    (void)context;
    CoreLog_AlarmRefused(refusal);
}

static void coreActorKeypadArmRefused(void *context, uint8_t armNotification)
{
    (void)context;
    CoreLog_KeypadArmRefused(armNotification);
}

/* --- the actor --- */

/* Both clocks read once, for every call into the core until the next read. */
static void coreActorReadClock(void)
{
    CoreClock clock;

    clock.monotonicMs = (uint32_t)Pl_MonotonicMs();
    clock.wallMs = Pl_WallClockMs();
    Core_SetClock(&s_coreActor.core, &clock);
}

static void coreActorStarted(const CoreDbLoadReport *report)
{
    s_coreActor.alarmPanelLogged = Alarm_Panel(&s_coreActor.core.alarm);
    CoreLog_DbLoaded(report);
    Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.startTag, LIFECYCLE_STARTED);
}

static void coreActorStopTimer(void)
{
    if (s_coreActor.isArmed)
        (void)Timer_Stop(RT_ACTOR_MODEL, s_coreActor.timerId);

    s_coreActor.isArmed = 0;
}

static void coreActorArmTimer(void)
{
    uint32_t nowMs = s_coreActor.core.clock.monotonicMs;
    uint32_t inMs = 0;
    uint32_t atMs;

    if (!Core_NextDeadline(&s_coreActor.core, &atMs))
    {
        coreActorStopTimer();
        return;
    }

    if (s_coreActor.isArmed && s_coreActor.armedAtMs == atMs)
        return;

    if (!DcDeadline_IsReached(atMs, nowMs))
        inMs = atMs - nowMs;

    coreActorStopTimer();
    s_coreActor.timerId++;
    s_coreActor.armedAtMs = atMs;
    s_coreActor.isArmed = Timer_Start(RT_ACTOR_MODEL, s_coreActor.timerId, inMs) == DC_OK;
}

/* While stopping, a refused save is logged: LIFECYCLE_STOPPED follows without those rows written. */
static void coreActorSaveNext(void)
{
    if (Core_SaveNext(&s_coreActor.core) != DC_OK && s_coreActor.isStopping)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store refused a save job at the stop: rows not written");
}

/* Arms the timer for the core's earliest deadline, and submits the next changed row to the store. */
static void coreActorSettle(void)
{
    if (!s_coreActor.isStopping)
        coreActorArmTimer();

    coreActorSaveNext();
}

/* Reports LIFECYCLE_STOPPED once stopping and the last save is answered. */
static void coreActorFlushed(void)
{
    if (!s_coreActor.isStopping || !Core_IsFlushed(&s_coreActor.core))
        return;

    s_coreActor.isStopping = 0;
    CoreLog_Stopped(&s_coreActor.core.model);
    Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.stopTag, LIFECYCLE_STOPPED);
}

static void coreActorOnJobDone(uint16_t tag, DcStatus status)
{
    CoreDbLoadReport report;
    CoreDbSyncResult result = Core_OnJobDone(&s_coreActor.core, tag, status, &report);

    switch (result)
    {
    case CORE_DB_SYNC_LOADED:
    case CORE_DB_SYNC_LOAD_FAILED:
        coreActorStarted(&report);
        break;
    case CORE_DB_SYNC_DELETE_FAILED:
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a deleted device's or sensor's rows could not be deleted from zll.db");
        break;
    case CORE_DB_SYNC_SAVE_FAILED:
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a row could not be written to zll.db");
        break;
    case CORE_DB_SYNC_SAVED:
    case CORE_DB_SYNC_NOT_ITS_JOB:
        break;
    }
}

static void coreActorOnStart(uint16_t tag)
{
    CoreDbLoadReport report;

    s_coreActor.startTag = tag;

    if (Core_Load(&s_coreActor.core, &report) == DC_OK)
        return;

    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store refused the load job");
    coreActorStarted(&report);
}

static void coreActorOnStop(uint16_t tag)
{
    coreActorStopTimer();
    s_coreActor.isStopping = 1;
    s_coreActor.stopTag = tag;
    Core_Flush(&s_coreActor.core);
}

static int coreActorOnLifecycle(struct am_message *msg)
{
    uint16_t tag;

    if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    switch (msg->id)
    {
    case LIFECYCLE_M_START:
        coreActorOnStart(tag);
        return AM_CB_STATUS_OK;
    case LIFECYCLE_M_STOP:
        coreActorOnStop(tag);
        return AM_CB_STATUS_OK;
    default:
        return AM_CB_STATUS_UNSUPPORTED;
    }
}

/* A refused arming would leave the core without its deadlines: it is logged, and the next message
   arms the timer again. */
static void coreActorOnTimerStarted(struct am_message *msg)
{
    uint16_t tag = Rt_Api()->msg_get_u16(msg);
    uint8_t status = Rt_Api()->msg_get_u8(msg);

    if (msg->status != AM_MSG_STATUS_OK || status == AM_RESPONSE_STATUS_OK ||
        tag != (uint16_t)s_coreActor.timerId)
        return;

    s_coreActor.isArmed = 0;
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "no timer for the model's deadlines");
}

static DcStatus coreActorOnIndication(struct am_message *msg)
{
    NetDataIndication indication;
    CoreAps aps;
    DcStatus status = NetMsg_GetDataIndication(msg, &indication);

    if (status != DC_OK)
        return status;

    if (s_coreActor.isApsWanted && s_coreActor.watchers.aps)
    {
        CoreAps_Indication(&indication, s_coreActor.core.clock.monotonicMs, &aps);
        s_coreActor.watchers.aps(s_coreActor.watchers.context, &aps);
    }

    Core_OnIndication(&s_coreActor.core, &indication);
    return DC_OK;
}

static DcStatus coreActorOnConfirm(struct am_message *msg)
{
    NetDataConfirm confirm;
    CoreAps aps;
    DcStatus status = NetMsg_GetDataConfirm(msg, &confirm);

    if (status != DC_OK)
        return status;

    if (s_coreActor.isApsWanted && s_coreActor.watchers.aps &&
        CoreAps_Confirm(&s_coreActor.apsRequests, &confirm, &aps))
        s_coreActor.watchers.aps(s_coreActor.watchers.context, &aps);

    Core_OnConfirm(&s_coreActor.core, &confirm);
    return DC_OK;
}

static DcStatus coreActorOnState(struct am_message *msg)
{
    uint64_t coordinator = s_coreActor.core.model.coordinator;
    NetInfo info;
    DcStatus status = NetMsg_GetState(msg, &info);

    if (status != DC_OK)
        return status;

    Core_OnState(&s_coreActor.core, &info);

    if (s_coreActor.core.model.coordinator != coordinator)
        CoreLog_Coordinator(&s_coreActor.core.model);

    return DC_OK;
}

static int coreActorOnNetwork(struct am_message *msg)
{
    Core *core = &s_coreActor.core;
    NetAddressChange address;
    NetPolled polled;
    NetJoined joined;
    NetJoining joining;
    NetLeft left;
    DcStatus status;

    switch (msg->id)
    {
    case NET_M_DATA_INDICATION:
        status = coreActorOnIndication(msg);
        break;
    case NET_M_DATA_CONFIRM:
        status = coreActorOnConfirm(msg);
        break;
    case NET_M_STATE:
        status = coreActorOnState(msg);
        break;
    case NET_M_JOINED:
        status = NetMsg_GetJoined(msg, &joined);

        if (status == DC_OK)
            Core_OnJoined(core, &joined);

        break;
    case NET_M_LEFT:
        status = NetMsg_GetLeft(msg, &left);

        if (status == DC_OK)
            Core_OnLeft(core, &left);

        break;
    case NET_M_ADDRESS:
        status = NetMsg_GetAddress(msg, &address);

        if (status == DC_OK)
            Core_OnAddress(core, &address);

        break;
    case NET_M_POLLED:
        status = NetMsg_GetPolled(msg, &polled);

        if (status == DC_OK)
            Core_OnPolled(core, &polled);

        break;
    case NET_M_JOINING:
        status = NetMsg_GetJoining(msg, &joining);

        if (status == DC_OK)
            Core_OnJoining(core, &joining);

        break;
    default:
        return AM_CB_STATUS_UNSUPPORTED;
    }

    if (status != DC_OK)
        return AM_CB_STATUS_INVALID;

    return AM_CB_STATUS_OK;
}

static int coreActorOnMessage(struct am_message *msg)
{
    uint32_t timerId;
    uint16_t tag;
    DcStatus done;
    int status = AM_CB_STATUS_OK;

    coreActorReadClock();

    if (msg->src == RT_ACTOR_SUPERVISOR)
    {
        status = coreActorOnLifecycle(msg);
    }
    else if (msg->src == RT_ACTOR_TIMER && Timer_IsExpired(msg, &timerId))
    {
        if (timerId == s_coreActor.timerId)
            s_coreActor.isArmed = 0;
    }
    else if (msg->src == RT_ACTOR_TIMER && msg->id == TIMER_M_START_RSP)
    {
        coreActorOnTimerStarted(msg);
    }
    else if (msg->src == RT_ACTOR_NET0)
    {
        status = coreActorOnNetwork(msg);
    }
    else if (msg->src == RT_ACTOR_STORE && Store_IsJobDone(msg, &tag, &done))
    {
        coreActorOnJobDone(tag, done);
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    Core_Turn(&s_coreActor.core);
    CoreLog_Refusals(&s_coreActor.core.model, &s_coreActor.logged);
    CoreLog_Compiles(s_coreActor.core.devices.ddfLoad, &s_coreActor.logged);
    coreActorSettle();
    coreActorFlushed();
    return status;
}

DcStatus CoreActor_Init(DdfLoad *load, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms)
{
    CoreSink sink = { .apsDataRequest = coreActorApsDataRequest,
                      .permitJoin = coreActorPermitJoin,
                      .forgetLinkKey = coreActorForgetLinkKey,
                      .submit = coreActorSubmit,
                      .random = coreActorRandom,
                      .utcOffset = coreActorUtcOffset,
                      .alarmCodeHash = coreActorAlarmCodeHash,
                      .alarmCodeVerify = coreActorAlarmCodeVerify,
                      .modelEvent = coreActorModelEvent,
                      .deviceEvent = coreActorDeviceEvent,
                      .zclServerEvent = coreActorZclServerEvent,
                      .alarmChanged = coreActorAlarmChanged,
                      .alarmRefused = coreActorAlarmRefused,
                      .keypadArmRefused = coreActorKeypadArmRefused,
                      .deviceDeleting = coreActorDeviceDeleting,
                      .context = 0 };

    Dc_memset(&s_coreActor, 0, sizeof(s_coreActor));
    Core_Init(&s_coreActor.core, &sink, load, ddfStatusMask, generic, atoms);
    coreActorReadClock();
    AM_INIT_ACTOR(&s_coreActor.actor, RT_ACTOR_MODEL, coreActorOnMessage);
    return Rt_RegisterActor(&s_coreActor.actor, RT_QUEUE_CORE);
}

/* --- what the other actors on the core queue call --- */

void CoreActor_ReadClock(void)
{
    coreActorReadClock();
}

void CoreActor_Settle(void)
{
    coreActorSettle();
}

const Model *CoreActor_Model(void)
{
    return &s_coreActor.core.model;
}

const Devices *CoreActor_Devices(void)
{
    return &s_coreActor.core.devices;
}

const Groups *CoreActor_Groups(void)
{
    return &s_coreActor.core.groups;
}

const AlarmSystem *CoreActor_Alarm(void)
{
    return &s_coreActor.core.alarm;
}

const ApiWriteInputs *CoreActor_ApiWriteInputs(void)
{
    return Core_ApiWriteInputs(&s_coreActor.core);
}

uint32_t CoreActor_SearchRound(uint64_t *startMs)
{
    return CoreGateway_Round(&s_coreActor.core.gateway, startMs);
}

int CoreActor_IsUnlocked(void)
{
    return CoreGateway_IsUnlocked(&s_coreActor.core.gateway, (uint32_t)Pl_MonotonicMs());
}

uint32_t CoreActor_PermitLeft(void)
{
    return CoreGateway_PermitLeft(&s_coreActor.core.gateway, (uint32_t)Pl_MonotonicMs());
}

void CoreActor_SetIdentity(DcStr modelId, DcStr swBuild)
{
    ZclServer_SetIdentity(&s_coreActor.core.zclServer, modelId, swBuild);
}

void CoreActor_SetQuirks(const DdfQuirks *quirks)
{
    ZclServer_SetQuirks(&s_coreActor.core.zclServer, quirks);
}

void CoreActor_Watch(const CoreActorWatchers *watchers)
{
    s_coreActor.watchers = *watchers;
}

void CoreActor_WantAps(int isWanted)
{
    if (!isWanted)
        CoreAps_Init(&s_coreActor.apsRequests);

    s_coreActor.isApsWanted = isWanted != 0;
}
