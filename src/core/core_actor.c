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
#include "u_sstream_ex.h"

#define MODEL_ACTOR_TAG_LOAD 1
#define MODEL_ACTOR_TAG_SAVE 2

/* The model's refusals of text, logged once each time one is counted (coding rules §7). */
typedef struct ModelActorRefusals
{
    uint32_t names;
    uint32_t groupsOverlong;
    uint32_t groupsRefused;
} ModelActorRefusals;

/* What one save writes: a device's rows, when they are due, and its items due. */
typedef struct ModelActorSave
{
    int hasDevice;
    ModelKeptDevice device;
    ModelKeptItems items;
} ModelActorSave;

typedef struct ModelActor
{
    struct am_actor actor;
    Model model;
    uint32_t timerId;               /* the arming awaited; an expiry of another is late */
    int isArmed;
    uint32_t armedAtMs;
    uint32_t sendsFailed;
    StoreJob loadJob;
    StoreJob saveJob;
    ModelKept kept;                 /* the load's, the store's until it answers */
    ModelActorSave lent;            /* the save's, likewise */
    int isLoading;                  /* the start is answered once the load is */
    uint16_t startTag;
    int isKeeping;                  /* the store took the load: devices are kept in this run */
    int isSaving;
    uint8_t isSaveDue[MODEL_DEVICE_MAX];
    uint8_t isItemsDue[MODEL_DEVICE_MAX];   /* an item of it changed */
    int isFlushing;                 /* stopping: every item due is kept before the stop is reported */
    uint16_t stopTag;
    uint32_t saves;
    uint32_t savesFailed;
    ModelActorRefusals logged;      /* the refusals logged so far */
    CoreActorWatch watch;          /* 0: none */
    void *watchContext;
} ModelActor;

static ModelActor s_modelActor;

static uint32_t modelActorNowMs(void)
{
    return (uint32_t)Pl_MonotonicMs();
}

static void modelActorPutIeee(DcLogLine *line, uint64_t ieee)
{
    U_sstream_put_str(&line->ss, "0x");
    U_sstream_put_hex_u64(&line->ss, ieee, 16, 1);
}

static void modelActorPutDevice(DcLogLine *line, const ModelDevice *device)
{
    U_sstream_put_str(&line->ss, "device ");
    modelActorPutIeee(line, device->ieee);
    U_sstream_put_str(&line->ss, " at 0x");
    U_sstream_put_hex_u64(&line->ss, device->networkAddress, 4, 1);
}

/* What the chosen DDF makes of the device: its sub-devices, by type. */
static void modelActorPutCompiled(DcLogLine *line, const DdfDevice *ddf)
{
    uint32_t i;

    if (!ddf)
        return;

    U_sstream_put_str(&line->ss, ":");

    for (i = 0; i < ddf->subDeviceCount; i++)
    {
        U_sstream_put_str(&line->ss, " ");
        U_sstream_put_str(&line->ss, DcAtoms_Text(s_modelActor.model.atoms, ddf->subDevices[i].type).text);
    }
}

static void modelActorPutDdf(DcLogLine *line, const ModelDevice *device)
{
    if (!device->isMatched)
        return;

    if (device->ddf.hasChoice)
    {
        U_sstream_put_str(&line->ss, ", DDF ");
        U_sstream_put_str(&line->ss, DdfIndex_Path(s_modelActor.model.ddf, device->ddf.chosen));

        if (!s_modelActor.model.ddf->entries[device->ddf.chosen].device)
            U_sstream_put_str(&line->ss, " (not compiled)");

        if (DdfIndex_MatchExpr(s_modelActor.model.ddf, device->ddf.chosen))
            U_sstream_put_str(&line->ss, " (its matchexpr true)");
    }
    else
    {
        U_sstream_put_str(&line->ss, ", no DDF");
    }

    if (device->ddf.scriptsFalse != 0)
    {
        U_sstream_put_str(&line->ss, ", ");
        U_sstream_put_ulonglong(&line->ss, device->ddf.scriptsFalse);
        U_sstream_put_str(&line->ss, " left out by their matchexpr");
    }
}

