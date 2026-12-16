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
#include "model_uid.h"

DC_STATIC_ASSERT(core_db_sync_schedule_text, SCHEDULE_TEXT_MAX <= MODEL_RESOURCELINK_TEXT_MAX);
DC_STATIC_ASSERT(core_db_sync_alarm_hash, ALARM_HASH_MAX < MODEL_DB_ALARM_CODE_MAX);
DC_STATIC_ASSERT(core_db_sync_alarm_uniqueid, ALARM_UNIQUEID_MAX < MODEL_DB_ALARM_UNIQUEID_MAX);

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

static DcStatus coreDbSyncLoadJob(SqlDb *db, void *context)
{
    return ModelDb_Read(db, (ModelDbLoaded *)context);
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
    sync->loadJob.run = coreDbSyncLoadJob;
    sync->loadJob.context = &sync->loaded;
    sync->saveJob.run = coreDbSyncSaveJob;
    sync->saveJob.context = &sync->saveRow;
    sync->deviceDeleteJob.run = coreDbSyncDeviceDeleteJob;
    sync->deviceDeleteJob.context = &sync->deviceDeletes[0];
}

DcStatus CoreDbSync_Load(CoreDbSync *sync)
{
    DcStatus status = sync->calls.submit(sync->calls.context, CORE_DB_SYNC_TAG_LOAD, &sync->loadJob);

    sync->isLoading = status == DC_OK;
    sync->canWrite = sync->isLoading;
    return status;
}

/* Restores the loaded rules rows; their owner column is not read. Rules_HoldIds reserves every
   id of zll.db's rules table, also one whose row Rules_Restore refused. */
static void coreDbSyncRestoreRules(CoreDbSync *sync)
{
    const ModelDbRules *loaded = &sync->loaded.rules;
    const ModelDbRule *row;
    uint32_t i;

    Rules_HoldIds(sync->sources.rules, &loaded->held);

    for (i = 0; i < loaded->count; i++)
    {
        row = &loaded->rows[i];
        (void)Rules_Restore(sync->sources.rules, row->id, DcStr_Bounded(row->name, sizeof(row->name)),
                            DcStr_Bounded(row->created, sizeof(row->created)),
                            DcStr_Bounded(row->status, sizeof(row->status)), row->periodicMs, row->timesTriggered,
                            DcStr_Make(loaded->pool + row->conditionsAt, row->conditionsLength),
                            DcStr_Make(loaded->pool + row->actionsAt, row->actionsLength));
    }
}

/* Restores the loaded schedules rows, their next times reckoned from the model's wall clock.
   Schedules_HoldIds reserves every id of zll.db's schedules table. */
static void coreDbSyncRestoreSchedules(CoreDbSync *sync)
{
    const ModelDbSchedules *loaded = &sync->loaded.schedules;
    int64_t nowS = (int64_t)(sync->sources.model->wallMs / 1000u);
    uint32_t i;

    Schedules_HoldIds(sync->sources.schedules, &loaded->held);

    for (i = 0; i < loaded->count; i++)
        (void)Schedules_Restore(sync->sources.schedules, loaded->ids[i],
                                DcStr_Make(loaded->pool + loaded->at[i], loaded->length[i]), nowS);
}

/* Restores the loaded resourcelinks rows. ModelResourceLinks_HoldIds reserves every id of
   zll.db's resourcelinks table. */
static void coreDbSyncRestoreResourceLinks(CoreDbSync *sync)
{
    const ModelDbResourceLinks *loaded = &sync->loaded.resourceLinks;
    ModelResourceLinks *links = &sync->sources.model->resourceLinks;
    uint32_t i;

    ModelResourceLinks_HoldIds(links, &loaded->held);

    for (i = 0; i < loaded->count; i++)
        (void)ModelResourceLinks_Restore(links, loaded->ids[i],
                                         DcStr_Make(loaded->pool + loaded->at[i], loaded->length[i]));
}

/* Restores alarm system 1 from its loaded rows and starts it: ALARM_START_FROM_DB with rows,
   ALARM_START_NEW when zll.db has none, ALARM_START_NO_DB without a successful load (then its rows
   are never written). loaded.alarm.code is zeroed in every case. */
