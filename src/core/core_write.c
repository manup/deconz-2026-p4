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

#define CORE_GROUP_READ_BACK_DELAY_MS 1000u

static uint32_t coreRequestCommands(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                                    uint32_t count, DeviceRefusal *refusal, uint32_t *refused)
{
    Core *core = (Core *)context;

    return Device_ChangeByCommands(&core->devices, ieee, resource, commands, count, core->clock.monotonicMs, refusal,
                                  refused);
}

static DcStatus coreCancelRequest(void *context, uint32_t requestId)
{
    Core *core = (Core *)context;

    return Device_Cancel(&core->devices, requestId, core->clock.monotonicMs);
}

static uint32_t coreGroupMembers(Core *core, uint16_t address)
{
    const ModelDevice *device;
    uint32_t count = 0;
    uint32_t resource = 0;
    uint32_t at = 0;

    device = Group_NextLight(&core->model, address, &at, &resource);

    while (device && count < MODEL_REST_ID_MAX)
    {
        core->actGroupMembers[count].ieee = device->ieee;
        core->actGroupMembers[count].resource = resource;
        count++;
        device = Group_NextLight(&core->model, address, &at, &resource);
    }

    return count;
}

static DeviceRefusal coreActGroup(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                                  uint32_t transitionMs, const ModelGroupAction *action)
{
    Core *core = (Core *)context;
    ModelGroup *group = ModelGroups_ByAddress(&core->model.groups, address);
    DeviceRefusal refusal;
    uint32_t memberCount;
    uint32_t refused;

    if (!group || group->isDeleted)
        return DEVICE_REFUSED_NO_DEVICE;

    memberCount = coreGroupMembers(core, address);
    refusal = Device_GroupCommands(&core->devices, address, core->actGroupMembers, memberCount, commands, count,
                                  &refused);

    if (refusal != DEVICE_REFUSED_NONE)
        return refusal;

    group->action = *action;
    Group_ReadBack(&core->groups, address, transitionMs + CORE_GROUP_READ_BACK_DELAY_MS, core->clock.monotonicMs);
    return DEVICE_REFUSED_NONE;
}

static uint16_t coreMakeGroup(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    return ModelGroups_Make(&((Core *)context)->model.groups, name, type, className, uniqueId);
}

static int coreSetGroupText(void *context, uint16_t address, ModelGroupField field, DcStr text)
{
    return ModelGroups_SetText(&((Core *)context)->model.groups, address, field, text);
}

static int coreSetGroupHidden(void *context, uint16_t address, int isHidden)
{
    return ModelGroups_SetHidden(&((Core *)context)->model.groups, address, isHidden);
}

static int coreAddLight(void *context, uint16_t lightId, uint16_t address)
{
    return Group_AddLight(&((Core *)context)->groups, lightId, address);
}

static int coreRemoveLight(void *context, uint16_t lightId, uint16_t address)
{
    return Group_RemoveLight(&((Core *)context)->groups, lightId, address);
}

static DcStatus coreDeleteGroup(void *context, uint16_t address)
{
    return Group_Delete(&((Core *)context)->groups, address);
}

static uint8_t coreMakeScene(void *context, uint16_t address, uint8_t id, DcStr name)
{
    Core *core = (Core *)context;

    return Group_SceneMake(&core->groups, address, id, name, core->clock.monotonicMs);
}

static int coreStoreScene(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    Core *core = (Core *)context;

    return Group_SceneStore(&core->groups, address, id, hasTt, tt, core->clock.monotonicMs);
}

static int coreRecallScene(void *context, uint16_t address, uint8_t id)
{
    Core *core = (Core *)context;

    return Group_SceneRecall(&core->groups, address, id, core->clock.monotonicMs);
}

static int coreNameScene(void *context, uint16_t address, uint8_t id, DcStr name)
{
    return ModelScenes_SetName(&((Core *)context)->model.scenes, address, id, name);
}