static void modelActorPutResources(DcLogLine *line, const ModelDevice *device)
{
    const Model *model = &s_modelActor.model;
    uint32_t items = 0;
    uint32_t i;

    for (i = 0; i < device->resourceCount; i++)
        items += model->resources[device->firstResource + i].itemCount;

    U_sstream_put_str(&line->ss, " has its resources: ");
    U_sstream_put_ulonglong(&line->ss, device->resourceCount);
    U_sstream_put_str(&line->ss, " sub-devices, ");
    U_sstream_put_ulonglong(&line->ss, items);
    U_sstream_put_str(&line->ss, " items");
    modelActorPutCompiled(line, device->ddfDevice);
}

/* What its interview, or the earlier run that kept it, holds of the device. */
static void modelActorLogInterviewed(const ModelDevice *device, const char *how)
{
    DcLogLine line;
    uint32_t i;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    modelActorPutDevice(&line, device);
    U_sstream_put_str(&line.ss, how);
    U_sstream_put_str(&line.ss, ": endpoints");

    for (i = 0; i < device->endpointCount; i++)
    {
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_hex_u64(&line.ss, device->endpoints[i], 2, 1);
    }

    if (device->endpointCount == 0)
        U_sstream_put_str(&line.ss, " none");

    if (device->basicEndpoint == 0)
    {
        U_sstream_put_str(&line.ss, ", no Basic");
    }
    else
    {
        U_sstream_put_str(&line.ss, ", \"");
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_modelActor.model.atoms, device->manufacturer).text);
        U_sstream_put_str(&line.ss, "\" \"");
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_modelActor.model.atoms, device->model).text);
        U_sstream_put_str(&line.ss, "\"");
    }

    modelActorPutDdf(&line, device);
    DcLog_LineEnd(&line);
}

/* An item a DDF script set: changed at info, the same value again at debug. Items hold no key. */
static void modelActorLogItem(const ModelEvent *event)
{
    char text[MODEL_ITEM_TEXT_MAX];
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    if (event->type == MODEL_EVENT_ITEM_SET)
        level = DC_LOG_LEVEL_DEBUG;

    (void)ModelItem_Text(event->item, text, sizeof(text));
    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    modelActorPutDevice(&line, event->device);
    U_sstream_put_str(&line.ss, " ");
    U_sstream_put_str(&line.ss, DcAtoms_Text(s_modelActor.model.atoms, event->resource->ddf->type).text);
    U_sstream_put_str(&line.ss, " ");
    U_sstream_put_str(&line.ss, DcAtoms_Text(s_modelActor.model.atoms, event->item->ddf->name).text);
    U_sstream_put_str(&line.ss, " = ");
    U_sstream_put_str(&line.ss, text);

    if (event->type == MODEL_EVENT_ITEM_SET)
        U_sstream_put_str(&line.ss, " (unchanged)");

    DcLog_LineEnd(&line);
}

/* A binding made, its reports configured, or a round's end. */
static const char *const s_changeResults[] = { "open", "finished", "failed", "refused", "cancelled", "replaced",
                                                 "gone" };

