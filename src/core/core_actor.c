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
#include "core_alarm.h"
#include "core_action.h"
#include "core_gateway.h"
#include "core_daylight.h"
#include "group.h"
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

#define CORE_ACTOR_TAG_LOAD 1
#define CORE_ACTOR_TAG_SAVE 2
#define CORE_ACTOR_TAG_DEVICE_DELETE 3
#define CORE_ACTOR_READ_BACK_MS 1000u      /* a group's lights read back this long after its transition */
#define CORE_ACTOR_DELETES_MAX 8           /* each delete queue's: rows that wait for the store, in turn */

/* What one save writes: a device's rows, when they are due, and its items due. */
typedef struct CoreActorSave
{
    int hasDevice;
    ModelKeptDevice device;
    ModelKeptItems items;
    int hasGroup;
    ModelGroup group;
    int hasScene;                   /* a scene's row to write, or to delete */
    ModelScene scene;
    int hasRule;                    /* a rule's row to write, or to delete */
    ModelKeepRuleRow ruleRow;
    char ruleName[RULE_NAME_MAX * 2 + 1];
    char ruleCreated[DC_TIME_TEXT_LENGTH + 1];
    char ruleEtag[33];
    char ruleLast[DC_TIME_TEXT_LENGTH + 1];
    char ruleOwner[RULE_OWNER_MAX];
    char ruleConditions[RULE_TEXT_MAX + 1];
    char ruleActions[RULE_TEXT_MAX + 1];
    int hasSchedule;                /* a schedule's row to write, or to delete */
    uint16_t scheduleId;
    uint8_t isScheduleDeleted;
    uint32_t scheduleLength;
    char scheduleText[SCHEDULE_TEXT_MAX];
    int hasResourceLink;            /* a resource link's row to write, or to delete */
    uint16_t resourceLinkId;
    uint8_t isResourceLinkDeleted;
    uint32_t resourceLinkLength;
    char resourceLinkText[MODEL_RESOURCELINK_TEXT_MAX];
    int hasAlarm;                   /* a row of the alarm system's */
    AlarmRow alarm;
    ModelKeepAlarmRow alarmRow;     /* its row, of alarm's texts */
    int hasVirtual;
    ModelKeptVirtualWrite virtual;
    uint16_t deleteSensor;          /* a sensor deleted alone, its row to delete; 0: none */
    uint64_t pinCoordinator;        /* the coordinator whose place to write, or to let go; 0: none */
    uint8_t isCoordinatorPinned;
    int32_t coordinatorPinX;
    int32_t coordinatorPinY;
} CoreActorSave;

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
    Schedules schedules;            /* legacy's schedules, fired on the core's deadline */
    Rules rules;                    /* legacy's rules, on the model's events and the core's deadline */
    AlarmSystem alarm;              /* deCONZ v2's alarm system 1, on the model's events and the core's deadline */
    uint8_t alarmPanel;             /* its panel status last logged */
    uint8_t groupOn[MODEL_GROUP_MAX];   /* a group's any_on (2) and all_on (4) last told its rules, 1 known */
    uint8_t isGroupSaveDue[MODEL_GROUP_MAX];
    DeviceGroupMember groupMembers[MODEL_REST_ID_MAX];  /* a group's lights, as its action is sent */
    uint32_t timerId;               /* the arming awaited; an expiry of another is late */
    int isArmed;
    uint32_t armedAtMs;
    uint32_t sendsFailed;
    StoreJob loadJob;
    StoreJob saveJob;
    StoreJob deviceDeleteJob;       /* one device's rows deleted, deviceDeletes[0]'s */
    uint64_t deviceDeletes[CORE_ACTOR_DELETES_MAX];
    uint32_t deviceDeleteCount;
    int isDeviceDeleting;           /* deviceDeleteJob is the store's */
    ModelKept kept;                 /* the load's, the store's until it answers */
    CoreActorSave lent;            /* the save's, likewise */
    int isLoading;                  /* the start is answered once the load is */
    uint16_t startTag;
    int isKeeping;                  /* the store took the load: devices are kept in this run */
    int isSaving;
    uint8_t isSaveDue[MODEL_DEVICE_MAX];
    uint8_t isItemsDue[MODEL_DEVICE_MAX];   /* an item of it changed */
    uint64_t pinDueCoordinator;     /* the coordinator whose place changed; 0: none */
    int isRestored;                 /* the kept devices and sensors restored: the Daylight sensor may be made */
    uint32_t daylightAtMs;          /* the Daylight sensor's next reckoning (core_daylight.h) */
    uint32_t sensorDeleteCount;
    uint16_t sensorDeletes[CORE_ACTOR_DELETES_MAX];    /* sensors deleted alone, virtual or a device's */
    int isFlushing;                 /* stopping: every item due is kept before the stop is reported */
    uint16_t stopTag;
    uint32_t saves;
    uint32_t savesFailed;
    CoreLogRefusals logged;
    CoreActorWatch watch;          /* 0: none */
    void *watchContext;
    CoreActorModelWatch modelWatch; /* 0: none */
    void *modelWatchContext;
    CoreActorApsWatch apsWatch;    /* 0: none */
    CoreActorAlarmWatch alarmWatch; /* 0: none */
    void *alarmWatchContext;
    void *apsWatchContext;
    int isApsWanted;
    CoreApsRequests apsRequests;   /* the APS requests sent while wanted, their confirms awaited */
    uint8_t permitOnUp;             /* --permit-join's seconds, opened by the network as it comes up */
    int isPermitting;               /* joining open, until permitUntilMs */
    uint32_t permitUntilMs;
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
        s_coreActor.isSaveDue[device - s_coreActor.model.devices] = 1;
}

static void coreActorArm(uint32_t nowMs);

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

static void coreActorRuleValue(const ModelItem *item, RuleItem *out)
{
    out->isSet = item->isSet;
    out->number = item->number;
    out->setAtS = item->setAtS;
    out->changedAtS = item->changedAtS;
}

/* the rules' item reader: a sensor's, a light's, a group's state */
static int coreActorRuleItem(void *context, const RuleItemRef *ref, RuleItem *out)
{
    const ModelVirtual *virtual;
    const ModelDevice *device;
    const ModelItem *item = 0;
    const ModelItem *on = 0;
    DcAtom atom;
    uint32_t resource = 0;
    uint32_t i;
    int anyOn;
    int allOn;
    uint16_t address = ref->id;
    ModelRestKind kind = MODEL_REST_KIND_SENSORS;

    (void)context;
    Dc_memset(out, 0, sizeof(*out));

    if (ref->resource == RULE_RESOURCE_GROUP)
    {
        if (ref->id == 0)
            address = s_coreActor.model.groups.allAddress;

        if (!Group_State(&s_coreActor.model, address, &anyOn, &allOn))
            return 0;

        if (!Dc_streq(ref->name, "state/any_on") && !Dc_streq(ref->name, "state/all_on"))
            return 1;

        out->hasItem = 1;
        out->isSet = 1;
        out->number = anyOn;

        if (Dc_streq(ref->name, "state/all_on"))
            out->number = allOn;

        return 1;
    }

    if (ref->resource == RULE_RESOURCE_LIGHT)
        kind = MODEL_REST_KIND_LIGHTS;

    device = Model_ByRestId(&s_coreActor.model, kind, ref->id, &resource);

    virtual = 0;

    if (device)
    {
        item = Model_Value(&s_coreActor.model, Model_ItemOf(&s_coreActor.model, device, resource, ref->name));
        on = Model_Value(&s_coreActor.model, Model_ItemOf(&s_coreActor.model, device, resource, "config/on"));
    }
    else if (ref->resource == RULE_RESOURCE_SENSOR)
    {
        virtual = ModelVirtuals_ById(&s_coreActor.model.virtuals, ref->id);

        for (i = 0; virtual && i < virtual->itemCount; i++)
        {
            atom = virtual->items[i].def->name;

            if (Dc_streq(DcAtoms_Text(s_coreActor.model.atoms, atom).text, ref->name))
                item = &virtual->items[i];

            if (Dc_streq(DcAtoms_Text(s_coreActor.model.atoms, atom).text, "config/on"))
                on = &virtual->items[i];
        }
    }

    /* the resource there, its item not: the condition does not hold, the rule left as it is */
    if (!device && !virtual)
        return 0;

    if (!item)
        return 1;

    out->hasItem = 1;
    coreActorRuleValue(item, out);

    /* legacy's: a sensor switched off holds no condition but of its config/on */
    if (ref->resource == RULE_RESOURCE_SENSOR && on && on != item && on->isSet && on->number == 0)
        out->isSensorOff = 1;

    return 1;
}

