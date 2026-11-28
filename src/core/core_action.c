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

static uint32_t coreActionItems(uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                                uint32_t count, DeviceRefusal *refusal)
{
    uint32_t refused;

    return CoreActor_Request(ieee, resource, targets, count, refusal, &refused);
}

static DcStatus coreActionPermitJoin(uint32_t seconds)
{
    return CoreActor_PermitJoin((uint8_t)seconds);
}

static const RuleActionSink s_sink = {
    .requestLight = coreActionLight,
    .actGroup = CoreActor_GroupAction,
    .makeGroup = CoreActor_MakeGroup,
    .setGroupText = CoreActor_SetGroupText,
    .setGroupHidden = CoreActor_SetGroupHidden,
    .addLight = CoreActor_GroupAddLight,
    .removeLight = CoreActor_GroupRemoveLight,
    .deleteGroup = CoreActor_DeleteGroup,
    .makeScene = CoreActor_SceneMake,
    .storeScene = CoreActor_SceneStore,
    .recallScene = CoreActor_SceneRecall,
    .nameScene = CoreActor_SceneName,
    .deleteScene = CoreActor_SceneDelete,
    .requestItems = coreActionItems,
    .setItem = CoreActor_SetItem,
    .setVirtual = CoreActor_SetVirtualItem,
    .nameVirtual = CoreActor_SetVirtualName,
    .addVirtual = CoreActor_AddVirtual,
    .deleteVirtual = CoreActor_DeleteVirtual,
    .hideSensor = CoreActor_HideSensor,
    .deleteDevice = CoreActor_Delete,
    .permitJoin = coreActionPermitJoin,
    .unlock = CoreActor_Unlock,
    .search = CoreActor_Search,
    .makeRule = CoreActor_RuleMake,
    .setRule = CoreActor_RuleSet,
    .deleteRule = CoreActor_RuleDelete,
    .makeSchedule = CoreActor_ScheduleMake,
    .setSchedule = CoreActor_ScheduleSet,
    .deleteSchedule = CoreActor_ScheduleDelete,
};

const RuleActionSink *CoreActor_ActionSink(void)
{
    return &s_sink;
}
