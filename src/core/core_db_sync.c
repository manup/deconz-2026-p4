/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_db_sync.h"
#include "dc_deadline.h"
#include "dc_mem.h"

DC_STATIC_ASSERT(core_db_sync_schedule_text, SCHEDULE_TEXT_MAX <= MODEL_RESOURCELINK_TEXT_MAX);
DC_STATIC_ASSERT(core_db_sync_alarm_hash, ALARM_HASH_MAX < MODEL_DB_ALARM_CODE_MAX);
DC_STATIC_ASSERT(core_db_sync_alarm_uniqueid, ALARM_UNIQUEID_MAX < MODEL_DB_ALARM_UNIQUEID_MAX);

typedef DcStatus (*CoreDbSyncSubmitDue)(CoreDbSync *sync, int *isDue);

static int coreDbSyncHasItemRows(const ModelDbItems *items)
{
    return items->count > 0 || items->ownCount > 0;
}

static DcStatus coreDbSyncWriteDeviceRows(SqlDb *db, const CoreDbSyncDeviceRows *rows)
{
    DcStatus status;

    if (rows->hasDeviceRow)
    {
        status = ModelDb_Write(db, &rows->device);

        if (status != DC_OK)
            return status;
    }

    if (!coreDbSyncHasItemRows(&rows->items))
        return DC_OK;

    return ModelDb_WriteItems(db, &rows->items);
}

static DcStatus coreDbSyncWriteAlarm(SqlDb *db, const AlarmRow *alarm)
{
    ModelDbAlarmRow row;

    Alarm_ToDbRow(alarm, &row);
    return ModelDb_WriteAlarm(db, &row);
}

static DcStatus coreDbSyncWriteCoordinatorPin(SqlDb *db, const ModelCoordinatorPin *pin)
{
    return ModelDb_WriteCoordinatorPin(db, pin->ieee, pin->isPinned, pin->x, pin->y);
}

static DcStatus coreDbSyncSaveJob(SqlDb *db, void *context)
{
    const CoreDbSyncRow *row = (const CoreDbSyncRow *)context;

    switch (row->kind)
    {
    case CORE_DB_SYNC_ROW_DEVICE_DELETE:
        return ModelDb_Delete(db, row->as.deviceDeleteIeee);
    case CORE_DB_SYNC_ROW_SENSOR_DELETE:
        return ModelDb_DeleteSensor(db, row->as.sensorDeleteId);
    case CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS:
        return coreDbSyncWriteDeviceRows(db, &row->as.device);
    case CORE_DB_SYNC_ROW_RULE:
        return ModelDb_WriteRule(db, &row->as.rule.row);
    case CORE_DB_SYNC_ROW_SCHEDULE:
        return ModelDb_WriteSchedule(db, row->as.schedule.id, row->as.schedule.text, row->as.schedule.length,
                                     row->as.schedule.isDeleted);
    case CORE_DB_SYNC_ROW_RESOURCE_LINK:
        return ModelDb_WriteResourceLink(db, row->as.resourceLink.id,
                                         DcStr_Make(row->as.resourceLink.text, row->as.resourceLink.length),
                                         row->as.resourceLink.isDeleted);
    case CORE_DB_SYNC_ROW_ALARM:
        return coreDbSyncWriteAlarm(db, &row->as.alarm);
    case CORE_DB_SYNC_ROW_SCENE:
        return ModelDb_WriteScene(db, &row->as.scene);
    case CORE_DB_SYNC_ROW_GROUP:
        return ModelDb_WriteGroupRow(db, &row->as.group);
    case CORE_DB_SYNC_ROW_COORDINATOR_PIN:
        return coreDbSyncWriteCoordinatorPin(db, &row->as.coordinatorPin);
    case CORE_DB_SYNC_ROW_VIRTUAL_SENSOR:
        return ModelDb_WriteVirtual(db, &row->as.virtualSensor);
    case CORE_DB_SYNC_ROW_NONE:
        break;
    }

    return DC_ERR_INVALID;
}