/* the rules' uniqueid reader: the REST id of the sensor or light that has it */
static uint16_t coreActorRuleIdOf(void *context, uint8_t resource, const char *uniqueId)
{
    const ModelRestIds *ids = &s_coreActor.model.sensors;
    const ModelRestId *entry;
    uint64_t ieee;
    uint8_t endpoint;
    uint16_t cluster;
    int hasCluster;
    uint32_t i;

    (void)context;

    if (resource == RULE_RESOURCE_LIGHT)
        ids = &s_coreActor.model.lights;

    if (ModelUid_ParseSubDevice(uniqueId, &ieee, &endpoint, &hasCluster, &cluster) != DC_OK)
        return 0;

    for (i = 0; i < ids->count; i++)
    {
        entry = &ids->entries[i];

        if (entry->ieee == ieee && entry->endpoint == endpoint && entry->hasCluster == (uint8_t)(hasCluster != 0) &&
            (!hasCluster || entry->cluster == cluster))
            return entry->id;
    }

    return 0;
}

/* An item set told the rules it triggers; a light's, its groups' any_on and all_on when they
   changed. */
static void coreActorRuleEvent(const ModelEvent *event)
{
    RuleItemRef ref;
    const ModelRestId *light;
    DcStr name = DcAtoms_Text(s_coreActor.model.atoms, event->item->def->name);
    int64_t nowS = (int64_t)(Pl_WallClockMs() / 1000u);
    int64_t atS;
    uint32_t g;
    uint32_t j;
    int anyOn;
    int allOn;
    uint8_t told;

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

    /* a light's on or reachable: each group it is in, its state told when it changed */
    light = 0;

    if (ref.resource == RULE_RESOURCE_LIGHT && (Dc_streq(ref.name, "state/on") || Dc_streq(ref.name, "state/reachable")))
        light = ModelRestIds_ById(&s_coreActor.model.lights, ref.id);

    for (j = 0; light && j < light->groupCount; j++)
    {
        const ModelGroup *row = ModelGroups_ByAddress(&s_coreActor.model.groups, light->groups[j]);

        if (!row || !Group_State(&s_coreActor.model, light->groups[j], &anyOn, &allOn))
            continue;

        g = (uint32_t)(row - s_coreActor.model.groups.groups);

        told = s_coreActor.groupOn[g];
        s_coreActor.groupOn[g] = (uint8_t)(1 | (anyOn << 1) | (allOn << 2));
        Dc_memset(&ref, 0, sizeof(ref));
        ref.resource = RULE_RESOURCE_GROUP;
        ref.id = light->groups[j];

        if (light->groups[j] == s_coreActor.model.groups.allAddress)
            ref.id = 0;

        if ((told & 1) == 0 || ((told >> 1) & 1) != anyOn)
        {
            Dc_memcpy(ref.name, "state/any_on", 13);
            Rules_OnItem(&s_coreActor.rules, &ref, anyOn, (told >> 1) & 1, nowS);
        }

        if ((told & 1) == 0 || ((told >> 2) & 1) != allOn)
        {
            Dc_memcpy(ref.name, "state/all_on", 13);
            Rules_OnItem(&s_coreActor.rules, &ref, allOn, (told >> 2) & 1, nowS);
        }
    }

    /* a rule to fire: the core's turn, after this message */
    if (Rules_NextDeadline(&s_coreActor.rules, nowS, &atS) && atS <= nowS)
        coreActorArm(coreActorNowMs());
}

/* a rule's row into the save job, its texts copied */
static void coreActorRuleRow(CoreActorSave *save, const Rule *rule)
{
    ModelKeepRuleRow *row = &save->ruleRow;
    DcStr conditions = Rules_Conditions(&s_coreActor.rules, rule);
    DcStr actions = Rules_Actions(&s_coreActor.rules, rule);

    Dc_memset(row, 0, sizeof(*row));
    Dc_memcpy(save->ruleName, rule->name, sizeof(save->ruleName));
    Dc_memcpy(save->ruleCreated, rule->created, sizeof(save->ruleCreated));
    Dc_memcpy(save->ruleEtag, rule->etag, sizeof(save->ruleEtag));
    Dc_memcpy(save->ruleOwner, rule->owner, sizeof(save->ruleOwner));
    Dc_memcpy(save->ruleConditions, conditions.text, conditions.length);
    save->ruleConditions[conditions.length] = '\0';
    Dc_memcpy(save->ruleActions, actions.text, actions.length);
    save->ruleActions[actions.length] = '\0';
    Dc_memcpy(save->ruleLast, "none", 5);

    if (rule->lastTriggeredS != 0)
        DcTime_UtcText((uint64_t)rule->lastTriggeredS * 1000u, save->ruleLast);

    row->id = rule->id;
    row->isDeleted = rule->isDeleted;
    row->isNew = rule->isNew;
    row->name = save->ruleName;
    row->created = save->ruleCreated;
    row->etag = save->ruleEtag;
    row->lastTriggered = save->ruleLast;
    row->owner = save->ruleOwner;
    row->status = "enabled";

    if (!rule->isEnabled)
        row->status = "disabled";

    row->timesTriggered = rule->timesTriggered;
    row->periodicMs = rule->periodicMs;
    row->actions = save->ruleActions;
    row->conditions = save->ruleConditions;
    save->hasRule = 1;
}

/* legacy's rules rows taken back, their owner never read */
static void coreActorRestoreRules(void)
{
    const ModelKeptRules *kept = &s_coreActor.kept.rules;
    const ModelKeptRule *row;
    uint32_t i;

    for (i = 0; i < kept->count; i++)
    {
        row = &kept->rows[i];
        (void)Rules_Restore(&s_coreActor.rules, row->id, DcStr_Bounded(row->name, sizeof(row->name)),
                            DcStr_Bounded(row->created, sizeof(row->created)),
                            DcStr_Bounded(row->status, sizeof(row->status)), row->periodicMs, row->timesTriggered,
                            DcStr_Make(kept->pool + row->conditionsAt, row->conditionsLength),
                            DcStr_Make(kept->pool + row->actionsAt, row->actionsLength));
    }
}

const ApiWriteInputs *CoreActor_ActionInputs(void)
{
    return &s_coreActor.actionInputs;
}

const Rules *CoreActor_Rules(void)
{
    return &s_coreActor.rules;
}

uint16_t CoreActor_MakeRule(const RuleInput *input, DcStr owner)
{
    uint16_t id = Rules_Make(&s_coreActor.rules, input, owner, (int64_t)(Pl_WallClockMs() / 1000u));

    coreActorArm(coreActorNowMs());
    return id;
}

int CoreActor_SetRule(uint16_t id, const RuleInput *input)
{
    int isSet = Rules_Set(&s_coreActor.rules, id, input, (int64_t)(Pl_WallClockMs() / 1000u));

    coreActorArm(coreActorNowMs());
    return isSet;
}

int CoreActor_DeleteRule(uint16_t id)
{
    int isDeleted = Rules_Delete(&s_coreActor.rules, id);

    coreActorArm(coreActorNowMs());
    return isDeleted;
}

/* legacy's schedules rows taken back, their times from now */
static void coreActorRestoreSchedules(void)
{
    const ModelKeptSchedules *kept = &s_coreActor.kept.schedules;
    int64_t nowS = (int64_t)(Pl_WallClockMs() / 1000u);
    DcStr row;
    uint32_t i;

    for (i = 0; i < kept->count; i++)
    {
        row = DcStr_Make(kept->pool + kept->at[i], kept->length[i]);
        (void)Schedules_Restore(&s_coreActor.schedules, kept->ids[i], row, nowS);
    }
}

/* deCONZ v2's resourcelinks rows taken back, every id the table holds kept from being given */
static void coreActorRestoreResourceLinks(void)
{
    const ModelKeptResourceLinks *kept = &s_coreActor.kept.resourceLinks;
    uint32_t i;

    ModelResourceLinks_HoldIds(&s_coreActor.model.resourceLinks, kept->held);

    for (i = 0; i < kept->count; i++)
        (void)ModelResourceLinks_Restore(&s_coreActor.model.resourceLinks, kept->ids[i],
                                         DcStr_Make(kept->pool + kept->at[i], kept->length[i]));
}

