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
#include "dc_mem.h"

DC_STATIC_ASSERT(core_db_sync_schedule_text, SCHEDULE_TEXT_MAX <= MODEL_RESOURCELINK_TEXT_MAX);

static DcStatus coreDbSyncWriteDevice(SqlDb *db, const CoreDbDeviceRows *rows)
{
    DcStatus status = DC_OK;

    if (rows->hasDevice)
        status = ModelDb_Write(db, &rows->device);

    if (status == DC_OK && (rows->items.count > 0 || rows->items.ownCount > 0))
        status = ModelDb_WriteItems(db, &rows->items);

    return status;
}

static DcStatus coreDbSyncSaveJob(SqlDb *db, void *context)
{
    const CoreDbRow *row = (const CoreDbRow *)context;

    switch (row->kind)
    {
    case CORE_DB_ROW_DEVICE:
        return coreDbSyncWriteDevice(db, &row->as.device);
    case CORE_DB_ROW_RULE:
        return ModelDb_WriteRule(db, &row->as.rule.row);
    case CORE_DB_ROW_SCHEDULE:
        return ModelDb_WriteSchedule(db, row->as.json.id, row->as.json.text, row->as.json.length,
                                     row->as.json.isDeleted);
    case CORE_DB_ROW_RESOURCE_LINK:
        return ModelDb_WriteResourceLink(db, row->as.json.id, DcStr_Make(row->as.json.text, row->as.json.length),
                                         row->as.json.isDeleted);
    case CORE_DB_ROW_ALARM:
        return ModelDb_WriteAlarm(db, &row->as.alarm.row);
    case CORE_DB_ROW_SCENE:
        return ModelDb_WriteScene(db, &row->as.scene);
    case CORE_DB_ROW_GROUP:
        return ModelDb_WriteGroupRow(db, &row->as.group);
    case CORE_DB_ROW_COORDINATOR_PIN:
        return ModelDb_WriteCoordinatorPin(db, row->as.pin.ieee, row->as.pin.isPinned, row->as.pin.x,
                                           row->as.pin.y);
    case CORE_DB_ROW_SENSOR_DELETE:
        return ModelDb_DeleteSensor(db, row->as.sensorId);
    case CORE_DB_ROW_VIRTUAL:
        return ModelDb_WriteVirtual(db, &row->as.virtual);
    case CORE_DB_ROW_NONE:
        break;
    }

    return DC_ERR_INVALID;
}

static DcStatus coreDbSyncDeviceDeleteJob(SqlDb *db, void *context)
{
    return ModelDb_Delete(db, *(const uint64_t *)context);
}

void CoreDbSync_Init(CoreDbSync *sync, const CoreDbSyncCalls *calls, const CoreDbSources *sources)
{
    Dc_memset(sync, 0, sizeof(*sync));
    sync->calls = *calls;
    sync->sources = *sources;
    sync->saveJob.run = coreDbSyncSaveJob;
    sync->saveJob.context = &sync->lent;
    sync->deviceDeleteJob.run = coreDbSyncDeviceDeleteJob;
    sync->deviceDeleteJob.context = &sync->deviceDeletes[0];
}

void CoreDbSync_Start(CoreDbSync *sync)
{
    sync->hasDb = 1;
}

static uint32_t coreDbSyncIndexOf(const CoreDbSync *sync, const ModelDevice *device)
{
    return (uint32_t)(device - sync->sources.model->devices);
}

void CoreDbSync_OnModelEvent(CoreDbSync *sync, const ModelEvent *event)
{
    const Model *model = sync->sources.model;
    uint32_t index;

    /* a deleted device's rows are being deleted; a light's or a sensor's new name is its nodes or
       sensors row's, which the device's row writes */
    if (!event->device || event->type == MODEL_EVENT_DELETED)
        return;

    index = coreDbSyncIndexOf(sync, event->device);

    if (event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED)
        sync->isItemsDue[index] = 1;

    if (event->type == MODEL_EVENT_RESOURCES || event->type == MODEL_EVENT_ADDRESS ||
        event->type == MODEL_EVENT_OTA_VERSION ||
        (event->type == MODEL_EVENT_ITEM_CHANGED && event->item && event->item->def->name == model->names.name))
        sync->isDeviceDue[index] = 1;
}

void CoreDbSync_OnDeviceEvent(CoreDbSync *sync, const DeviceEvent *event)
{
    if (event->device && (event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_ANNOUNCED))
        sync->isDeviceDue[coreDbSyncIndexOf(sync, event->device)] = 1;
}

