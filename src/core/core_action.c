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
#include "pl.h"

static CoreActorRunner s_runner;
static void *s_runnerContext;
static uint8_t s_isUnlocked;            /* PUT /config's unlock: keys made from any host until */
static uint32_t s_unlockedUntilMs;
static uint32_t s_searchRound;          /* 0 before any search */
static uint64_t s_searchStartMs;

static uint32_t coreActionLight(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                                uint32_t count)
{
    DeviceRefusal refusal;
    uint32_t refused;

    (void)context;
    return CoreActor_RequestCommands(ieee, resource, commands, count, &refusal, &refused);
}

static DeviceRefusal coreActionGroup(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                                     uint32_t transitionMs, const ModelGroupAction *action)
{
    (void)context;
    return CoreActor_GroupAction(address, commands, count, transitionMs, action);
}

/* the core actor's calls of a group and its scenes */
static uint16_t coreActionMakeGroup(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    (void)context;
    return CoreActor_MakeGroup(name, type, className, uniqueId);
}

static int coreActionSetGroupText(void *context, uint16_t address, ModelGroupField field, DcStr text)
{
    (void)context;
    return CoreActor_SetGroupText(address, field, text);
}

static int coreActionSetGroupHidden(void *context, uint16_t address, int isHidden)
{
    (void)context;
    return CoreActor_SetGroupHidden(address, isHidden);
}

static int coreActionAddLight(void *context, uint16_t lightId, uint16_t address)
{
    (void)context;
    return CoreActor_GroupAddLight(lightId, address);
}

static int coreActionRemoveLight(void *context, uint16_t lightId, uint16_t address)
{
    (void)context;
    return CoreActor_GroupRemoveLight(lightId, address);
}

static DcStatus coreActionRemoveGroup(void *context, uint16_t address)
{
    (void)context;
    return CoreActor_DeleteGroup(address);
}

static uint8_t coreActionSceneMake(void *context, uint16_t address, uint8_t id, DcStr name)
{
    (void)context;
    return CoreActor_SceneMake(address, id, name);
}

static int coreActionSceneStore(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    (void)context;
    return CoreActor_SceneStore(address, id, hasTt, tt);
}

static int coreActionSceneRecall(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    return CoreActor_SceneRecall(address, id);
}

static int coreActionSceneName(void *context, uint16_t address, uint8_t id, DcStr name)
{
    (void)context;
    return CoreActor_SceneName(address, id, name);
}

static int coreActionSceneDelete(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    return CoreActor_SceneDelete(address, id);
}

/* the core actor's rules and schedules */
static const Rules *coreActionRules(void *context)
{
    (void)context;
    return CoreActor_Rules();
}

static uint16_t coreActionMakeRule(void *context, const RuleInput *input, DcStr owner)
{
    (void)context;
    return CoreActor_RuleMake(input, owner);
}

static int coreActionSetRule(void *context, uint16_t id, const RuleInput *input)
{
    (void)context;
    return CoreActor_RuleSet(id, input);
}

static int coreActionDeleteRule(void *context, uint16_t id)
{
    (void)context;
    return CoreActor_RuleDelete(id);
}

static uint16_t coreActionMakeSchedule(void *context, const char *body, uint32_t length, ScheduleFault *fault)
{
    (void)context;
    return CoreActor_ScheduleMake(body, length, fault);
}

static int coreActionSetSchedule(void *context, uint16_t id, const char *body, uint32_t length,
                                 ScheduleSetResult *out)
{
    (void)context;
    return CoreActor_ScheduleSet(id, body, length, out);
}

static int coreActionDeleteSchedule(void *context, uint16_t id)
{
    (void)context;
    return CoreActor_ScheduleDelete(id);
}

/* the core actor's request of a sensor's items, its set of one by the client */
static uint32_t coreActionItems(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                                uint32_t count, DeviceRefusal *refusal)
{
    uint32_t refused;

    (void)context;
    return CoreActor_Request(ieee, resource, targets, count, refusal, &refused);
}

static ModelItemResult coreActionSetItem(void *context, uint64_t ieee, uint32_t resource, const char *name,
                                         const ModelValue *value)
{
    (void)context;
    return CoreActor_SetItem(ieee, resource, name, value);
}

/* the device layer's word on a sensor's item */
static int coreActionIsWritten(void *context, const ModelItem *item)
{
    (void)context;
    return Device_IsItemWritten(CoreActor_Devices(), item);
}