static void coreDbSyncRestoreAlarm(CoreDbSync *sync, uint32_t nowMs, CoreDbAlarmRestored *out)
{
    AlarmSystem *alarm = sync->sources.alarm;
    ModelDbAlarm *loaded = &sync->loaded.alarm;
    int isLoaded = sync->isLoaded;
    DcStr uniqueId;
    uint64_t ieee;
    uint32_t i;

    out->start = ALARM_START_NO_DB;
    out->unrestored = loaded->dropped;

    for (i = 0; isLoaded && i < loaded->itemCount; i++)
        (void)Alarm_RestoreItem(alarm, DcStr_Bounded(loaded->items[i].suffix, sizeof(loaded->items[i].suffix)),
                                DcStr_Make(loaded->items[i].value, loaded->items[i].valueLength));

    for (i = 0; isLoaded && i < loaded->deviceCount; i++)
    {
        uniqueId = DcStr_Bounded(loaded->devices[i].uniqueId, sizeof(loaded->devices[i].uniqueId));

        if (ModelUid_DeviceOf(uniqueId, &ieee) == DC_OK)
            (void)Alarm_RestoreDevice(alarm, uniqueId, ieee, loaded->devices[i].flags);
        else
            out->unrestored++;
    }

    if (isLoaded && loaded->codeLength > 0 && !Alarm_RestoreCode(alarm, DcStr_Make(loaded->code, loaded->codeLength)))
        out->unrestored++;

    Dc_memset(loaded->code, 0, sizeof(loaded->code));

    if (isLoaded && loaded->itemCount > 0)
        out->start = ALARM_START_FROM_DB;
    else if (isLoaded)
        out->start = ALARM_START_NEW;

    Alarm_Start(alarm, out->start, nowMs);
    out->unrestored += alarm->stats.unreadable;
}

int CoreDbSync_Restore(CoreDbSync *sync, uint32_t nowMs, CoreDbAlarmRestored *alarm)
{
    Model *model = sync->sources.model;
    const ModelDbLoaded *loaded = &sync->loaded;

    if (!sync->isLoaded)
    {
        coreDbSyncRestoreAlarm(sync, nowMs, alarm);
        return 0;
    }

    Model_RestoreGroups(model, loaded->groups, loaded->groupCount);
    model->scenes = loaded->scenes;

    /* before the rules, whose conditions by uniqueid look up these ids */
    Model_RestoreRestIds(model, &loaded->lights, &loaded->sensors);
    Model_RestoreVirtuals(model, loaded->virtuals, loaded->virtualCount);
    coreDbSyncRestoreSchedules(sync);
    coreDbSyncRestoreResourceLinks(sync);
    coreDbSyncRestoreRules(sync);
    coreDbSyncRestoreAlarm(sync, nowMs, alarm);
    model->groups.allAddress = loaded->allGroup;
    model->dbBridgeId = loaded->bridgeId;
    model->pinnedCoordinator = loaded->pinnedCoordinator;
    model->coordinatorPinX = loaded->coordinatorPinX;
    model->coordinatorPinY = loaded->coordinatorPinY;
    Dc_memcpy(model->dbUuid, loaded->uuid, sizeof(model->dbUuid));
    Device_Restore(sync->sources.devices, loaded->devices, loaded->count, nowMs);
    Device_RestoreNodes(sync->sources.devices, loaded->nodes, loaded->nodeCount);

    /* With isNodesListed, Device_UnknownMask takes a bind target absent from the model for one
       the network does not know: set only when ModelDb_Read dropped no device or node row. */
    if (loaded->dropped == 0 && loaded->unreadable == 0 && loaded->nodesDropped == 0)
        Device_KnowAllNodes(sync->sources.devices);

    return 1;
}

static uint32_t coreDbSyncIndexOf(const CoreDbSync *sync, const ModelDevice *device)
{
    return (uint32_t)(device - sync->sources.model->devices);
}

void CoreDbSync_OnModelEvent(CoreDbSync *sync, const ModelEvent *event)
{
    const Model *model = sync->sources.model;
    uint32_t index;

    /* a deleted device's rows are deleted, not written; a light's or a sensor's new name is in its
       nodes or sensors row, which ModelDb_Write writes with the devices row */
    if (!event->device || event->type == MODEL_EVENT_DELETED)
        return;

    index = coreDbSyncIndexOf(sync, event->device);

    if (event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED)
        sync->isItemsChanged[index] = 1;

    if (event->type == MODEL_EVENT_RESOURCES || event->type == MODEL_EVENT_ADDRESS ||
        event->type == MODEL_EVENT_OTA_VERSION ||
        (event->type == MODEL_EVENT_ITEM_CHANGED && event->item && event->item->def->name == model->names.name))
        sync->isDeviceChanged[index] = 1;
}