static int coreDeleteScene(void *context, uint16_t address, uint8_t id)
{
    return Group_SceneDelete(&((Core *)context)->groups, address, id);
}

static uint32_t coreRequestItems(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                                 uint32_t count, DeviceRefusal *refusal)
{
    Core *core = (Core *)context;
    uint32_t refused;

    return Device_Change(&core->devices, ieee, resource, targets, count, core->clock.monotonicMs, refusal,
                          &refused);
}

static ModelItemResult coreSetItem(void *context, uint64_t ieee, uint32_t resource, const char *name,
                                   const ModelValue *value)
{
    return Device_SetItemNamed(&((Core *)context)->devices, ieee, resource, name, value);
}

static ModelItemResult coreSetVirtual(void *context, uint16_t id, const char *name, const ModelValue *value)
{
    Core *core = (Core *)context;
    DcAtom atom = 0;

    if (DcAtoms_Find(core->model.atoms, DcStr_Bounded(name, MODEL_ITEM_TEXT_MAX), &atom) != DC_OK)
        return MODEL_ITEM_REFUSED;

    return Model_SetVirtualItem(&core->model, id, atom, value);
}

static ModelItemResult coreNameVirtual(void *context, uint16_t id, DcStr name)
{
    if (!ModelVirtuals_SetName(&((Core *)context)->model.virtuals, id, name))
        return MODEL_ITEM_REFUSED;

    return MODEL_ITEM_CHANGED;
}

static uint16_t coreAddVirtual(void *context, DcStr type, DcStr uniqueId, DcStr name, DcStr modelId,
                               DcStr manufacturer, DcStr swVersion)
{
    Core *core = (Core *)context;
    DcAtom atom = 0;

    if (DcAtoms_Find(core->model.atoms, type, &atom) != DC_OK)
        return 0;

    return Model_AddVirtual(&core->model, atom, uniqueId, name, modelId, manufacturer, swVersion);
}

static DcStatus coreDeleteVirtual(void *context, uint16_t id)
{
    Core *core = (Core *)context;

    if (!ModelVirtuals_ById(&core->model.virtuals, id))
        return DC_ERR_NOT_FOUND;

    if (!CoreDbSync_CanDeleteSensor(&core->dbSync))
        return DC_ERR_NO_SPACE;

    Model_DeleteVirtual(&core->model, id);
    return CoreDbSync_DeleteSensor(&core->dbSync, id);
}

static DcStatus coreHideSensor(void *context, uint64_t ieee, uint32_t resource)
{
    Core *core = (Core *)context;
    ModelDevice *device = Model_ByIeee(&core->model, ieee);
    uint16_t id;

    if (!device)
        return DC_ERR_NOT_FOUND;

    if (!CoreDbSync_CanDeleteSensor(&core->dbSync))
        return DC_ERR_NO_SPACE;

    id = Model_HideSensor(&core->model, device, resource);

    if (id == 0)
        return DC_ERR_NOT_FOUND;

    return CoreDbSync_DeleteSensor(&core->dbSync, id);
}

static DcStatus coreDeleteModelDevice(Core *core, const ModelDevice *device)
{
    uint32_t index = Model_IndexOf(&core->model, device);
    uint64_t ieee = device->ieee;
    DcStatus status = CoreDbSync_DeleteDevice(&core->dbSync, device);

    if (status != DC_OK)
        return status;

    core->sink.deviceDeleting(core->sink.context, device);
    status = Device_Delete(&core->devices, ieee, core->clock.monotonicMs);
    ZclServer_Forget(&core->zclServer, index);
    core->sink.forgetLinkKey(core->sink.context, ieee);
    return status;
}

static DcStatus coreDeleteNode(Core *core, uint64_t ieee)
{
    if (!Device_IsLearned(&core->devices, ieee))
        return DC_ERR_NOT_FOUND;

    core->sink.nodeDeleting(core->sink.context, ieee);
    Device_Unlearn(&core->devices, ieee);
    core->sink.forgetLinkKey(core->sink.context, ieee);
    return DC_OK;
}

