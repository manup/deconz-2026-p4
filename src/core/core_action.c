/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_action.h"
#include "core_actor.h"

static uint32_t coreActionCommands(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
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

static const ApiWriteSink s_sink = {
    .requestCommands = coreActionCommands,
    .actGroup = CoreActor_ActGroup,
    .makeGroup = CoreActor_MakeGroup,
    .setGroupText = CoreActor_SetGroupText,
    .setGroupHidden = CoreActor_SetGroupHidden,
    .addLight = CoreActor_AddGroupLight,
    .removeLight = CoreActor_RemoveGroupLight,
    .deleteGroup = CoreActor_DeleteGroup,
    .makeScene = CoreActor_MakeScene,
    .storeScene = CoreActor_StoreScene,
    .recallScene = CoreActor_RecallScene,
    .nameScene = CoreActor_NameScene,
    .deleteScene = CoreActor_DeleteScene,
    .requestItems = coreActionItems,
    .setItem = CoreActor_SetItem,
    .setVirtual = CoreActor_SetVirtualItem,
    .nameVirtual = CoreActor_SetVirtualName,
    .addVirtual = CoreActor_AddVirtual,
    .deleteVirtual = CoreActor_DeleteVirtual,
    .hideSensor = CoreActor_HideSensor,
    .deleteDevice = CoreActor_Delete,
    .permitJoin = CoreActor_PermitJoin,
    .unlock = CoreActor_Unlock,
    .search = CoreActor_Search,
    .makeRule = CoreActor_MakeRule,
    .setRule = CoreActor_SetRule,
    .deleteRule = CoreActor_DeleteRule,
    .makeSchedule = CoreActor_MakeSchedule,
    .setSchedule = CoreActor_SetSchedule,
    .deleteSchedule = CoreActor_DeleteSchedule,
    .makeResourceLink = CoreActor_MakeResourceLink,
    .setResourceLink = CoreActor_SetResourceLink,
    .deleteResourceLink = CoreActor_DeleteResourceLink,
    .setAlarmName = CoreActor_SetAlarmName,
    .setAlarmDelay = CoreActor_SetAlarmDelay,
    .setAlarmCode = CoreActor_SetAlarmCode,
    .armAlarm = CoreActor_ArmAlarm,
    .putAlarmDevice = CoreActor_PutAlarmDevice,
    .removeAlarmDevice = CoreActor_RemoveAlarmDevice,
};

const ApiWriteSink *CoreAction_Sink(void)
{
    return &s_sink;
}
