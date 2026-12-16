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
#include "api_state.h"
#include "core_alarm.h"
#include "core_gateway.h"
#include "core_daylight.h"
#include "core_db_sync.h"
#include "core_deadline.h"
#include "core_keypad.h"
#include "group.h"
#include "rule.h"
#include "schedule.h"
#include "core_log.h"
#include "device.h"
#include "dc_log.h"
#include "dc_mem.h"
#include "lifecycle.h"
#include "ddf_compile.h"
#include "net_msg.h"
#include "pl.h"
#include "rt.h"
#include "rt_ids.h"
#include "store.h"
#include "timer.h"
#include "zcl_server.h"

#define CORE_ACTOR_READ_BACK_MS 1000u      /* a group's lights read back this long after its transition */
#define CORE_ACTOR_RULE_TICK_MS 1000u      /* rules that wait on the time are turned this often */

typedef struct CoreActor
{
    struct am_actor actor;
    Model model;
    Devices devices;
    ZclServer zclServer;            /* the coordinator answering devices, beside the device layer */
    Groups groups;                  /* lights' groups kept on the lights, beside the device layer */
    ApiWrite actionWrite;    /* a rule's or a schedule's action while it is made */
    ApiWriteInputs actionInputs;
    CoreGateway gateway;            /* the unlock of PUT /config, a sensor search's rounds */
    Schedules schedules;            /* fired on the core's deadline */
    Rules rules;                    /* on the model's events and the core's deadline */
    AlarmSystem alarm;              /* system 1, on the model's events and the core's deadline */
    uint8_t alarmPanel;             /* its panel status last logged */
    DeviceGroupMember groupMembers[MODEL_REST_ID_MAX];  /* a group's lights, as its action is sent */
    uint32_t timerId;               /* the arming awaited; an expiry of another is late */
    int isArmed;
    uint32_t armedAtMs;
    uint32_t sendsFailed;
    uint16_t startTag;              /* LIFECYCLE_M_START's, for LIFECYCLE_STARTED once the load is answered */
    CoreDbSync dbSync;
    int isRestored;                 /* the load's rows restored: rule events, the group, schedule and rule turns and
                                       the Daylight sensor run */
    uint32_t daylightAtMs;          /* the Daylight sensor's next reckoning */
    int isStopping;                 /* LIFECYCLE_STOPPED waits for CoreDbSync_IsFlushed */
    uint16_t stopTag;
    CoreLogRefusals logged;
    CoreActorWatchers watchers;     /* each 0: none */
    int isApsWanted;
    CoreApsRequests apsRequests;   /* the APS requests sent while wanted, their confirms awaited */
} CoreActor;

static CoreActor s_coreActor;

static uint32_t coreActorNowMs(void)
{
    return (uint32_t)Pl_MonotonicMs();
}

static void coreActorOnZclServerEvent(void *context, const ZclServerEvent *event)
{
    (void)context;
    CoreLog_DefaultResponse(event);
}

static uint64_t coreActorWallMs(void *context)
{
    (void)context;
    return Pl_WallClockMs();
}

static DcStatus coreActorUtcOffset(void *context, int64_t utcS, int32_t *offsetS)
{
    (void)context;
    return Pl_UtcOffset(utcS, offsetS);
}

static uint8_t coreActorNextSequence(void *context)
{
    (void)context;
    return Device_NextSequence(&s_coreActor.devices);
}

/* zcl_server's answers, within the device layer's budget. */
static DcStatus coreActorSendAnswer(void *context, const ModelDevice *device, NetDataRequest *request)
{
    (void)context;
    return Device_SendAnswer(&s_coreActor.devices, device, request);
}

/* the group behaviour's: a light's groups changed, its device's rows to write (its nodes row) */
static void coreActorLightGroupsChanged(void *context, uint16_t lightId)
{
    const ModelRestId *light = ModelRestIds_ById(&s_coreActor.model.lights, lightId);
    const ModelDevice *device = 0;

    (void)context;

    if (light)
        device = Model_DeviceOf(&s_coreActor.model, light->ieee);

    if (device)
        CoreDbSync_DeviceChanged(&s_coreActor.dbSync, device);
}

static uint32_t coreActorRandom(void *context)
{
    uint32_t value = 0;

    (void)context;
    (void)Pl_Entropy((uint8_t *)&value, sizeof(value));
    return value;
}

/* a rule's or a schedule's action, as api_write makes it and gives it to its behaviour */
static int coreActorRun(void *context, DcStr address, DcStr method, DcStr body)
{
    (void)context;
    return ApiWrite_Action(&s_coreActor.actionWrite, CoreActor_ActionInputs(), address, method, body);
}

static int coreActorRuleItem(void *context, const RuleItemRef *ref, RuleItem *out)
{
    return ApiState_RuleItem((const ApiState *)context, ref, out);
}

static uint16_t coreActorRuleIdOf(void *context, uint8_t resource, const char *uniqueId)
{
    return ApiState_RuleIdOf((const ApiState *)context, resource, uniqueId);
}

/* An item set told the rules it triggers; a light's, its groups' any_on and all_on when they
   changed. */
static void coreActorRuleEvent(const ModelEvent *event)
{
    RuleItemRef ref;
    DcStr name = DcAtoms_Text(s_coreActor.model.atoms, event->item->def->name);
    int64_t nowS = (int64_t)(Pl_WallClockMs() / 1000u);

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

    Rules_OnItem(&s_coreActor.rules, &ref, event->item->number, event->previous, nowS);

    /* a sensor's state set stamps its lastupdated, which tells no event of its own: told the
       rules here, Phoscon's switch rules naming it with dx */
    if (ref.resource == RULE_RESOURCE_SENSOR && DcStr_StartsWith(name, DC_STR("state/")) &&
        !DcStr_EqualText(name, "state/lastupdated"))
    {
        Dc_memset(ref.name, 0, sizeof(ref.name));
        Dc_memcpy(ref.name, "state/lastupdated", 17);
        Rules_OnItem(&s_coreActor.rules, &ref, (int64_t)Pl_WallClockMs(), 0, nowS);
        Dc_memset(ref.name, 0, sizeof(ref.name));
        Dc_memcpy(ref.name, name.text, name.length);
    }

    if (ref.resource == RULE_RESOURCE_LIGHT &&
        (Dc_streq(ref.name, "state/on") || Dc_streq(ref.name, "state/reachable")))
        Group_OnLightState(&s_coreActor.groups, ref.id);
}