static DcStatus coreDeleteDevice(void *context, uint64_t ieee)
{
    Core *core = (Core *)context;
    const ModelDevice *device = Model_DeviceOf(&core->model, ieee);

    if (device)
        return coreDeleteModelDevice(core, device);

    return coreDeleteNode(core, ieee);
}

static DcStatus corePin(void *context, uint64_t ieee, int isPinned, int32_t x, int32_t y)
{
    Core *core = (Core *)context;
    Model *model = &core->model;
    ModelDevice *device = Model_ByIeee(model, ieee);

    if (isPinned && !Model_IsPinInRange(x, y))
        return DC_ERR_INVALID;

    if (device)
    {
        Model_PinDevice(device, isPinned, x, y);
        CoreDbSync_MarkDeviceRowDue(&core->dbSync, device);
        return DC_OK;
    }

    if (ieee == 0 || ieee != model->coordinator)
        return DC_ERR_NOT_FOUND;

    Model_PinCoordinator(model, ieee, isPinned, x, y);
    return DC_OK;
}

static DcStatus corePermitJoin(void *context, uint8_t seconds)
{
    Core *core = (Core *)context;

    if (!Device_IsNetworkUp(&core->devices))
        return DC_ERR_STATE;

    return core->sink.permitJoin(core->sink.context, seconds);
}

static void coreUnlock(void *context, uint32_t seconds)
{
    Core *core = (Core *)context;

    DcWindow_Open(&core->unlock, seconds, core->clock.monotonicMs);
}

static void coreSearchStarted(Core *core, int wasJoiningOpen)
{
    if (wasJoiningOpen && core->searchRound != 0)
        return;

    core->searchRound++;
    core->searchStartWallMs = core->clock.wallMs;
}

static DcStatus coreSearch(void *context, uint8_t seconds)
{
    Core *core = (Core *)context;
    int wasJoiningOpen = Core_JoiningSecondsLeft(core) > 0;
    DcStatus status = corePermitJoin(core, seconds);

    if (status == DC_OK)
        coreSearchStarted(core, wasJoiningOpen);

    return status;
}

static uint16_t coreMakeRule(void *context, const RuleInput *input, DcStr owner)
{
    Core *core = (Core *)context;

    return Rules_Make(&core->rules, input, owner, Core_WallS(core));
}

static int coreSetRule(void *context, uint16_t id, const RuleInput *input)
{
    Core *core = (Core *)context;

    return Rules_Set(&core->rules, id, input, Core_WallS(core));
}

static int coreDeleteRule(void *context, uint16_t id)
{
    return Rules_Delete(&((Core *)context)->rules, id);
}

static uint16_t coreMakeSchedule(void *context, DcStr body, ScheduleFault *fault)
{
    Core *core = (Core *)context;

    return Schedules_Make(&core->schedules, body, Core_WallS(core), fault);
}

static int coreSetSchedule(void *context, uint16_t id, DcStr body, ScheduleSetResult *out)
{
    Core *core = (Core *)context;

    return Schedules_Set(&core->schedules, id, body, Core_WallS(core), out);
}

static int coreDeleteSchedule(void *context, uint16_t id)
{
    return Schedules_Delete(&((Core *)context)->schedules, id);
}

static uint16_t coreMakeResourceLink(void *context, const ModelResourceLinkInput *input, DcStr owner,
                                     ModelResourceLinkRefusal *refusal)
{
    return ModelResourceLinks_Make(&((Core *)context)->model.resourceLinks, input, owner, refusal);
}

static ModelResourceLinkRefusal coreSetResourceLink(void *context, uint16_t id, const ModelResourceLinkInput *input)
{
    return ModelResourceLinks_Set(&((Core *)context)->model.resourceLinks, id, input);
}

static int coreDeleteResourceLink(void *context, uint16_t id)
{
    return ModelResourceLinks_Delete(&((Core *)context)->model.resourceLinks, id);
}