uint16_t CoreActor_MakeResourceLink(const ModelResourceLinkInput *input, DcStr owner,
                                    ModelResourceLinkRefusal *refusal)
{
    uint16_t id = ModelResourceLinks_Make(&s_coreActor.model.resourceLinks, input, owner, refusal);

    coreActorArm(coreActorNowMs());
    return id;
}

ModelResourceLinkRefusal CoreActor_SetResourceLink(uint16_t id, const ModelResourceLinkInput *input)
{
    ModelResourceLinkRefusal refusal = ModelResourceLinks_Set(&s_coreActor.model.resourceLinks, id, input);

    coreActorArm(coreActorNowMs());
    return refusal;
}

int CoreActor_DeleteResourceLink(uint16_t id)
{
    int isDeleted = ModelResourceLinks_Delete(&s_coreActor.model.resourceLinks, id);

    coreActorArm(coreActorNowMs());
    return isDeleted;
}

DC_STATIC_ASSERT(core_alarm_hash, ALARM_HASH_MAX < MODEL_KEEP_ALARM_CODE_MAX);
DC_STATIC_ASSERT(core_alarm_uniqueid, ALARM_UNIQUEID_MAX < MODEL_KEEP_ALARM_UNIQUEID_MAX);
DC_STATIC_ASSERT(core_alarm_devices, ALARM_DEVICES_MAX == MODEL_KEEP_ALARM_DEVICES_MAX);

/* deCONZ v2's alarm system 1 taken back from its rows, or made where it has none, and begun; made
   and never written when nothing is kept in this run. The kept code's hash forgotten once the
   system holds it; rows not taken back logged. */
static void coreActorRestoreAlarm(int isKept, uint32_t nowMs)
{
    ModelKeptAlarm *kept = &s_coreActor.kept.alarm;
    AlarmStart start = ALARM_START_UNKEPT;
    uint32_t unread = kept->dropped;
    DcLogLine line;
    uint64_t ieee;
    uint32_t i;

    for (i = 0; isKept && i < kept->itemCount; i++)
        (void)Alarm_RestoreItem(&s_coreActor.alarm, DcStr_Bounded(kept->items[i].suffix, sizeof(kept->items[i].suffix)),
                                DcStr_Make(kept->items[i].value, kept->items[i].valueLength));

    for (i = 0; isKept && i < kept->deviceCount; i++)
    {
        if (ModelUid_DeviceOf(DcStr_Bounded(kept->devices[i].uniqueId, sizeof(kept->devices[i].uniqueId)), &ieee) ==
            DC_OK)
            (void)Alarm_RestoreDevice(&s_coreActor.alarm,
                                      DcStr_Bounded(kept->devices[i].uniqueId, sizeof(kept->devices[i].uniqueId)), ieee,
                                      kept->devices[i].flags);
        else
            unread++;
    }

    if (isKept && kept->codeLength > 0 && !Alarm_RestoreCode(&s_coreActor.alarm, DcStr_Make(kept->code, kept->codeLength)))
        unread++;

    Dc_memset(kept->code, 0, sizeof(kept->code));

    if (isKept && kept->itemCount > 0)
        start = ALARM_START_KEPT;
    else if (isKept)
        start = ALARM_START_NEW;

    Alarm_Start(&s_coreActor.alarm, start, nowMs);
    s_coreActor.alarmPanel = Alarm_Panel(&s_coreActor.alarm);
    unread += s_coreActor.alarm.stats.unreadable;

    if (unread > 0)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "alarm system 1: rows not taken back: ");
        U_sstream_put_ulonglong(&line.ss, unread);
        DcLog_LineEnd(&line);
    }

    if (start == ALARM_START_UNKEPT)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: made as new, not kept in this run");
}

/* The alarm system's panel status and seconds left mirrored onto each keypad added to it, its
   items set as the keypad's own, as deCONZ v2's mirrorKeypadAlarmSystemState sets them; no frame is
   sent. A keypad of neither item is left alone. */
static void coreActorAlarmMirror(void)
{
    const AlarmSystem *alarm = &s_coreActor.alarm;
    const AlarmDevice *keypad;
    ModelRestObject object;
    ModelValue panel;
    ModelValue seconds;
    uint16_t id;
    uint32_t i;

    Dc_memset(&panel, 0, sizeof(panel));
    Dc_memset(&seconds, 0, sizeof(seconds));
    panel.kind = MODEL_VALUE_STRING;
    panel.text = DcStr_Bounded(Alarm_PanelName(Alarm_Panel(alarm)), 16);
    seconds.kind = MODEL_VALUE_NUMBER;
    seconds.number = Alarm_SecondsShown(alarm);

    for (i = 0; i < ALARM_DEVICES_MAX; i++)
    {
        keypad = &alarm->devices[i];

        if (keypad->ieee == 0 || keypad->isDeleted || (keypad->flags & ALARM_FLAG_KEYPAD) == 0)
            continue;

        id = Model_RestIdOf(&s_coreActor.model, MODEL_REST_KIND_SENSORS,
                            DcStr_Make(keypad->uniqueId, keypad->uniqueIdLength));

        if (id == 0 || !Model_SensorOf(&s_coreActor.model, id, &object) || !object.device)
            continue;

        (void)CoreActor_SetItem(object.device->ieee, object.resource, "state/panel", &panel);
        (void)CoreActor_SetItem(object.device->ieee, object.resource, "state/seconds_remaining", &seconds);
    }
}

/* a keypad's state/action set to text, as deCONZ v2 sets its ZHAAncillaryControl's of the
   endpoint the command came from */
static void coreActorAceAction(const ModelDevice *device, uint8_t endpoint, const char *text)
{
    const ModelResource *resource;
    ModelValue value;
    uint32_t i;

    Dc_memset(&value, 0, sizeof(value));
    value.kind = MODEL_VALUE_STRING;
    value.text = DcStr_Bounded(text, 24);

    for (i = 0; i < device->resourceCount && device->firstResource + i < MODEL_RESOURCE_MAX; i++)
    {
        resource = &s_coreActor.model.resources[device->firstResource + i];

        if (resource->endpoint == endpoint && !resource->isLight)
            (void)CoreActor_SetItem(device->ieee, i, "state/action", &value);
    }
}