/* group's: a group's state/any_on or state/all_on changed, handed to Rules_OnItem; the All group
   as group id 0, as deCONZ v2's rules name it */
static void coreActorGroupStateChanged(void *context, uint16_t address, GroupStateItem item, int value, int previous)
{
    RuleItemRef ref;

    (void)context;
    Dc_memset(&ref, 0, sizeof(ref));
    ref.resource = RULE_RESOURCE_GROUP;
    ref.id = address;

    if (address == s_coreActor.model.groups.allAddress)
        ref.id = 0;

    if (item == GROUP_STATE_ALL_ON)
        Dc_memcpy(ref.name, "state/all_on", sizeof("state/all_on"));
    else
        Dc_memcpy(ref.name, "state/any_on", sizeof("state/any_on"));

    Rules_OnItem(&s_coreActor.rules, &ref, value, previous, (int64_t)(Pl_WallClockMs() / 1000u));
}

const ApiWriteInputs *CoreActor_ActionInputs(void)
{
    return &s_coreActor.actionInputs;
}

static uint16_t coreActorMakeRule(void *context, const RuleInput *input, DcStr owner)
{
    (void)context;
    return Rules_Make(&s_coreActor.rules, input, owner, (int64_t)(Pl_WallClockMs() / 1000u));
}

static int coreActorSetRule(void *context, uint16_t id, const RuleInput *input)
{
    (void)context;
    return Rules_Set(&s_coreActor.rules, id, input, (int64_t)(Pl_WallClockMs() / 1000u));
}

static int coreActorDeleteRule(void *context, uint16_t id)
{
    (void)context;
    return Rules_Delete(&s_coreActor.rules, id);
}

static uint16_t coreActorMakeResourceLink(void *context, const ModelResourceLinkInput *input, DcStr owner,
                                          ModelResourceLinkRefusal *refusal)
{
    (void)context;
    return ModelResourceLinks_Make(&s_coreActor.model.resourceLinks, input, owner, refusal);
}

static ModelResourceLinkRefusal coreActorSetResourceLink(void *context, uint16_t id,
                                                         const ModelResourceLinkInput *input)
{
    (void)context;
    return ModelResourceLinks_Set(&s_coreActor.model.resourceLinks, id, input);
}

static int coreActorDeleteResourceLink(void *context, uint16_t id)
{
    (void)context;
    return ModelResourceLinks_Delete(&s_coreActor.model.resourceLinks, id);
}

/* Logs the alarm rows the restore could not restore, and whether the alarm system runs without
   zll.db. Sets alarmPanel to the started system's panel status, so that coreActorAlarmChanged logs
   only a later change. */
