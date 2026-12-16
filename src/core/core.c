/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core.h"
#include "api_state.h"
#include "core_daylight.h"
#include "dc_deadline.h"
#include "core_keypad.h"
#include "dc_mem.h"

#define CORE_READ_BACK_MS 1000u             /* a group's lights read back this long after its transition */

static int64_t coreWallS(const Core *core)
{
    return (int64_t)(core->clock.wallMs / 1000u);
}

/* --- the behaviours' sinks: context is the Core --- */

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

static uint32_t coreHash(void *context, DcStr code, char *out, uint32_t cap)
{
    Core *core = (Core *)context;

    return core->sink.hash(core->sink.context, code, out, cap);
}

static int coreVerify(void *context, DcStr hash, DcStr code)
{
    Core *core = (Core *)context;

    return core->sink.verify(core->sink.context, hash, code);
}

static uint8_t coreNextSequence(void *context)
{
    return Device_NextSequence(&((Core *)context)->devices);
}

/* zcl_server's and group's answers to a device, within the device layer's budget */
static DcStatus coreSendAnswer(void *context, const ModelDevice *device, NetDataRequest *request)
{
    return Device_SendAnswer(&((Core *)context)->devices, device, request);
}

static DcStatus coreSubmit(void *context, uint16_t tag, StoreJob *job)
{
    Core *core = (Core *)context;

    return core->sink.submit(core->sink.context, tag, job);
}

static DcStatus coreRequest(void *context, const NetDataRequest *request)
{
    Core *core = (Core *)context;

    return core->sink.send(core->sink.context, request);
}

static void coreOnZclServerEvent(void *context, const ZclServerEvent *event)
{
    Core *core = (Core *)context;

    core->sink.zclServerEvent(core->sink.context, event);
}

/* group's: a light's groups changed, its device's row (its nodes row) to write */
static void coreLightGroupsChanged(void *context, uint16_t lightId)
{
    Core *core = (Core *)context;
    const ModelRestId *light = ModelRestIds_ById(&core->model.lights, lightId);
    const ModelDevice *device = 0;

    if (light)
        device = Model_DeviceOf(&core->model, light->ieee);

    if (device)
        CoreDbSync_DeviceChanged(&core->dbSync, device);
}

/* group's: a group's row to write: one a light had and no row held, or one a client made or changed */
static void coreGroupChanged(void *context, uint16_t address)
{
    CoreDbSync_GroupChanged(&((Core *)context)->dbSync, address);
}

/* group's: a light read back after its group's action, its state items each read at its next visit */
static void coreReadBack(void *context, uint16_t lightId)
{
    static const char *const names[] = { "state/on", "state/bri", "state/ct", "state/x", "state/y", "state/hue",
                                         "state/sat" };
    Core *core = (Core *)context;
    uint32_t resource = 0;
    const ModelDevice *device = Model_ByRestId(&core->model, MODEL_REST_KIND_LIGHTS, lightId, &resource);
    uint32_t i;

    for (i = 0; device && i < sizeof(names) / sizeof(names[0]); i++)
        (void)Device_ReadNow(&core->devices, device->ieee, resource, names[i]);
}

/* group's: a group's state/any_on or state/all_on changed, handed to Rules_OnItem; the All group
   as group id 0, as deCONZ v2's rules name it */
static void coreGroupStateChanged(void *context, uint16_t address, GroupStateItem item, int value, int previous)
{
    Core *core = (Core *)context;
    RuleItemRef ref;

    Dc_memset(&ref, 0, sizeof(ref));
    ref.resource = RULE_RESOURCE_GROUP;
    ref.id = address;

    if (address == core->model.groups.allAddress)
        ref.id = 0;

    if (item == GROUP_STATE_ALL_ON)
        Dc_memcpy(ref.name, "state/all_on", sizeof("state/all_on"));
    else
        Dc_memcpy(ref.name, "state/any_on", sizeof("state/any_on"));

    Rules_OnItem(&core->rules, &ref, value, previous, coreWallS(core));
}

/* a rule's or a schedule's action, as api_write makes it and gives it to its behaviour */
static int coreRunAction(void *context, DcStr address, DcStr method, DcStr body)
{
    Core *core = (Core *)context;

    return ApiWrite_Action(&core->actionWrite, &core->inputs, address, method, body);
}