/* A request's end: its id, its result, a refusal's status, and how many writes and reads it took. */
static void modelActorLogRequest(const ModelEvent *event)
{
    const ModelChange *change = &event->request->change;
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;
    uint32_t t;

    if (change->result == MODEL_CHANGE_FAILED || change->result == MODEL_CHANGE_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    modelActorPutDevice(&line, event->device);
    U_sstream_put_str(&line.ss, " request ");
    U_sstream_put_ulonglong(&line.ss, event->request->id);
    U_sstream_put_str(&line.ss, " ");

    if ((uint32_t)change->result < sizeof(s_changeResults) / sizeof(s_changeResults[0]))
        U_sstream_put_str(&line.ss, s_changeResults[change->result]);

    for (t = 0; change->result == MODEL_CHANGE_REFUSED && t < change->targetCount; t++)
    {
        if (change->targets[t].status != 0)
        {
            U_sstream_put_str(&line.ss, " status ");
            U_sstream_put_hex_u64(&line.ss, change->targets[t].status, 2, 1);
        }
    }

    U_sstream_put_str(&line.ss, ", sends ");
    U_sstream_put_ulonglong(&line.ss, change->sent);
    U_sstream_put_str(&line.ss, ", writes ");
    U_sstream_put_ulonglong(&line.ss, change->writes);
    U_sstream_put_str(&line.ss, ", reads ");
    U_sstream_put_ulonglong(&line.ss, change->reads);
    DcLog_LineEnd(&line);
}

static void modelActorLogBinding(const ModelEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    if (event->type == MODEL_EVENT_BINDINGS_FAILED || event->type == MODEL_EVENT_UNBIND_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    modelActorPutDevice(&line, event->device);

    if (event->type == MODEL_EVENT_UNBOUND || event->type == MODEL_EVENT_UNBIND_REFUSED)
    {
        U_sstream_put_str(&line.ss, " cluster 0x");
        U_sstream_put_hex_u64(&line.ss, event->stray.clusterId, 4, 1);
        U_sstream_put_str(&line.ss, " of endpoint 0x");
        U_sstream_put_hex_u64(&line.ss, event->stray.srcEndpoint, 2, 1);

        if (event->stray.dstMode == ZDP_CODEC_BIND_GROUP)
        {
            U_sstream_put_str(&line.ss, " to group ");
            U_sstream_put_ulonglong(&line.ss, event->stray.group);
        }
        else if (event->stray.dstIeee != s_modelActor.model.coordinator)
        {
            U_sstream_put_str(&line.ss, " to ");
            modelActorPutIeee(&line, event->stray.dstIeee);
            U_sstream_put_str(&line.ss, " 0x");
            U_sstream_put_hex_u64(&line.ss, event->stray.dstEndpoint, 2, 1);
            U_sstream_put_str(&line.ss, ", unknown,");
        }
        else
        {
            U_sstream_put_str(&line.ss, " to the coordinator's 0x");
            U_sstream_put_hex_u64(&line.ss, event->stray.dstEndpoint, 2, 1);
        }
    }

    if (event->binding)
    {
        U_sstream_put_str(&line.ss, " cluster 0x");
        U_sstream_put_hex_u64(&line.ss, event->binding->ddf->cluster, 4, 1);
        U_sstream_put_str(&line.ss, " of endpoint 0x");
        U_sstream_put_hex_u64(&line.ss, event->binding->ddf->srcEp, 2, 1);
    }

    if (event->type == MODEL_EVENT_BOUND && event->binding->isGroupcast)
    {
        U_sstream_put_str(&line.ss, " bound to group ");
        U_sstream_put_ulonglong(&line.ss, event->binding->group);
    }
    else if (event->type == MODEL_EVENT_BOUND)
    {
        U_sstream_put_str(&line.ss, " bound to the coordinator");
    }
    else if (event->type == MODEL_EVENT_REPORTING)
    {
        U_sstream_put_str(&line.ss, " reports configured: ");
        U_sstream_put_ulonglong(&line.ss, event->count);
    }
    else if (event->type == MODEL_EVENT_UNBOUND)
    {
        U_sstream_put_str(&line.ss, " unbound: its DDF, config/group or the network no longer names it");
    }
    else if (event->type == MODEL_EVENT_UNBIND_REFUSED)
    {
        U_sstream_put_str(&line.ss, " not unbound: the device refused, asked again next round");
    }
    else if (event->type == MODEL_EVENT_BINDINGS_CHECKED)
    {
        U_sstream_put_str(&line.ss, " bindings checked, round ");
        U_sstream_put_ulonglong(&line.ss, event->device->bind.round);
        U_sstream_put_str(&line.ss, ": reports checked ");
        U_sstream_put_ulonglong(&line.ss, event->count);
    }
    else
    {
        U_sstream_put_str(&line.ss, " binding round failed: tried again, told once until one is done");
    }

    DcLog_LineEnd(&line);
}

/* What the store is to keep of a device, written once no other save is with the store. */
static void modelActorSaveDue(const ModelEvent *event)
{
    if (event->type == MODEL_EVENT_ITEM_CHANGED || event->type == MODEL_EVENT_ITEM_SET)
        s_modelActor.isItemsDue[event->device - s_modelActor.model.devices] = 1;

    if (event->type != MODEL_EVENT_INTERVIEWED && event->type != MODEL_EVENT_RESOURCES &&
        event->type != MODEL_EVENT_ANNOUNCED && event->type != MODEL_EVENT_ADDRESS &&
        event->type != MODEL_EVENT_OTA_VERSION)
        return;

    s_modelActor.isSaveDue[event->device - s_modelActor.model.devices] = 1;
}

static void modelActorOnEvent(void *context, const ModelEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    (void)context;

    if (event->device)
        modelActorSaveDue(event);

    if (s_modelActor.watch)
        s_modelActor.watch(s_modelActor.watchContext, event);

    if (event->type == MODEL_EVENT_INTERVIEWED)
    {
        modelActorLogInterviewed(event->device, " interviewed");
        return;
    }

    if (event->type == MODEL_EVENT_RESTORED && event->device->interview.state == INTERVIEW_DONE)
    {
        modelActorLogInterviewed(event->device, " kept");
        return;
    }

    if (event->type == MODEL_EVENT_TABLE_FULL)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "no room for device ");
        modelActorPutIeee(&line, event->ieee);
        DcLog_LineEnd(&line);
        return;
    }

    if (event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED)
    {
        modelActorLogItem(event);
        return;
    }

    if (event->type == MODEL_EVENT_SCRIPT_ERROR)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        modelActorPutDevice(&line, event->device);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_modelActor.model.atoms, event->resource->ddf->type).text);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_modelActor.model.atoms, event->item->ddf->name).text);
        U_sstream_put_str(&line.ss, " script failed: ");
        U_sstream_put_str(&line.ss, Js_ErrorName(event->error->kind));

        if (event->error->message)
        {
            U_sstream_put_str(&line.ss, ": ");
            U_sstream_put_str(&line.ss, event->error->message);
        }

        U_sstream_put_str(&line.ss, " (told once an item in the run)");
        DcLog_LineEnd(&line);
        return;
    }

    if (event->type >= MODEL_EVENT_BOUND && event->type <= MODEL_EVENT_UNBIND_REFUSED)
    {
        modelActorLogBinding(event);
        return;
    }

    if (event->type == MODEL_EVENT_REQUEST_HANDLED)
    {
        modelActorLogRequest(event);
        return;
    }

    if (event->type == MODEL_EVENT_INTERVIEW_FAILED || event->type == MODEL_EVENT_UNREACHABLE)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    modelActorPutDevice(&line, event->device);

    if (event->type == MODEL_EVENT_ADDED)
        U_sstream_put_str(&line.ss, " announced: interviewing");
    else if (event->type == MODEL_EVENT_ANNOUNCED && event->device->interview.state == INTERVIEW_DONE)
        U_sstream_put_str(&line.ss, " announced again: already interviewed");
    else if (event->type == MODEL_EVENT_ANNOUNCED)
        U_sstream_put_str(&line.ss, " announced again");
    else if (event->type == MODEL_EVENT_RESOURCES)
        modelActorPutResources(&line, event->device);
    else if (event->type == MODEL_EVENT_HEARD)
        U_sstream_put_str(&line.ss, " heard without an announcement: interviewing");
    else if (event->type == MODEL_EVENT_RESTORED)
        U_sstream_put_str(&line.ss, " kept from an earlier run without what a match needs: interviewed, a sleeper when heard");
    else if (event->type == MODEL_EVENT_ADDRESS)
        U_sstream_put_str(&line.ss, " has a new network address");
    else if (event->type == MODEL_EVENT_POLLED)
        U_sstream_put_str(&line.ss, " polled: awake, its other polls in this run counted");
    else if (event->type == MODEL_EVENT_UNREACHABLE)
        U_sstream_put_str(&line.ss, " not reachable: 17 requests failed in a row; not read until heard");
    else if (event->type == MODEL_EVENT_REACHABLE)
        U_sstream_put_str(&line.ss, " heard: reachable again");
    else if (event->type == MODEL_EVENT_OTA_VERSION)
    {
        U_sstream_put_str(&line.ss, " OTA version 0x");
        U_sstream_put_hex_u64(&line.ss, event->device->otaVersion, 8, 1);
    }
    else
        U_sstream_put_str(&line.ss, " did not answer its interview");

    DcLog_LineEnd(&line);
}

