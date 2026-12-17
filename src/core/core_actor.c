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
#include "core_log.h"
#include "crypto.h"
#include "dc_deadline.h"
#include "dc_mem.h"
#include "lifecycle.h"
#include "zigbee_msg.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "store.h"
#include "timer.h"

#define CORE_ACTOR_SUBMIT_RETRY_MS 100u

typedef enum CoreActorPhase
{
    CORE_ACTOR_IDLE = 0,
    CORE_ACTOR_LOADING,
    CORE_ACTOR_RUNNING,
    CORE_ACTOR_STOPPING,
    CORE_ACTOR_STOPPED
} CoreActorPhase;

typedef struct CoreActor
{
    struct am_actor actor;
    Core core;
    CoreActorPhase phase;
    uint32_t armedTimerId;
    int isArmed;
    int isTimerRefused;
    uint32_t armedAtMs;
    uint16_t startTag;
    uint16_t stopTag;
    uint8_t alarmPanelLogged;
    CoreLogRefusalsLogged refusalsLogged;
    CoreActorWatchers watchers;
} CoreActor;

static CoreActor s_coreActor;

static DcStatus coreActorApsDataRequest(void *context, const ZigbeeApsDataRequest *request)
{
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_CORE, RT_ACTOR_ZIGBEE0, ZIGBEE_M_APS_DATA_REQUEST);

    (void)context;

    if (!msg)
        return DC_ERR_NO_SPACE;

    ZigbeeMsg_PutApsDataRequest(msg, request);

    if (Rt_Send(msg) != DC_OK)
        return DC_ERR_NO_SPACE;

    if (s_coreActor.watchers.apsDataRequest)
        s_coreActor.watchers.apsDataRequest(s_coreActor.watchers.context, request);

    return DC_OK;
}

static DcStatus coreActorPermitJoin(void *context, uint8_t seconds)
{
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_CORE, RT_ACTOR_ZIGBEE0, ZIGBEE_M_PERMIT_JOIN);
    ZigbeePermitJoin permit;

    (void)context;

    if (!msg)
        return DC_ERR_NO_SPACE;

    Dc_memset(&permit, 0, sizeof(permit));
    permit.seconds = seconds;
    ZigbeeMsg_PutPermitJoin(msg, &permit);

    if (Rt_Send(msg) != DC_OK)
        return DC_ERR_NO_SPACE;

    CoreLog_PermitJoin(seconds);
    return DC_OK;
}

static DcStatus coreActorSendForgetLinkKey(uint64_t ieee)
{
    struct am_message *msg = Rt_NewMessage(RT_ACTOR_CORE, RT_ACTOR_ZIGBEE0, ZIGBEE_M_FORGET_LINK_KEY);
    ZigbeeForgetLinkKey forget;

    if (!msg)
        return DC_ERR_NO_SPACE;

    Dc_memset(&forget, 0, sizeof(forget));
    forget.ieee = ieee;
    ZigbeeMsg_PutForgetLinkKey(msg, &forget);
    return Rt_Send(msg);
}

static void coreActorForgetLinkKey(void *context, uint64_t ieee)
{
    (void)context;

    if (coreActorSendForgetLinkKey(ieee) != DC_OK)
        CoreLog_ForgetLinkKeyNotSent();
}

static DcStatus coreActorSubmit(void *context, uint16_t tag, StoreJob *job)
{
    (void)context;
    return Store_Submit(RT_ACTOR_CORE, tag, job);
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

    if (Crypto_AlarmCodeHashText(code, out, cap, &length) != DC_OK)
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

    CoreLog_ModelEvent(&s_coreActor.core.devices, event);
}

static void coreActorDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;

    if (s_coreActor.watchers.device)
        s_coreActor.watchers.device(s_coreActor.watchers.context, event);

    CoreLog_DeviceEvent(&s_coreActor.core.devices, event);
}

static void coreActorZclServerEvent(void *context, const ZclServerEvent *event)
{
    (void)context;
    CoreLog_DefaultResponse(event);
}