/* zcl_server's: a keypad's Arm, by the alarm system */
static uint8_t coreActorAceArm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t mode, DcStr code,
                               int isWhole)
{
    uint32_t nowMs = coreActorNowMs();
    uint8_t answer = ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE;

    (void)context;

    if (isWhole)
        answer = Alarm_KeypadArm(&s_coreActor.alarm, device->ieee, (AlarmMode)mode, code, nowMs);

    if (answer == ZCL_IAS_ACE_ARM_NOTIFICATION_INVALID_ARM_DISARM_CODE)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: a keypad's arm refused, its code not the system's");
    else if (answer == ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a keypad's arm answered not ready: it is in no alarm system");

    coreActorAceAction(device, endpoint, Alarm_ArmResponseName(answer));
    coreActorArm(nowMs);
    return answer;
}

/* zcl_server's: a keypad's Get Panel Status, by the alarm system */
static int coreActorAcePanel(void *context, const ModelDevice *device, uint8_t *status, uint8_t *seconds)
{
    (void)context;
    return Alarm_KeypadPanel(&s_coreActor.alarm, device->ieee, status, seconds);
}

/* zcl_server's: a keypad's Emergency, Fire or Panic, its state/action, and a trigger of the alarm
   system as any other device's, where deCONZ v2 also takes an Arm night or away for one */
static void coreActorAceAlarm(void *context, const ModelDevice *device, uint8_t endpoint, uint8_t command)
{
    static const char *const names[] = { "emergency", "fire", "panic" };
    uint32_t nowMs = coreActorNowMs();

    (void)context;
    coreActorAceAction(device, endpoint, names[(command - ZCL_CMD_IAS_ACE_EMERGENCY) % 3u]);
    Alarm_Trigger(&s_coreActor.alarm, device->ieee, nowMs);
    coreActorArm(nowMs);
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

/* the alarm system's parts changed: its events, its keypads' mirror, and its panel status logged
   when it moved */
static void coreActorAlarmChanged(void *context, uint8_t parts)
{
    uint8_t panel = Alarm_Panel(&s_coreActor.alarm);
    DcLogLine line;

    (void)context;

    if ((parts & ALARM_PART_STATE) != 0)
        coreActorAlarmMirror();

    if (panel != s_coreActor.alarmPanel)
    {
        s_coreActor.alarmPanel = panel;
        DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "alarm system 1 ");
        U_sstream_put_str(&line.ss, Alarm_PanelName(panel));
        DcLog_LineEnd(&line);
    }

    if (s_coreActor.alarmWatch)
        s_coreActor.alarmWatch(s_coreActor.alarmWatchContext, parts);
}

const AlarmSystem *CoreActor_Alarm(void)
{
    return &s_coreActor.alarm;
}

int CoreActor_SetAlarmName(DcStr name)
{
    int isSet = Alarm_SetName(&s_coreActor.alarm, name);

    coreActorArm(coreActorNowMs());
    return isSet;
}

void CoreActor_SetAlarmDelay(AlarmDelay delay, uint8_t seconds)
{
    Alarm_SetDelay(&s_coreActor.alarm, delay, seconds);
    coreActorArm(coreActorNowMs());
}

AlarmRefusal CoreActor_SetAlarmCode(DcStr code)
{
    AlarmRefusal refusal = Alarm_SetCode(&s_coreActor.alarm, code);

    if (refusal != ALARM_REFUSED_NONE)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: its code not set, no OpenSSL hashed it");

    coreActorArm(coreActorNowMs());
    return refusal;
}

AlarmRefusal CoreActor_ArmAlarm(AlarmMode mode, DcStr code)
{
    uint32_t nowMs = coreActorNowMs();
    AlarmRefusal refusal = Alarm_Arm(&s_coreActor.alarm, mode, code, nowMs);

    if (refusal != ALARM_REFUSED_NONE)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: an arm refused, its code not the system's");

    coreActorArm(nowMs);
    return refusal;
}

AlarmRefusal CoreActor_PutAlarmDevice(DcStr uniqueId, uint64_t ieee, uint32_t flags)
{
    AlarmRefusal refusal = Alarm_PutDevice(&s_coreActor.alarm, uniqueId, ieee, flags);

    if (refusal == ALARM_REFUSED_FULL)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: a device refused, its devices full");
    else if (refusal == ALARM_REFUSED_TOO_LONG)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: a device refused, its uniqueid too long");

    coreActorArm(coreActorNowMs());
    return refusal;
}

int CoreActor_RemoveAlarmDevice(uint64_t ieee)
{
    int isRemoved = Alarm_RemoveDevice(&s_coreActor.alarm, ieee);

    coreActorArm(coreActorNowMs());
    return isRemoved;
}

void CoreActor_WatchAlarm(CoreActorAlarmWatch watch, void *context)
{
    s_coreActor.alarmWatch = watch;
    s_coreActor.alarmWatchContext = context;
}

const Schedules *CoreActor_Schedules(void)
{
    return &s_coreActor.schedules;
}

uint16_t CoreActor_MakeSchedule(DcStr body, ScheduleFault *fault)
{
    uint16_t id = Schedules_Make(&s_coreActor.schedules, body, (int64_t)(Pl_WallClockMs() / 1000u), fault);

    coreActorArm(coreActorNowMs());
    return id;
}

int CoreActor_SetSchedule(uint16_t id, DcStr body, ScheduleSetResult *out)
{
    int isFound = Schedules_Set(&s_coreActor.schedules, id, body, (int64_t)(Pl_WallClockMs() / 1000u), out);

    coreActorArm(coreActorNowMs());
    return isFound;
}

int CoreActor_DeleteSchedule(uint16_t id)
{
    int isDeleted = Schedules_Delete(&s_coreActor.schedules, id);

    coreActorArm(coreActorNowMs());
    return isDeleted;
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
    uint32_t i;

    (void)context;

    for (i = 0; i < s_coreActor.model.groups.count; i++)
    {
        if (s_coreActor.model.groups.groups[i].address == address)
            s_coreActor.isGroupSaveDue[i] = 1;
    }
}

/* What the store is to keep of a device, written once no other save is with the store. */
static void coreActorSaveDue(const ModelDevice *device, int isItems, int isDevice)
{
    if (isItems)
        s_coreActor.isItemsDue[device - s_coreActor.model.devices] = 1;

    if (isDevice)
        s_coreActor.isSaveDue[device - s_coreActor.model.devices] = 1;
}

static void coreActorArm(uint32_t nowMs);
static void coreActorRuleEvent(const ModelEvent *event);

static void coreActorOnEvent(void *context, const ModelEvent *event)
{
    int isItem = event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED;

    (void)context;

    if (s_coreActor.modelWatch)
        s_coreActor.modelWatch(s_coreActor.modelWatchContext, event);

    if (isItem && s_coreActor.isRestored)
        coreActorRuleEvent(event);

    if (isItem && s_coreActor.alarm.isStarted)
        coreActorAlarmEvent(event, coreActorNowMs());

    /* a device deleted is not saved again: its rows are being deleted; a light's or a sensor's
       new name is its nodes or sensors row's, which the device's save writes */
    if (event->device && event->type != MODEL_EVENT_DELETED)
        coreActorSaveDue(event->device, isItem,
                         event->type == MODEL_EVENT_RESOURCES || event->type == MODEL_EVENT_ADDRESS ||
                             event->type == MODEL_EVENT_OTA_VERSION ||
                             (event->type == MODEL_EVENT_ITEM_CHANGED && event->item &&
                              event->item->def->name == s_coreActor.model.names.name));

    /* a DDF the event's match compiled or refused is told before the device's line */
    CoreLog_Compiles(s_coreActor.devices.ddfLoad, &s_coreActor.logged);
    CoreLog_ModelEvent(&s_coreActor.devices, event);
}

static void coreActorOnDeviceEvent(void *context, const DeviceEvent *event)
{
    (void)context;

    if (event->device)
        coreActorSaveDue(event->device, 0,
                         event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_ANNOUNCED);

    /* a sensor a client deleted alone comes back with a new id as its device announces again */
    if (event->device && event->type == DEVICE_EVENT_ANNOUNCED &&
        Model_UnhideSensors(&s_coreActor.model, Model_ByIeee(&s_coreActor.model, event->device->ieee)) > 0)
        coreActorSaveDue(event->device, 0, 1);

    /* a zone's enrolment moved on, as legacy's when a sensor is probed and when its bindings are checked */
    if (event->device && (event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_BINDINGS_CHECKED))
        ZclServer_Enroll(&s_coreActor.zclServer, event->device, coreActorNowMs());

    if (s_coreActor.watch)
        s_coreActor.watch(s_coreActor.watchContext, event);

    CoreLog_Compiles(s_coreActor.devices.ddfLoad, &s_coreActor.logged);
    CoreLog_DeviceEvent(&s_coreActor.devices, event);
}

static DcStatus coreActorRequest(void *context, const NetDataRequest *request)
{
    struct am_message *msg;

    (void)context;

    if (s_coreActor.isApsWanted && s_coreActor.apsWatch)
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
static void coreActorArm(uint32_t nowMs)
{
    uint32_t atMs;
    uint32_t inMs = 0;
    uint32_t groupAtMs;
    int64_t scheduleAtS;
    int hasDeadline = Device_NextDeadline(&s_coreActor.devices, nowMs, &atMs);

    /* the group behaviour's next command among the deadlines */
    if (s_coreActor.isRestored && Group_NextDeadline(&s_coreActor.groups, nowMs, &groupAtMs) &&
        (!hasDeadline || (int32_t)(groupAtMs - atMs) < 0))
    {
        atMs = groupAtMs;
        hasDeadline = 1;
    }

    /* the next schedule due among the deadlines, its wall time as the monotonic one */
    if (s_coreActor.isRestored && Schedules_NextDeadline(&s_coreActor.schedules, &scheduleAtS))
    {
        int64_t inS = scheduleAtS - (int64_t)(Pl_WallClockMs() / 1000u);
        uint32_t scheduleAtMs = nowMs;

        if (inS > 0)
            scheduleAtMs = nowMs + (uint32_t)(inS * 1000);

        if (inS > 86400)
            scheduleAtMs = nowMs + 86400000u;

        if (!hasDeadline || (int32_t)(scheduleAtMs - atMs) < 0)
        {
            atMs = scheduleAtMs;
            hasDeadline = 1;
        }
    }

    /* a rule pending, or the tick of the rules that wait on time */
    if (s_coreActor.isRestored &&
        Rules_NextDeadline(&s_coreActor.rules, (int64_t)(Pl_WallClockMs() / 1000u), &scheduleAtS))
    {
        uint32_t ruleAtMs = nowMs;

        if (scheduleAtS > (int64_t)(Pl_WallClockMs() / 1000u))
            ruleAtMs = nowMs + 1000u;

        if (!hasDeadline || (int32_t)(ruleAtMs - atMs) < 0)
        {
            atMs = ruleAtMs;
            hasDeadline = 1;
        }
    }

    /* the alarm system's next second among the deadlines */
    if (s_coreActor.alarm.isStarted && Alarm_NextDeadline(&s_coreActor.alarm, &groupAtMs) &&
        (!hasDeadline || (int32_t)(groupAtMs - atMs) < 0))
    {
        atMs = groupAtMs;
        hasDeadline = 1;
    }

    /* the Daylight sensor's reckoning among the deadlines */
    if (s_coreActor.isRestored && (!hasDeadline || (int32_t)(s_coreActor.daylightAtMs - atMs) < 0))
    {
        atMs = s_coreActor.daylightAtMs;
        hasDeadline = 1;
    }

    if (!hasDeadline)
    {
        if (s_coreActor.isArmed)
            Timer_Stop(RT_ACTOR_MODEL, s_coreActor.timerId);

        s_coreActor.isArmed = 0;
        return;
    }

    if (s_coreActor.isArmed && s_coreActor.armedAtMs == atMs)
        return;

    if ((int32_t)(atMs - nowMs) > 0)
        inMs = atMs - nowMs;

    s_coreActor.timerId++;
    s_coreActor.armedAtMs = atMs;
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
    NetLeft left;
    NetInfo info;
    uint64_t coordinator;
    DcStatus status = DC_OK;

    if (msg->id == NET_M_DATA_INDICATION)
    {
        status = NetMsg_GetDataIndication(msg, &indication);

        if (status == DC_OK && s_coreActor.isApsWanted && s_coreActor.apsWatch)
        {
            CoreAps_Indication(&indication, nowMs, &aps);
            s_coreActor.apsWatch(s_coreActor.apsWatchContext, &aps);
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

        if (status == DC_OK && s_coreActor.isApsWanted && s_coreActor.apsWatch &&
            CoreAps_Confirm(&s_coreActor.apsRequests, &confirm, &aps))
            s_coreActor.apsWatch(s_coreActor.apsWatchContext, &aps);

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

            /* legacy moves a zone's enrolment on a poll while a search is open */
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

        /* the network opens joining for --permit-join's seconds as it comes up */
        if (status == DC_OK && info.state == NET_STATE_UP && s_coreActor.permitOnUp != 0)
        {
            s_coreActor.isPermitting = 1;
            s_coreActor.permitUntilMs = nowMs + (uint32_t)s_coreActor.permitOnUp * 1000u;
            s_coreActor.permitOnUp = 0;
        }
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    if (status != DC_OK)
        return AM_CB_STATUS_INVALID;

    return AM_CB_STATUS_OK;
}

static DcStatus coreActorLoadJob(SqlDb *db, void *context)
{
    return ModelKeep_Read(db, (ModelKept *)context);
}

static DcStatus coreActorDeviceDeleteJob(SqlDb *db, void *context)
{
    return ModelKeep_Delete(db, *(const uint64_t *)context);
}

/* The next deleted device's rows to the store, one at a time. */
static void coreActorDeviceDeleteNext(void)
{
    if (s_coreActor.isDeviceDeleting || s_coreActor.deviceDeleteCount == 0 || !s_coreActor.isKeeping)
        return;

    s_coreActor.deviceDeleteJob.context = &s_coreActor.deviceDeletes[0];

    if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_DEVICE_DELETE, &s_coreActor.deviceDeleteJob) == DC_OK)
        s_coreActor.isDeviceDeleting = 1;
}

static DcStatus coreActorSaveJob(SqlDb *db, void *context)
{
    const CoreActorSave *save = (const CoreActorSave *)context;
    DcStatus status = DC_OK;

    if (save->hasDevice)
        status = ModelKeep_Write(db, &save->device);

    if (status == DC_OK && (save->items.count > 0 || save->items.ownCount > 0))
        status = ModelKeep_WriteItems(db, &save->items);

    if (status == DC_OK && save->hasGroup)
        status = ModelKeep_WriteGroupRow(db, &save->group);

    if (status == DC_OK && save->hasScene)
        status = ModelKeep_WriteScene(db, &save->scene);

    if (status == DC_OK && save->hasRule)
        status = ModelKeep_WriteRule(db, &save->ruleRow);

    if (status == DC_OK && save->hasSchedule)
        status = ModelKeep_WriteSchedule(db, save->scheduleId, save->scheduleText, save->scheduleLength,
                                         save->isScheduleDeleted);

    if (status == DC_OK && save->hasResourceLink)
        status = ModelKeep_WriteResourceLink(db, save->resourceLinkId,
                                             DcStr_Make(save->resourceLinkText, save->resourceLinkLength),
                                             save->isResourceLinkDeleted);

    if (status == DC_OK && save->hasAlarm)
        status = ModelKeep_WriteAlarm(db, &save->alarmRow);

    if (status == DC_OK && save->hasVirtual)
        status = ModelKeep_WriteVirtual(db, &save->virtual);

    if (status == DC_OK && save->deleteSensor != 0)
        status = ModelKeep_DeleteSensor(db, save->deleteSensor);

    if (status == DC_OK && save->pinCoordinator != 0)
        status = ModelKeep_WriteCoordinatorPin(db, save->pinCoordinator, save->isCoordinatorPinned,
                                               save->coordinatorPinX, save->coordinatorPinY);

    return status;
}

/* a rule's row, 1 when one was due; a deleted one's entry freed once its delete is with the store */
static int coreActorSaveRule(CoreActorSave *save)
{
    Rule *rule;
    uint32_t i;

    for (i = 0; i < RULE_MAX; i++)
    {
        rule = &s_coreActor.rules.entries[i];

        if (rule->id == 0 || !rule->isSaveDue)
            continue;

        coreActorRuleRow(save, rule);

        if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
        {
            Rules_Saved(&s_coreActor.rules, rule);
            s_coreActor.isSaving = 1;
        }

        return 1;
    }

    return 0;
}

/* a schedule's row, 1 when one was due; a deleted one's entry freed once its delete is with the store */
static int coreActorSaveSchedule(CoreActorSave *save)
{
    Schedule *schedule;
    DcStr text;
    uint32_t i;

    for (i = 0; i < SCHEDULE_MAX; i++)
    {
        schedule = &s_coreActor.schedules.entries[i];

        if (schedule->id == 0 || !schedule->isSaveDue)
            continue;

        text = Schedules_Text(&s_coreActor.schedules, schedule);
        save->scheduleId = schedule->id;
        save->isScheduleDeleted = schedule->isDeleted;
        save->scheduleLength = text.length;
        Dc_memcpy(save->scheduleText, text.text, text.length);
        save->hasSchedule = 1;

        if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
        {
            Schedules_Saved(&s_coreActor.schedules, schedule);
            s_coreActor.isSaving = 1;
        }

        return 1;
    }

    return 0;
}

/* a resource link's row, 1 when one was due; a deleted one's entry freed once its delete is with the
   store */
static int coreActorSaveResourceLink(CoreActorSave *save)
{
    ModelResourceLinks *links = &s_coreActor.model.resourceLinks;
    ModelResourceLink *link;
    DcStr text;
    uint32_t i;

    for (i = 0; i < MODEL_RESOURCELINKS_MAX; i++)
    {
        link = &links->entries[i];

        if (link->id == 0 || !link->isSaveDue)
            continue;

        text = ModelResourceLinks_Text(links, link);
        save->resourceLinkId = link->id;
        save->isResourceLinkDeleted = link->isDeleted;
        save->resourceLinkLength = text.length;
        Dc_memcpy(save->resourceLinkText, text.text, text.length);
        save->hasResourceLink = 1;

        if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
        {
            ModelResourceLinks_Saved(link);
            s_coreActor.isSaving = 1;
        }

        return 1;
    }

    return 0;
}

/* a row of the alarm system's, 1 when one was due */
static int coreActorSaveAlarm(CoreActorSave *save)
{
    static const uint8_t kinds[] = { 0, MODEL_KEEP_ALARM_SYSTEM, MODEL_KEEP_ALARM_ITEM, MODEL_KEEP_ALARM_CODE,
                                     MODEL_KEEP_ALARM_DEVICE, MODEL_KEEP_ALARM_DEVICE_DELETED };

    if (!Alarm_NextRow(&s_coreActor.alarm, &save->alarm) || save->alarm.kind >= sizeof(kinds))
        return 0;

    save->alarmRow.kind = kinds[save->alarm.kind];
    save->alarmRow.suffix = save->alarm.suffix;
    save->alarmRow.value = save->alarm.value;
    save->alarmRow.uniqueId = save->alarm.uniqueId;
    save->alarmRow.flags = save->alarm.flags;
    save->hasAlarm = 1;

    if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
    {
        Alarm_RowSaved(&s_coreActor.alarm, &save->alarm);
        s_coreActor.isSaving = 1;
    }

    return 1;
}

/* a scene's row, 1 when one was due; a deleted one's entry freed once its delete is with the store */
static int coreActorSaveScene(CoreActorSave *save)
{
    ModelScene *scene;
    uint32_t i;

    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        scene = &s_coreActor.model.scenes.scenes[i];

        if (scene->group == 0 || !scene->isSaveDue)
            continue;

        save->scene = *scene;
        save->hasScene = 1;

        if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
        {
            ModelScenes_Saved(scene);
            s_coreActor.isSaving = 1;
        }

        return 1;
    }

    return 0;
}

/* a group's row, 1 when one was due; tried again at the next turn when the store takes none */
static int coreActorSaveGroup(CoreActorSave *save)
{
    uint32_t i;

    for (i = 0; i < s_coreActor.model.groups.count; i++)
    {
        if (!s_coreActor.isGroupSaveDue[i])
            continue;

        save->group = s_coreActor.model.groups.groups[i];
        save->hasGroup = 1;

        if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
        {
            s_coreActor.isGroupSaveDue[i] = 0;
            s_coreActor.isSaving = 1;
        }

        return 1;
    }

    return 0;
}

/* the coordinator's place, 1 when one was due; tried again at the next turn when the store takes none */
static int coreActorSaveCoordinatorPin(CoreActorSave *save)
{
    const Model *model = &s_coreActor.model;

    if (s_coreActor.pinDueCoordinator == 0)
        return 0;

    save->pinCoordinator = s_coreActor.pinDueCoordinator;
    save->isCoordinatorPinned = model->pinnedCoordinator == save->pinCoordinator;
    save->coordinatorPinX = model->coordinatorPinX;
    save->coordinatorPinY = model->coordinatorPinY;

    if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
    {
        s_coreActor.pinDueCoordinator = 0;
        s_coreActor.isSaving = 1;
    }

    return 1;
}

/* a virtual sensor's row, or the row of a sensor deleted alone; tried again at the next turn when
   the store takes none */
static void coreActorSaveSensor(CoreActorSave *save)
{
    ModelVirtual *virtual;
    uint32_t i;

    if (s_coreActor.sensorDeleteCount > 0)
    {
        save->deleteSensor = s_coreActor.sensorDeletes[0];
        s_coreActor.sensorDeleteCount--;
        Dc_memmove(&s_coreActor.sensorDeletes[0], &s_coreActor.sensorDeletes[1],
                   s_coreActor.sensorDeleteCount * sizeof(uint16_t));
    }

    for (i = 0; save->deleteSensor == 0 && i < MODEL_VIRTUAL_MAX && !save->hasVirtual; i++)
    {
        virtual = &s_coreActor.model.virtuals.entries[i];

        if (!virtual->isUsed || !virtual->isSaveDue)
            continue;

        Model_KeepVirtual(&s_coreActor.model, virtual, &save->virtual);
        save->hasVirtual = 1;
        virtual->isSaveDue = 0;
    }

    if (save->deleteSensor == 0 && !save->hasVirtual)
        return;

    if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) == DC_OK)
    {
        s_coreActor.isSaving = 1;
        return;
    }

    if (save->hasVirtual)
    {
        ModelVirtuals_ById(&s_coreActor.model.virtuals, save->virtual.id)->isSaveDue = 1;
    }
    else
    {
        /* back at the head it was taken from, so the deletes stay in turn */
        Dc_memmove(&s_coreActor.sensorDeletes[1], &s_coreActor.sensorDeletes[0],
                   s_coreActor.sensorDeleteCount * sizeof(uint16_t));
        s_coreActor.sensorDeletes[0] = save->deleteSensor;
        s_coreActor.sensorDeleteCount++;
    }
}