static DcStatus modelActorRequest(void *context, const NetDataRequest *request)
{
    struct am_message *msg;

    (void)context;
    msg = Rt_NewMessage(RT_ACTOR_MODEL, RT_ACTOR_NET0, NET_M_DATA_REQUEST);

    if (!msg)
    {
        s_modelActor.sendsFailed++;
        return DC_ERR_NO_SPACE;
    }

    NetMsg_PutDataRequest(msg, request);

    if (Rt_Send(msg) != DC_OK)
    {
        s_modelActor.sendsFailed++;
        return DC_ERR_NO_SPACE;
    }

    return DC_OK;
}

/* One timer, armed for the earliest deadline whenever that changed. */
static void modelActorArm(uint32_t nowMs)
{
    uint32_t atMs;
    uint32_t inMs = 0;

    if (!Device_NextDeadline(&s_modelActor.model, nowMs, &atMs))
    {
        if (s_modelActor.isArmed)
            Timer_Stop(RT_ACTOR_MODEL, s_modelActor.timerId);

        s_modelActor.isArmed = 0;
        return;
    }

    if (s_modelActor.isArmed && s_modelActor.armedAtMs == atMs)
        return;

    if ((int32_t)(atMs - nowMs) > 0)
        inMs = atMs - nowMs;

    s_modelActor.timerId++;
    s_modelActor.armedAtMs = atMs;
    s_modelActor.isArmed = Timer_Start(RT_ACTOR_MODEL, s_modelActor.timerId, inMs) == DC_OK;
}

