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
#include "api_state.h"
#include "core_keypad.h"

static uint64_t coreWallMs(void *context)
{
    return ((const Core *)context)->clock.wallMs;
}

static DcStatus coreUtcOffset(void *context, int64_t utcS, int32_t *offsetS)
{
    Core *core = (Core *)context;

    return core->sink.utcOffset(core->sink.context, utcS, offsetS);
}

static uint32_t coreRandom(void *context)
{
    Core *core = (Core *)context;

    return core->sink.random(core->sink.context);
}

static uint32_t coreAlarmCodeHash(void *context, DcStr code, char *out, uint32_t cap)
{
    Core *core = (Core *)context;

    return core->sink.alarmCodeHash(core->sink.context, code, out, cap);
}

static int coreAlarmCodeVerify(void *context, DcStr hash, DcStr code)
{
    Core *core = (Core *)context;

    return core->sink.alarmCodeVerify(core->sink.context, hash, code);
}

static uint8_t coreNextSequence(void *context)
{
    return Device_NextSequence(&((Core *)context)->devices);
}

static DcStatus coreSendAnswer(void *context, const ModelDevice *device, NetDataRequest *request)
{
    return Device_SendAnswer(&((Core *)context)->devices, device, request);
}

static DcStatus coreApsDataRequest(void *context, const NetDataRequest *request)
{
    Core *core = (Core *)context;

    return core->sink.apsDataRequest(core->sink.context, request);
}

static void coreOnZclServerEvent(void *context, const ZclServerEvent *event)
{
    Core *core = (Core *)context;

    core->sink.zclServerEvent(core->sink.context, event);
}

static void coreLightGroupsChanged(void *context, uint16_t lightId)
{
    Core *core = (Core *)context;
    const ModelRestId *light = ModelRestIds_ById(&core->model.lights, lightId);
    const ModelDevice *device;

    if (!light)
        return;

    device = Model_DeviceOf(&core->model, light->ieee);

    if (device)
        CoreDbSync_MarkDeviceRowDue(&core->dbSync, device);
}

static void coreReadBack(void *context, uint16_t lightId)
{
    Core *core = (Core *)context;
    uint32_t resource = 0;
    const ModelDevice *device = Model_ByRestId(&core->model, MODEL_REST_KIND_LIGHTS, lightId, &resource);
    uint32_t i;

    if (!device)
        return;

    for (i = 0; i < GROUP_READ_BACK_ITEM_COUNT; i++)
        (void)Device_ReadNow(&core->devices, device->ieee, resource, Group_ReadBackItem(i));
}

static void coreRulesOnItem(Core *core, RuleResource resource, uint16_t id, DcStr name, int64_t value,
                            int64_t previous)
{
    RuleItemRef ref;

    if (RuleItemRef_Init(&ref, resource, id, name))
        Rules_OnItem(&core->rules, &ref, value, previous, Core_WallS(core));
}

static void coreGroupStateChanged(void *context, uint16_t groupId, GroupStateItem item, int value, int previous)
{
    DcStr name = DC_STR("state/any_on");

    if (item == GROUP_STATE_ALL_ON)
        name = DC_STR("state/all_on");

    coreRulesOnItem((Core *)context, RULE_RESOURCE_GROUP, groupId, name, value, previous);
}

static int coreRunAction(void *context, DcStr address, DcStr method, DcStr body)
{
    Core *core = (Core *)context;

    return ApiWrite_Action(&core->ruleActionWrite, &core->apiWriteInputs, address, method, body);
}

static int coreRuleItem(void *context, const RuleItemRef *ref, RuleItem *out)
{
    return ApiState_RuleItem(&((const Core *)context)->apiWriteInputs.state, ref, out);
}

static uint16_t coreRuleIdOf(void *context, uint8_t resource, const char *uniqueId)
{
    return ApiState_RuleIdOf(&((const Core *)context)->apiWriteInputs.state, resource, uniqueId);
}

static int coreIsKeypadArmRefused(uint8_t armNotification)
{
    if (armNotification == ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE)
        return 1;

    return armNotification == ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM;
}

static uint8_t coreAceArm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t aceArmMode, DcStr code,
                          int isCodeWhole)
{
    Core *core = (Core *)context;
    uint8_t armNotification = CoreKeypad_Arm(&core->devices, &core->alarm, device, endpoint, aceArmMode, code,
                                             isCodeWhole, core->clock.monotonicMs);

    if (coreIsKeypadArmRefused(armNotification))
        core->sink.keypadArmRefused(core->sink.context, armNotification);

    return armNotification;
}

static int coreAcePanel(void *context, const ModelDevice *device, uint8_t *status, uint8_t *seconds)
{
    return Alarm_KeypadPanel(&((Core *)context)->alarm, device->ieee, status, seconds);
}

static void coreAceAlarm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t command)
{
    Core *core = (Core *)context;

    CoreKeypad_Trigger(&core->devices, &core->alarm, device, endpoint, command, core->clock.monotonicMs);
}

static void coreAlarmChanged(void *context, uint8_t parts)
{
    Core *core = (Core *)context;

    if ((parts & ALARM_PART_STATE) != 0)
        CoreKeypad_ShowPanel(&core->devices, &core->alarm);

    core->sink.alarmChanged(core->sink.context, parts);
}