/* The next row due of those not a device's, one a turn, lent to the store once no device is
   due: a rule's, a schedule's, a resource link's, the alarm system's, a scene's, a group's, then a
   virtual sensor's. */
static void coreActorSaveRows(void)
{
    CoreActorSave *save = &s_coreActor.lent;

    save->hasDevice = 0;
    save->items.count = 0;
    save->items.ownCount = 0;
    save->hasVirtual = 0;
    save->hasGroup = 0;
    save->hasScene = 0;
    save->hasSchedule = 0;
    save->hasResourceLink = 0;
    save->hasAlarm = 0;
    save->hasRule = 0;
    save->deleteSensor = 0;
    save->pinCoordinator = 0;

    if (coreActorSaveRule(save) || coreActorSaveSchedule(save) || coreActorSaveResourceLink(save) ||
        coreActorSaveAlarm(save) ||
        coreActorSaveScene(save) || coreActorSaveGroup(save) || coreActorSaveCoordinatorPin(save))
        return;

    coreActorSaveSensor(save);
}

/* The next device due, its rows or its items, lent to the store; one at a time. */
static void coreActorSaveNext(void)
{
    CoreActorSave *save = &s_coreActor.lent;
    ModelDevice *device;
    uint32_t i;

    if (!s_coreActor.isKeeping || s_coreActor.isSaving)
        return;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (!s_coreActor.isSaveDue[i] && !s_coreActor.isItemsDue[i])
            continue;

        device = &s_coreActor.model.devices[i];
        save->hasDevice = s_coreActor.isSaveDue[i] && Device_Keep(&s_coreActor.devices, device, &save->device);
        save->items.count = 0;
        save->hasVirtual = 0;
        save->hasGroup = 0;
        save->hasScene = 0;
        save->hasSchedule = 0;
        save->hasResourceLink = 0;
        save->hasAlarm = 0;
        save->hasRule = 0;
        save->deleteSensor = 0;
        save->pinCoordinator = 0;

        if (s_coreActor.isItemsDue[i])
            (void)Model_StoreItems(&s_coreActor.model, device, s_coreActor.isFlushing, &save->items);

        s_coreActor.isSaveDue[i] = 0;
        s_coreActor.isItemsDue[i] = save->items.count == MODEL_KEEP_ITEMS_WRITE_MAX;

        if (!save->hasDevice && save->items.count == 0 && save->items.ownCount == 0)
            continue;

        if (Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_SAVE, &s_coreActor.saveJob) != DC_OK)
        {
            s_coreActor.isSaveDue[i] = save->hasDevice;
            s_coreActor.isItemsDue[i] = 1;

            if (s_coreActor.isFlushing)
                DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store took no save at the stop: items not kept");

            return;
        }

        s_coreActor.isSaving = 1;
        return;
    }

    coreActorSaveRows();
}