/* Binding rounds start only once the model knows the coordinator: the log says when. */
static void modelActorLogCoordinator(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "coordinator ");
    modelActorPutIeee(&line, s_modelActor.model.coordinator);
    U_sstream_put_str(&line.ss, " known: devices with resources are bound to it");
    DcLog_LineEnd(&line);
}

static int modelActorOnNetwork(struct am_message *msg, uint32_t nowMs)
{
    NetDataIndication indication;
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

        if (status == DC_OK)
            Device_OnIndication(&s_modelActor.model, &indication, nowMs);
    }
    else if (msg->id == NET_M_DATA_CONFIRM)
    {
        status = NetMsg_GetDataConfirm(msg, &confirm);

        if (status == DC_OK)
            Device_OnConfirm(&s_modelActor.model, &confirm, nowMs);
    }
    else if (msg->id == NET_M_JOINED)
    {
        status = NetMsg_GetJoined(msg, &joined);

        if (status == DC_OK)
            Device_OnJoined(&s_modelActor.model, &joined, nowMs);
    }
    else if (msg->id == NET_M_LEFT)
    {
        status = NetMsg_GetLeft(msg, &left);

        if (status == DC_OK)
            Device_OnLeft(&s_modelActor.model, &left, nowMs);
    }
    else if (msg->id == NET_M_ADDRESS)
    {
        status = NetMsg_GetAddress(msg, &address);

        if (status == DC_OK)
            Device_OnAddress(&s_modelActor.model, &address);
    }
    else if (msg->id == NET_M_POLLED)
    {
        status = NetMsg_GetPolled(msg, &polled);

        if (status == DC_OK)
            Device_OnPolled(&s_modelActor.model, &polled, nowMs);
    }
    else if (msg->id == NET_M_STATE)
    {
        status = NetMsg_GetState(msg, &info);
        coordinator = s_modelActor.model.coordinator;

        if (status == DC_OK)
            Device_OnState(&s_modelActor.model, &info, nowMs);

        if (status == DC_OK && s_modelActor.model.coordinator != coordinator)
            modelActorLogCoordinator();
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    if (status != DC_OK)
        return AM_CB_STATUS_INVALID;

    return AM_CB_STATUS_OK;
}

static DcStatus modelActorLoadJob(SqlDb *db, void *context)
{
    return ModelKeep_Read(db, (ModelKept *)context);
}

static DcStatus modelActorSaveJob(SqlDb *db, void *context)
{
    const ModelActorSave *save = (const ModelActorSave *)context;
    DcStatus status = DC_OK;

    if (save->hasDevice)
        status = ModelKeep_Write(db, &save->device);

    if (status == DC_OK && save->items.count > 0)
        status = ModelKeep_WriteItems(db, &save->items);

    return status;
}