static void coreRulesOnLastUpdated(Core *core, uint16_t sensorId, DcStr name)
{
    if (!DcStr_StartsWith(name, DC_STR("state/")))
        return;

    if (DcStr_EqualText(name, "state/lastupdated"))
        return;

    coreRulesOnItem(core, RULE_RESOURCE_SENSOR, sensorId, DC_STR("state/lastupdated"), (int64_t)core->clock.wallMs,
                    0);
}

static void coreGroupsOnLightState(Core *core, uint16_t lightId, DcStr name)
{
    if (DcStr_EqualText(name, "state/on") || DcStr_EqualText(name, "state/reachable"))
        Group_OnLightState(&core->groups, lightId);
}

static void coreRulesOnModelItem(Core *core, const ModelEvent *event)
{
    DcStr name = DcAtoms_Text(core->model.atoms, event->item->def->name);
    RuleResource resource = RULE_RESOURCE_SENSOR;
    uint16_t id = event->virtualId;

    if (event->resource)
        id = event->resource->restId;

    if (event->resource && event->resource->isLight)
        resource = RULE_RESOURCE_LIGHT;

    if (id == 0)
        return;

    coreRulesOnItem(core, resource, id, name, event->item->number, event->previous);

    if (resource == RULE_RESOURCE_SENSOR)
        coreRulesOnLastUpdated(core, id, name);
    else
        coreGroupsOnLightState(core, id, name);
}

static void coreAlarmOnModelItem(Core *core, const ModelEvent *event)
{
    if (!core->alarm.isStarted)
        return;

    if (!event->device || !event->resource)
        return;

    Alarm_OnItem(&core->alarm, event->device->ieee, event->resource->isLight,
                 DcAtoms_Text(core->model.atoms, event->item->def->name), event->item->number,
                 event->type == MODEL_EVENT_ITEM_CHANGED, core->clock.monotonicMs);
}

static int coreIsItemEvent(const ModelEvent *event)
{
    return event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED;
}

static void coreOnModelEvent(void *context, const ModelEvent *event)
{
    Core *core = (Core *)context;

    core->sink.modelEvent(core->sink.context, event);

    if (coreIsItemEvent(event) && core->isRestored)
        coreRulesOnModelItem(core, event);

    if (coreIsItemEvent(event))
        coreAlarmOnModelItem(core, event);

    CoreDbSync_OnModelEvent(&core->dbSync, event);
}

static void coreUnhideSensors(Core *core, const ModelDevice *device)
{
    ModelDevice *mutableDevice = &core->model.devices[Model_IndexOf(&core->model, device)];

    if (Model_UnhideSensors(&core->model, mutableDevice) > 0)
        CoreDbSync_MarkDeviceRowDue(&core->dbSync, device);
}

static void coreOnDeviceOfEvent(Core *core, const DeviceEvent *event)
{
    switch (event->type)
    {
    case DEVICE_EVENT_ANNOUNCED:
        coreUnhideSensors(core, event->device);
        break;
    case DEVICE_EVENT_INTERVIEWED:
    case DEVICE_EVENT_BINDINGS_CHECKED:
        ZclServer_Enroll(&core->zclServer, event->device, core->clock.monotonicMs);
        break;
    default:
        break;
    }
}

static void coreOnDeviceEvent(void *context, const DeviceEvent *event)
{
    Core *core = (Core *)context;

    CoreDbSync_OnDeviceEvent(&core->dbSync, event);

    if (event->device)
        coreOnDeviceOfEvent(core, event);

    core->sink.deviceEvent(core->sink.context, event);
}

void CoreEvents_Init(Core *core, DcAtoms *atoms)
{
    ModelSink modelSink = { .event = coreOnModelEvent, .context = core };
    DeviceSink deviceSink = { .request = coreApsDataRequest, .event = coreOnDeviceEvent, .context = core };
    ZclServerSink serverSink = { .send = coreSendAnswer,
                                 .event = coreOnZclServerEvent,
                                 .nextSequence = coreNextSequence,
                                 .wallMs = coreWallMs,
                                 .utcOffset = coreUtcOffset,
                                 .aceArm = coreAceArm,
                                 .acePanel = coreAcePanel,
                                 .aceAlarm = coreAceAlarm,
                                 .context = core };
    GroupSink groupSink = { .send = coreSendAnswer,
                            .nextSequence = coreNextSequence,
                            .lightChanged = coreLightGroupsChanged,
                            .readBack = coreReadBack,
                            .stateChanged = coreGroupStateChanged,
                            .context = core };
    ScheduleSink scheduleSink = { .act = coreRunAction,
                                  .offset = core->sink.utcOffset,
                                  .offsetContext = core->sink.context,
                                  .random = coreRandom,
                                  .context = core };
    RuleSink ruleSink = { .item = coreRuleItem,
                          .idOf = coreRuleIdOf,
                          .act = coreRunAction,
                          .offset = core->sink.utcOffset,
                          .offsetContext = core->sink.context,
                          .context = core };
    AlarmSink alarmSink = { .hash = coreAlarmCodeHash,
                            .verify = coreAlarmCodeVerify,
                            .changed = coreAlarmChanged,
                            .context = core };

    Model_Init(&core->model, &modelSink, atoms);
    Device_Init(&core->devices, &core->model, &deviceSink);
    ZclServer_Init(&core->zclServer, &core->model, &serverSink);
    Group_Init(&core->groups, &core->model, &groupSink);
    Schedules_Init(&core->schedules, &scheduleSink);
    Rules_Init(&core->rules, &ruleSink);
    Alarm_Init(&core->alarm, &alarmSink);
}