void CoreDbSync_OnDeviceEvent(CoreDbSync *sync, const DeviceEvent *event)
{
    if (event->device && (event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_ANNOUNCED))
        sync->isDeviceChanged[coreDbSyncIndexOf(sync, event->device)] = 1;
}

void CoreDbSync_DeviceChanged(CoreDbSync *sync, const ModelDevice *device)
{
    sync->isDeviceChanged[coreDbSyncIndexOf(sync, device)] = 1;
}

void CoreDbSync_GroupChanged(CoreDbSync *sync, uint16_t address)
{
    const ModelGroups *groups = &sync->sources.model->groups;
    uint32_t i;

    for (i = 0; i < groups->count; i++)
    {
        if (groups->groups[i].address == address)
            sync->isGroupChanged[i] = 1;
    }
}

void CoreDbSync_CoordinatorPinChanged(CoreDbSync *sync, uint64_t ieee)
{
    sync->coordinatorPinChanged = ieee;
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

    sync->isDeviceChanged[index] = 0;
    sync->isItemsChanged[index] = 0;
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

/* Submits the first changed device's rows; 1 when a device was submitted or refused. On refusal
   isDeviceChanged and isItemsChanged are set again and *refusal is DC_ERR_NO_SPACE. */
static int coreDbSyncDevice(CoreDbSync *sync, DcStatus *refusal)
{
    Model *model = sync->sources.model;
    CoreDbDeviceRows *rows = &sync->saveRow.as.device;
    ModelDevice *device;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (!sync->isDeviceChanged[i] && !sync->isItemsChanged[i])
            continue;

        device = &model->devices[i];
        Dc_memset(rows, 0, sizeof(*rows));
        sync->saveRow.kind = CORE_DB_ROW_DEVICE;
        rows->hasDevice = sync->isDeviceChanged[i] && Device_ToDbDevice(sync->sources.devices, device, &rows->device);

        if (sync->isItemsChanged[i])
            (void)Model_StoreItems(model, device, sync->isFlushing, &rows->items);

        sync->isDeviceChanged[i] = 0;
        sync->isItemsChanged[i] = rows->items.count == MODEL_DB_ITEMS_WRITE_MAX;

        if (!rows->hasDevice && rows->items.count == 0 && rows->items.ownCount == 0)
            continue;

        if (!coreDbSyncSubmit(sync, CORE_DB_SYNC_TAG_SAVE, &sync->saveJob))
        {
            sync->isDeviceChanged[i] = (uint8_t)rows->hasDevice;
            sync->isItemsChanged[i] = 1;
            *refusal = DC_ERR_NO_SPACE;
            return 1;
        }

        sync->isSaving = 1;
        return 1;
    }

    return 0;
}

/* AlarmRowKind mapped to zll.db's alarm row kinds; out's text pointers point into row. 0 for
   ALARM_ROW_NONE. */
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
    CoreDbJsonRow *row = &sync->saveRow.as.json;

    sync->saveRow.kind = kind;
    row->id = id;
    row->isDeleted = isDeleted;
    row->length = text.length;
    Dc_memcpy(row->text, text.text, text.length);
}

/* Copies the next changed row that is not a device's into saveRow and returns its kind, or
   CORE_DB_ROW_NONE; *index is its entry in its owner's table, for coreDbSyncSubmitted. */