static DcStatus coreDbSyncLoadJob(SqlDb *db, void *context)
{
    return ModelDb_Read(db, (ModelDbLoaded *)context);
}

void CoreDbSync_Init(CoreDbSync *sync, const CoreDbSyncCalls *calls, const CoreDbSyncOwners *owners)
{
    Dc_memset(sync, 0, sizeof(*sync));
    sync->calls = *calls;
    sync->owners = *owners;
    sync->loadJob.run = coreDbSyncLoadJob;
    sync->loadJob.context = &sync->loaded;
    sync->saveJob.run = coreDbSyncSaveJob;
    sync->saveJob.context = &sync->saveRow;
}

DcStatus CoreDbSync_Load(CoreDbSync *sync)
{
    DcStatus status = sync->calls.submit(sync->calls.context, CORE_DB_SYNC_TAG_LOAD, &sync->loadJob);

    sync->load = CORE_DB_SYNC_LOAD_LOADING;

    if (status != DC_OK)
        sync->load = CORE_DB_SYNC_LOAD_FAILED;

    return status;
}

static void coreDbSyncReportLoaded(const CoreDbSync *sync, CoreDbSyncLoadReport *report)
{
    const ModelDbLoaded *loaded = &sync->loaded;
    const ModelResourceLinkStats *links = &sync->owners.model->resourceLinks.stats;
    const RuleStats *rules = &sync->owners.rules->stats;
    const ScheduleStats *schedules = &sync->owners.schedules->stats;

    report->devices = loaded->count;
    report->devicesToInterview = sync->owners.model->stats.devicesRestoredPart;
    report->isEveryNodeKnown = sync->owners.devices->isNodesListed && !sync->owners.devices->isNodeMissed;
    report->groups = loaded->groupCount;
    report->nodes = loaded->nodeCount;
    report->unreadable = loaded->unreadable + loaded->rulesUnreadable + loaded->resourceLinks.unreadable;
    report->unreadable += links->unreadable;
    report->noRoom = loaded->dropped + loaded->nodesDropped + loaded->groupsDropped + loaded->resourceLinks.dropped;
    report->noRoom += links->tooLong + links->full;
    report->rulesNotRestored = loaded->rules.dropped + rules->full + rules->tooLong;
    report->schedulesNotRestored = loaded->schedules.dropped + schedules->full + schedules->tooLong;
}

void CoreDbSync_Restore(CoreDbSync *sync, uint32_t nowMs, int64_t wallS, CoreDbSyncLoadReport *report)
{
    const ModelDbLoaded *loaded = &sync->loaded;

    Dc_memset(report, 0, sizeof(*report));
    report->load = sync->load;
    report->alarmStart = ALARM_START_NO_DB;

    if (sync->load != CORE_DB_SYNC_LOAD_LOADED)
        return;

    Model_RestoreDb(sync->owners.model, loaded);
    Schedules_RestoreDb(sync->owners.schedules, &loaded->schedules, wallS);
    Rules_RestoreDb(sync->owners.rules, &loaded->rules);
    report->alarmStart = Alarm_RestoreDb(sync->owners.alarm, &loaded->alarm, &report->alarmRowsNotRestored);
    Device_RestoreDb(sync->owners.devices, loaded, nowMs);
    coreDbSyncReportLoaded(sync, report);
    Dc_memset(&sync->loaded, 0, sizeof(sync->loaded));
}

void CoreDbSync_MarkDeviceRowDue(CoreDbSync *sync, const ModelDevice *device)
{
    sync->isDeviceRowDue[Model_IndexOf(sync->owners.model, device)] = 1;
}

static int coreDbSyncIsDeviceName(const CoreDbSync *sync, const ModelItem *item)
{
    if (!item)
        return 0;

    return item->def->name == sync->owners.model->names.name;
}

