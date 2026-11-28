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

static uint32_t coreActionLight(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                                uint32_t count)
{
    DeviceRefusal refusal;
    uint32_t refused;

    return CoreActor_RequestCommands(ieee, resource, commands, count, &refusal, &refused);
}

static DeviceRefusal coreActionGroup(uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                                     uint32_t transitionMs, const ModelGroupAction *action)
{
    return CoreActor_GroupAction(address, commands, count, transitionMs, action);
}

/* the core actor's calls of a group and its scenes */
static uint16_t coreActionMakeGroup(DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    return CoreActor_MakeGroup(name, type, className, uniqueId);
}

static int coreActionSetGroupText(uint16_t address, ModelGroupField field, DcStr text)
{
    return CoreActor_SetGroupText(address, field, text);
}

static int coreActionSetGroupHidden(uint16_t address, int isHidden)
{
    return CoreActor_SetGroupHidden(address, isHidden);
}

static int coreActionAddLight(uint16_t lightId, uint16_t address)
{
    return CoreActor_GroupAddLight(lightId, address);
}

static int coreActionRemoveLight(uint16_t lightId, uint16_t address)
{
    return CoreActor_GroupRemoveLight(lightId, address);
}

static DcStatus coreActionDeleteGroup(uint16_t address)
{
    return CoreActor_DeleteGroup(address);
}

static uint8_t coreActionMakeScene(uint16_t address, uint8_t id, DcStr name)
{
    return CoreActor_SceneMake(address, id, name);
}

static int coreActionStoreScene(uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    return CoreActor_SceneStore(address, id, hasTt, tt);
}

static int coreActionRecallScene(uint16_t address, uint8_t id)
{
    return CoreActor_SceneRecall(address, id);
}

static int coreActionNameScene(uint16_t address, uint8_t id, DcStr name)
{
    return CoreActor_SceneName(address, id, name);
}

static int coreActionDeleteScene(uint16_t address, uint8_t id)
{
    return CoreActor_SceneDelete(address, id);
}

static uint16_t coreActionMakeRule(const RuleInput *input, DcStr owner)
{
    return CoreActor_RuleMake(input, owner);
}

static int coreActionSetRule(uint16_t id, const RuleInput *input)
{
    return CoreActor_RuleSet(id, input);
}

static int coreActionDeleteRule(uint16_t id)
{
    return CoreActor_RuleDelete(id);
}

static uint16_t coreActionMakeSchedule(const char *body, uint32_t length, ScheduleFault *fault)
{
    return CoreActor_ScheduleMake(body, length, fault);
}

static int coreActionSetSchedule(uint16_t id, const char *body, uint32_t length,
                                 ScheduleSetResult *out)
{
    return CoreActor_ScheduleSet(id, body, length, out);
}

static int coreActionDeleteSchedule(uint16_t id)
{
    return CoreActor_ScheduleDelete(id);
}

/* the core actor's request of a sensor's items, its set of one by the client */
static uint32_t coreActionItems(uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                                uint32_t count, DeviceRefusal *refusal)
{
    uint32_t refused;

    return CoreActor_Request(ieee, resource, targets, count, refusal, &refused);
}

static ModelItemResult coreActionSetItem(uint64_t ieee, uint32_t resource, const char *name,
                                         const ModelValue *value)
{
    return CoreActor_SetItem(ieee, resource, name, value);
}

/* the core actor's calls of a virtual sensor */
static ModelItemResult coreActionSetVirtual(uint16_t id, const char *name, const ModelValue *value)
{
    return CoreActor_SetVirtualItem(id, name, value);
}

static ModelItemResult coreActionNameVirtual(uint16_t id, DcStr name)
{
    return CoreActor_SetVirtualName(id, name);
}

static uint16_t coreActionAddVirtual(DcStr type, DcStr uniqueId, DcStr name, DcStr modelId,
                                     DcStr manufacturer, DcStr swVersion)
{
    return CoreActor_AddVirtual(type, uniqueId, name, modelId, manufacturer, swVersion);
}

static DcStatus coreActionDeleteVirtual(uint16_t id)
{
    return CoreActor_DeleteVirtual(id);
}

static DcStatus coreActionHideSensor(uint64_t ieee, uint32_t resource)
{
    return CoreActor_HideSensor(ieee, resource);
}

static DcStatus coreActionDeleteDevice(uint64_t ieee)
{
    return CoreActor_Delete(ieee);
}

static DcStatus coreActionPermitJoin(uint32_t seconds)
{
    return CoreActor_PermitJoin((uint8_t)seconds);
}

static void coreActionUnlock(uint32_t seconds)
{
    CoreActor_Unlock(seconds);
}

static DcStatus coreActionSearch(uint32_t seconds)
{
    return CoreActor_Search(seconds);
}

static const RuleActionSink s_sink = {
    .requestLight = coreActionLight,
    .actGroup = coreActionGroup,
    .makeGroup = coreActionMakeGroup,
    .setGroupText = coreActionSetGroupText,
    .setGroupHidden = coreActionSetGroupHidden,
    .addLight = coreActionAddLight,
    .removeLight = coreActionRemoveLight,
    .deleteGroup = coreActionDeleteGroup,
    .makeScene = coreActionMakeScene,
    .storeScene = coreActionStoreScene,
    .recallScene = coreActionRecallScene,
    .nameScene = coreActionNameScene,
    .deleteScene = coreActionDeleteScene,
    .requestItems = coreActionItems,
    .setItem = coreActionSetItem,
    .setVirtual = coreActionSetVirtual,
    .nameVirtual = coreActionNameVirtual,
    .addVirtual = coreActionAddVirtual,
    .deleteVirtual = coreActionDeleteVirtual,
    .hideSensor = coreActionHideSensor,
    .deleteDevice = coreActionDeleteDevice,
    .permitJoin = coreActionPermitJoin,
    .unlock = coreActionUnlock,
    .search = coreActionSearch,
    .makeRule = coreActionMakeRule,
    .setRule = coreActionSetRule,
    .deleteRule = coreActionDeleteRule,
    .makeSchedule = coreActionMakeSchedule,
    .setSchedule = coreActionSetSchedule,
    .deleteSchedule = coreActionDeleteSchedule,
};

const RuleActionInputs *CoreActor_ActionInputs(void)
{
    static RuleActionInputs inputs;

    inputs.model = CoreActor_Model();
    inputs.devices = CoreActor_Devices();
    inputs.rules = CoreActor_Rules();
    inputs.schedules = CoreActor_Schedules();
    inputs.sink = &s_sink;
    return &inputs;
}