/* The next device due, its rows or its items, lent to the store; one at a time. */
static void modelActorSaveNext(void)
{
    ModelActorSave *save = &s_modelActor.lent;
    ModelDevice *device;
    uint32_t i;

    if (!s_modelActor.isKeeping || s_modelActor.isSaving)
        return;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (!s_modelActor.isSaveDue[i] && !s_modelActor.isItemsDue[i])
            continue;

        device = &s_modelActor.model.devices[i];
        save->hasDevice = s_modelActor.isSaveDue[i] && Model_Keep(&s_modelActor.model, device, &save->device);
        save->items.count = 0;

        if (s_modelActor.isItemsDue[i])
            (void)Model_StoreItems(&s_modelActor.model, device, s_modelActor.isFlushing, &save->items);

        s_modelActor.isSaveDue[i] = 0;
        s_modelActor.isItemsDue[i] = save->items.count == MODEL_KEEP_ITEMS_WRITE_MAX;

        if (!save->hasDevice && save->items.count == 0)
            continue;

        if (Store_Submit(RT_ACTOR_MODEL, MODEL_ACTOR_TAG_SAVE, &s_modelActor.saveJob) != DC_OK)
        {
            s_modelActor.isSaveDue[i] = save->hasDevice;
            s_modelActor.isItemsDue[i] = 1;

            if (s_modelActor.isFlushing)
                DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store took no save at the stop: items not kept");

            return;
        }

        s_modelActor.isSaving = 1;
        return;
    }
}

static void modelActorLogPolls(void);

/* Stopping: the stop is reported once nothing is left to keep. */
static void modelActorFlushed(void)
{
    DcLogLine line;

    if (!s_modelActor.isFlushing || s_modelActor.isSaving)
        return;

    s_modelActor.isFlushing = 0;
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "items kept: ");
    U_sstream_put_ulonglong(&line.ss, s_modelActor.model.stats.itemsStored);
    U_sstream_put_str(&line.ss, " in the run, the last at the stop; restored at the start ");
    U_sstream_put_ulonglong(&line.ss, s_modelActor.model.stats.itemsRestored);
    DcLog_LineEnd(&line);
    modelActorLogPolls();
    Lifecycle_Report(RT_ACTOR_MODEL, s_modelActor.stopTag, LIFECYCLE_STOPPED);
}

static void modelActorLogKept(DcStatus status)
{
    const ModelKept *kept = &s_modelActor.kept;
    DcLogLine line;

    if (status != DC_OK)
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the kept devices could not be read: none is known yet");
        return;
    }

    /* within a log line's 160 characters */
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "kept: ");
    U_sstream_put_ulonglong(&line.ss, kept->count);
    U_sstream_put_str(&line.ss, " devices (");
    U_sstream_put_ulonglong(&line.ss, s_modelActor.model.stats.devicesRestoredPart);
    U_sstream_put_str(&line.ss, " to interview), ");
    U_sstream_put_ulonglong(&line.ss, kept->groupCount);
    U_sstream_put_str(&line.ss, " groups, ");
    U_sstream_put_ulonglong(&line.ss, kept->nodeCount);
    U_sstream_put_str(&line.ss, " network nodes; unreadable ");
    U_sstream_put_ulonglong(&line.ss, kept->unreadable);
    U_sstream_put_str(&line.ss, ", no room ");
    U_sstream_put_ulonglong(&line.ss, kept->dropped + kept->nodesDropped + kept->groupsDropped);

    if (s_modelActor.model.isNodesListed && !s_modelActor.model.isNodeMissed)
        U_sstream_put_str(&line.ss, "; every node known");

    DcLog_LineEnd(&line);
}

static void modelActorLogRefusal(const char *what, uint32_t count)
{
    DcAtomStats atoms;
    DcLogLine line;

    DcAtoms_Stats(s_modelActor.model.atoms, &atoms);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, what);
    U_sstream_put_str(&line.ss, " (");
    U_sstream_put_ulonglong(&line.ss, count);
    U_sstream_put_str(&line.ss, " so far; atoms ");
    U_sstream_put_ulonglong(&line.ss, atoms.count);
    U_sstream_put_str(&line.ss, ", ");
    U_sstream_put_ulonglong(&line.ss, atoms.poolUsed);
    U_sstream_put_str(&line.ss, " bytes)");
    DcLog_LineEnd(&line);
}