static CoreDbRowKind coreDbSyncNextRow(CoreDbSync *sync, uint32_t *index)
{
    Model *model = sync->sources.model;
    Rules *rules = sync->sources.rules;
    Schedules *schedules = sync->sources.schedules;
    ModelResourceLinks *links = &model->resourceLinks;
    CoreDbAlarmRow *alarm = &sync->saveRow.as.alarm;
    ModelVirtual *virtual;
    uint32_t i;

    sync->saveRow.kind = CORE_DB_ROW_NONE;

    for (i = 0; i < RULE_MAX; i++)
    {
        if (rules->entries[i].id != 0 && rules->entries[i].isSaveDue)
        {
            *index = i;
            sync->saveRow.kind = CORE_DB_ROW_RULE;
            Rules_ToDbRow(rules, &rules->entries[i], &sync->saveRow.as.rule);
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
        sync->saveRow.kind = CORE_DB_ROW_ALARM;
        return CORE_DB_ROW_ALARM;
    }

    for (i = 0; i < MODEL_SCENE_MAX; i++)
    {
        if (model->scenes.scenes[i].group != 0 && model->scenes.scenes[i].isSaveDue)
        {
            *index = i;
            sync->saveRow.kind = CORE_DB_ROW_SCENE;
            sync->saveRow.as.scene = model->scenes.scenes[i];
            return CORE_DB_ROW_SCENE;
        }
    }

    for (i = 0; i < model->groups.count; i++)
    {
        if (sync->isGroupChanged[i])
        {
            *index = i;
            sync->saveRow.kind = CORE_DB_ROW_GROUP;
            sync->saveRow.as.group = model->groups.groups[i];
            return CORE_DB_ROW_GROUP;
        }
    }

    if (sync->coordinatorPinChanged != 0)
    {
        sync->saveRow.kind = CORE_DB_ROW_COORDINATOR_PIN;
        sync->saveRow.as.pin.ieee = sync->coordinatorPinChanged;
        sync->saveRow.as.pin.isPinned = model->pinnedCoordinator == sync->coordinatorPinChanged;
        sync->saveRow.as.pin.x = model->coordinatorPinX;
        sync->saveRow.as.pin.y = model->coordinatorPinY;
        return CORE_DB_ROW_COORDINATOR_PIN;
    }

    if (sync->sensorDeleteCount > 0)
    {
        sync->saveRow.kind = CORE_DB_ROW_SENSOR_DELETE;
        sync->saveRow.as.sensorId = sync->sensorDeletes[0];
        return CORE_DB_ROW_SENSOR_DELETE;
    }

    for (i = 0; i < MODEL_VIRTUAL_MAX; i++)
    {
        virtual = &model->virtuals.entries[i];

        if (virtual->isUsed && virtual->isSaveDue)
        {
            *index = i;
            sync->saveRow.kind = CORE_DB_ROW_VIRTUAL;
            Model_ToDbVirtualWrite(model, virtual, &sync->saveRow.as.virtual);
            return CORE_DB_ROW_VIRTUAL;
        }
    }

    return CORE_DB_ROW_NONE;
}

/* After the store accepted saveRow: clears the row's changed mark at its owner (Rules_Saved,
   Schedules_Saved, ModelResourceLinks_Saved, Alarm_RowSaved, ModelScenes_Saved, or the flags
   here), which also frees the entry of a deleted rule, schedule, link or scene. */
static void coreDbSyncSubmitted(CoreDbSync *sync, uint32_t i)
{
    Model *model = sync->sources.model;

    switch (sync->saveRow.kind)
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
        Alarm_RowSaved(sync->sources.alarm, &sync->saveRow.as.alarm.alarm);
        break;
    case CORE_DB_ROW_SCENE:
        ModelScenes_Saved(&model->scenes.scenes[i]);
        break;
    case CORE_DB_ROW_GROUP:
        sync->isGroupChanged[i] = 0;
        break;
    case CORE_DB_ROW_COORDINATOR_PIN:
        sync->coordinatorPinChanged = 0;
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

    if (!sync->canWrite)
        return DC_OK;

    coreDbSyncDeviceDeleteNext(sync);

    if (sync->isSaving || coreDbSyncDevice(sync, &refusal))
        return refusal;

    if (coreDbSyncNextRow(sync, &index) == CORE_DB_ROW_NONE)
        return DC_OK;

    if (!coreDbSyncSubmit(sync, CORE_DB_SYNC_TAG_SAVE, &sync->saveJob))
        return DC_ERR_NO_SPACE;

    coreDbSyncSubmitted(sync, index);
    sync->isSaving = 1;
    return DC_OK;
}

void CoreDbSync_Flush(CoreDbSync *sync)
{
    sync->isFlushing = 1;
    Dc_memset(sync->isItemsChanged, 1, sizeof(sync->isItemsChanged));
}

int CoreDbSync_IsFlushed(const CoreDbSync *sync)
{
    return sync->isFlushing && !sync->isSaving;
}

CoreDbSyncResult CoreDbSync_OnJobDone(CoreDbSync *sync, uint16_t tag, DcStatus status)
{
    if (tag == CORE_DB_SYNC_TAG_LOAD && sync->isLoading)
    {
        sync->isLoading = 0;
        sync->isLoaded = status == DC_OK;

        if (!sync->isLoaded)
            return CORE_DB_SYNC_LOAD_FAILED;

        return CORE_DB_SYNC_LOADED;
    }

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