void CoreDbSync_OnModelEvent(CoreDbSync *sync, const ModelEvent *event)
{
    uint32_t index;

    if (!event->device)
        return;

    index = Model_IndexOf(sync->owners.model, event->device);

    switch (event->type)
    {
    case MODEL_EVENT_ITEM_SET:
        sync->isItemRowsDue[index] = 1;
        break;
    case MODEL_EVENT_ITEM_CHANGED:
        sync->isItemRowsDue[index] = 1;

        if (coreDbSyncIsDeviceName(sync, event->item))
            sync->isDeviceRowDue[index] = 1;

        break;
    case MODEL_EVENT_RESOURCES:
    case MODEL_EVENT_ADDRESS:
    case MODEL_EVENT_OTA_VERSION:
        sync->isDeviceRowDue[index] = 1;
        break;
    default:
        break;
    }
}

void CoreDbSync_OnDeviceEvent(CoreDbSync *sync, const DeviceEvent *event)
{
    if (!event->device)
        return;

    if (event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_ANNOUNCED)
        CoreDbSync_MarkDeviceRowDue(sync, event->device);
}

int CoreDbSync_CanDeleteSensor(const CoreDbSync *sync)
{
    return sync->sensorDeleteCount < CORE_DB_SYNC_QUEUED_DELETES_MAX;
}

int CoreDbSync_CanDeleteDevice(const CoreDbSync *sync)
{
    return sync->deviceDeleteCount < CORE_DB_SYNC_QUEUED_DELETES_MAX;
}

DcStatus CoreDbSync_DeleteSensor(CoreDbSync *sync, uint16_t id)
{
    if (sync->load == CORE_DB_SYNC_LOAD_FAILED)
        return DC_OK;

    if (!CoreDbSync_CanDeleteSensor(sync))
        return DC_ERR_NO_SPACE;

    sync->sensorDeletes[sync->sensorDeleteCount] = id;
    sync->sensorDeleteCount++;
    return DC_OK;
}

DcStatus CoreDbSync_DeleteDevice(CoreDbSync *sync, const ModelDevice *device)
{
    uint32_t index = Model_IndexOf(sync->owners.model, device);

    if (sync->load == CORE_DB_SYNC_LOAD_FAILED)
        return DC_OK;

    if (!CoreDbSync_CanDeleteDevice(sync))
        return DC_ERR_NO_SPACE;

    sync->isDeviceRowDue[index] = 0;
    sync->isItemRowsDue[index] = 0;
    sync->deviceDeletes[sync->deviceDeleteCount] = device->ieee;
    sync->deviceDeleteCount++;
    return DC_OK;
}

static DcStatus coreDbSyncSubmitSave(CoreDbSync *sync)
{
    DcStatus status = sync->calls.submit(sync->calls.context, CORE_DB_SYNC_TAG_SAVE, &sync->saveJob);

    if (status != DC_OK)
    {
        sync->stats.submitsRefused++;
        return status;
    }

    sync->isSaving = 1;
    sync->isDeviceTurn = sync->saveRow.kind != CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS;
    return DC_OK;
}

static DcStatus coreDbSyncSubmitDeviceDelete(CoreDbSync *sync, int *isDue)
{
    DcStatus status;

    *isDue = sync->deviceDeleteCount > 0;

    if (!*isDue)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_DEVICE_DELETE;
    sync->saveRow.as.deviceDeleteIeee = sync->deviceDeletes[0];
    status = coreDbSyncSubmitSave(sync);

    if (status != DC_OK)
        return status;

    sync->deviceDeleteCount--;
    Dc_memmove(&sync->deviceDeletes[0], &sync->deviceDeletes[1], sync->deviceDeleteCount * sizeof(uint64_t));
    return DC_OK;
}