static int coreRuleItem(void *context, const RuleItemRef *ref, RuleItem *out)
{
    return ApiState_RuleItem(&((const Core *)context)->inputs.state, ref, out);
}

static uint16_t coreRuleIdOf(void *context, uint8_t resource, const char *uniqueId)
{
    return ApiState_RuleIdOf(&((const Core *)context)->inputs.state, resource, uniqueId);
}

/* zcl_server's: a keypad's Arm, by the alarm system */
static uint8_t coreAceArm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t mode, DcStr code,
                          int isWhole)
{
    Core *core = (Core *)context;
    uint8_t answer = CoreKeypad_Arm(&core->devices, &core->alarm, device, endpoint, mode, code, isWhole,
                                    core->clock.monotonicMs);

    if (answer == ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE)
        core->sink.refused(core->sink.context, CORE_REFUSED_KEYPAD_ARM_CODE);
    else if (answer == ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM)
        core->sink.refused(core->sink.context, CORE_REFUSED_KEYPAD_NOT_READY);

    return answer;
}

/* zcl_server's: a keypad's Get Panel Status, by the alarm system */
static int coreAcePanel(void *context, const ModelDevice *device, uint8_t *status, uint8_t *seconds)
{
    return Alarm_KeypadPanel(&((Core *)context)->alarm, device->ieee, status, seconds);
}

/* zcl_server's: a keypad's Emergency, Fire or Panic */
static void coreAceAlarm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t command)
{
    Core *core = (Core *)context;

    CoreKeypad_Alarm(&core->devices, &core->alarm, device, endpoint, command, core->clock.monotonicMs);
}

/* alarm's: its parts changed (ALARM_PART_*): CoreKeypad_ShowPanel on a state change, then the sink */
static void coreAlarmChanged(void *context, uint8_t parts)
{
    Core *core = (Core *)context;

    if ((parts & ALARM_PART_STATE) != 0)
        CoreKeypad_ShowPanel(&core->devices, &core->alarm);

    core->sink.alarmChanged(core->sink.context, parts);
}

/* An item set handed to the rules it triggers: a sensor's state/ item also as its
   state/lastupdated, which no event of its own tells (Phoscon's switch rules name it with dx); a
   light's state/on or state/reachable also to its groups (Group_OnLightState). */
static void coreRuleEvent(Core *core, const ModelEvent *event)
{
    RuleItemRef ref;
    DcStr name = DcAtoms_Text(core->model.atoms, event->item->def->name);
    int64_t wallS = coreWallS(core);

    if (name.length >= sizeof(ref.name))
        return;

    Dc_memset(&ref, 0, sizeof(ref));
    Dc_memcpy(ref.name, name.text, name.length);
    ref.resource = RULE_RESOURCE_SENSOR;
    ref.id = event->virtualId;

    if (event->resource)
    {
        ref.id = event->resource->restId;

        if (event->resource->isLight)
            ref.resource = RULE_RESOURCE_LIGHT;
    }

    if (ref.id == 0)
        return;

    Rules_OnItem(&core->rules, &ref, event->item->number, event->previous, wallS);

    if (ref.resource == RULE_RESOURCE_SENSOR && DcStr_StartsWith(name, DC_STR("state/")) &&
        !DcStr_EqualText(name, "state/lastupdated"))
    {
        Dc_memset(ref.name, 0, sizeof(ref.name));
        Dc_memcpy(ref.name, "state/lastupdated", sizeof("state/lastupdated"));
        Rules_OnItem(&core->rules, &ref, (int64_t)core->clock.wallMs, 0, wallS);
        Dc_memset(ref.name, 0, sizeof(ref.name));
        Dc_memcpy(ref.name, name.text, name.length);
    }

    if (ref.resource == RULE_RESOURCE_LIGHT &&
        (Dc_streq(ref.name, "state/on") || Dc_streq(ref.name, "state/reachable")))
        Group_OnLightState(&core->groups, ref.id);
}

