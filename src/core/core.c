/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_inner.h"
#include "core_keypad.h"
#include "dc_deadline.h"
#include "dc_mem.h"

int64_t Core_WallS(const Core *core)
{
    return (int64_t)(core->clock.wallMs / 1000u);
}

static DcStatus coreSubmit(void *context, uint16_t tag, StoreJob *job)
{
    Core *core = (Core *)context;

    return core->sink.submit(core->sink.context, tag, job);
}

static void coreSetZclServer(Core *core, const CoreSetup *setup)
{
    if (setup->basicModelId.length > 0)
        ZclServer_SetIdentity(&core->zclServer, setup->basicModelId, setup->basicSwBuild);

    if (setup->quirks)
        ZclServer_SetQuirks(&core->zclServer, setup->quirks);
}

void Core_Init(Core *core, const CoreSink *sink, const CoreSetup *setup)
{
    CoreDbSyncCalls dbCalls = { .context = core, .submit = coreSubmit };
    CoreDbSyncOwners dbOwners = { .model = &core->model,
                              .devices = &core->devices,
                              .rules = &core->rules,
                              .schedules = &core->schedules,
                              .alarm = &core->alarm };

    Dc_memset(core, 0, sizeof(*core));
    core->sink = *sink;
    CoreDbSync_Init(&core->dbSync, &dbCalls, &dbOwners);
    CoreEvents_InitBehaviours(core, setup->atoms);
    CoreWrite_Init(core);
    coreSetZclServer(core, setup);

    if (setup->ddfLoad)
        Device_SetDdf(&core->devices, setup->ddfLoad, setup->ddfStatusMask);

    Device_SetCommands(&core->devices, setup->ddfGeneric);
}

void Core_SetClock(Core *core, const CoreClock *clock)
{
    core->clock = *clock;
    Model_SetWallClock(&core->model, clock->wallMs);
}

void Core_OnIndication(Core *core, const ZigbeeApsDataIndication *indication)
{
    uint32_t nowMs = core->clock.monotonicMs;
    ZclCodecHandling handling;

    /* a Mgmt_Lqi_rsp, the coordinator's own from its address among them, which is no device */
    if (ZdpMgmtLqi_OnIndication(&core->mgmtLqi, indication, nowMs) &&
        !Model_ByAddress(&core->model, indication->srcAddress))
        return;

    handling = Device_OnIndication(&core->devices, indication, nowMs);

    handling = Group_OnIndication(&core->groups, indication, handling);
    ZclServer_OnIndication(&core->zclServer, indication, handling, nowMs);
}

void Core_OnConfirm(Core *core, const ZigbeeApsDataConfirm *confirm)
{
    uint32_t nowMs = core->clock.monotonicMs;
    uint32_t ownerTag;
    ApsdeOwner owner = Apsde_OnConfirm(&core->apsde, confirm, &ownerTag);

    switch (owner)
    {
    case APSDE_OWNER_DEVICE_MACHINE:
    case APSDE_OWNER_DEVICE:
        Device_OnConfirm(&core->devices, owner, ownerTag, confirm, nowMs);
        break;
    case APSDE_OWNER_MGMT_LQI:
        ZdpMgmtLqi_OnConfirm(&core->mgmtLqi, ownerTag, confirm, nowMs);
        break;
    case APSDE_OWNER_NONE:
        break;
    }
}

void Core_OnDeviceAnnce(Core *core, const ZigbeeDeviceAnnce *joined)
{
    Device_OnDeviceAnnce(&core->devices, joined, core->clock.monotonicMs);
}

void Core_OnLeft(Core *core, const ZigbeeLeft *left)
{
    Device_OnLeft(&core->devices, left, core->clock.monotonicMs);
}

void Core_OnAddress(Core *core, const ZigbeeAddressChange *address)
{
    Device_OnAddress(&core->devices, address);
}

void Core_OnPolled(Core *core, const ZigbeePolled *polled)
{
    uint32_t nowMs = core->clock.monotonicMs;

    Device_OnPolled(&core->devices, polled, nowMs);

    if (Core_JoiningSecondsLeft(core) > 0)
        ZclServer_Enroll(&core->zclServer, Model_ByAddress(&core->model, polled->networkAddress), nowMs);
}

void Core_OnState(Core *core, const ZigbeeInfo *info)
{
    uint32_t nowMs = core->clock.monotonicMs;

    /* down, what the network held is confirmed by a stop or a failed start, or comes once
       it is back: no request is waited for, and no table read */
    if (info->state == ZIGBEE_STATE_UP)
    {
        ZdpMgmtLqi_Start(&core->mgmtLqi, nowMs);
    }
    else
    {
        Apsde_OnNetworkDown(&core->apsde);
        ZdpMgmtLqi_Stop(&core->mgmtLqi);
    }

    Device_OnState(&core->devices, info, nowMs);

    if (core->isRestored)
        CoreDaylight_Make(&core->model);
}

void Core_OnPermitJoining(Core *core, const ZigbeePermitJoining *joining)
{
    DcWindow_Open(&core->joining, joining->seconds, core->clock.monotonicMs);
}