static int coreActionIsFromDevice(void *context, const ModelItem *item)
{
    (void)context;
    return Device_IsItemFromDevice(CoreActor_Devices(), item);
}

/* the core actor's calls of a virtual sensor */
static ModelItemResult coreActionSetVirtual(void *context, uint16_t id, const char *name, const ModelValue *value)
{
    (void)context;
    return CoreActor_SetVirtualItem(id, name, value);
}

static ModelItemResult coreActionNameVirtual(void *context, uint16_t id, DcStr name)
{
    (void)context;
    return CoreActor_SetVirtualName(id, name);
}

static uint16_t coreActionAddVirtual(void *context, DcStr type, DcStr uniqueId, DcStr name, DcStr modelId,
                                     DcStr manufacturer, DcStr swVersion)
{
    (void)context;
    return CoreActor_AddVirtual(type, uniqueId, name, modelId, manufacturer, swVersion);
}

static DcStatus coreActionDeleteVirtual(void *context, uint16_t id)
{
    (void)context;
    return CoreActor_DeleteVirtual(id);
}

static DcStatus coreActionHideSensor(void *context, uint64_t ieee, uint32_t resource)
{
    (void)context;
    return CoreActor_HideSensor(ieee, resource);
}

static DcStatus coreActionDeleteDevice(void *context, uint64_t ieee)
{
    (void)context;
    return CoreActor_Delete(ieee);
}

static DcStatus coreActionPermitJoin(void *context, uint32_t seconds)
{
    (void)context;
    return CoreActor_PermitJoin((uint8_t)seconds);
}

static void coreActionUnlock(void *context, uint32_t seconds)
{
    (void)context;
    s_isUnlocked = seconds > 0;
    s_unlockedUntilMs = (uint32_t)Pl_MonotonicMs() + seconds * 1000u;
}

int CoreActor_IsUnlocked(uint32_t nowMs)
{
    return s_isUnlocked && (int32_t)(s_unlockedUntilMs - nowMs) > 0;
}

/* joining opened for a search, as legacy's searchNewSensors: a new one begun, its time kept,
   unless one is still open */
static DcStatus coreActionSearch(void *context, uint32_t seconds)
{
    int isOpen = CoreActor_PermitLeft() > 0;
    DcStatus status = CoreActor_PermitJoin(seconds);

    (void)context;

    if (status != DC_OK)
        return status;

    if (!isOpen || s_searchRound == 0)
    {
        s_searchRound++;
        s_searchStartMs = Pl_WallClockMs();
    }

    return DC_OK;
}

uint32_t CoreActor_SearchRound(uint64_t *startMs)
{
    if (startMs)
        *startMs = s_searchStartMs;

    return s_searchRound;
}

/* a write rule_action has not mapped, through the REST actor's routes */
static int coreActionRun(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    return s_runner && s_runner(s_runnerContext, address, method, body);
}

static const RuleActionSink s_sink = {
    .requestLight = coreActionLight,
    .actGroup = coreActionGroup,
    .makeGroup = coreActionMakeGroup,
    .setGroupText = coreActionSetGroupText,
    .setGroupHidden = coreActionSetGroupHidden,
    .addLight = coreActionAddLight,
    .removeLight = coreActionRemoveLight,
    .removeGroup = coreActionRemoveGroup,
    .sceneMake = coreActionSceneMake,
    .sceneStore = coreActionSceneStore,
    .sceneRecall = coreActionSceneRecall,
    .sceneName = coreActionSceneName,
    .sceneDelete = coreActionSceneDelete,
    .isWritten = coreActionIsWritten,
    .isFromDevice = coreActionIsFromDevice,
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
    .rules = coreActionRules,
    .makeRule = coreActionMakeRule,
    .setRule = coreActionSetRule,
    .deleteRule = coreActionDeleteRule,
    .makeSchedule = coreActionMakeSchedule,
    .setSchedule = coreActionSetSchedule,
    .deleteSchedule = coreActionDeleteSchedule,
    .run = coreActionRun,
};

const RuleActionSink *CoreActor_ActionSink(void)
{
    return &s_sink;
}

void CoreActor_SetRunner(CoreActorRunner runner, void *context)
{
    s_runner = runner;
    s_runnerContext = context;
}