/* Each refusal of text the model counted since the last turn, once. */
static void modelActorLogRefusals(void)
{
    const Model *model = &s_modelActor.model;
    ModelActorRefusals *logged = &s_modelActor.logged;

    if (model->stats.stringsRefused != logged->names)
    {
        logged->names = model->stats.stringsRefused;
        modelActorLogRefusal("a device's manufacturer or model the atom table refused: it matches no DDF", logged->names);
    }

    if (model->groups.overlong != logged->groupsOverlong)
    {
        logged->groupsOverlong = model->groups.overlong;
        modelActorLogRefusal("a config/group too long for its 64 octets, left as it is", logged->groupsOverlong);
    }

    if (model->groups.refused != logged->groupsRefused)
    {
        logged->groupsRefused = model->groups.refused;
        modelActorLogRefusal("a group config/group names had no room", logged->groupsRefused);
    }
}

/* The children's polls of the run, at its end: each device's first is logged as it comes. */
static void modelActorLogPolls(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "children's polls in this run: ");
    U_sstream_put_ulonglong(&line.ss, s_modelActor.model.stats.polls);
    U_sstream_put_str(&line.ss, ", of children not known ");
    U_sstream_put_ulonglong(&line.ss, s_modelActor.model.stats.pollsUnknown);
    DcLog_LineEnd(&line);
}

/* The store's answer: the load that the start waits for, or a save. */
static void modelActorOnJobDone(uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == MODEL_ACTOR_TAG_LOAD && s_modelActor.isLoading)
    {
        s_modelActor.isLoading = 0;

        if (status == DC_OK)
        {
            Model_RestoreGroups(&s_modelActor.model, s_modelActor.kept.groups, s_modelActor.kept.groupCount);
            Device_Restore(&s_modelActor.model, s_modelActor.kept.devices, s_modelActor.kept.count, nowMs);
            Device_RestoreNodes(&s_modelActor.model, s_modelActor.kept.nodes, s_modelActor.kept.nodeCount);

            /* a device or node of the file left out would be taken for one the network does not know */
            if (s_modelActor.kept.dropped == 0 && s_modelActor.kept.unreadable == 0 &&
                s_modelActor.kept.nodesDropped == 0)
                Device_KnowAllNodes(&s_modelActor.model);
        }

        modelActorLogKept(status);
        Lifecycle_Report(RT_ACTOR_MODEL, s_modelActor.startTag, LIFECYCLE_STARTED);
        return;
    }

    if (tag != MODEL_ACTOR_TAG_SAVE)
        return;

    s_modelActor.isSaving = 0;

    if (status == DC_OK)
        s_modelActor.saves++;

    if (status != DC_OK)
    {
        s_modelActor.savesFailed++;
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a device could not be kept: written again when it next changes");
    }

    if (s_modelActor.isFlushing)
    {
        modelActorSaveNext();
        modelActorFlushed();
    }
}

static int modelActorOnLifecycle(struct am_message *msg)
{
    uint16_t tag;

    if (Lifecycle_ReadCommand(msg, &tag) != DC_OK)
        return AM_CB_STATUS_INVALID;

    /* the kept devices first, so they are known before the network comes up */
    if (msg->id == LIFECYCLE_M_START)
    {
        s_modelActor.startTag = tag;
        s_modelActor.isKeeping = Store_Submit(RT_ACTOR_MODEL, MODEL_ACTOR_TAG_LOAD, &s_modelActor.loadJob) == DC_OK;
        s_modelActor.isLoading = s_modelActor.isKeeping;

        if (!s_modelActor.isKeeping)
        {
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store took no load: devices are not kept in this run");
            Lifecycle_Report(RT_ACTOR_MODEL, tag, LIFECYCLE_STARTED);
        }

        return AM_CB_STATUS_OK;
    }

    if (s_modelActor.isArmed)
        Timer_Stop(RT_ACTOR_MODEL, s_modelActor.timerId);

    /* every item changed is kept, a state/ item's delay or not, as legacy's appAboutToQuit keeps them */
    s_modelActor.isArmed = 0;
    s_modelActor.isFlushing = 1;
    s_modelActor.stopTag = tag;
    Dc_memset(s_modelActor.isItemsDue, 1, sizeof(s_modelActor.isItemsDue));
    modelActorSaveNext();
    modelActorFlushed();
    return AM_CB_STATUS_OK;
}