static DcStatus coreDbSyncSubmitSensorDelete(CoreDbSync *sync, int *isDue)
{
    DcStatus status;

    *isDue = sync->sensorDeleteCount > 0;

    if (!*isDue)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_SENSOR_DELETE;
    sync->saveRow.as.sensorDeleteId = sync->sensorDeletes[0];
    status = coreDbSyncSubmitSave(sync);

    if (status != DC_OK)
        return status;

    sync->sensorDeleteCount--;
    Dc_memmove(&sync->sensorDeletes[0], &sync->sensorDeletes[1], sync->sensorDeleteCount * sizeof(uint16_t));
    return DC_OK;
}

static int coreDbSyncCopyDeviceRows(CoreDbSync *sync, uint32_t index)
{
    Model *model = sync->owners.model;
    CoreDbSyncDeviceRows *rows = &sync->saveRow.as.device;
    const ModelDevice *device = &model->devices[index];

    if (!sync->isDeviceRowDue[index] && !sync->isItemRowsDue[index])
        return 0;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS;
    Dc_memset(rows, 0, sizeof(*rows));
    rows->deviceIndex = index;

    if (sync->isDeviceRowDue[index])
        rows->hasDeviceRow = Device_ToDbDevice(sync->owners.devices, device, &rows->device);

    if (sync->isItemRowsDue[index])
        (void)Model_CopyItemsDue(model, device, sync->isFlushing, &rows->items, &rows->due);

    if (rows->hasDeviceRow || coreDbSyncHasItemRows(&rows->items))
        return 1;

    sync->isDeviceRowDue[index] = 0;
    sync->isItemRowsDue[index] = 0;
    return 0;
}

static DcStatus coreDbSyncSubmitDeviceRows(CoreDbSync *sync, uint32_t index)
{
    CoreDbSyncDeviceRows *rows = &sync->saveRow.as.device;
    DcStatus status = coreDbSyncSubmitSave(sync);

    if (status != DC_OK)
        return status;

    Model_ItemsStored(sync->owners.model, &rows->items, &rows->due);
    sync->isDeviceRowDue[index] = 0;
    sync->isItemRowsDue[index] = rows->items.count == MODEL_DB_ITEMS_WRITE_MAX;
    return DC_OK;
}

static DcStatus coreDbSyncSubmitDevice(CoreDbSync *sync, int *isDue)
{
    uint32_t index;
    uint32_t n;

    for (n = 0; n < MODEL_DEVICE_MAX; n++)
    {
        index = (sync->nextDeviceIndex + n) % MODEL_DEVICE_MAX;

        if (!coreDbSyncCopyDeviceRows(sync, index))
            continue;

        *isDue = 1;
        sync->nextDeviceIndex = (index + 1) % MODEL_DEVICE_MAX;
        return coreDbSyncSubmitDeviceRows(sync, index);
    }

    *isDue = 0;
    return DC_OK;
}

static void coreDbSyncCopyJsonRow(CoreDbSyncJsonRow *row, uint16_t id, uint8_t isDeleted, DcStr text)
{
    row->id = id;
    row->isDeleted = isDeleted;
    row->length = text.length;
    Dc_memcpy(row->text, text.text, text.length);
}

static DcStatus coreDbSyncSubmitRule(CoreDbSync *sync, int *isDue)
{
    Rules *rules = sync->owners.rules;
    Rule *rule = Rules_NextSaveDue(rules);
    DcStatus status;

    *isDue = rule != 0;

    if (!rule)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_RULE;
    Rules_ToDbRow(rules, rule, &sync->saveRow.as.rule);
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        Rules_Saved(rules, rule);

    return status;
}

static DcStatus coreDbSyncSubmitSchedule(CoreDbSync *sync, int *isDue)
{
    Schedules *schedules = sync->owners.schedules;
    Schedule *schedule = Schedules_NextSaveDue(schedules);
    DcStatus status;

    *isDue = schedule != 0;

    if (!schedule)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_SCHEDULE;
    coreDbSyncCopyJsonRow(&sync->saveRow.as.schedule, schedule->id, schedule->isDeleted,
                          Schedules_Text(schedules, schedule));
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        Schedules_Saved(schedules, schedule);

    return status;
}

