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
#include "crypto_scrypt.h"
#include "core_log.h"
#include "dc_log.h"
#include "dc_mem.h"
#include "lifecycle.h"
#include "net_msg.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "store.h"
#include "timer.h"

/* deCONZ v2's parameters of an alarm system's code: scrypt's cost, block size and parallelism, and
   the octets of its salt */
#define CORE_ACTOR_ALARM_SCRYPT_N 1024u
#define CORE_ACTOR_ALARM_SCRYPT_R 8u
#define CORE_ACTOR_ALARM_SCRYPT_P 16u
#define CORE_ACTOR_ALARM_SALT_OCTETS 16u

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
    uint8_t alarmPanel;             /* the alarm system's panel status last logged */
    CoreLogRefusals logged;
    CoreActorWatchers watchers;     /* each 0: none */
    int isApsWanted;
    CoreApsRequests apsRequests;    /* the APS requests sent while wanted, their confirms awaited */
} CoreActor;

static CoreActor s_coreActor;

/* --- the core's sink: messages, the store, the platform and the log --- */

static DcStatus coreActorSend(void *context, const NetDataRequest *request)
{
    struct am_message *msg;

    (void)context;

    if (s_coreActor.isApsWanted && s_coreActor.watchers.aps)
        CoreAps_Request(&s_coreActor.apsRequests, request, s_coreActor.core.clock.monotonicMs);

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

static void coreActorForget(void *context, uint64_t ieee)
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

static uint32_t coreActorAlarmHash(void *context, DcStr code, char *out, uint32_t cap)
{
    (void)context;
    return Crypto_ScryptHashNew(code, CORE_ACTOR_ALARM_SALT_OCTETS, CORE_ACTOR_ALARM_SCRYPT_N,
                                CORE_ACTOR_ALARM_SCRYPT_R, CORE_ACTOR_ALARM_SCRYPT_P, out, cap);
}

static int coreActorAlarmVerify(void *context, DcStr hash, DcStr code)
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

/* the alarm system's panel status logged when it moved, then the watchers' alarm callback */
static void coreActorAlarmChanged(void *context, uint8_t parts)
{
    uint8_t panel = Alarm_Panel(&s_coreActor.core.alarm);
    DcLogLine line;

    (void)context;

    if (panel != s_coreActor.alarmPanel)
    {
        s_coreActor.alarmPanel = panel;
        DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "alarm system 1 ");
        U_sstream_put_str(&line.ss, Alarm_PanelName(panel));
        DcLog_LineEnd(&line);
    }

    if (s_coreActor.watchers.alarm)
        s_coreActor.watchers.alarm(s_coreActor.watchers.context, parts);
}

static void coreActorDeleting(void *context, const ModelDevice *device, uint64_t ieee)
{
    (void)context;
    CoreLog_Deleted(device, ieee);
}

static void coreActorRefused(void *context, CoreRefusal refusal)
{
    const char *text;

    (void)context;

    switch (refusal)
    {
    case CORE_REFUSED_ALARM_CODE_NOT_HASHED:
        text = "alarm system 1: its code not set, no OpenSSL hashed it";
        break;
    case CORE_REFUSED_ALARM_ARM_CODE:
        text = "alarm system 1: an arm refused, its code not the system's";
        break;
    case CORE_REFUSED_ALARM_DEVICES_FULL:
        text = "alarm system 1: a device refused, its devices full";
        break;
    case CORE_REFUSED_ALARM_UNIQUEID_LONG:
        text = "alarm system 1: a device refused, its uniqueid too long";
        break;
    case CORE_REFUSED_KEYPAD_ARM_CODE:
        text = "alarm system 1: a keypad's arm refused, its code not the system's";
        break;
    case CORE_REFUSED_KEYPAD_NOT_READY:
        text = "a keypad's arm answered not ready: it is in no alarm system";
        break;
    default:
        return;
    }

    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, text);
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

/* Logs the alarm rows the restore could not restore, and whether the alarm system runs without
   zll.db. Sets alarmPanel to the started system's panel status, so that coreActorAlarmChanged logs
   only a later change. */
static void coreActorLogAlarmRestored(void)
{
    const CoreDbAlarmRestored *restored = &s_coreActor.core.alarmRestored;
    DcLogLine line;

    s_coreActor.alarmPanel = Alarm_Panel(&s_coreActor.core.alarm);

    if (restored->unrestored > 0)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "alarm system 1: rows not restored: ");
        U_sstream_put_ulonglong(&line.ss, restored->unrestored);
        DcLog_LineEnd(&line);
    }

    if (restored->start == ALARM_START_NO_DB)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL,
                   "alarm system 1: made as new, zll.db not loaded: its rows are not written");
}