static void coreOnModelEvent(void *context, const ModelEvent *event)
{
    Core *core = (Core *)context;
    int isItem = event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED;

    core->sink.modelEvent(core->sink.context, event);

    if (isItem && core->isRestored)
        coreRuleEvent(core, event);

    /* a device's item set: an alarm trigger when it is of one added to the system (Alarm_OnItem) */
    if (isItem && core->alarm.isStarted && event->device && event->resource)
        Alarm_OnItem(&core->alarm, event->device->ieee, event->resource->isLight,
                     DcAtoms_Text(core->model.atoms, event->item->def->name), event->item->number,
                     event->type == MODEL_EVENT_ITEM_CHANGED, core->clock.monotonicMs);

    CoreDbSync_OnModelEvent(&core->dbSync, event);
}

static void coreOnDeviceEvent(void *context, const DeviceEvent *event)
{
    Core *core = (Core *)context;

    CoreDbSync_OnDeviceEvent(&core->dbSync, event);

    /* a sensor a client deleted alone comes back with a new id as its device announces again */
    if (event->device && event->type == DEVICE_EVENT_ANNOUNCED &&
        Model_UnhideSensors(&core->model, Model_ByIeee(&core->model, event->device->ieee)) > 0)
        CoreDbSync_DeviceChanged(&core->dbSync, event->device);

    if (event->device && (event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_BINDINGS_CHECKED))
        ZclServer_Enroll(&core->zclServer, event->device, core->clock.monotonicMs);

    core->sink.deviceEvent(core->sink.context, event);
}

/* --- api_write's sink: context is the Core --- */

static uint32_t coreRequestCommands(void *context, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                                    uint32_t count, DeviceRefusal *refusal)
{
    uint32_t refused;

    return Core_RequestCommands((Core *)context, ieee, resource, commands, count, refusal, &refused);
}

static DeviceRefusal coreActGroup(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                                  uint32_t transitionMs, const ModelGroupAction *action)
{
    Core *core = (Core *)context;
    ModelGroup *group = ModelGroups_ByAddress(&core->model.groups, address);
    const ModelDevice *device;
    DeviceRefusal refusal;
    uint32_t memberCount = 0;
    uint32_t resource = 0;
    uint32_t refused;
    uint32_t at = 0;

    if (!group || group->isDeleted)
        return DEVICE_REFUSED_NO_DEVICE;

    device = Group_NextLight(&core->model, address, &at, &resource);

    while (device)
    {
        core->groupMembers[memberCount].ieee = device->ieee;
        core->groupMembers[memberCount].resource = resource;
        memberCount++;
        device = Group_NextLight(&core->model, address, &at, &resource);
    }

    refusal = Device_RequestGroup(&core->devices, address, core->groupMembers, memberCount, commands, count,
                                  &refused);

    if (refusal == DEVICE_REFUSED_NONE)
    {
        group->action = *action;
        Group_ReadBack(&core->groups, address, transitionMs + CORE_READ_BACK_MS, core->clock.monotonicMs);
    }

    return refusal;
}

static uint16_t coreMakeGroup(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    Core *core = (Core *)context;
    uint16_t address = ModelGroups_FreeAddress(&core->model.groups);
    ModelGroup group;

    if (address == 0)
        return 0;

    Dc_memset(&group, 0, sizeof(group));
    group.address = address;

    if (DC_TEXT_SET(group.name, name) != DC_OK)
        return 0;

    (void)DC_TEXT_SET(group.type, type);
    (void)DC_TEXT_SET(group.className, className);
    (void)DC_TEXT_SET(group.uniqueId, uniqueId);

    if (!ModelGroups_Add(&core->model.groups, &group))
        return 0;

    CoreDbSync_GroupChanged(&core->dbSync, address);
    return address;
}

static int coreSetGroupText(void *context, uint16_t address, ModelGroupField field, DcStr text)
{
    Core *core = (Core *)context;

    if (!ModelGroups_SetText(&core->model.groups, address, field, text))
        return 0;

    CoreDbSync_GroupChanged(&core->dbSync, address);
    return 1;
}