static DcStatus coreDbSyncSubmitResourceLink(CoreDbSync *sync, int *isDue)
{
    ModelResourceLinks *links = &sync->owners.model->resourceLinks;
    ModelResourceLink *link = ModelResourceLinks_NextSaveDue(links);
    DcStatus status;

    *isDue = link != 0;

    if (!link)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_RESOURCE_LINK;
    coreDbSyncCopyJsonRow(&sync->saveRow.as.resourceLink, link->id, link->isDeleted,
                          ModelResourceLinks_Text(links, link));
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        ModelResourceLinks_Saved(link);

    return status;
}

static DcStatus coreDbSyncSubmitAlarm(CoreDbSync *sync, int *isDue)
{
    DcStatus status;

    *isDue = Alarm_NextRow(sync->owners.alarm, &sync->saveRow.as.alarm);

    if (!*isDue)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_ALARM;
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        Alarm_RowSaved(sync->owners.alarm, &sync->saveRow.as.alarm);

    return status;
}

static DcStatus coreDbSyncSubmitScene(CoreDbSync *sync, int *isDue)
{
    ModelScene *scene = ModelScenes_NextSaveDue(&sync->owners.model->scenes);
    DcStatus status;

    *isDue = scene != 0;

    if (!scene)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_SCENE;
    sync->saveRow.as.scene = *scene;
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        ModelScenes_Saved(scene);

    return status;
}

static DcStatus coreDbSyncSubmitGroup(CoreDbSync *sync, int *isDue)
{
    ModelGroup *group = ModelGroups_NextSaveDue(&sync->owners.model->groups);
    DcStatus status;

    *isDue = group != 0;

    if (!group)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_GROUP;
    sync->saveRow.as.group = *group;
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        ModelGroups_Saved(group);

    return status;
}

static DcStatus coreDbSyncSubmitCoordinatorPin(CoreDbSync *sync, int *isDue)
{
    Model *model = sync->owners.model;
    DcStatus status;

    *isDue = model->coordinatorPin.isSaveDue;

    if (!*isDue)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_COORDINATOR_PIN;
    sync->saveRow.as.coordinatorPin = model->coordinatorPin;
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        Model_CoordinatorPinSaved(model);

    return status;
}

static DcStatus coreDbSyncSubmitVirtualSensor(CoreDbSync *sync, int *isDue)
{
    Model *model = sync->owners.model;
    ModelVirtual *virtual = ModelVirtuals_NextSaveDue(&model->virtuals);
    DcStatus status;

    *isDue = virtual != 0;

    if (!virtual)
        return DC_OK;

    sync->saveRow.kind = CORE_DB_SYNC_ROW_VIRTUAL_SENSOR;
    Model_ToDbVirtualWrite(model, virtual, &sync->saveRow.as.virtualSensor);
    status = coreDbSyncSubmitSave(sync);

    if (status == DC_OK)
        ModelVirtuals_Saved(virtual);

    return status;
}

static DcStatus coreDbSyncSubmitFirstDue(CoreDbSync *sync, const CoreDbSyncSubmitDue *submitters, uint32_t count,
                                         int *isDue)
{
    DcStatus status;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        status = submitters[i](sync, isDue);

        if (*isDue)
            return status;
    }

    return DC_OK;
}

static DcStatus coreDbSyncSubmitDelete(CoreDbSync *sync, int *isDue)
{
    static const CoreDbSyncSubmitDue deletes[] = { coreDbSyncSubmitDeviceDelete, coreDbSyncSubmitSensorDelete };

    return coreDbSyncSubmitFirstDue(sync, deletes, sizeof(deletes) / sizeof(deletes[0]), isDue);
}