void CoreDbSync_DeviceDue(CoreDbSync *sync, const ModelDevice *device)
{
    sync->isDeviceDue[coreDbSyncIndexOf(sync, device)] = 1;
}

void CoreDbSync_GroupDue(CoreDbSync *sync, uint16_t address)
{
    const ModelGroups *groups = &sync->sources.model->groups;
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        if (groups->groups[i].address == address)
            sync->isGroupDue[i] = 1;
    }
}

void CoreDbSync_CoordinatorPinDue(CoreDbSync *sync, uint64_t ieee)
{
    sync->pinDueCoordinator = ieee;
}

int CoreDbSync_CanDeleteSensor(const CoreDbSync *sync)
{
    return sync->sensorDeleteCount < CORE_DB_SYNC_DELETES_MAX;
}

int CoreDbSync_CanDeleteDevice(const CoreDbSync *sync)
{
    return sync->deviceDeleteCount < CORE_DB_SYNC_DELETES_MAX;
}

DcStatus CoreDbSync_DeleteSensor(CoreDbSync *sync, uint16_t id)
{
    if (!CoreDbSync_CanDeleteSensor(sync))
        return DC_ERR_NO_SPACE;

    sync->sensorDeletes[sync->sensorDeleteCount] = id;
    sync->sensorDeleteCount++;
    return DC_OK;
}

DcStatus CoreDbSync_DeleteDevice(CoreDbSync *sync, const ModelDevice *device)
{
    uint32_t index = coreDbSyncIndexOf(sync, device);

    if (!CoreDbSync_CanDeleteDevice(sync))
        return DC_ERR_NO_SPACE;

    sync->isDeviceDue[index] = 0;
    sync->isItemsDue[index] = 0;
    sync->deviceDeletes[sync->deviceDeleteCount] = device->ieee;
    sync->deviceDeleteCount++;
    return DC_OK;
}

static int coreDbSyncSubmit(CoreDbSync *sync, uint16_t tag, StoreJob *job)
{
    return sync->calls.submit(sync->calls.context, tag, job) == DC_OK;
}

static void coreDbSyncDeviceDeleteNext(CoreDbSync *sync)
{
    if (sync->isDeviceDeleting || sync->deviceDeleteCount == 0)
        return;

    sync->isDeviceDeleting = coreDbSyncSubmit(sync, CORE_DB_SYNC_TAG_DEVICE_DELETE, &sync->deviceDeleteJob);
}

/* a device's row and its items due, 1 when one was found; its flags set again when the store
   took none */
static int coreDbSyncDevice(CoreDbSync *sync, DcStatus *refusal)
{
    Model *model = sync->sources.model;
    CoreDbDeviceRows *rows = &sync->lent.as.device;
    ModelDevice *device;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (!sync->isDeviceDue[i] && !sync->isItemsDue[i])
            continue;

        device = &model->devices[i];
        Dc_memset(rows, 0, sizeof(*rows));
        sync->lent.kind = CORE_DB_ROW_DEVICE;
        rows->hasDevice = sync->isDeviceDue[i] && Device_ToDbDevice(sync->sources.devices, device, &rows->device);

        if (sync->isItemsDue[i])
            (void)Model_StoreItems(model, device, sync->isFlushing, &rows->items);

        sync->isDeviceDue[i] = 0;
        sync->isItemsDue[i] = rows->items.count == MODEL_DB_ITEMS_WRITE_MAX;

        if (!rows->hasDevice && rows->items.count == 0 && rows->items.ownCount == 0)
            continue;

        if (!coreDbSyncSubmit(sync, CORE_DB_SYNC_TAG_SAVE, &sync->saveJob))
        {
            sync->isDeviceDue[i] = (uint8_t)rows->hasDevice;
            sync->isItemsDue[i] = 1;
            *refusal = DC_ERR_NO_SPACE;
            return 1;
        }

        sync->isSaving = 1;
        return 1;
    }

    return 0;
}

/* an alarm system's row as zll.db's alarm tables hold it, its texts the row's; 0 for no row */
static int coreDbSyncAlarmRow(const AlarmRow *row, ModelDbAlarmRow *out)
{
    static const uint8_t kinds[] = { 0, MODEL_DB_ALARM_SYSTEM, MODEL_DB_ALARM_ITEM, MODEL_DB_ALARM_CODE,
                                     MODEL_DB_ALARM_DEVICE, MODEL_DB_ALARM_DEVICE_DELETED };

    if (row->kind == ALARM_ROW_NONE || row->kind >= sizeof(kinds))
        return 0;

    out->kind = kinds[row->kind];
    out->suffix = row->suffix;
    out->value = row->value;
    out->uniqueId = row->uniqueId;
    out->flags = row->flags;
    return 1;
}