static void coreActorLogAlarmRestored(const CoreDbAlarmRestored *restored)
{
    DcLogLine line;

    s_coreActor.alarmPanel = Alarm_Panel(&s_coreActor.alarm);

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

static ModelItemResult coreActorSetItem(void *context, uint64_t ieee, uint32_t resource, const char *name,
                                        const ModelValue *value)
{
    (void)context;
    return Device_SetItemNamed(&s_coreActor.devices, ieee, resource, name, value);
}

/* zcl_server's: a keypad's Arm, by the alarm system */
static uint8_t coreActorAceArm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t mode, DcStr code,
                               int isWhole)
{
    uint8_t answer;

    (void)context;
    answer = CoreKeypad_Arm(&s_coreActor.devices, &s_coreActor.alarm, device, endpoint, mode, code, isWhole,
                            coreActorNowMs());

    if (answer == ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: a keypad's arm refused, its code not the system's");
    else if (answer == ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a keypad's arm answered not ready: it is in no alarm system");

    return answer;
}

/* zcl_server's: a keypad's Get Panel Status, by the alarm system */
static int coreActorAcePanel(void *context, const ModelDevice *device, uint8_t *status, uint8_t *seconds)
{
    (void)context;
    return Alarm_KeypadPanel(&s_coreActor.alarm, device->ieee, status, seconds);
}

/* zcl_server's: a keypad's Emergency, Fire or Panic */
static void coreActorAceAlarm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t command)
{
    (void)context;
    CoreKeypad_Alarm(&s_coreActor.devices, &s_coreActor.alarm, device, endpoint, command, coreActorNowMs());
}

/* a device's item set, an alarm trigger when it is of one added to the system (Alarm_OnItem) */
static void coreActorAlarmEvent(const ModelEvent *event, uint32_t nowMs)
{
    if (!event->device || !event->resource)
        return;

    Alarm_OnItem(&s_coreActor.alarm, event->device->ieee, event->resource->isLight,
                 DcAtoms_Text(s_coreActor.model.atoms, event->item->def->name), event->item->number,
                 event->type == MODEL_EVENT_ITEM_CHANGED, nowMs);
}

/* alarm's: the system's parts changed (ALARM_PART_*): CoreKeypad_ShowPanel on a state change, its
   panel status logged when it moved, and the watchers' alarm callback */
static void coreActorAlarmChanged(void *context, uint8_t parts)
{
    uint8_t panel = Alarm_Panel(&s_coreActor.alarm);
    DcLogLine line;

    (void)context;

    if ((parts & ALARM_PART_STATE) != 0)
        CoreKeypad_ShowPanel(&s_coreActor.devices, &s_coreActor.alarm);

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

const AlarmSystem *CoreActor_Alarm(void)
{
    return &s_coreActor.alarm;
}

static int coreActorSetAlarmName(void *context, DcStr name)
{
    (void)context;
    return Alarm_SetName(&s_coreActor.alarm, name);
}

static void coreActorSetAlarmDelay(void *context, AlarmDelay delay, uint8_t seconds)
{
    (void)context;
    Alarm_SetDelay(&s_coreActor.alarm, delay, seconds);
}

static AlarmRefusal coreActorSetAlarmCode(void *context, DcStr code)
{
    AlarmRefusal refusal = Alarm_SetCode(&s_coreActor.alarm, code);

    (void)context;

    if (refusal != ALARM_REFUSED_NONE)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: its code not set, no OpenSSL hashed it");

    return refusal;
}

static AlarmRefusal coreActorArmAlarm(void *context, AlarmMode mode, DcStr code)
{
    uint32_t nowMs = coreActorNowMs();
    AlarmRefusal refusal = Alarm_Arm(&s_coreActor.alarm, mode, code, nowMs);

    (void)context;

    if (refusal != ALARM_REFUSED_NONE)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: an arm refused, its code not the system's");

    return refusal;
}

static AlarmRefusal coreActorPutAlarmDevice(void *context, DcStr uniqueId, uint64_t ieee, uint32_t flags)
{
    AlarmRefusal refusal = Alarm_PutDevice(&s_coreActor.alarm, uniqueId, ieee, flags);

    (void)context;

    if (refusal == ALARM_REFUSED_FULL)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: a device refused, its devices full");
    else if (refusal == ALARM_REFUSED_TOO_LONG)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: a device refused, its uniqueid too long");

    return refusal;
}

static int coreActorRemoveAlarmDevice(void *context, uint64_t ieee)
{
    (void)context;
    return Alarm_RemoveDevice(&s_coreActor.alarm, ieee);
}

static uint16_t coreActorMakeSchedule(void *context, DcStr body, ScheduleFault *fault)
{
    (void)context;
    return Schedules_Make(&s_coreActor.schedules, body, (int64_t)(Pl_WallClockMs() / 1000u), fault);
}

static int coreActorSetSchedule(void *context, uint16_t id, DcStr body, ScheduleSetResult *out)
{
    (void)context;
    return Schedules_Set(&s_coreActor.schedules, id, body, (int64_t)(Pl_WallClockMs() / 1000u), out);
}

static int coreActorDeleteSchedule(void *context, uint16_t id)
{
    (void)context;
    return Schedules_Delete(&s_coreActor.schedules, id);
}

/* the group behaviour's: a light read back after its group's action, its state items each read at
   its next visit */
static void coreActorReadBack(void *context, uint16_t lightId)
{
    static const char *const names[] = { "state/on", "state/bri", "state/ct", "state/x", "state/y", "state/hue",
                                         "state/sat" };
    uint32_t resource = 0;
    const ModelDevice *device = Model_ByRestId(&s_coreActor.model, MODEL_REST_KIND_LIGHTS, lightId, &resource);
    uint32_t i;

    (void)context;

    for (i = 0; device && i < sizeof(names) / sizeof(names[0]); i++)
        (void)Device_ReadNow(&s_coreActor.devices, device->ieee, resource, names[i]);
}

/* a group's row to write: one a light had and no row held, or one a client made or changed */
static void coreActorGroupChanged(void *context, uint16_t address)
{
    (void)context;
    CoreDbSync_GroupChanged(&s_coreActor.dbSync, address);
}

static void coreActorOnEvent(void *context, const ModelEvent *event)
{
    int isItem = event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED;

    (void)context;

    if (s_coreActor.watchers.model)
        s_coreActor.watchers.model(s_coreActor.watchers.context, event);

    if (isItem && s_coreActor.isRestored)
        coreActorRuleEvent(event);

    if (isItem && s_coreActor.alarm.isStarted)
        coreActorAlarmEvent(event, coreActorNowMs());

    CoreDbSync_OnModelEvent(&s_coreActor.dbSync, event);

    /* a DDF the event's match compiled or refused is told before the device's line */
    CoreLog_Compiles(s_coreActor.devices.ddfLoad, &s_coreActor.logged);
    CoreLog_ModelEvent(&s_coreActor.devices, event);
}

static void coreActorOnDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;

    CoreDbSync_OnDeviceEvent(&s_coreActor.dbSync, event);

    /* a sensor a client deleted alone comes back with a new id as its device announces again */
    if (event->device && event->type == DEVICE_EVENT_ANNOUNCED &&
        Model_UnhideSensors(&s_coreActor.model, Model_ByIeee(&s_coreActor.model, event->device->ieee)) > 0)
        CoreDbSync_DeviceChanged(&s_coreActor.dbSync, event->device);

    if (event->device && (event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_BINDINGS_CHECKED))
        ZclServer_Enroll(&s_coreActor.zclServer, event->device, coreActorNowMs());

    if (s_coreActor.watchers.device)
        s_coreActor.watchers.device(s_coreActor.watchers.context, event);

    CoreLog_Compiles(s_coreActor.devices.ddfLoad, &s_coreActor.logged);
    CoreLog_DeviceEvent(&s_coreActor.devices, event);
}

static DcStatus coreActorRequest(void *context, const NetDataRequest *request)
{
    struct am_message *msg;

    (void)context;

    if (s_coreActor.isApsWanted && s_coreActor.watchers.aps)
        CoreAps_Request(&s_coreActor.apsRequests, request, coreActorNowMs());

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

/* One timer, armed for the earliest deadline whenever that changed. */
static void coreActorArmTimer(uint32_t nowMs)
{
    int64_t nowS = (int64_t)(Pl_WallClockMs() / 1000u);
    CoreDeadline deadline = { 0, 0 };
    uint32_t inMs = 0;
    uint32_t atMs;
    int64_t atS;

    if (Device_NextDeadline(&s_coreActor.devices, nowMs, &atMs))
        CoreDeadline_Take(&deadline, atMs);

    if (s_coreActor.isRestored && Group_NextDeadline(&s_coreActor.groups, nowMs, &atMs))
        CoreDeadline_Take(&deadline, atMs);

    if (s_coreActor.isRestored && Schedules_NextDeadline(&s_coreActor.schedules, &atS))
        CoreDeadline_Take(&deadline, CoreDeadline_FromWall(atS, nowS, nowMs));

    /* a rule to fire now, else the tick of the rules that wait on time */
    if (s_coreActor.isRestored && Rules_NextDeadline(&s_coreActor.rules, nowS, &atS))
    {
        atMs = nowMs;

        if (atS > nowS)
            atMs = nowMs + CORE_ACTOR_RULE_TICK_MS;

        CoreDeadline_Take(&deadline, atMs);
    }

    if (s_coreActor.alarm.isStarted && Alarm_NextDeadline(&s_coreActor.alarm, &atMs))
        CoreDeadline_Take(&deadline, atMs);

    if (s_coreActor.isRestored)
        CoreDeadline_Take(&deadline, s_coreActor.daylightAtMs);

    if (!deadline.hasDeadline)
    {
        if (s_coreActor.isArmed)
            Timer_Stop(RT_ACTOR_MODEL, s_coreActor.timerId);

        s_coreActor.isArmed = 0;
        return;
    }

    if (s_coreActor.isArmed && s_coreActor.armedAtMs == deadline.atMs)
        return;

    if ((int32_t)(deadline.atMs - nowMs) > 0)
        inMs = deadline.atMs - nowMs;

    s_coreActor.timerId++;
    s_coreActor.armedAtMs = deadline.atMs;
    s_coreActor.isArmed = Timer_Start(RT_ACTOR_MODEL, s_coreActor.timerId, inMs) == DC_OK;
}

static int coreActorOnNetwork(struct am_message *msg, uint32_t nowMs)
{
    NetDataIndication indication;
    CoreAps aps;
    NetDataConfirm confirm;
    NetAddressChange address;
    NetPolled polled;
    NetJoined joined;
    NetJoining joining;
    NetLeft left;
    NetInfo info;
    uint64_t coordinator;
    DcStatus status = DC_OK;

    if (msg->id == NET_M_DATA_INDICATION)
    {
        status = NetMsg_GetDataIndication(msg, &indication);

        if (status == DC_OK && s_coreActor.isApsWanted && s_coreActor.watchers.aps)
        {
            CoreAps_Indication(&indication, nowMs, &aps);
            s_coreActor.watchers.aps(s_coreActor.watchers.context, &aps);
        }

        if (status == DC_OK)
            ZclServer_OnIndication(&s_coreActor.zclServer, &indication,
                                   Group_OnIndication(&s_coreActor.groups, &indication,
                                                      Device_OnIndication(&s_coreActor.devices, &indication, nowMs)),
                                   nowMs);
    }
    else if (msg->id == NET_M_DATA_CONFIRM)
    {
        status = NetMsg_GetDataConfirm(msg, &confirm);

        if (status == DC_OK && s_coreActor.isApsWanted && s_coreActor.watchers.aps &&
            CoreAps_Confirm(&s_coreActor.apsRequests, &confirm, &aps))
            s_coreActor.watchers.aps(s_coreActor.watchers.context, &aps);

        if (status == DC_OK)
            Device_OnConfirm(&s_coreActor.devices, &confirm, nowMs);
    }
    else if (msg->id == NET_M_JOINED)
    {
        status = NetMsg_GetJoined(msg, &joined);

        if (status == DC_OK)
            Device_OnJoined(&s_coreActor.devices, &joined, nowMs);
    }
    else if (msg->id == NET_M_LEFT)
    {
        status = NetMsg_GetLeft(msg, &left);

        if (status == DC_OK)
            Device_OnLeft(&s_coreActor.devices, &left, nowMs);
    }
    else if (msg->id == NET_M_ADDRESS)
    {
        status = NetMsg_GetAddress(msg, &address);

        if (status == DC_OK)
            Device_OnAddress(&s_coreActor.devices, &address);
    }
    else if (msg->id == NET_M_POLLED)
    {
        status = NetMsg_GetPolled(msg, &polled);

        if (status == DC_OK)
        {
            Device_OnPolled(&s_coreActor.devices, &polled, nowMs);

            if (CoreActor_PermitLeft() > 0)
                ZclServer_Enroll(&s_coreActor.zclServer, Model_ByAddress(&s_coreActor.model, polled.networkAddress),
                                 nowMs);
        }
    }
    else if (msg->id == NET_M_STATE)
    {
        status = NetMsg_GetState(msg, &info);
        coordinator = s_coreActor.model.coordinator;

        if (status == DC_OK)
            Device_OnState(&s_coreActor.devices, &info, nowMs);

        if (status == DC_OK && s_coreActor.model.coordinator != coordinator)
            CoreLog_Coordinator(&s_coreActor.model);
    }
    else if (msg->id == NET_M_JOINING)
    {
        status = NetMsg_GetJoining(msg, &joining);

        if (status == DC_OK)
            CoreGateway_Permitted(&s_coreActor.gateway, joining.seconds, nowMs);
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    if (status != DC_OK)
        return AM_CB_STATUS_INVALID;

    return AM_CB_STATUS_OK;
}

static DcStatus coreActorSubmit(void *context, uint16_t tag, StoreJob *job)
{
    (void)context;
    return Store_Submit(RT_ACTOR_MODEL, tag, job);
}

/* While stopping, a refused save is logged: LIFECYCLE_STOPPED follows without those rows written. */
static void coreActorDbNext(void)
{
    if (CoreDbSync_Next(&s_coreActor.dbSync) != DC_OK && s_coreActor.isStopping)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store refused a save job at the stop: rows not written");
}

/* Reports LIFECYCLE_STOPPED once stopping and the last save is answered. */
static void coreActorFlushed(void)
{
    if (!s_coreActor.isStopping || !CoreDbSync_IsFlushed(&s_coreActor.dbSync))
        return;

    s_coreActor.isStopping = 0;
    CoreLog_Stopped(&s_coreActor.model);
    Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.stopTag, LIFECYCLE_STOPPED);
}

/* Restores what the load read, or without a load starts the alarm system alone. */
static void coreActorRestore(uint32_t nowMs)
{
    CoreDbAlarmRestored alarm;

    s_coreActor.isRestored = CoreDbSync_Restore(&s_coreActor.dbSync, nowMs, &alarm);
    coreActorLogAlarmRestored(&alarm);

    /* each restored keypad shows the alarm system's panel status, as deCONZ v2 sets it at its start */
    if (s_coreActor.isRestored)
        CoreKeypad_ShowPanel(&s_coreActor.devices, &s_coreActor.alarm);
}

/* The store's answer to the load, a save or a device delete. */
static void coreActorOnJobDone(uint16_t tag, DcStatus status, uint32_t nowMs)
{
    CoreDbSyncResult result;

    result = CoreDbSync_OnJobDone(&s_coreActor.dbSync, tag, status);

    if (result == CORE_DB_SYNC_LOADED || result == CORE_DB_SYNC_LOAD_FAILED)
    {
        coreActorRestore(nowMs);
        CoreLog_DbLoaded(&s_coreActor.devices, &s_coreActor.dbSync.loaded, &s_coreActor.rules,
                         &s_coreActor.schedules, status);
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
        coreActorDbNext();
        coreActorFlushed();
    }
}

static int coreActorOnLifecycle(struct am_message *msg)
{
    uint16_t tag;

    if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    /* the kept devices first, so they are known before the network comes up */
    if (msg->id == LIFECYCLE_M_START)
    {
        s_coreActor.startTag = tag;

        if (CoreDbSync_Load(&s_coreActor.dbSync) != DC_OK)
        {
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL,
                       "the store refused the load job: zll.db is neither read nor written in this run");
            coreActorRestore(coreActorNowMs());
            Lifecycle_Report(RT_ACTOR_MODEL, tag, LIFECYCLE_STARTED);
        }

        return AM_CB_STATUS_OK;
    }

    if (s_coreActor.isArmed)
        Timer_Stop(RT_ACTOR_MODEL, s_coreActor.timerId);

    s_coreActor.isArmed = 0;
    s_coreActor.isStopping = 1;
    s_coreActor.stopTag = tag;
    CoreDbSync_Flush(&s_coreActor.dbSync);
    coreActorDbNext();
    coreActorFlushed();
    return AM_CB_STATUS_OK;
}

/* A refused arming would leave the model without its deadlines: it is logged, and the next message tries again. */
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

/* Arms the timer for the earliest deadline of all behaviours, and submits the next changed row to
   the store. */
static void coreActorSettle(uint32_t nowMs)
{
    coreActorArmTimer(nowMs);
    coreActorDbNext();
}

static int coreActorOnMessage(struct am_message *msg)
{
    uint32_t nowMs = coreActorNowMs();
    uint32_t timerId;
    uint16_t tag;
    DcStatus done;
    int status = AM_CB_STATUS_OK;

    Model_SetWallClock(&s_coreActor.model, Pl_WallClockMs());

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
        status = coreActorOnNetwork(msg, nowMs);
    }
    else if (msg->src == RT_ACTOR_STORE && Store_IsJobDone(msg, &tag, &done))
    {
        coreActorOnJobDone(tag, done, nowMs);
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    Device_Turn(&s_coreActor.devices, nowMs);

    if (s_coreActor.isRestored)
        Group_Turn(&s_coreActor.groups, nowMs);

    if (s_coreActor.isRestored)
        Schedules_Turn(&s_coreActor.schedules, (int64_t)(Pl_WallClockMs() / 1000u));

    if (s_coreActor.isRestored)
        Rules_Turn(&s_coreActor.rules, (int64_t)(Pl_WallClockMs() / 1000u));

    if (s_coreActor.alarm.isStarted)
        Alarm_Turn(&s_coreActor.alarm, nowMs);

    /* the Daylight sensor, once what was kept is restored */
    if (s_coreActor.isRestored && (int32_t)(nowMs - s_coreActor.daylightAtMs) >= 0)
    {
        CoreDaylight_Turn(&s_coreActor.model, s_coreActor.model.wallMs);
        s_coreActor.daylightAtMs = nowMs + CORE_DAYLIGHT_EVERY_MS;
    }

    CoreLog_Refusals(&s_coreActor.model, &s_coreActor.logged);
    CoreLog_Compiles(s_coreActor.devices.ddfLoad, &s_coreActor.logged);
    coreActorSettle(nowMs);
    return status;
}

const Model *CoreActor_Model(void)
{
    return &s_coreActor.model;
}

const Groups *CoreActor_Groups(void)
{
    return &s_coreActor.groups;
}

const Devices *CoreActor_Devices(void)
{
    return &s_coreActor.devices;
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

uint32_t CoreActor_RequestCommands(uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands, uint32_t count,
                                   DeviceRefusal *refusal, uint32_t *refused)
{
    return Device_RequestCommands(&s_coreActor.devices, ieee, resource, commands, count, coreActorNowMs(), refusal,
                                  refused);
}

static uint32_t coreActorRequestCommands(void *context, uint64_t ieee, uint32_t resource,
                                         const DeviceCommandIn *commands, uint32_t count, DeviceRefusal *refusal)
{
    uint32_t refused;

    (void)context;
    return Device_RequestCommands(&s_coreActor.devices, ieee, resource, commands, count, coreActorNowMs(), refusal,
                                  &refused);
}

static uint32_t coreActorRequestItems(void *context, uint64_t ieee, uint32_t resource, const DeviceTarget *targets,
                                      uint32_t count, DeviceRefusal *refusal)
{
    uint32_t refused;

    (void)context;
    return Device_Request(&s_coreActor.devices, ieee, resource, targets, count, coreActorNowMs(), refusal, &refused);
}

static uint16_t coreActorAddVirtual(void *context, DcStr type, DcStr uniqueId, DcStr name, DcStr modelId,
                                    DcStr manufacturer, DcStr swVersion)
{
    DcAtom atom = 0;

    (void)context;

    if (DcAtoms_Find(s_coreActor.model.atoms, type, &atom) != DC_OK)
        return 0;

    return Model_AddVirtual(&s_coreActor.model, atom, uniqueId, name, modelId, manufacturer, swVersion);
}

static ModelItemResult coreActorSetVirtual(void *context, uint16_t id, const char *name, const ModelValue *value)
{
    DcAtom atom = 0;

    (void)context;

    if (DcAtoms_Find(s_coreActor.model.atoms, DcStr_Bounded(name, MODEL_ITEM_TEXT_MAX), &atom) != DC_OK)
        return MODEL_ITEM_REFUSED;

    return Model_SetVirtualItem(&s_coreActor.model, id, atom, value);
}

static ModelItemResult coreActorNameVirtual(void *context, uint16_t id, DcStr name)
{
    ModelVirtual *virtual = ModelVirtuals_ById(&s_coreActor.model.virtuals, id);

    (void)context;

    if (!virtual || name.length == 0 || DC_TEXT_SET(virtual->name, name) != DC_OK)
        return MODEL_ITEM_REFUSED;

    virtual->isSaveDue = 1;
    return MODEL_ITEM_CHANGED;
}

static DcStatus coreActorHideSensor(void *context, uint64_t ieee, uint32_t resource)
{
    ModelDevice *device = Model_ByIeee(&s_coreActor.model, ieee);
    uint16_t id;

    (void)context;

    if (!device)
        return DC_ERR_NOT_FOUND;

    if (!CoreDbSync_CanDeleteSensor(&s_coreActor.dbSync))
        return DC_ERR_NO_SPACE;

    id = Model_HideSensor(&s_coreActor.model, device, resource);

    if (id == 0)
        return DC_ERR_NOT_FOUND;

    return CoreDbSync_DeleteSensor(&s_coreActor.dbSync, id);
}

static DcStatus coreActorDeleteVirtual(void *context, uint16_t id)
{
    (void)context;

    if (!ModelVirtuals_ById(&s_coreActor.model.virtuals, id))
        return DC_ERR_NOT_FOUND;

    if (!CoreDbSync_CanDeleteSensor(&s_coreActor.dbSync))
        return DC_ERR_NO_SPACE;

    Model_DeleteVirtual(&s_coreActor.model, id);
    return CoreDbSync_DeleteSensor(&s_coreActor.dbSync, id);
}

static uint16_t coreActorMakeGroup(void *context, DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    uint16_t address = ModelGroups_FreeAddress(&s_coreActor.model.groups);
    ModelGroup group;

    (void)context;

    if (address == 0)
        return 0;

    Dc_memset(&group, 0, sizeof(group));
    group.address = address;

    if (DC_TEXT_SET(group.name, name) != DC_OK)
        return 0;

    (void)DC_TEXT_SET(group.type, type);
    (void)DC_TEXT_SET(group.className, className);
    (void)DC_TEXT_SET(group.uniqueId, uniqueId);

    if (!ModelGroups_Add(&s_coreActor.model.groups, &group))
        return 0;

    coreActorGroupChanged(0, address);
    return address;
}

static int coreActorSetGroupText(void *context, uint16_t address, ModelGroupField field, DcStr text)
{
    (void)context;

    if (!ModelGroups_SetText(&s_coreActor.model.groups, address, field, text))
        return 0;

    coreActorGroupChanged(0, address);
    return 1;
}

static int coreActorSetGroupHidden(void *context, uint16_t address, int isHidden)
{
    ModelGroup *group = ModelGroups_ByAddress(&s_coreActor.model.groups, address);

    (void)context;

    if (!group)
        return 0;

    group->isHidden = (uint8_t)(isHidden != 0);
    coreActorGroupChanged(0, address);
    return 1;
}

static int coreActorAddLight(void *context, uint16_t lightId, uint16_t address)
{
    (void)context;
    return Group_AddLight(&s_coreActor.groups, lightId, address);
}

static int coreActorRemoveLight(void *context, uint16_t lightId, uint16_t address)
{
    (void)context;
    return Group_RemoveLight(&s_coreActor.groups, lightId, address);
}

static DeviceRefusal coreActorActGroup(void *context, uint16_t address, const DeviceCommandIn *commands, uint32_t count,
                                       uint32_t transitionMs, const ModelGroupAction *action)
{
    ModelGroup *group = ModelGroups_ByAddress(&s_coreActor.model.groups, address);
    DeviceGroupMember *members = s_coreActor.groupMembers;
    const ModelDevice *device;
    DeviceRefusal refusal;
    uint32_t nowMs = coreActorNowMs();
    uint32_t memberCount = 0;
    uint32_t resource = 0;
    uint32_t refused;
    uint32_t at = 0;

    (void)context;

    if (!group || group->isDeleted)
        return DEVICE_REFUSED_NO_DEVICE;

    while ((device = Group_NextLight(&s_coreActor.model, address, &at, &resource)) != 0)
    {
        members[memberCount].ieee = device->ieee;
        members[memberCount].resource = resource;
        memberCount++;
    }

    refusal = Device_RequestGroup(&s_coreActor.devices, address, members, memberCount, commands, count, &refused);

    if (refusal == DEVICE_REFUSED_NONE)
    {
        group->action = *action;
        Group_ReadBack(&s_coreActor.groups, address, transitionMs + CORE_ACTOR_READ_BACK_MS, nowMs);
    }

    return refusal;
}

static uint8_t coreActorMakeScene(void *context, uint16_t address, uint8_t id, DcStr name)
{
    (void)context;
    return Group_SceneMake(&s_coreActor.groups, address, id, name, coreActorNowMs());
}

static int coreActorStoreScene(void *context, uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    (void)context;
    return Group_SceneStore(&s_coreActor.groups, address, id, hasTt, tt, coreActorNowMs());
}

static int coreActorRecallScene(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    return Group_SceneRecall(&s_coreActor.groups, address, id, coreActorNowMs());
}

static int coreActorNameScene(void *context, uint16_t address, uint8_t id, DcStr name)
{
    ModelScene *scene = ModelScenes_Find(&s_coreActor.model.scenes, address, id);

    (void)context;

    if (!scene || scene->isDeleted || DC_TEXT_SET(scene->name, name) != DC_OK)
        return 0;

    scene->isSaveDue = 1;
    return 1;
}

static int coreActorDeleteScene(void *context, uint16_t address, uint8_t id)
{
    (void)context;
    return Group_SceneDelete(&s_coreActor.groups, address, id);
}

static DcStatus coreActorDeleteGroup(void *context, uint16_t address)
{
    ModelGroup *group = ModelGroups_ByAddress(&s_coreActor.model.groups, address);

    (void)context;

    if (!group || group->isDeleted)
        return DC_ERR_NOT_FOUND;

    Group_RemoveGroup(&s_coreActor.groups, address);
    group->isDeleted = 1;
    coreActorGroupChanged(0, address);
    return DC_OK;
}

DcStatus CoreActor_Delete(uint64_t ieee)
{
    uint32_t nowMs = coreActorNowMs();
    const ModelDevice *device = Model_DeviceOf(&s_coreActor.model, ieee);
    struct am_message *msg;
    NetForget forget;
    uint32_t index;

    if (!device && !Device_IsLearned(&s_coreActor.devices, ieee))
        return DC_ERR_NOT_FOUND;

    if (device && !CoreDbSync_CanDeleteDevice(&s_coreActor.dbSync))
        return DC_ERR_NO_SPACE;

    CoreLog_Deleted(device, ieee);

    if (device)
    {
        index = Model_IndexOf(&s_coreActor.model, device);
        (void)CoreDbSync_DeleteDevice(&s_coreActor.dbSync, device);
        (void)Device_Delete(&s_coreActor.devices, ieee, nowMs);
        ZclServer_Forget(&s_coreActor.zclServer, index);
    }
    else
    {
        Device_Unlearn(&s_coreActor.devices, ieee);
    }

    /* the network's link key of it, so that it joins again with the global key once reset */
    msg = Rt_NewMessage(RT_ACTOR_MODEL, RT_ACTOR_NET0, NET_M_FORGET);

    if (msg)
    {
        Dc_memset(&forget, 0, sizeof(forget));
        forget.ieee = ieee;
        NetMsg_PutForget(msg, &forget);

        if (Rt_Send(msg) != DC_OK)
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "network 0 not told to forget a deleted device's link key");
    }

    return DC_OK;
}

static DcStatus coreActorDeleteDevice(void *context, uint64_t ieee)
{
    (void)context;
    return CoreActor_Delete(ieee);
}

void CoreActor_SetIdentity(DcStr modelId, DcStr swBuild)
{
    ZclServer_SetIdentity(&s_coreActor.zclServer, modelId, swBuild);
}

void CoreActor_SetQuirks(const DdfQuirks *quirks)
{
    ZclServer_SetQuirks(&s_coreActor.zclServer, quirks);
}

static DcStatus coreActorPermitJoin(void *context, uint8_t seconds)
{
    struct am_message *msg;
    NetPermitJoin permit;

    (void)context;

    if (s_coreActor.devices.network.state != NET_STATE_UP)
        return DC_ERR_STATE;

    msg = Rt_NewMessage(RT_ACTOR_MODEL, RT_ACTOR_NET0, NET_M_PERMIT_JOIN);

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

uint32_t CoreActor_PermitLeft(void)
{
    return CoreGateway_PermitLeft(&s_coreActor.gateway, coreActorNowMs());
}

static void coreActorUnlock(void *context, uint32_t seconds)
{
    (void)context;
    CoreGateway_Unlock(&s_coreActor.gateway, seconds, (uint32_t)Pl_MonotonicMs());
}

int CoreActor_IsUnlocked(void)
{
    return CoreGateway_IsUnlocked(&s_coreActor.gateway, (uint32_t)Pl_MonotonicMs());
}

static DcStatus coreActorSearch(void *context, uint8_t seconds)
{
    int wasOpen = CoreActor_PermitLeft() > 0;
    DcStatus status = coreActorPermitJoin(context, seconds);

    (void)context;

    if (status == DC_OK)
        CoreGateway_Searched(&s_coreActor.gateway, wasOpen, Pl_WallClockMs());

    return status;
}

uint32_t CoreActor_SearchRound(uint64_t *startMs)
{
    return CoreGateway_Round(&s_coreActor.gateway, startMs);
}

DcStatus CoreActor_Cancel(uint32_t id)
{
    return Device_Cancel(&s_coreActor.devices, id, coreActorNowMs());
}

DcStatus CoreActor_Pin(uint64_t ieee, int isPinned, int32_t x, int32_t y)
{
    Model *model = &s_coreActor.model;
    const ModelDevice *found = Model_DeviceOf(model, ieee);
    ModelDevice *device;

    if (!found && (ieee == 0 || ieee != model->coordinator))
        return DC_ERR_NOT_FOUND;

    if (isPinned && (x < -MODEL_DB_PIN_MAX || x > MODEL_DB_PIN_MAX || y < -MODEL_DB_PIN_MAX || y > MODEL_DB_PIN_MAX))
        return DC_ERR_INVALID;

    /* the coordinator, no device of the model: its place kept apart, in its own row */
    if (!found)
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

        CoreDbSync_CoordinatorPinChanged(&s_coreActor.dbSync, ieee);
        return DC_OK;
    }

    device = &model->devices[found - model->devices];

    device->isPinned = isPinned != 0;
    device->pinX = 0;
    device->pinY = 0;

    if (isPinned)
    {
        device->pinX = x;
        device->pinY = y;
    }

    CoreDbSync_DeviceChanged(&s_coreActor.dbSync, device);
    return DC_OK;
}

void CoreActor_Settle(void)
{
    coreActorSettle(coreActorNowMs());
}

static const ApiWriteSink s_coreActorSink = {
    .requestCommands = coreActorRequestCommands,
    .actGroup = coreActorActGroup,
    .makeGroup = coreActorMakeGroup,
    .setGroupText = coreActorSetGroupText,
    .setGroupHidden = coreActorSetGroupHidden,
    .addLight = coreActorAddLight,
    .removeLight = coreActorRemoveLight,
    .deleteGroup = coreActorDeleteGroup,
    .makeScene = coreActorMakeScene,
    .storeScene = coreActorStoreScene,
    .recallScene = coreActorRecallScene,
    .nameScene = coreActorNameScene,
    .deleteScene = coreActorDeleteScene,
    .requestItems = coreActorRequestItems,
    .setItem = coreActorSetItem,
    .setVirtual = coreActorSetVirtual,
    .nameVirtual = coreActorNameVirtual,
    .addVirtual = coreActorAddVirtual,
    .deleteVirtual = coreActorDeleteVirtual,
    .hideSensor = coreActorHideSensor,
    .deleteDevice = coreActorDeleteDevice,
    .permitJoin = coreActorPermitJoin,
    .unlock = coreActorUnlock,
    .search = coreActorSearch,
    .makeRule = coreActorMakeRule,
    .setRule = coreActorSetRule,
    .deleteRule = coreActorDeleteRule,
    .makeSchedule = coreActorMakeSchedule,
    .setSchedule = coreActorSetSchedule,
    .deleteSchedule = coreActorDeleteSchedule,
    .makeResourceLink = coreActorMakeResourceLink,
    .setResourceLink = coreActorSetResourceLink,
    .deleteResourceLink = coreActorDeleteResourceLink,
    .setAlarmName = coreActorSetAlarmName,
    .setAlarmDelay = coreActorSetAlarmDelay,
    .setAlarmCode = coreActorSetAlarmCode,
    .armAlarm = coreActorArmAlarm,
    .putAlarmDevice = coreActorPutAlarmDevice,
    .removeAlarmDevice = coreActorRemoveAlarmDevice,
    .context = &s_coreActor,
};

DcStatus CoreActor_Init(DdfLoad *load, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms)
{
    ModelSink sink;
    DeviceSink deviceSink;
    ZclServerSink serverSink;
    GroupSink groupSink;
    ScheduleSink scheduleSink;
    RuleSink ruleSink;
    AlarmSink alarmSink;
    CoreDbSyncCalls dbCalls;
    CoreDbSources dbSources;

    Dc_memset(&s_coreActor, 0, sizeof(s_coreActor));
    deviceSink.request = coreActorRequest;
    deviceSink.event = coreActorOnDeviceEvent;
    deviceSink.context = 0;
    sink.event = coreActorOnEvent;
    sink.context = 0;
    Model_Init(&s_coreActor.model, &sink, atoms);
    Device_Init(&s_coreActor.devices, &s_coreActor.model, &deviceSink);
    serverSink.send = coreActorSendAnswer;
    serverSink.event = coreActorOnZclServerEvent;
    serverSink.nextSequence = coreActorNextSequence;
    serverSink.wallMs = coreActorWallMs;
    serverSink.utcOffset = coreActorUtcOffset;
    serverSink.aceArm = coreActorAceArm;
    serverSink.acePanel = coreActorAcePanel;
    serverSink.aceAlarm = coreActorAceAlarm;
    serverSink.context = 0;
    ZclServer_Init(&s_coreActor.zclServer, &s_coreActor.model, &serverSink);
    groupSink.send = coreActorSendAnswer;
    groupSink.nextSequence = coreActorNextSequence;
    groupSink.lightChanged = coreActorLightGroupsChanged;
    groupSink.groupMade = coreActorGroupChanged;
    groupSink.readBack = coreActorReadBack;
    groupSink.stateChanged = coreActorGroupStateChanged;
    groupSink.context = 0;
    Group_Init(&s_coreActor.groups, &s_coreActor.model, &groupSink);
    scheduleSink.act = coreActorRun;
    scheduleSink.offset = coreActorUtcOffset;
    scheduleSink.offsetContext = 0;
    scheduleSink.random = coreActorRandom;
    scheduleSink.context = 0;
    Schedules_Init(&s_coreActor.schedules, &scheduleSink);
    ruleSink.item = coreActorRuleItem;
    ruleSink.idOf = coreActorRuleIdOf;
    ruleSink.act = coreActorRun;
    ruleSink.offset = coreActorUtcOffset;
    ruleSink.offsetContext = 0;
    ruleSink.context = &s_coreActor.actionInputs.state;
    Rules_Init(&s_coreActor.rules, &ruleSink);
    alarmSink.hash = CoreAlarm_Hash;
    alarmSink.verify = CoreAlarm_Verify;
    alarmSink.changed = coreActorAlarmChanged;
    alarmSink.context = 0;
    Alarm_Init(&s_coreActor.alarm, &alarmSink);
    s_coreActor.actionInputs.state.model = &s_coreActor.model;
    s_coreActor.actionInputs.state.devices = &s_coreActor.devices;
    s_coreActor.actionInputs.state.rules = &s_coreActor.rules;
    s_coreActor.actionInputs.state.schedules = &s_coreActor.schedules;
    s_coreActor.actionInputs.state.alarm = &s_coreActor.alarm;
    s_coreActor.actionInputs.sink = &s_coreActorSink;
    if (load)
        Device_SetDdf(&s_coreActor.devices, load, ddfStatusMask);
    Device_SetCommands(&s_coreActor.devices, generic);
    dbCalls.submit = coreActorSubmit;
    dbCalls.context = 0;
    dbSources.model = &s_coreActor.model;
    dbSources.devices = &s_coreActor.devices;
    dbSources.rules = &s_coreActor.rules;
    dbSources.schedules = &s_coreActor.schedules;
    dbSources.alarm = &s_coreActor.alarm;
    CoreDbSync_Init(&s_coreActor.dbSync, &dbCalls, &dbSources);
    Model_SetWallClock(&s_coreActor.model, Pl_WallClockMs());
    AM_INIT_ACTOR(&s_coreActor.actor, RT_ACTOR_MODEL, coreActorOnMessage);
    return Rt_RegisterActor(&s_coreActor.actor, RT_QUEUE_CORE);
}