static void coreActorAlarmChanged(void *context, uint8_t alarmParts)
{
    uint8_t panel = Alarm_Panel(&s_coreActor.core.alarm);

    (void)context;

    if (panel != s_coreActor.alarmPanelLogged)
    {
        s_coreActor.alarmPanelLogged = panel;
        CoreLog_AlarmPanel(panel);
    }

    if (s_coreActor.watchers.alarm)
        s_coreActor.watchers.alarm(s_coreActor.watchers.context, alarmParts);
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

static void coreActorDeviceDeleting(void *context, const ModelDevice *device)
{
    (void)context;
    CoreLog_DeviceDeleted(device);
}

static void coreActorNodeDeleting(void *context, uint64_t ieee)
{
    (void)context;
    CoreLog_NodeDeleted(ieee);
}

static void coreActorDdfTried(void *context, const DdfLoad *load, uint32_t entry)
{
    (void)context;
    CoreLog_DdfTried(load, entry);
}

static void coreActorReadClock(void)
{
    CoreClock clock;

    clock.monotonicMs = (uint32_t)Pl_MonotonicMs();
    clock.wallMs = Pl_WallClockMs();
    Core_SetClock(&s_coreActor.core, &clock);
}

static void coreActorStarted(const CoreDbSyncLoadReport *report)
{
    s_coreActor.alarmPanelLogged = Alarm_Panel(&s_coreActor.core.alarm);
    CoreLog_DbLoaded(report);

    if (s_coreActor.phase != CORE_ACTOR_LOADING)
        return;

    s_coreActor.phase = CORE_ACTOR_RUNNING;
    Lifecycle_Report(RT_ACTOR_CORE, s_coreActor.startTag, LIFECYCLE_STARTED);
}

static void coreActorStopTimer(void)
{
    if (s_coreActor.isArmed)
        (void)Timer_Stop(RT_ACTOR_CORE, s_coreActor.armedTimerId);

    s_coreActor.isArmed = 0;
}

static void coreActorArmTimerAt(uint32_t atMs)
{
    uint32_t nowMs = s_coreActor.core.clock.monotonicMs;
    uint32_t inMs = 0;

    if (s_coreActor.isTimerRefused)
        return;

    if (s_coreActor.isArmed && s_coreActor.armedAtMs == atMs)
        return;

    if (!DcDeadline_IsReached(atMs, nowMs))
        inMs = atMs - nowMs;

    coreActorStopTimer();
    s_coreActor.armedTimerId++;
    s_coreActor.armedAtMs = atMs;
    s_coreActor.isArmed = Timer_Start(RT_ACTOR_CORE, s_coreActor.armedTimerId, inMs) == DC_OK;
}

static void coreActorArmTimer(void)
{
    uint32_t atMs;

    if (!Core_NextDeadline(&s_coreActor.core, &atMs))
    {
        coreActorStopTimer();
        return;
    }

    coreActorArmTimerAt(atMs);
}

static void coreActorSaveNextAtStop(void)
{
    if (Core_SaveNext(&s_coreActor.core) == DC_OK)
        return;

    CoreLog_SaveRefusedAtStop();
    coreActorArmTimerAt(s_coreActor.core.clock.monotonicMs + CORE_ACTOR_SUBMIT_RETRY_MS);
}

static void coreActorArmTimerAndSaveNext(void)
{
    switch (s_coreActor.phase)
    {
    case CORE_ACTOR_RUNNING:
        coreActorArmTimer();
        (void)Core_SaveNext(&s_coreActor.core);
        break;
    case CORE_ACTOR_STOPPING:
        coreActorSaveNextAtStop();
        break;
    case CORE_ACTOR_IDLE:
    case CORE_ACTOR_LOADING:
    case CORE_ACTOR_STOPPED:
        break;
    }
}

static void coreActorReportStoppedWhenFlushed(void)
{
    if (s_coreActor.phase != CORE_ACTOR_STOPPING)
        return;

    if (!Core_IsFlushed(&s_coreActor.core))
        return;

    s_coreActor.phase = CORE_ACTOR_STOPPED;
    CoreLog_Stopped(&s_coreActor.core.model);
    Lifecycle_Report(RT_ACTOR_CORE, s_coreActor.stopTag, LIFECYCLE_STOPPED);
}

static void coreActorOnJobDone(uint16_t tag, DcStatus status)
{
    CoreDbSyncLoadReport report;
    CoreDbSyncAnswer result = Core_OnJobDone(&s_coreActor.core, tag, status, &report);

    switch (result)
    {
    case CORE_DB_SYNC_ANSWER_LOADED:
    case CORE_DB_SYNC_ANSWER_LOAD_FAILED:
        coreActorStarted(&report);
        break;
    case CORE_DB_SYNC_ANSWER_SAVE_FAILED:
        CoreLog_SaveFailed(Core_LastSaveRowKind(&s_coreActor.core), status);
        break;
    case CORE_DB_SYNC_ANSWER_SAVED_AGAIN:
        CoreLog_SavedAgain();
        break;
    case CORE_DB_SYNC_ANSWER_SAVE_FAILED_AGAIN:
    case CORE_DB_SYNC_ANSWER_SAVED:
    case CORE_DB_SYNC_ANSWER_NOT_ITS_JOB:
        break;
    }
}

static void coreActorOnStart(uint16_t tag)
{
    CoreDbSyncLoadReport report;

    s_coreActor.startTag = tag;
    s_coreActor.phase = CORE_ACTOR_LOADING;

    if (Core_Load(&s_coreActor.core, &report) == DC_OK)
        return;

    CoreLog_LoadRefused();
    coreActorStarted(&report);
}

static void coreActorOnStop(uint16_t tag)
{
    coreActorStopTimer();
    s_coreActor.phase = CORE_ACTOR_STOPPING;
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

static int coreActorOnTimer(struct am_message *msg)
{
    uint32_t timerId;

    if (Timer_IsExpired(msg, &timerId))
    {
        if (timerId == s_coreActor.armedTimerId)
            s_coreActor.isArmed = 0;

        return AM_CB_STATUS_OK;
    }

    if (!Timer_IsStartRefused(msg, &timerId))
        return AM_CB_STATUS_OK;

    if (timerId != s_coreActor.armedTimerId)
        return AM_CB_STATUS_OK;

    s_coreActor.isArmed = 0;
    s_coreActor.isTimerRefused = 1;
    CoreLog_TimerRefused();
    return AM_CB_STATUS_OK;
}

static DcStatus coreActorOnIndication(struct am_message *msg)
{
    ZigbeeApsDataIndication indication;
    DcStatus status = ZigbeeMsg_GetApsDataIndication(msg, &indication);

    if (status != DC_OK)
        return status;

    if (s_coreActor.watchers.apsDataIndication)
        s_coreActor.watchers.apsDataIndication(s_coreActor.watchers.context, &indication);

    Core_OnIndication(&s_coreActor.core, &indication);
    return DC_OK;
}

static DcStatus coreActorOnConfirm(struct am_message *msg)
{
    ZigbeeApsDataConfirm confirm;
    DcStatus status = ZigbeeMsg_GetApsDataConfirm(msg, &confirm);

    if (status != DC_OK)
        return status;

    if (s_coreActor.watchers.apsDataConfirm)
        s_coreActor.watchers.apsDataConfirm(s_coreActor.watchers.context, &confirm);

    Core_OnConfirm(&s_coreActor.core, &confirm);
    return DC_OK;
}

static DcStatus coreActorOnState(struct am_message *msg)
{
    uint64_t coordinator = s_coreActor.core.model.coordinator;
    ZigbeeInfo info;
    DcStatus status = ZigbeeMsg_GetState(msg, &info);

    if (status != DC_OK)
        return status;

    Core_OnState(&s_coreActor.core, &info);

    if (s_coreActor.core.model.coordinator != coordinator)
        CoreLog_Coordinator(&s_coreActor.core.model);

    return DC_OK;
}

static DcStatus coreActorOnDeviceAnnce(struct am_message *msg)
{
    ZigbeeDeviceAnnce joined;
    DcStatus status = ZigbeeMsg_GetDeviceAnnce(msg, &joined);

    if (status == DC_OK)
        Core_OnDeviceAnnce(&s_coreActor.core, &joined);

    return status;
}

static DcStatus coreActorOnLeft(struct am_message *msg)
{
    ZigbeeLeft left;
    DcStatus status = ZigbeeMsg_GetLeft(msg, &left);

    if (status == DC_OK)
        Core_OnLeft(&s_coreActor.core, &left);

    return status;
}

static DcStatus coreActorOnAddress(struct am_message *msg)
{
    ZigbeeAddressChange address;
    DcStatus status = ZigbeeMsg_GetAddress(msg, &address);

    if (status == DC_OK)
        Core_OnAddress(&s_coreActor.core, &address);

    return status;
}

static DcStatus coreActorOnPolled(struct am_message *msg)
{
    ZigbeePolled polled;
    DcStatus status = ZigbeeMsg_GetPolled(msg, &polled);

    if (status == DC_OK)
        Core_OnPolled(&s_coreActor.core, &polled);

    return status;
}

static DcStatus coreActorOnPermitJoining(struct am_message *msg)
{
    ZigbeePermitJoining joining;
    DcStatus status = ZigbeeMsg_GetPermitJoining(msg, &joining);

    if (status == DC_OK)
        Core_OnPermitJoining(&s_coreActor.core, &joining);

    return status;
}

static int coreActorOnNetwork(struct am_message *msg)
{
    DcStatus status;

    switch (msg->id)
    {
    case ZIGBEE_M_APS_DATA_INDICATION:
        status = coreActorOnIndication(msg);
        break;
    case ZIGBEE_M_APS_DATA_CONFIRM:
        status = coreActorOnConfirm(msg);
        break;
    case ZIGBEE_M_STATE:
        status = coreActorOnState(msg);
        break;
    case ZIGBEE_M_DEVICE_ANNCE:
        status = coreActorOnDeviceAnnce(msg);
        break;
    case ZIGBEE_M_LEFT:
        status = coreActorOnLeft(msg);
        break;
    case ZIGBEE_M_ADDRESS:
        status = coreActorOnAddress(msg);
        break;
    case ZIGBEE_M_POLLED:
        status = coreActorOnPolled(msg);
        break;
    case ZIGBEE_M_PERMIT_JOINING:
        status = coreActorOnPermitJoining(msg);
        break;
    default:
        return AM_CB_STATUS_UNSUPPORTED;
    }

    if (status != DC_OK)
        return AM_CB_STATUS_INVALID;

    return AM_CB_STATUS_OK;
}

static int coreActorOnStoreJob(struct am_message *msg)
{
    uint16_t tag;
    DcStatus done;

    if (!Store_IsJobDone(msg, &tag, &done))
        return AM_CB_STATUS_UNSUPPORTED;

    coreActorOnJobDone(tag, done);
    return AM_CB_STATUS_OK;
}

static int coreActorDecode(struct am_message *msg)
{
    switch (msg->src)
    {
    case RT_ACTOR_SUPERVISOR:
        return coreActorOnLifecycle(msg);
    case RT_ACTOR_TIMER:
        return coreActorOnTimer(msg);
    case RT_ACTOR_ZIGBEE0:
        return coreActorOnNetwork(msg);
    case RT_ACTOR_STORE:
        return coreActorOnStoreJob(msg);
    default:
        return AM_CB_STATUS_UNSUPPORTED;
    }
}

static int coreActorOnMessage(struct am_message *msg)
{
    int status;

    coreActorReadClock();

    if (msg->src != RT_ACTOR_TIMER)
        s_coreActor.isTimerRefused = 0;

    status = coreActorDecode(msg);

    if (status == AM_CB_STATUS_UNSUPPORTED)
        return status;

    Core_Turn(&s_coreActor.core);
    CoreLog_Refusals(&s_coreActor.core.model, &s_coreActor.refusalsLogged);
    coreActorArmTimerAndSaveNext();
    coreActorReportStoppedWhenFlushed();
    return status;
}

DcStatus CoreActor_Init(const CoreSetup *setup)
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
                      .nodeDeleting = coreActorNodeDeleting,
                      .context = 0 };

    Dc_memset(&s_coreActor, 0, sizeof(s_coreActor));
    Core_Init(&s_coreActor.core, &sink, setup);

    if (setup->ddfLoad)
        DdfLoad_Watch(setup->ddfLoad, coreActorDdfTried, 0);

    coreActorReadClock();
    AM_INIT_ACTOR(&s_coreActor.actor, RT_ACTOR_CORE, coreActorOnMessage);
    return Rt_RegisterActor(&s_coreActor.actor, RT_QUEUE_CORE);
}