static void coreDbSyncJson(CoreDbSync *sync, CoreDbRowKind kind, uint16_t id, uint8_t isDeleted, DcStr text)
{
    CoreDbJsonRow *row = &sync->lent.as.json;

    sync->lent.kind = kind;
    row->id = id;
    row->isDeleted = isDeleted;
    row->length = text.length;
    Dc_memcpy(row->text, text.text, text.length);
}

/* The next row due of those not a device's into lent, *index its entry in its owner's table;
   CORE_DB_ROW_NONE for none. */
static CoreDbRowKind coreDbSyncNextRow(CoreDbSync *sync, uint32_t *index)
{
    Model *model = sync->sources.model;
    Rules *rules = sync->sources.rules;
    Schedules *schedules = sync->sources.schedules;
    ModelResourceLinks *links = &model->resourceLinks;
    CoreDbAlarmRow *alarm = &sync->lent.as.alarm;
    ModelVirtual *virtual;
    uint32_t i;

    sync->lent.kind = CORE_DB_ROW_NONE;

    for (i = 0; i < RULE_MAX; i++)
    {
        if (rules->entries[i].id != 0 && rules->entries[i].isSaveDue)
        {
            *index = i;
            sync->lent.kind = CORE_DB_ROW_RULE;
            Rules_ToDbRow(rules, &rules->entries[i], &sync->lent.as.rule);
            return CORE_DB_ROW_RULE;
        }
    }

    for (i = 0; i < SCHEDULE_MAX; i++)
    {
        if (schedules->entries[i].id != 0 && schedules->entries[i].isSaveDue)
        {
            *index = i;
            coreDbSyncJson(sync, CORE_DB_ROW_SCHEDULE, schedules->entries[i].id, schedules->entries[i].isDeleted,
                           Schedules_Text(schedules, &schedules->entries[i]));
            return CORE_DB_ROW_SCHEDULE;
        }
    }

    for (i = 0; i < MODEL_RESOURCELINKS_MAX; i++)
    {
        if (links->entries[i].id != 0 && links->entries[i].isSaveDue)
        {
            *index = i;
            coreDbSyncJson(sync, CORE_DB_ROW_RESOURCE_LINK, links->entries[i].id, links->entries[i].isDeleted,
                           ModelResourceLinks_Text(links, &links->entries[i]));
            return CORE_DB_ROW_RESOURCE_LINK;
        }
    }

    if (Alarm_NextRow(sync->sources.alarm, &alarm->alarm) && coreDbSyncAlarmRow(&alarm->alarm, &alarm->row))
    {
        sync->lent.kind = CORE_DB_ROW_ALARM;
        return CORE_DB_ROW_ALARM;
    }

    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        if (model->scenes.scenes[i].group != 0 && model->scenes.scenes[i].isSaveDue)
        {
            *index = i;
            sync->lent.kind = CORE_DB_ROW_SCENE;
            sync->lent.as.scene = model->scenes.scenes[i];
            return CORE_DB_ROW_SCENE;
        }
    }

    for (i = 0; i < model->groups.count; i++)
    {
        if (sync->isGroupDue[i])
        {
            *index = i;
            sync->lent.kind = CORE_DB_ROW_GROUP;
            sync->lent.as.group = model->groups.groups[i];
            return CORE_DB_ROW_GROUP;
        }
    }

    if (sync->pinDueCoordinator != 0)
    {
        sync->lent.kind = CORE_DB_ROW_COORDINATOR_PIN;
        sync->lent.as.pin.ieee = sync->pinDueCoordinator;
        sync->lent.as.pin.isPinned = model->pinnedCoordinator == sync->pinDueCoordinator;
        sync->lent.as.pin.x = model->coordinatorPinX;
        sync->lent.as.pin.y = model->coordinatorPinY;
        return CORE_DB_ROW_COORDINATOR_PIN;
    }

    if (sync->sensorDeleteCount > 0)
    {
        sync->lent.kind = CORE_DB_ROW_SENSOR_DELETE;
        sync->lent.as.sensorId = sync->sensorDeletes[0];
        return CORE_DB_ROW_SENSOR_DELETE;
    }

    for (i = 0; i < MODEL_VIRTUAL_MAX; i++)
    {
        virtual = &model->virtuals.entries[i];

        if (virtual->isUsed && virtual->isSaveDue)
        {
            *index = i;
            sync->lent.kind = CORE_DB_ROW_VIRTUAL;
            Model_ToDbVirtualWrite(model, virtual, &sync->lent.as.virtual);
            return CORE_DB_ROW_VIRTUAL;
        }
    }

    return CORE_DB_ROW_NONE;
}