/* A refused arming would leave the model without its deadlines: it is logged, and the next message tries again. */
static void modelActorOnTimerStarted(struct am_message *msg)
{
    uint16_t tag = Rt_Api()->msg_get_u16(msg);
    uint8_t status = Rt_Api()->msg_get_u8(msg);

    if (msg->status != AM_MSG_STATUS_OK || status == AM_RESPONSE_STATUS_OK ||
        tag != (uint16_t)s_modelActor.timerId)
        return;

    s_modelActor.isArmed = 0;
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "no timer for the model's deadlines");
}

static int modelActorOnMessage(struct am_message *msg)
{
    uint32_t nowMs = modelActorNowMs();
    uint32_t timerId;
    uint16_t tag;
    DcStatus done;
    int status = AM_CB_STATUS_OK;

    Model_SetWallClock(&s_modelActor.model, Pl_WallClockMs());

    if (msg->src == RT_ACTOR_SUPERVISOR && (msg->id == LIFECYCLE_M_START || msg->id == LIFECYCLE_M_STOP))
        return modelActorOnLifecycle(msg);

    if (msg->src == RT_ACTOR_TIMER && Timer_IsExpired(msg, &timerId))
    {
        if (timerId == s_modelActor.timerId)
            s_modelActor.isArmed = 0;
    }
    else if (msg->src == RT_ACTOR_TIMER && msg->id == TIMER_M_START_RSP)
    {
        modelActorOnTimerStarted(msg);
    }
    else if (msg->src == RT_ACTOR_NET0)
    {
        status = modelActorOnNetwork(msg, nowMs);
    }
    else if (msg->src == RT_ACTOR_STORE && Store_IsJobDone(msg, &tag, &done))
    {
        modelActorOnJobDone(tag, done, nowMs);
    }
    else
    {
        return AM_CB_STATUS_UNSUPPORTED;
    }

    Device_Turn(&s_modelActor.model, nowMs);
    modelActorLogRefusals();
    modelActorArm(nowMs);
    modelActorSaveNext();
    return status;
}

DcStatus CoreActor_Init(const DdfIndex *ddf, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms)
{
    ModelSink sink;

    Dc_memset(&s_modelActor, 0, sizeof(s_modelActor));
    sink.request = modelActorRequest;
    sink.event = modelActorOnEvent;
    sink.context = 0;
    Model_Init(&s_modelActor.model, &sink, atoms);
    Device_SetDdf(&s_modelActor.model, ddf, ddfStatusMask);
    Device_SetCommands(&s_modelActor.model, generic);
    s_modelActor.loadJob.run = modelActorLoadJob;
    s_modelActor.loadJob.context = &s_modelActor.kept;
    s_modelActor.saveJob.run = modelActorSaveJob;
    s_modelActor.saveJob.context = &s_modelActor.lent;
    Model_SetWallClock(&s_modelActor.model, Pl_WallClockMs());
    AM_INIT_ACTOR(&s_modelActor.actor, RT_ACTOR_MODEL, modelActorOnMessage);
    return Rt_RegisterActor(&s_modelActor.actor, RT_QUEUE_CORE);
}

const Model *CoreActor_Model(void)
{
    return &s_modelActor.model;
}

void CoreActor_Watch(CoreActorWatch watch, void *context)
{
    s_modelActor.watch = watch;
    s_modelActor.watchContext = context;
}

uint32_t CoreActor_RequestCommands(uint64_t ieee, uint32_t resource, const ModelCommandIn *commands, uint32_t count,
                                    ModelRefusal *refusal, uint32_t *refused)
{
    uint32_t nowMs = modelActorNowMs();
    uint32_t id = Device_RequestCommands(&s_modelActor.model, ieee, resource, commands, count, nowMs, refusal, refused);

    modelActorArm(nowMs);
    return id;
}

DcStatus CoreActor_Cancel(uint32_t id)
{
    uint32_t nowMs = modelActorNowMs();
    DcStatus status = Device_Cancel(&s_modelActor.model, id, nowMs);

    modelActorArm(nowMs);
    return status;
}