/* Stopping: the stop is reported once nothing is left to keep. */
static void coreActorFlushed(void)
{
    if (!s_coreActor.isFlushing || s_coreActor.isSaving)
        return;

    s_coreActor.isFlushing = 0;
    CoreLog_Stopped(&s_coreActor.model);
    Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.stopTag, LIFECYCLE_STOPPED);
}

/* The store's answer: the load that the start waits for, or a save. */
static void coreActorOnJobDone(uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == CORE_ACTOR_TAG_LOAD && s_coreActor.isLoading)
    {
        s_coreActor.isLoading = 0;

        if (status == DC_OK)
        {
            Model_RestoreGroups(&s_coreActor.model, s_coreActor.kept.groups, s_coreActor.kept.groupCount);
            s_coreActor.model.scenes = s_coreActor.kept.scenes;
            coreActorRestoreSchedules();
            coreActorRestoreResourceLinks();
            coreActorRestoreRules();
            coreActorRestoreAlarm(1, nowMs);
            s_coreActor.model.groups.allAddress = s_coreActor.kept.allGroup;
            s_coreActor.model.keptBridgeId = s_coreActor.kept.bridgeId;
            s_coreActor.model.pinnedCoordinator = s_coreActor.kept.pinnedCoordinator;
            s_coreActor.model.coordinatorPinX = s_coreActor.kept.coordinatorPinX;
            s_coreActor.model.coordinatorPinY = s_coreActor.kept.coordinatorPinY;
            Dc_memcpy(s_coreActor.model.keptUuid, s_coreActor.kept.uuid, sizeof(s_coreActor.model.keptUuid));
            Model_RestoreRestIds(&s_coreActor.model, &s_coreActor.kept.lights, &s_coreActor.kept.sensors);
            Model_RestoreVirtuals(&s_coreActor.model, s_coreActor.kept.virtuals, s_coreActor.kept.virtualCount);
            s_coreActor.isRestored = 1;
            Device_Restore(&s_coreActor.devices, s_coreActor.kept.devices, s_coreActor.kept.count, nowMs);
            Device_RestoreNodes(&s_coreActor.devices, s_coreActor.kept.nodes, s_coreActor.kept.nodeCount);

            /* the keypads restored take the system's state, as deCONZ v2's start mirrors it */
            coreActorAlarmMirror();

            /* a device or node of the file left out would be taken for one the network does not know */
            if (s_coreActor.kept.dropped == 0 && s_coreActor.kept.unreadable == 0 &&
                s_coreActor.kept.nodesDropped == 0)
                Device_KnowAllNodes(&s_coreActor.devices);
        }

        /* a load that failed makes system 1, writing none of its rows over those it could not read */
        if (status != DC_OK)
            coreActorRestoreAlarm(0, nowMs);

        CoreLog_Kept(&s_coreActor.devices, &s_coreActor.kept, status);
        Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.startTag, LIFECYCLE_STARTED);
        return;
    }

    if (tag == CORE_ACTOR_TAG_DEVICE_DELETE)
    {
        if (status != DC_OK)
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a deleted device's rows could not be deleted from zll.db");

        s_coreActor.isDeviceDeleting = 0;
        s_coreActor.deviceDeleteCount--;
        Dc_memmove(&s_coreActor.deviceDeletes[0], &s_coreActor.deviceDeletes[1], s_coreActor.deviceDeleteCount * sizeof(uint64_t));
        coreActorDeviceDeleteNext();
        return;
    }

    if (tag != CORE_ACTOR_TAG_SAVE)
        return;

    s_coreActor.isSaving = 0;

    if (status == DC_OK)
        s_coreActor.saves++;

    if (status != DC_OK)
    {
        s_coreActor.savesFailed++;
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a device could not be kept: written again when it next changes");
    }

    if (s_coreActor.isFlushing)
    {
        coreActorSaveNext();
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
        s_coreActor.isKeeping = Store_Submit(RT_ACTOR_MODEL, CORE_ACTOR_TAG_LOAD, &s_coreActor.loadJob) == DC_OK;
        s_coreActor.isLoading = s_coreActor.isKeeping;

        if (!s_coreActor.isKeeping)
        {
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store took no load: devices are not kept in this run");
            coreActorRestoreAlarm(0, coreActorNowMs());
            Lifecycle_Report(RT_ACTOR_MODEL, tag, LIFECYCLE_STARTED);
        }

        return AM_CB_STATUS_OK;
    }

    if (s_coreActor.isArmed)
        Timer_Stop(RT_ACTOR_MODEL, s_coreActor.timerId);

    /* every item changed is kept, a state/ item's delay or not, as legacy's appAboutToQuit keeps them */
    s_coreActor.isArmed = 0;
    s_coreActor.isFlushing = 1;
    s_coreActor.stopTag = tag;
    Dc_memset(s_coreActor.isItemsDue, 1, sizeof(s_coreActor.isItemsDue));
    coreActorSaveNext();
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

    /* the Daylight sensor, once what was kept is restored, as legacy's daylightTimer */
    if (s_coreActor.isRestored && (int32_t)(nowMs - s_coreActor.daylightAtMs) >= 0)
    {
        CoreDaylight_Turn(&s_coreActor.model, s_coreActor.model.wallMs);
        s_coreActor.daylightAtMs = nowMs + CORE_DAYLIGHT_EVERY_MS;
    }

    CoreLog_Refusals(&s_coreActor.model, &s_coreActor.logged);
    CoreLog_Compiles(s_coreActor.devices.ddfLoad, &s_coreActor.logged);
    coreActorArm(nowMs);
    coreActorSaveNext();
    return status;
}