/* the row lent, of the entry at index in its owner's table, taken by the store: no longer due
   with its owner; a deleted one's entry freed */
static void coreDbSyncTaken(CoreDbSync *sync, uint32_t i)
{
    Model *model = sync->sources.model;

    switch (sync->lent.kind)
    {
    case CORE_DB_ROW_RULE:
        Rules_Saved(sync->sources.rules, &sync->sources.rules->entries[i]);
        break;
    case CORE_DB_ROW_SCHEDULE:
        Schedules_Saved(sync->sources.schedules, &sync->sources.schedules->entries[i]);
        break;
    case CORE_DB_ROW_RESOURCE_LINK:
        ModelResourceLinks_Saved(&model->resourceLinks.entries[i]);
        break;
    case CORE_DB_ROW_ALARM:
        Alarm_RowSaved(sync->sources.alarm, &sync->lent.as.alarm.alarm);
        break;
    case CORE_DB_ROW_SCENE:
        ModelScenes_Saved(&model->scenes.scenes[i]);
        break;
    case CORE_DB_ROW_GROUP:
        sync->isGroupDue[i] = 0;
        break;
    case CORE_DB_ROW_COORDINATOR_PIN:
        sync->pinDueCoordinator = 0;
        break;
    case CORE_DB_ROW_SENSOR_DELETE:
        sync->sensorDeleteCount--;
        Dc_memmove(&sync->sensorDeletes[0], &sync->sensorDeletes[1], sync->sensorDeleteCount * sizeof(uint16_t));
        break;
    case CORE_DB_ROW_VIRTUAL:
        model->virtuals.entries[i].isSaveDue = 0;
        break;
    case CORE_DB_ROW_DEVICE:
    case CORE_DB_ROW_NONE:
        break;
    }
}

DcStatus CoreDbSync_Next(CoreDbSync *sync)
{
    DcStatus refusal = DC_OK;
    uint32_t index = 0;

    if (!sync->hasDb)
        return DC_OK;

    coreDbSyncDeviceDeleteNext(sync);

    if (sync->isSaving || coreDbSyncDevice(sync, &refusal))
        return refusal;

    if (coreDbSyncNextRow(sync, &index) == CORE_DB_ROW_NONE)
        return DC_OK;

    if (!coreDbSyncSubmit(sync, CORE_DB_SYNC_TAG_SAVE, &sync->saveJob))
        return DC_ERR_NO_SPACE;

    coreDbSyncTaken(sync, index);
    sync->isSaving = 1;
    return DC_OK;
}

void CoreDbSync_Flush(CoreDbSync *sync)
{
    sync->isFlushing = 1;
    Dc_memset(sync->isItemsDue, 1, sizeof(sync->isItemsDue));
}

int CoreDbSync_IsFlushed(const CoreDbSync *sync)
{
    return sync->isFlushing && !sync->isSaving;
}

CoreDbSyncResult CoreDbSync_OnJobDone(CoreDbSync *sync, uint16_t tag, DcStatus status)
{
    if (tag == CORE_DB_SYNC_TAG_DEVICE_DELETE && sync->isDeviceDeleting)
    {
        sync->isDeviceDeleting = 0;
        sync->deviceDeleteCount--;
        Dc_memmove(&sync->deviceDeletes[0], &sync->deviceDeletes[1], sync->deviceDeleteCount * sizeof(uint64_t));
        coreDbSyncDeviceDeleteNext(sync);

        if (status != DC_OK)
            return CORE_DB_SYNC_DELETE_FAILED;

        return CORE_DB_SYNC_DELETED;
    }

    if (tag != CORE_DB_SYNC_TAG_SAVE || !sync->isSaving)
        return CORE_DB_SYNC_NOTHING;

    sync->isSaving = 0;

    if (status != DC_OK)
    {
        sync->stats.savesFailed++;
        return CORE_DB_SYNC_SAVE_FAILED;
    }

    sync->stats.saves++;
    return CORE_DB_SYNC_SAVED;
}