static DcStatus coreDbSyncSubmitOtherRow(CoreDbSync *sync, int *isDue)
{
    static const CoreDbSyncSubmitDue others[] = { coreDbSyncSubmitRule,     coreDbSyncSubmitSchedule,
                                                  coreDbSyncSubmitResourceLink, coreDbSyncSubmitAlarm,
                                                  coreDbSyncSubmitScene,    coreDbSyncSubmitGroup,
                                                  coreDbSyncSubmitCoordinatorPin, coreDbSyncSubmitVirtualSensor };

    return coreDbSyncSubmitFirstDue(sync, others, sizeof(others) / sizeof(others[0]), isDue);
}

static DcStatus coreDbSyncSubmitInTurn(CoreDbSync *sync, int *isDue)
{
    static const CoreDbSyncSubmitDue devicesFirst[] = { coreDbSyncSubmitDelete, coreDbSyncSubmitDevice,
                                                        coreDbSyncSubmitOtherRow };
    static const CoreDbSyncSubmitDue othersFirst[] = { coreDbSyncSubmitDelete, coreDbSyncSubmitOtherRow,
                                                       coreDbSyncSubmitDevice };

    if (sync->isDeviceTurn)
        return coreDbSyncSubmitFirstDue(sync, devicesFirst, sizeof(devicesFirst) / sizeof(devicesFirst[0]), isDue);

    return coreDbSyncSubmitFirstDue(sync, othersFirst, sizeof(othersFirst) / sizeof(othersFirst[0]), isDue);
}

DcStatus CoreDbSync_Next(CoreDbSync *sync, uint32_t nowMs)
{
    DcStatus status;
    int isDue = 0;

    if (sync->load != CORE_DB_SYNC_LOAD_LOADED || sync->isSaving)
        return DC_OK;

    if (sync->isFailing && !DcDeadline_IsReached(sync->retryAtMs, nowMs))
        return DC_OK;

    status = coreDbSyncSubmitInTurn(sync, &isDue);
    sync->isNothingDue = !isDue;
    return status;
}

int CoreDbSync_NextDeadline(const CoreDbSync *sync, uint32_t *atMs)
{
    if (!sync->isFailing || sync->isSaving)
        return 0;

    *atMs = sync->retryAtMs;
    return 1;
}

void CoreDbSync_Flush(CoreDbSync *sync)
{
    const Model *model = sync->owners.model;
    uint32_t i;

    sync->isFlushing = 1;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed)
            sync->isItemRowsDue[i] = 1;
    }
}

int CoreDbSync_IsFlushed(const CoreDbSync *sync)
{
    if (!sync->isFlushing || sync->isSaving)
        return 0;

    if (sync->load == CORE_DB_SYNC_LOAD_LOADING)
        return 0;

    if (sync->load != CORE_DB_SYNC_LOAD_LOADED)
        return 1;

    if (sync->isFailing)
        return 1;

    return sync->isNothingDue;
}

static CoreDbSyncAnswer coreDbSyncNotItsJob(CoreDbSync *sync)
{
    sync->stats.answersNotItsJob++;
    return CORE_DB_SYNC_ANSWER_NOT_ITS_JOB;
}

static CoreDbSyncAnswer coreDbSyncOnLoadDone(CoreDbSync *sync, DcStatus status)
{
    if (sync->load != CORE_DB_SYNC_LOAD_LOADING)
        return coreDbSyncNotItsJob(sync);

    if (status != DC_OK)
    {
        sync->load = CORE_DB_SYNC_LOAD_FAILED;
        return CORE_DB_SYNC_ANSWER_LOAD_FAILED;
    }

    sync->load = CORE_DB_SYNC_LOAD_LOADED;
    return CORE_DB_SYNC_ANSWER_LOADED;
}