DcStatus CoreActor_Init(DdfLoad *load, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms)
{
    ModelSink sink;
    DeviceSink deviceSink;
    ZclServerSink serverSink;
    GroupSink groupSink;
    ScheduleSink scheduleSink;
    RuleSink ruleSink;
    AlarmSink alarmSink;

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
    ruleSink.context = 0;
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
    s_coreActor.actionInputs.sink = CoreAction_Sink();
    if (load)
        Device_SetDdf(&s_coreActor.devices, load, ddfStatusMask);
    Device_SetCommands(&s_coreActor.devices, generic);
    s_coreActor.loadJob.run = coreActorLoadJob;
    s_coreActor.loadJob.context = &s_coreActor.kept;
    s_coreActor.saveJob.run = coreActorSaveJob;
    s_coreActor.deviceDeleteJob.run = coreActorDeviceDeleteJob;
    s_coreActor.saveJob.context = &s_coreActor.lent;
    Model_SetWallClock(&s_coreActor.model, Pl_WallClockMs());
    AM_INIT_ACTOR(&s_coreActor.actor, RT_ACTOR_MODEL, coreActorOnMessage);
    return Rt_RegisterActor(&s_coreActor.actor, RT_QUEUE_CORE);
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

void CoreActor_Watch(CoreActorWatch watch, void *context)
{
    s_coreActor.watch = watch;
    s_coreActor.watchContext = context;
}

void CoreActor_WatchModel(CoreActorModelWatch watch, void *context)
{
    s_coreActor.modelWatch = watch;
    s_coreActor.modelWatchContext = context;
}

void CoreActor_WatchAps(CoreActorApsWatch watch, void *context)
{
    s_coreActor.apsWatch = watch;
    s_coreActor.apsWatchContext = context;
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
    uint32_t nowMs = coreActorNowMs();
    uint32_t id = Device_RequestCommands(&s_coreActor.devices, ieee, resource, commands, count, nowMs, refusal, refused);

    coreActorArm(nowMs);
    return id;
}

uint32_t CoreActor_Request(uint64_t ieee, uint32_t resource, const DeviceTarget *targets, uint32_t count,
                           DeviceRefusal *refusal, uint32_t *refused)
{
    uint32_t nowMs = coreActorNowMs();
    uint32_t id = Device_Request(&s_coreActor.devices, ieee, resource, targets, count, nowMs, refusal, refused);

    coreActorArm(nowMs);
    return id;
}

ModelItemResult CoreActor_SetItem(uint64_t ieee, uint32_t resource, const char *name, const ModelValue *value)
{
    ModelDevice *device = Model_ByIeee(&s_coreActor.model, ieee);
    ModelResource *sub;
    ModelItem *item;
    uint32_t i;

    if (!device || resource >= device->resourceCount)
        return MODEL_ITEM_REFUSED;

    sub = &s_coreActor.model.resources[device->firstResource + resource];

    for (i = 0; i < sub->itemCount; i++)
    {
        item = &s_coreActor.model.items[sub->firstItem + i];

        if (DcStr_EqualText(DcAtoms_Text(s_coreActor.model.atoms, item->def->name), name))
            return Device_SetItem(&s_coreActor.devices, device, sub, item, value);
    }

    return MODEL_ITEM_REFUSED;
}

uint16_t CoreActor_AddVirtual(DcStr type, DcStr uniqueId, DcStr name, DcStr modelId, DcStr manufacturer,
                              DcStr swVersion)
{
    DcAtom atom = 0;

    if (DcAtoms_Find(s_coreActor.model.atoms, type, &atom) != DC_OK)
        return 0;

    return Model_AddVirtual(&s_coreActor.model, atom, uniqueId, name, modelId, manufacturer, swVersion);
}

ModelItemResult CoreActor_SetVirtualItem(uint16_t id, const char *name, const ModelValue *value)
{
    DcAtom atom = 0;

    if (DcAtoms_Find(s_coreActor.model.atoms, DcStr_Bounded(name, MODEL_ITEM_TEXT_MAX), &atom) != DC_OK)
        return MODEL_ITEM_REFUSED;

    return Model_SetVirtualItem(&s_coreActor.model, id, atom, value);
}

ModelItemResult CoreActor_SetVirtualName(uint16_t id, DcStr name)
{
    ModelVirtual *virtual = ModelVirtuals_ById(&s_coreActor.model.virtuals, id);

    if (!virtual || name.length == 0 || DC_TEXT_SET(virtual->name, name) != DC_OK)
        return MODEL_ITEM_REFUSED;

    virtual->isSaveDue = 1;
    return MODEL_ITEM_CHANGED;
}

DcStatus CoreActor_HideSensor(uint64_t ieee, uint32_t resource)
{
    ModelDevice *device = Model_ByIeee(&s_coreActor.model, ieee);
    uint16_t id;

    if (!device)
        return DC_ERR_NOT_FOUND;

    if (s_coreActor.sensorDeleteCount >= CORE_ACTOR_DELETES_MAX)
        return DC_ERR_NO_SPACE;

    id = Model_HideSensor(&s_coreActor.model, device, resource);

    if (id == 0)
        return DC_ERR_NOT_FOUND;

    s_coreActor.sensorDeletes[s_coreActor.sensorDeleteCount] = id;
    s_coreActor.sensorDeleteCount++;
    return DC_OK;
}

DcStatus CoreActor_DeleteVirtual(uint16_t id)
{
    if (!ModelVirtuals_ById(&s_coreActor.model.virtuals, id))
        return DC_ERR_NOT_FOUND;

    if (s_coreActor.sensorDeleteCount >= CORE_ACTOR_DELETES_MAX)
        return DC_ERR_NO_SPACE;

    Model_DeleteVirtual(&s_coreActor.model, id);
    s_coreActor.sensorDeletes[s_coreActor.sensorDeleteCount] = id;
    s_coreActor.sensorDeleteCount++;
    return DC_OK;
}

uint16_t CoreActor_MakeGroup(DcStr name, DcStr type, DcStr className, DcStr uniqueId)
{
    uint16_t address = ModelGroups_FreeAddress(&s_coreActor.model.groups);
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

    if (!ModelGroups_Add(&s_coreActor.model.groups, &group))
        return 0;

    coreActorGroupChanged(0, address);
    return address;
}

int CoreActor_SetGroupText(uint16_t address, ModelGroupField field, DcStr text)
{
    if (!ModelGroups_SetText(&s_coreActor.model.groups, address, field, text))
        return 0;

    coreActorGroupChanged(0, address);
    return 1;
}

int CoreActor_SetGroupHidden(uint16_t address, int isHidden)
{
    ModelGroup *group = ModelGroups_ByAddress(&s_coreActor.model.groups, address);

    if (!group)
        return 0;

    group->isHidden = (uint8_t)(isHidden != 0);
    coreActorGroupChanged(0, address);
    return 1;
}

int CoreActor_AddGroupLight(uint16_t lightId, uint16_t address)
{
    int isAdded = Group_AddLight(&s_coreActor.groups, lightId, address);

    coreActorArm(coreActorNowMs());
    return isAdded;
}

int CoreActor_RemoveGroupLight(uint16_t lightId, uint16_t address)
{
    int isRemoved = Group_RemoveLight(&s_coreActor.groups, lightId, address);

    coreActorArm(coreActorNowMs());
    return isRemoved;
}

DeviceRefusal CoreActor_ActGroup(uint16_t address, const DeviceCommandIn *commands, uint32_t count,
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

    coreActorArm(nowMs);
    return refusal;
}

uint8_t CoreActor_MakeScene(uint16_t address, uint8_t id, DcStr name)
{
    uint32_t nowMs = coreActorNowMs();
    uint8_t made = Group_SceneMake(&s_coreActor.groups, address, id, name, nowMs);

    coreActorArm(nowMs);
    return made;
}

int CoreActor_StoreScene(uint16_t address, uint8_t id, int hasTt, uint16_t tt)
{
    uint32_t nowMs = coreActorNowMs();
    int isStored = Group_SceneStore(&s_coreActor.groups, address, id, hasTt, tt, nowMs);

    coreActorArm(nowMs);
    return isStored;
}

int CoreActor_RecallScene(uint16_t address, uint8_t id)
{
    uint32_t nowMs = coreActorNowMs();
    int isRecalled = Group_SceneRecall(&s_coreActor.groups, address, id, nowMs);

    coreActorArm(nowMs);
    return isRecalled;
}

int CoreActor_NameScene(uint16_t address, uint8_t id, DcStr name)
{
    ModelScene *scene = ModelScenes_Find(&s_coreActor.model.scenes, address, id);

    if (!scene || scene->isDeleted || DC_TEXT_SET(scene->name, name) != DC_OK)
        return 0;

    scene->isSaveDue = 1;
    coreActorArm(coreActorNowMs());
    return 1;
}

int CoreActor_DeleteScene(uint16_t address, uint8_t id)
{
    int isDeleted = Group_SceneDelete(&s_coreActor.groups, address, id);

    coreActorArm(coreActorNowMs());
    return isDeleted;
}

DcStatus CoreActor_DeleteGroup(uint16_t address)
{
    ModelGroup *group = ModelGroups_ByAddress(&s_coreActor.model.groups, address);

    if (!group || group->isDeleted)
        return DC_ERR_NOT_FOUND;

    Group_RemoveGroup(&s_coreActor.groups, address);
    group->isDeleted = 1;
    coreActorGroupChanged(0, address);
    coreActorArm(coreActorNowMs());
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

    if (device && s_coreActor.deviceDeleteCount >= CORE_ACTOR_DELETES_MAX)
        return DC_ERR_NO_SPACE;

    CoreLog_Deleted(device, ieee);

    if (device)
    {
        index = Model_IndexOf(&s_coreActor.model, device);
        (void)Device_Delete(&s_coreActor.devices, ieee, nowMs);
        ZclServer_Forget(&s_coreActor.zclServer, index);
        s_coreActor.isSaveDue[index] = 0;
        s_coreActor.isItemsDue[index] = 0;
        s_coreActor.deviceDeletes[s_coreActor.deviceDeleteCount] = ieee;
        s_coreActor.deviceDeleteCount++;
        coreActorDeviceDeleteNext();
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

    coreActorArm(nowMs);
    return DC_OK;
}

void CoreActor_SetIdentity(DcStr modelId, DcStr swBuild)
{
    ZclServer_SetIdentity(&s_coreActor.zclServer, modelId, swBuild);
}

void CoreActor_SetQuirks(const DdfQuirks *quirks)
{
    ZclServer_SetQuirks(&s_coreActor.zclServer, quirks);
}

void CoreActor_SetPermitOnUp(uint8_t seconds)
{
    s_coreActor.permitOnUp = seconds;
}

DcStatus CoreActor_PermitJoin(uint8_t seconds)
{
    uint32_t nowMs = coreActorNowMs();
    struct am_message *msg;
    NetPermitJoin permit;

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

    s_coreActor.isPermitting = seconds != 0;
    s_coreActor.permitUntilMs = nowMs + (uint32_t)seconds * 1000u;
    CoreLog_PermitJoin(seconds);
    return DC_OK;
}

uint32_t CoreActor_PermitLeft(void)
{
    uint32_t nowMs = coreActorNowMs();
    uint32_t left;

    /* past its end, across the wrap of the millisecond clock */
    if (!s_coreActor.isPermitting || (int32_t)(nowMs - s_coreActor.permitUntilMs) >= 0)
        return 0;

    left = s_coreActor.permitUntilMs - nowMs;
    return (left + 999u) / 1000u;
}

void CoreActor_Unlock(uint32_t seconds)
{
    CoreGateway_Unlock(&s_coreActor.gateway, seconds, (uint32_t)Pl_MonotonicMs());
}

int CoreActor_IsUnlocked(void)
{
    return CoreGateway_IsUnlocked(&s_coreActor.gateway, (uint32_t)Pl_MonotonicMs());
}

DcStatus CoreActor_Search(uint8_t seconds)
{
    int wasOpen = CoreActor_PermitLeft() > 0;
    DcStatus status = CoreActor_PermitJoin(seconds);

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
    uint32_t nowMs = coreActorNowMs();
    DcStatus status = Device_Cancel(&s_coreActor.devices, id, nowMs);

    coreActorArm(nowMs);
    return status;
}

DcStatus CoreActor_Pin(uint64_t ieee, int isPinned, int32_t x, int32_t y)
{
    Model *model = &s_coreActor.model;
    const ModelDevice *found = Model_DeviceOf(model, ieee);
    ModelDevice *device;

    if (!found && (ieee == 0 || ieee != model->coordinator))
        return DC_ERR_NOT_FOUND;

    if (isPinned && (x < -MODEL_KEEP_PIN_MAX || x > MODEL_KEEP_PIN_MAX || y < -MODEL_KEEP_PIN_MAX || y > MODEL_KEEP_PIN_MAX))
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

        s_coreActor.pinDueCoordinator = ieee;
        coreActorSaveNext();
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

    coreActorSaveDue(device, 0, 1);
    coreActorSaveNext();
    return DC_OK;
}