static int coreSetAlarmName(void *context, DcStr name)
{
    return Alarm_SetName(&((Core *)context)->alarm, name);
}

static void coreSetAlarmDelay(void *context, AlarmDelay delay, uint8_t seconds)
{
    Alarm_SetDelay(&((Core *)context)->alarm, delay, seconds);
}

static AlarmRefusal coreTellAlarmRefused(Core *core, AlarmRefusal refusal)
{
    if (refusal != ALARM_REFUSED_NONE)
        core->sink.alarmRefused(core->sink.context, refusal);

    return refusal;
}

static AlarmRefusal coreSetAlarmCode(void *context, DcStr code)
{
    Core *core = (Core *)context;

    return coreTellAlarmRefused(core, Alarm_SetCode(&core->alarm, code));
}

static AlarmRefusal coreArmAlarm(void *context, AlarmMode mode, DcStr code)
{
    Core *core = (Core *)context;

    return coreTellAlarmRefused(core, Alarm_Arm(&core->alarm, mode, code, core->clock.monotonicMs));
}

static AlarmRefusal corePutAlarmDevice(void *context, DcStr uniqueId, uint64_t ieee, uint32_t flags)
{
    Core *core = (Core *)context;

    return coreTellAlarmRefused(core, Alarm_PutDevice(&core->alarm, uniqueId, ieee, flags));
}

static int coreRemoveAlarmDevice(void *context, uint64_t ieee)
{
    return Alarm_RemoveDevice(&((Core *)context)->alarm, ieee);
}

void CoreWrite_Init(Core *core)
{
    static const ApiWriteSink sink = {
        .requestCommands = coreRequestCommands,
        .cancelRequest = coreCancelRequest,
        .actGroup = coreActGroup,
        .makeGroup = coreMakeGroup,
        .setGroupText = coreSetGroupText,
        .setGroupHidden = coreSetGroupHidden,
        .addLight = coreAddLight,
        .removeLight = coreRemoveLight,
        .deleteGroup = coreDeleteGroup,
        .makeScene = coreMakeScene,
        .storeScene = coreStoreScene,
        .recallScene = coreRecallScene,
        .nameScene = coreNameScene,
        .deleteScene = coreDeleteScene,
        .requestItems = coreRequestItems,
        .setItem = coreSetItem,
        .setVirtual = coreSetVirtual,
        .nameVirtual = coreNameVirtual,
        .addVirtual = coreAddVirtual,
        .deleteVirtual = coreDeleteVirtual,
        .hideSensor = coreHideSensor,
        .deleteDevice = coreDeleteDevice,
        .pin = corePin,
        .permitJoin = corePermitJoin,
        .unlock = coreUnlock,
        .search = coreSearch,
        .makeRule = coreMakeRule,
        .setRule = coreSetRule,
        .deleteRule = coreDeleteRule,
        .makeSchedule = coreMakeSchedule,
        .setSchedule = coreSetSchedule,
        .deleteSchedule = coreDeleteSchedule,
        .makeResourceLink = coreMakeResourceLink,
        .setResourceLink = coreSetResourceLink,
        .deleteResourceLink = coreDeleteResourceLink,
        .setAlarmName = coreSetAlarmName,
        .setAlarmDelay = coreSetAlarmDelay,
        .setAlarmCode = coreSetAlarmCode,
        .armAlarm = coreArmAlarm,
        .putAlarmDevice = corePutAlarmDevice,
        .removeAlarmDevice = coreRemoveAlarmDevice,
        .context = 0,
    };

    core->writeSink = sink;
    core->writeSink.context = core;
    core->apiWriteInputs.state.model = &core->model;
    core->apiWriteInputs.state.devices = &core->devices;
    core->apiWriteInputs.state.groups = &core->groups;
    core->apiWriteInputs.state.rules = &core->rules;
    core->apiWriteInputs.state.schedules = &core->schedules;
    core->apiWriteInputs.state.alarm = &core->alarm;
    core->apiWriteInputs.sink = &core->writeSink;
}