void CoreActor_ReadClock(void)
{
    coreActorReadClock();
}

void CoreActor_ArmTimerAndSaveNext(void)
{
    coreActorArmTimerAndSaveNext();
}

const ApiState *CoreActor_State(void)
{
    return &Core_ApiWriteInputs(&s_coreActor.core)->state;
}

const ApiWriteInputs *CoreActor_ApiWriteInputs(void)
{
    return Core_ApiWriteInputs(&s_coreActor.core);
}

const CoreClock *CoreActor_Clock(void)
{
    return &s_coreActor.core.clock;
}

const CoreDbSyncStats *CoreActor_DbSyncStats(void)
{
    return &s_coreActor.core.dbSync.stats;
}

uint32_t CoreActor_SearchRound(uint64_t *startWallMs)
{
    if (startWallMs)
        *startWallMs = s_coreActor.core.searchStartWallMs;

    return s_coreActor.core.searchRound;
}

int CoreActor_IsUnlocked(void)
{
    return Core_IsUnlocked(&s_coreActor.core);
}

uint32_t CoreActor_JoiningSecondsLeft(void)
{
    return Core_JoiningSecondsLeft(&s_coreActor.core);
}

void CoreActor_Watch(const CoreActorWatchers *watchers)
{
    s_coreActor.watchers = *watchers;
}