static void coreDbSyncDeviceDeleteDueAgain(CoreDbSync *sync, uint64_t ieee)
{
    if (sync->deviceDeleteCount == CORE_DB_SYNC_QUEUED_DELETES_MAX)
    {
        sync->stats.deletesDropped++;
        return;
    }

    Dc_memmove(&sync->deviceDeletes[1], &sync->deviceDeletes[0], sync->deviceDeleteCount * sizeof(uint64_t));
    sync->deviceDeletes[0] = ieee;
    sync->deviceDeleteCount++;
}

static void coreDbSyncSensorDeleteDueAgain(CoreDbSync *sync, uint16_t id)
{
    if (sync->sensorDeleteCount == CORE_DB_SYNC_QUEUED_DELETES_MAX)
    {
        sync->stats.deletesDropped++;
        return;
    }

    Dc_memmove(&sync->sensorDeletes[1], &sync->sensorDeletes[0], sync->sensorDeleteCount * sizeof(uint16_t));
    sync->sensorDeletes[0] = id;
    sync->sensorDeleteCount++;
}

static void coreDbSyncDeviceRowsDueAgain(CoreDbSync *sync, const CoreDbSyncDeviceRows *rows)
{
    Model *model = sync->owners.model;
    const ModelDevice *device = &model->devices[rows->deviceIndex];

    if (!device->isUsed)
        return;

    if (rows->hasDeviceRow)
        sync->isDeviceRowDue[rows->deviceIndex] = 1;

    if (!coreDbSyncHasItemRows(&rows->items))
        return;

    Model_ItemsStoreFailed(model, &rows->items, &rows->due);
    sync->isItemRowsDue[rows->deviceIndex] = 1;
}

static void coreDbSyncRowDueAgain(CoreDbSync *sync)
{
    switch (sync->saveRow.kind)
    {
    case CORE_DB_SYNC_ROW_DEVICE_DELETE:
        coreDbSyncDeviceDeleteDueAgain(sync, sync->saveRow.as.deviceDeleteIeee);
        break;
    case CORE_DB_SYNC_ROW_SENSOR_DELETE:
        coreDbSyncSensorDeleteDueAgain(sync, sync->saveRow.as.sensorDeleteId);
        break;
    case CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS:
        coreDbSyncDeviceRowsDueAgain(sync, &sync->saveRow.as.device);
        break;
    default:
        break;
    }
}

static CoreDbSyncAnswer coreDbSyncOnSaveFailed(CoreDbSync *sync, uint32_t nowMs)
{
    int wasFailing = sync->isFailing;

    sync->stats.savesFailed++;
    sync->isFailing = 1;
    sync->retryAtMs = nowMs + CORE_DB_SYNC_RETRY_AFTER_MS;
    coreDbSyncRowDueAgain(sync);

    if (wasFailing)
        return CORE_DB_SYNC_ANSWER_SAVE_FAILED_AGAIN;

    return CORE_DB_SYNC_ANSWER_SAVE_FAILED;
}

static CoreDbSyncAnswer coreDbSyncOnSaveDone(CoreDbSync *sync, DcStatus status, uint32_t nowMs)
{
    int wasFailing = sync->isFailing;

    if (!sync->isSaving)
        return coreDbSyncNotItsJob(sync);

    sync->isSaving = 0;

    if (status != DC_OK)
        return coreDbSyncOnSaveFailed(sync, nowMs);

    sync->stats.saves++;
    sync->isFailing = 0;

    if (wasFailing)
        return CORE_DB_SYNC_ANSWER_SAVED_AGAIN;

    return CORE_DB_SYNC_ANSWER_SAVED;
}

CoreDbSyncAnswer CoreDbSync_OnJobDone(CoreDbSync *sync, uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == CORE_DB_SYNC_TAG_LOAD)
        return coreDbSyncOnLoadDone(sync, status);

    if (tag == CORE_DB_SYNC_TAG_SAVE)
        return coreDbSyncOnSaveDone(sync, status, nowMs);

    return coreDbSyncNotItsJob(sync);
}