static int coreSetGroupHidden(void *context, uint16_t address, int isHidden)
{
    Core *core = (Core *)context;
    ModelGroup *group = ModelGroups_ByAddress(&core->model.groups, address);

    if (!group)
        return 0;

    group->isHidden = (uint8_t)(isHidden != 0);
    CoreDbSync_GroupChanged(&core->dbSync, address);
    return 1;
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
    Core *core = (Core *)context;
    ModelGroup *group = ModelGroups_ByAddress(&core->model.groups, address);

    if (!group || group->isDeleted)
        return DC_ERR_NOT_FOUND;

    Group_RemoveGroup(&core->groups, address);
    group->isDeleted = 1;
    CoreDbSync_GroupChanged(&core->dbSync, address);
    return DC_OK;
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
    ModelScene *scene = ModelScenes_Find(&((Core *)context)->model.scenes, address, id);

    if (!scene || scene->isDeleted || DC_TEXT_SET(scene->name, name) != DC_OK)
        return 0;

    scene->isSaveDue = 1;
    return 1;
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

    return Device_Request(&core->devices, ieee, resource, targets, count, core->clock.monotonicMs, refusal,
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
    ModelVirtual *virtual = ModelVirtuals_ById(&((Core *)context)->model.virtuals, id);

    if (!virtual || name.length == 0 || DC_TEXT_SET(virtual->name, name) != DC_OK)
        return MODEL_ITEM_REFUSED;

    virtual->isSaveDue = 1;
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

static DcStatus coreDeleteDevice(void *context, uint64_t ieee)
{
    return Core_Delete((Core *)context, ieee);
}

static DcStatus corePermitJoin(void *context, uint8_t seconds)
{
    Core *core = (Core *)context;

    if (core->devices.network.state != NET_STATE_UP)
        return DC_ERR_STATE;

    return core->sink.permitJoin(core->sink.context, seconds);
}

static void coreUnlock(void *context, uint32_t seconds)
{
    Core *core = (Core *)context;

    CoreGateway_Unlock(&core->gateway, seconds, core->clock.monotonicMs);
}

static DcStatus coreSearch(void *context, uint8_t seconds)
{
    Core *core = (Core *)context;
    int wasOpen = CoreGateway_PermitLeft(&core->gateway, core->clock.monotonicMs) > 0;
    DcStatus status = corePermitJoin(core, seconds);

    if (status == DC_OK)
        CoreGateway_Searched(&core->gateway, wasOpen, core->clock.wallMs);

    return status;
}

static uint16_t coreMakeRule(void *context, const RuleInput *input, DcStr owner)
{
    Core *core = (Core *)context;

    return Rules_Make(&core->rules, input, owner, coreWallS(core));
}

static int coreSetRule(void *context, uint16_t id, const RuleInput *input)
{
    Core *core = (Core *)context;

    return Rules_Set(&core->rules, id, input, coreWallS(core));
}

static int coreDeleteRule(void *context, uint16_t id)
{
    return Rules_Delete(&((Core *)context)->rules, id);
}

static uint16_t coreMakeSchedule(void *context, DcStr body, ScheduleFault *fault)
{
    Core *core = (Core *)context;

    return Schedules_Make(&core->schedules, body, coreWallS(core), fault);
}

static int coreSetSchedule(void *context, uint16_t id, DcStr body, ScheduleSetResult *out)
{
    Core *core = (Core *)context;

    return Schedules_Set(&core->schedules, id, body, coreWallS(core), out);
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

static AlarmRefusal coreSetAlarmCode(void *context, DcStr code)
{
    Core *core = (Core *)context;
    AlarmRefusal refusal = Alarm_SetCode(&core->alarm, code);

    if (refusal != ALARM_REFUSED_NONE)
        core->sink.refused(core->sink.context, CORE_REFUSED_ALARM_CODE_NOT_HASHED);

    return refusal;
}

static AlarmRefusal coreArmAlarm(void *context, AlarmMode mode, DcStr code)
{
    Core *core = (Core *)context;
    AlarmRefusal refusal = Alarm_Arm(&core->alarm, mode, code, core->clock.monotonicMs);

    if (refusal != ALARM_REFUSED_NONE)
        core->sink.refused(core->sink.context, CORE_REFUSED_ALARM_ARM_CODE);

    return refusal;
}

static AlarmRefusal corePutAlarmDevice(void *context, DcStr uniqueId, uint64_t ieee, uint32_t flags)
{
    Core *core = (Core *)context;
    AlarmRefusal refusal = Alarm_PutDevice(&core->alarm, uniqueId, ieee, flags);

    if (refusal == ALARM_REFUSED_FULL)
        core->sink.refused(core->sink.context, CORE_REFUSED_ALARM_DEVICES_FULL);
    else if (refusal == ALARM_REFUSED_TOO_LONG)
        core->sink.refused(core->sink.context, CORE_REFUSED_ALARM_UNIQUEID_LONG);

    return refusal;
}

static int coreRemoveAlarmDevice(void *context, uint64_t ieee)
{
    return Alarm_RemoveDevice(&((Core *)context)->alarm, ieee);
}

static const ApiWriteSink s_coreWriteSink = {
    .requestCommands = coreRequestCommands,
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

/* --- the core's own calls --- */

void Core_Init(Core *core, const CoreSink *sink, DdfLoad *load, uint32_t ddfStatusMask, const DdfGeneric *generic,
               DcAtoms *atoms)
{
    ModelSink modelSink;
    DeviceSink deviceSink;
    ZclServerSink serverSink;
    GroupSink groupSink;
    ScheduleSink scheduleSink;
    RuleSink ruleSink;
    AlarmSink alarmSink;
    CoreDbSyncCalls dbCalls;
    CoreDbSources dbSources;

    Dc_memset(core, 0, sizeof(*core));
    core->sink = *sink;
    modelSink.event = coreOnModelEvent;
    modelSink.context = core;
    Model_Init(&core->model, &modelSink, atoms);
    deviceSink.request = coreRequest;
    deviceSink.event = coreOnDeviceEvent;
    deviceSink.context = core;
    Device_Init(&core->devices, &core->model, &deviceSink);
    serverSink.send = coreSendAnswer;
    serverSink.event = coreOnZclServerEvent;
    serverSink.nextSequence = coreNextSequence;
    serverSink.wallMs = coreWallMs;
    serverSink.utcOffset = coreUtcOffset;
    serverSink.aceArm = coreAceArm;
    serverSink.acePanel = coreAcePanel;
    serverSink.aceAlarm = coreAceAlarm;
    serverSink.context = core;
    ZclServer_Init(&core->zclServer, &core->model, &serverSink);
    groupSink.send = coreSendAnswer;
    groupSink.nextSequence = coreNextSequence;
    groupSink.lightChanged = coreLightGroupsChanged;
    groupSink.groupMade = coreGroupChanged;
    groupSink.readBack = coreReadBack;
    groupSink.stateChanged = coreGroupStateChanged;
    groupSink.context = core;
    Group_Init(&core->groups, &core->model, &groupSink);
    scheduleSink.act = coreRunAction;
    scheduleSink.offset = coreUtcOffset;
    scheduleSink.offsetContext = core;
    scheduleSink.random = coreRandom;
    scheduleSink.context = core;
    Schedules_Init(&core->schedules, &scheduleSink);
    ruleSink.item = coreRuleItem;
    ruleSink.idOf = coreRuleIdOf;
    ruleSink.act = coreRunAction;
    ruleSink.offset = coreUtcOffset;
    ruleSink.offsetContext = core;
    ruleSink.context = core;
    Rules_Init(&core->rules, &ruleSink);
    alarmSink.hash = coreHash;
    alarmSink.verify = coreVerify;
    alarmSink.changed = coreAlarmChanged;
    alarmSink.context = core;
    Alarm_Init(&core->alarm, &alarmSink);
    core->inputs.state.model = &core->model;
    core->inputs.state.devices = &core->devices;
    core->inputs.state.rules = &core->rules;
    core->inputs.state.schedules = &core->schedules;
    core->inputs.state.alarm = &core->alarm;
    core->inputs.sink = &core->writeSink;
    core->writeSink = s_coreWriteSink;
    core->writeSink.context = core;

    if (load)
        Device_SetDdf(&core->devices, load, ddfStatusMask);

    Device_SetCommands(&core->devices, generic);
    dbCalls.submit = coreSubmit;
    dbCalls.context = core;
    dbSources.model = &core->model;
    dbSources.devices = &core->devices;
    dbSources.rules = &core->rules;
    dbSources.schedules = &core->schedules;
    dbSources.alarm = &core->alarm;
    CoreDbSync_Init(&core->dbSync, &dbCalls, &dbSources);
}

void Core_SetClock(Core *core, const CoreClock *clock)
{
    core->clock = *clock;
    Model_SetWallClock(&core->model, clock->wallMs);
}

void Core_OnIndication(Core *core, const NetDataIndication *indication)
{
    uint32_t nowMs = core->clock.monotonicMs;
    ZclCodecTaken taken = Device_OnIndication(&core->devices, indication, nowMs);

    taken = Group_OnIndication(&core->groups, indication, taken);
    ZclServer_OnIndication(&core->zclServer, indication, taken, nowMs);
}

void Core_OnConfirm(Core *core, const NetDataConfirm *confirm)
{
    Device_OnConfirm(&core->devices, confirm, core->clock.monotonicMs);
}

void Core_OnJoined(Core *core, const NetJoined *joined)
{
    Device_OnJoined(&core->devices, joined, core->clock.monotonicMs);
}

void Core_OnLeft(Core *core, const NetLeft *left)
{
    Device_OnLeft(&core->devices, left, core->clock.monotonicMs);
}

void Core_OnAddress(Core *core, const NetAddressChange *address)
{
    Device_OnAddress(&core->devices, address);
}

void Core_OnPolled(Core *core, const NetPolled *polled)
{
    uint32_t nowMs = core->clock.monotonicMs;

    Device_OnPolled(&core->devices, polled, nowMs);

    if (CoreGateway_PermitLeft(&core->gateway, nowMs) > 0)
        ZclServer_Enroll(&core->zclServer, Model_ByAddress(&core->model, polled->networkAddress), nowMs);
}

void Core_OnState(Core *core, const NetInfo *info)
{
    Device_OnState(&core->devices, info, core->clock.monotonicMs);
}

void Core_OnJoining(Core *core, const NetJoining *joining)
{
    CoreGateway_Permitted(&core->gateway, joining->seconds, core->clock.monotonicMs);
}

DcStatus Core_Load(Core *core)
{
    return CoreDbSync_Load(&core->dbSync);
}

void Core_Restore(Core *core)
{
    core->isRestored = CoreDbSync_Restore(&core->dbSync, core->clock.monotonicMs, &core->alarmRestored);

    /* each restored keypad shows the alarm system's panel status, as deCONZ v2 sets it at its start */
    if (core->isRestored)
        CoreKeypad_ShowPanel(&core->devices, &core->alarm);
}

CoreDbSyncResult Core_OnJobDone(Core *core, uint16_t tag, DcStatus status)
{
    CoreDbSyncResult result = CoreDbSync_OnJobDone(&core->dbSync, tag, status);

    if (result == CORE_DB_SYNC_LOADED || result == CORE_DB_SYNC_LOAD_FAILED)
        Core_Restore(core);

    return result;
}

void Core_Turn(Core *core)
{
    uint32_t nowMs = core->clock.monotonicMs;

    Device_Turn(&core->devices, nowMs);

    if (core->isRestored)
        Group_Turn(&core->groups, nowMs);

    if (core->isRestored)
        Schedules_Turn(&core->schedules, coreWallS(core));

    if (core->isRestored)
        Rules_Turn(&core->rules, coreWallS(core));

    if (core->alarm.isStarted)
        Alarm_Turn(&core->alarm, nowMs);

    if (core->isRestored && DcDeadline_IsReached(core->daylightAtMs, nowMs))
    {
        CoreDaylight_Turn(&core->model, core->clock.wallMs);
        core->daylightAtMs = nowMs + CORE_DAYLIGHT_EVERY_MS;
    }
}

int Core_NextDeadline(const Core *core, uint32_t *atMs)
{
    uint32_t nowMs = core->clock.monotonicMs;
    int64_t wallS = coreWallS(core);
    DcDeadline deadline = { 0, 0 };
    uint32_t behaviourAtMs;
    int64_t behaviourAtS;

    if (Device_NextDeadline(&core->devices, &behaviourAtMs))
        DcDeadline_KeepEarlier(&deadline, behaviourAtMs);

    if (core->isRestored && Group_NextDeadline(&core->groups, nowMs, &behaviourAtMs))
        DcDeadline_KeepEarlier(&deadline, behaviourAtMs);

    if (core->isRestored && Schedules_NextDeadline(&core->schedules, &behaviourAtS))
        DcDeadline_KeepEarlier(&deadline, DcDeadline_MonotonicOfWallSecond(behaviourAtS, core->clock.wallMs, nowMs));

    if (core->isRestored && Rules_NextDeadline(&core->rules, wallS, &behaviourAtS))
        DcDeadline_KeepEarlier(&deadline, DcDeadline_MonotonicOfWallSecond(behaviourAtS, core->clock.wallMs, nowMs));

    if (core->alarm.isStarted && Alarm_NextDeadline(&core->alarm, &behaviourAtMs))
        DcDeadline_KeepEarlier(&deadline, behaviourAtMs);

    if (core->isRestored)
        DcDeadline_KeepEarlier(&deadline, core->daylightAtMs);

    *atMs = deadline.atMs;
    return deadline.isSet;
}

DcStatus Core_SaveNext(Core *core)
{
    return CoreDbSync_Next(&core->dbSync);
}

void Core_Flush(Core *core)
{
    CoreDbSync_Flush(&core->dbSync);
}

int Core_IsFlushed(const Core *core)
{
    return CoreDbSync_IsFlushed(&core->dbSync);
}

const ApiWriteInputs *Core_Inputs(const Core *core)
{
    return &core->inputs;
}

uint32_t Core_RequestCommands(Core *core, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                              uint32_t count, DeviceRefusal *refusal, uint32_t *refused)
{
    return Device_RequestCommands(&core->devices, ieee, resource, commands, count, core->clock.monotonicMs, refusal,
                                  refused);
}

DcStatus Core_Cancel(Core *core, uint32_t id)
{
    return Device_Cancel(&core->devices, id, core->clock.monotonicMs);
}

DcStatus Core_Delete(Core *core, uint64_t ieee)
{
    const ModelDevice *device = Model_DeviceOf(&core->model, ieee);
    uint32_t index;

    if (!device && !Device_IsLearned(&core->devices, ieee))
        return DC_ERR_NOT_FOUND;

    if (device && !CoreDbSync_CanDeleteDevice(&core->dbSync))
        return DC_ERR_NO_SPACE;

    core->sink.deleting(core->sink.context, device, ieee);

    if (device)
    {
        index = Model_IndexOf(&core->model, device);
        (void)CoreDbSync_DeleteDevice(&core->dbSync, device);
        (void)Device_Delete(&core->devices, ieee, core->clock.monotonicMs);
        ZclServer_Forget(&core->zclServer, index);
    }
    else
    {
        Device_Unlearn(&core->devices, ieee);
    }

    /* so that it joins again with the global link key once reset */
    core->sink.forget(core->sink.context, ieee);
    return DC_OK;
}

DcStatus Core_Pin(Core *core, uint64_t ieee, int isPinned, int32_t x, int32_t y)
{
    Model *model = &core->model;
    ModelDevice *device = Model_ByIeee(model, ieee);

    if (!device && (ieee == 0 || ieee != model->coordinator))
        return DC_ERR_NOT_FOUND;

    if (isPinned && (x < -MODEL_DB_PIN_MAX || x > MODEL_DB_PIN_MAX || y < -MODEL_DB_PIN_MAX || y > MODEL_DB_PIN_MAX))
        return DC_ERR_INVALID;

    /* the coordinator, no device of the model: its place kept apart, in its own row */
    if (!device)
    {
        model->pinnedCoordinator = 0;
        model->coordinatorPinX = 0;
        model->coordinatorPinY = 0;

        if (isPinned)
        {
            model->pinnedCoordinator = ieee;
            model->coordinatorPinX = x;
            model->coordinatorPinY = y;
        }

        CoreDbSync_CoordinatorPinChanged(&core->dbSync, ieee);
        return DC_OK;
    }

    device->isPinned = isPinned != 0;
    device->pinX = 0;
    device->pinY = 0;

    if (isPinned)
    {
        device->pinX = x;
        device->pinY = y;
    }

    CoreDbSync_DeviceChanged(&core->dbSync, device);
    return DC_OK;
}