/* One timer, armed for the core's earliest deadline whenever that changed. */
static void coreActorArmTimer(void)
{
    uint32_t nowMs = s_coreActor.core.clock.monotonicMs;
    uint32_t inMs = 0;
    uint32_t atMs;

    if (!Core_NextDeadline(&s_coreActor.core, &atMs))
    {
        if (s_coreActor.isArmed)
            Timer_Stop(RT_ACTOR_MODEL, s_coreActor.timerId);

        s_coreActor.isArmed = 0;
        return;
    }

    if (s_coreActor.isArmed && s_coreActor.armedAtMs == atMs)
        return;

    if ((int32_t)(atMs - nowMs) > 0)
        inMs = atMs - nowMs;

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

/* The store's answer to the load, a save or a device delete. */
static void coreActorOnJobDone(uint16_t tag, DcStatus status)
{
    CoreDbSyncResult result = Core_OnJobDone(&s_coreActor.core, tag, status);

    if (result == CORE_DB_SYNC_LOADED || result == CORE_DB_SYNC_LOAD_FAILED)
    {
        coreActorLogAlarmRestored();
        CoreLog_DbLoaded(&s_coreActor.core.devices, &s_coreActor.core.dbSync.loaded, &s_coreActor.core.rules,
                         &s_coreActor.core.schedules, status);
        Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.startTag, LIFECYCLE_STARTED);
        return;
    }

    if (result == CORE_DB_SYNC_NOTHING)
        return;

    if (result == CORE_DB_SYNC_DELETE_FAILED)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a deleted device's rows could not be deleted from zll.db");
    else if (result == CORE_DB_SYNC_SAVE_FAILED)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a row could not be written to zll.db");

    if (s_coreActor.isStopping)
    {
        coreActorSaveNext();
        coreActorFlushed();
    }
}

static int coreActorOnLifecycle(struct am_message *msg)
{
    uint16_t tag;

    if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    /* zll.db's devices first, so that they are known before the network comes up */
    if (msg->id == LIFECYCLE_M_START)
    {
        s_coreActor.startTag = tag;

        if (Core_Load(&s_coreActor.core) != DC_OK)
        {
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL,
                       "the store refused the load job: zll.db is neither read nor written in this run");
            Core_Restore(&s_coreActor.core);
            coreActorLogAlarmRestored();
            Lifecycle_Report(RT_ACTOR_MODEL, tag, LIFECYCLE_STARTED);
        }

        return AM_CB_STATUS_OK;
    }

    if (s_coreActor.isArmed)
        Timer_Stop(RT_ACTOR_MODEL, s_coreActor.timerId);

    s_coreActor.isArmed = 0;
    s_coreActor.isStopping = 1;
    s_coreActor.stopTag = tag;
    Core_Flush(&s_coreActor.core);
    coreActorSaveNext();
    coreActorFlushed();
    return AM_CB_STATUS_OK;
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

    if (msg->src == RT_ACTOR_SUPERVISOR && (msg->id == LIFECYCLE_M_START || msg->id == LIFECYCLE_M_STOP))
        return coreActorOnLifecycle(msg);

    if (msg->src == RT_ACTOR_TIMER && Timer_IsExpired(msg, &timerId))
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
    return status;
}

DcStatus CoreActor_Init(DdfLoad *load, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms)
{
    CoreSink sink;

    Dc_memset(&s_coreActor, 0, sizeof(s_coreActor));
    sink.send = coreActorSend;
    sink.permitJoin = coreActorPermitJoin;
    sink.forget = coreActorForget;
    sink.submit = coreActorSubmit;
    sink.random = coreActorRandom;
    sink.utcOffset = coreActorUtcOffset;
    sink.hash = coreActorAlarmHash;
    sink.verify = coreActorAlarmVerify;
    sink.modelEvent = coreActorModelEvent;
    sink.deviceEvent = coreActorDeviceEvent;
    sink.zclServerEvent = coreActorZclServerEvent;
    sink.alarmChanged = coreActorAlarmChanged;
    sink.deleting = coreActorDeleting;
    sink.refused = coreActorRefused;
    sink.context = 0;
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

const ApiWriteInputs *CoreActor_ActionInputs(void)
{
    return Core_Inputs(&s_coreActor.core);
}

uint32_t CoreActor_RequestCommands(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands, uint32_t count,
                                   DeviceRefusal *refusal, uint32_t *refused)
{
    return Core_RequestCommands(&s_coreActor.core, ieee, resource, commands, count, refusal, refused);
}

DcStatus CoreActor_Cancel(uint32_t id)
{
    return Core_Cancel(&s_coreActor.core, id);
}

DcStatus CoreActor_Delete(uint64_t ieee)
{
    return Core_Delete(&s_coreActor.core, ieee);
}

DcStatus CoreActor_Pin(uint64_t ieee, int isPinned, int32_t x, int32_t y)
{
    return Core_Pin(&s_coreActor.core, ieee, isPinned, x, y);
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