static void coreRestore(Core *core, CoreDbSyncLoadReport *report)
{
    uint32_t nowMs = core->clock.monotonicMs;

    CoreDbSync_Restore(&core->dbSync, nowMs, Core_WallS(core), report);
    Alarm_Start(&core->alarm, report->alarmStart, nowMs);
    core->isRestored = 1;
    CoreKeypad_ShowPanel(&core->devices, &core->alarm);
    CoreDaylight_Make(&core->model);
    CoreDaylight_Start(&core->daylight, nowMs);
}

DcStatus Core_Load(Core *core, CoreDbSyncLoadReport *report)
{
    DcStatus status = CoreDbSync_Load(&core->dbSync);

    if (status != DC_OK)
        coreRestore(core, report);

    return status;
}

CoreDbSyncAnswer Core_OnJobDone(Core *core, uint16_t tag, DcStatus status, CoreDbSyncLoadReport *report)
{
    CoreDbSyncAnswer result = CoreDbSync_OnJobDone(&core->dbSync, tag, status, core->clock.monotonicMs);

    if (result == CORE_DB_SYNC_ANSWER_LOADED || result == CORE_DB_SYNC_ANSWER_LOAD_FAILED)
        coreRestore(core, report);

    return result;
}

static void coreTurnRestored(Core *core)
{
    uint32_t nowMs = core->clock.monotonicMs;
    int64_t wallS = Core_WallS(core);

    Group_Turn(&core->groups, nowMs);
    Schedules_Turn(&core->schedules, wallS);
    Rules_Turn(&core->rules, wallS);
    Alarm_Turn(&core->alarm, nowMs);
    CoreDaylight_Turn(&core->daylight, &core->model, nowMs, core->clock.wallMs);
}

void Core_Turn(Core *core)
{
    uint32_t nowMs = core->clock.monotonicMs;

    DcWindow_CloseWhenEnded(&core->joining, nowMs);
    DcWindow_CloseWhenEnded(&core->unlock, nowMs);
    Device_Turn(&core->devices, nowMs);
    ZdpMgmtLqi_Turn(&core->mgmtLqi, nowMs);

    if (core->isRestored)
        coreTurnRestored(core);
}

static void coreKeepRestoredDeadline(const Core *core, DcDeadline *deadline)
{
    uint32_t nowMs = core->clock.monotonicMs;
    uint64_t wallMs = core->clock.wallMs;
    uint32_t atMs;
    int64_t atS;

    if (Group_NextDeadline(&core->groups, nowMs, &atMs))
        DcDeadline_KeepEarlier(deadline, atMs);

    if (Schedules_NextDeadline(&core->schedules, &atS))
        DcDeadline_KeepEarlier(deadline, DcDeadline_MonotonicOfWallSecond(atS, wallMs, nowMs));

    if (Rules_NextDeadline(&core->rules, Core_WallS(core), &atS))
        DcDeadline_KeepEarlier(deadline, DcDeadline_MonotonicOfWallSecond(atS, wallMs, nowMs));

    if (Alarm_NextDeadline(&core->alarm, &atMs))
        DcDeadline_KeepEarlier(deadline, atMs);

    if (CoreDaylight_NextDeadline(&core->daylight, &core->model, &atMs))
        DcDeadline_KeepEarlier(deadline, atMs);

    if (CoreDbSync_NextDeadline(&core->dbSync, &atMs))
        DcDeadline_KeepEarlier(deadline, atMs);
}

static void coreKeepWindowEnd(const DcWindow *window, DcDeadline *deadline)
{
    if (window->isOpen)
        DcDeadline_KeepEarlier(deadline, window->untilMs);
}

int Core_NextDeadline(const Core *core, uint32_t *atMs)
{
    DcDeadline deadline = { 0, 0 };
    uint32_t atMsOf;

    if (Device_NextDeadline(&core->devices, &atMsOf))
        DcDeadline_KeepEarlier(&deadline, atMsOf);

    if (ZdpMgmtLqi_NextDeadline(&core->mgmtLqi, &atMsOf))
        DcDeadline_KeepEarlier(&deadline, atMsOf);

    coreKeepWindowEnd(&core->joining, &deadline);
    coreKeepWindowEnd(&core->unlock, &deadline);

    if (core->isRestored)
        coreKeepRestoredDeadline(core, &deadline);

    *atMs = deadline.atMs;
    return deadline.isSet;
}

DcStatus Core_SaveNext(Core *core)
{
    return CoreDbSync_Next(&core->dbSync, core->clock.monotonicMs);
}

void Core_Flush(Core *core)
{
    CoreDbSync_Flush(&core->dbSync);
}

int Core_IsFlushed(const Core *core)
{
    return CoreDbSync_IsFlushed(&core->dbSync);
}

const ApiWriteInputs *Core_ApiWriteInputs(const Core *core)
{
    return &core->apiWriteInputs;
}

int Core_IsUnlocked(const Core *core)
{
    return DcWindow_SecondsLeft(&core->unlock, core->clock.monotonicMs) > 0;
}

uint32_t Core_JoiningSecondsLeft(const Core *core)
{
    return DcWindow_SecondsLeft(&core->joining, core->clock.monotonicMs);
}

CoreDbSyncRowKind Core_LastSaveRowKind(const Core *core)
{
    return core->dbSync.saveRow.kind;
}
