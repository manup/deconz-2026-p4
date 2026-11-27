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
#include "zcl_server.h"

#define MODEL_ACTOR_TAG_LOAD 1
#define MODEL_ACTOR_TAG_SAVE 2
#define MODEL_ACTOR_TAG_DELETE 3
#define CORE_ACTOR_DELETES_MAX 8           /* deleted devices whose rows wait for the store, in turn */

/* The model's refusals of text, logged once each time one is counted (coding rules §7). */
typedef struct CoreActorRefusals
{
    uint32_t names;
    uint32_t groupsOverlong;
    uint32_t groupsRefused;
} CoreActorRefusals;

/* What one save writes: a device's rows, when they are due, and its items due. */
typedef struct CoreActorSave
{
    int hasDevice;
    ModelKeptDevice device;
    ModelKeptItems items;
} CoreActorSave;

typedef struct CoreActor
{
    struct am_actor actor;
    Model model;
    Devices devices;
    ZclServer zclServer;            /* the coordinator answering devices, beside the device layer */
    uint32_t timerId;               /* the arming awaited; an expiry of another is late */
    int isArmed;
    uint32_t armedAtMs;
    uint32_t sendsFailed;
    StoreJob loadJob;
    StoreJob saveJob;
    StoreJob deleteJob;             /* one device's rows deleted, deletes[0]'s */
    uint64_t deletes[CORE_ACTOR_DELETES_MAX];
    uint32_t deleteCount;
    int isDeleting;                 /* deleteJob is the store's */
    ModelKept kept;                 /* the load's, the store's until it answers */
    CoreActorSave lent;            /* the save's, likewise */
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
    CoreActorRefusals logged;      /* the refusals logged so far */
    CoreActorWatch watch;          /* 0: none */
    void *watchContext;
    CoreActorModelWatch modelWatch; /* 0: none */
    void *modelWatchContext;
    CoreActorApsWatch apsWatch;    /* 0: none */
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

static void coreActorPutIeee(DcLogLine *line, uint64_t ieee)
{
    U_sstream_put_str(&line->ss, "0x");
    U_sstream_put_hex_u64(&line->ss, ieee, 16, 1);
}

static void coreActorPutDevice(DcLogLine *line, const ModelDevice *device)
{
    U_sstream_put_str(&line->ss, "device ");
    coreActorPutIeee(line, device->ieee);
    U_sstream_put_str(&line->ss, " at 0x");
    U_sstream_put_hex_u64(&line->ss, device->networkAddress, 4, 1);
}

/* What the chosen DDF makes of the device: its sub-devices, by type. */
static void coreActorPutCompiled(DcLogLine *line, const DdfDevice *ddf)
{
    uint32_t i;

    if (!ddf)
        return;

    U_sstream_put_str(&line->ss, ":");

    for (i = 0; i < ddf->subDeviceCount; i++)
    {
        U_sstream_put_str(&line->ss, " ");
        U_sstream_put_str(&line->ss, DcAtoms_Text(s_coreActor.model.atoms, ddf->subDevices[i].type).text);
    }
}

static void coreActorPutDdf(DcLogLine *line, const ModelDevice *device)
{
    if (!Device_StateOf(&s_coreActor.devices, device)->isMatched)
        return;

    if (Device_StateOf(&s_coreActor.devices, device)->ddf.hasChoice)
    {
        U_sstream_put_str(&line->ss, ", DDF ");
        U_sstream_put_str(&line->ss, DdfIndex_Path(s_coreActor.devices.ddf, Device_StateOf(&s_coreActor.devices, device)->ddf.chosen));

        if (!s_coreActor.devices.ddf->entries[Device_StateOf(&s_coreActor.devices, device)->ddf.chosen].device)
            U_sstream_put_str(&line->ss, " (not compiled)");

        if (DdfIndex_MatchExpr(s_coreActor.devices.ddf, Device_StateOf(&s_coreActor.devices, device)->ddf.chosen))
            U_sstream_put_str(&line->ss, " (its matchexpr true)");
    }
    else
    {
        U_sstream_put_str(&line->ss, ", no DDF");
    }

    if (Device_StateOf(&s_coreActor.devices, device)->ddf.scriptsFalse != 0)
    {
        U_sstream_put_str(&line->ss, ", ");
        U_sstream_put_ulonglong(&line->ss, Device_StateOf(&s_coreActor.devices, device)->ddf.scriptsFalse);
        U_sstream_put_str(&line->ss, " left out by their matchexpr");
    }
}

static void coreActorPutResources(DcLogLine *line, const ModelDevice *device)
{
    const Model *model = &s_coreActor.model;
    uint32_t items = 0;
    uint32_t i;

    for (i = 0; i < device->resourceCount; i++)
        items += model->resources[device->firstResource + i].itemCount;

    U_sstream_put_str(&line->ss, " has its resources: ");
    U_sstream_put_ulonglong(&line->ss, device->resourceCount);
    U_sstream_put_str(&line->ss, " sub-devices, ");
    U_sstream_put_ulonglong(&line->ss, items);
    U_sstream_put_str(&line->ss, " items");
    coreActorPutCompiled(line, Device_StateOf(&s_coreActor.devices, device)->ddfDevice);
}

/* What its interview, or the earlier run that kept it, holds of the device. */
static void coreActorLogInterviewed(const ModelDevice *device, const char *how)
{
    DcLogLine line;
    uint32_t i;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    coreActorPutDevice(&line, device);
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
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_coreActor.model.atoms, device->manufacturer).text);
        U_sstream_put_str(&line.ss, "\" \"");
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_coreActor.model.atoms, device->model).text);
        U_sstream_put_str(&line.ss, "\"");
    }

    coreActorPutDdf(&line, device);
    DcLog_LineEnd(&line);
}

/* An item a DDF script set: changed at info, the same value again at debug. Items hold no key. */
static void coreActorLogItem(const ModelEvent *event)
{
    char text[MODEL_ITEM_TEXT_MAX];
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    if (event->type == MODEL_EVENT_ITEM_SET)
        level = DC_LOG_LEVEL_DEBUG;

    (void)ModelItem_Text(event->item, text, sizeof(text));
    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreActorPutDevice(&line, event->device);
    U_sstream_put_str(&line.ss, " ");
    U_sstream_put_str(&line.ss, DcAtoms_Text(s_coreActor.model.atoms, event->resource->type).text);
    U_sstream_put_str(&line.ss, " ");
    U_sstream_put_str(&line.ss, DcAtoms_Text(s_coreActor.model.atoms, event->item->def->name).text);
    U_sstream_put_str(&line.ss, " = ");
    U_sstream_put_str(&line.ss, text);

    if (event->type == MODEL_EVENT_ITEM_SET)
        U_sstream_put_str(&line.ss, " (unchanged)");

    DcLog_LineEnd(&line);
}

/* a request's results in words, by StateChange's codes */
static const char *const s_changeResults[] = { "open", "finished", "failed", "refused", "cancelled", "replaced",
                                                 "gone" };

/* A device's first Default Response of a status in the run: the frame it answered; its others counted. */
static void coreActorOnZclServerEvent(void *context, const ZclServerEvent *event)
{
    DcLogLine line;
    const char *word = "MALFORMED_COMMAND";

    if (event->status == ZCL_STATUS_SUCCESS)
        word = "SUCCESS";
    else if (event->status == ZCL_STATUS_UNSUP_COMMAND)
        word = "UNSUP_COMMAND";
    else if (event->status == ZCL_STATUS_UNSUPPORTED_CLUSTER)
        word = "UNSUPPORTED_CLUSTER";

    (void)context;
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_ZCL_SERVER);
    coreActorPutDevice(&line, event->device);
    U_sstream_put_str(&line.ss, " answered with a Default Response ");
    U_sstream_put_str(&line.ss, word);
    U_sstream_put_str(&line.ss, ": cluster 0x");
    U_sstream_put_hex_u64(&line.ss, event->cluster, 4, 1);

    if (event->isClusterCommand)
        U_sstream_put_str(&line.ss, ", its command 0x");
    else
        U_sstream_put_str(&line.ss, ", general command 0x");

    U_sstream_put_hex_u64(&line.ss, event->command, 2, 1);
    U_sstream_put_str(&line.ss, "; its others of this status in this run counted");
    DcLog_LineEnd(&line);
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

/* A request's end: its id, its result, a refusal's status, and how many writes and reads it took. */
static void coreActorLogRequest(const DeviceEvent *event)
{
    const StateChange *change = &event->request->change;
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;
    uint32_t t;

    if (change->result == STATE_CHANGE_FAILED || change->result == STATE_CHANGE_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreActorPutDevice(&line, event->device);
    U_sstream_put_str(&line.ss, " request ");
    U_sstream_put_ulonglong(&line.ss, event->request->id);
    U_sstream_put_str(&line.ss, " ");

    if ((uint32_t)change->result < sizeof(s_changeResults) / sizeof(s_changeResults[0]))
        U_sstream_put_str(&line.ss, s_changeResults[change->result]);

    for (t = 0; change->result == STATE_CHANGE_REFUSED && t < change->targetCount; t++)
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

/* A binding made, its reports configured, or a round's end. */
static void coreActorLogBinding(const DeviceEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    if (event->type == DEVICE_EVENT_BINDINGS_FAILED || event->type == DEVICE_EVENT_UNBIND_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreActorPutDevice(&line, event->device);

    if (event->type == DEVICE_EVENT_UNBOUND || event->type == DEVICE_EVENT_UNBIND_REFUSED)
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
        else if (event->stray.dstIeee != s_coreActor.model.coordinator)
        {
            U_sstream_put_str(&line.ss, " to ");
            coreActorPutIeee(&line, event->stray.dstIeee);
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

    if (event->type == DEVICE_EVENT_BOUND && event->binding->isGroupcast)
    {
        U_sstream_put_str(&line.ss, " bound to group ");
        U_sstream_put_ulonglong(&line.ss, event->binding->group);
    }
    else if (event->type == DEVICE_EVENT_BOUND)
    {
        U_sstream_put_str(&line.ss, " bound to the coordinator");
    }
    else if (event->type == DEVICE_EVENT_REPORTING)
    {
        U_sstream_put_str(&line.ss, " reports configured: ");
        U_sstream_put_ulonglong(&line.ss, event->count);
    }
    else if (event->type == DEVICE_EVENT_UNBOUND)
    {
        U_sstream_put_str(&line.ss, " unbound: its DDF, config/group or the network no longer names it");
    }
    else if (event->type == DEVICE_EVENT_UNBIND_REFUSED)
    {
        U_sstream_put_str(&line.ss, " not unbound: the device refused, asked again next round");
    }
    else if (event->type == DEVICE_EVENT_BINDINGS_CHECKED)
    {
        U_sstream_put_str(&line.ss, " bindings checked, round ");
        U_sstream_put_ulonglong(&line.ss, Device_StateOf(&s_coreActor.devices, event->device)->bind.round);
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
static void coreActorSaveDue(const ModelDevice *device, int isItems, int isDevice)
{
    if (isItems)
        s_coreActor.isItemsDue[device - s_coreActor.model.devices] = 1;

    if (isDevice)
        s_coreActor.isSaveDue[device - s_coreActor.model.devices] = 1;
}

/* A line of what happened to the device, at level. */
static void coreActorLogDevice(const ModelDevice *device, DcLogLevel level, const char *what)
{
    DcLogLine line;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreActorPutDevice(&line, device);
    U_sstream_put_str(&line.ss, what);
    DcLog_LineEnd(&line);
}

static void coreActorOnEvent(void *context, const ModelEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;
    int isItem = event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED;

    (void)context;

    if (s_coreActor.modelWatch)
        s_coreActor.modelWatch(s_coreActor.modelWatchContext, event);

    if (event->device)
        coreActorSaveDue(event->device, isItem,
                         event->type == MODEL_EVENT_RESOURCES || event->type == MODEL_EVENT_ADDRESS ||
                             event->type == MODEL_EVENT_OTA_VERSION);

    if (event->type == MODEL_EVENT_RESTORED && Device_StateOf(&s_coreActor.devices, event->device)->interview.state == INTERVIEW_DONE)
    {
        coreActorLogInterviewed(event->device, " kept");
        return;
    }

    if (event->type == MODEL_EVENT_TABLE_FULL)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "no room for device ");
        coreActorPutIeee(&line, event->ieee);
        DcLog_LineEnd(&line);
        return;
    }

    if (isItem)
    {
        coreActorLogItem(event);
        return;
    }

    if (event->type == MODEL_EVENT_UNREACHABLE)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreActorPutDevice(&line, event->device);

    if (event->type == MODEL_EVENT_ADDED)
        U_sstream_put_str(&line.ss, " announced: interviewing");
    else if (event->type == MODEL_EVENT_RESOURCES)
        coreActorPutResources(&line, event->device);
    else if (event->type == MODEL_EVENT_RESTORED)
        U_sstream_put_str(&line.ss, " kept from an earlier run without what a match needs: interviewed, a sleeper when heard");
    else if (event->type == MODEL_EVENT_ADDRESS)
        U_sstream_put_str(&line.ss, " has a new network address");
    else if (event->type == MODEL_EVENT_UNREACHABLE)
        U_sstream_put_str(&line.ss, " not reachable: 17 requests failed in a row; not read until heard");
    else if (event->type == MODEL_EVENT_REACHABLE)
        U_sstream_put_str(&line.ss, " heard: reachable again");
    else if (event->type == MODEL_EVENT_OTA_VERSION)
    {
        U_sstream_put_str(&line.ss, " OTA version 0x");
        U_sstream_put_hex_u64(&line.ss, event->device->otaVersion, 8, 1);
    }

    DcLog_LineEnd(&line);
}

static void coreActorOnDeviceEvent(void *context, const DeviceEvent *event)
{
    DcLogLine line;

    (void)context;

    if (event->device)
        coreActorSaveDue(event->device, 0,
                         event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_ANNOUNCED);

    /* a zone's enrolment moved on, as legacy's when a sensor is probed and when its bindings are checked */
    if (event->device && (event->type == DEVICE_EVENT_INTERVIEWED || event->type == DEVICE_EVENT_BINDINGS_CHECKED))
        ZclServer_Enroll(&s_coreActor.zclServer, event->device, coreActorNowMs());

    if (s_coreActor.watch)
        s_coreActor.watch(s_coreActor.watchContext, event);

    if (event->type == DEVICE_EVENT_INTERVIEWED)
    {
        coreActorLogInterviewed(event->device, " interviewed");
        return;
    }

    if (event->type == DEVICE_EVENT_SCRIPT_ERROR)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        coreActorPutDevice(&line, event->device);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_coreActor.model.atoms, event->resource->type).text);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(s_coreActor.model.atoms, event->item->def->name).text);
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

    if (event->type >= DEVICE_EVENT_BOUND && event->type <= DEVICE_EVENT_UNBIND_REFUSED)
    {
        coreActorLogBinding(event);
        return;
    }

    if (event->type == DEVICE_EVENT_REQUEST_HANDLED)
    {
        coreActorLogRequest(event);
        return;
    }

    if (event->type == DEVICE_EVENT_ANNOUNCED && Device_StateOf(&s_coreActor.devices, event->device)->interview.state == INTERVIEW_DONE)
        coreActorLogDevice(event->device, DC_LOG_LEVEL_INFO, " announced again: already interviewed");
    else if (event->type == DEVICE_EVENT_ANNOUNCED)
        coreActorLogDevice(event->device, DC_LOG_LEVEL_INFO, " announced again");
    else if (event->type == DEVICE_EVENT_HEARD)
        coreActorLogDevice(event->device, DC_LOG_LEVEL_INFO, " heard without an announcement: interviewing");
    else if (event->type == DEVICE_EVENT_POLLED)
        coreActorLogDevice(event->device, DC_LOG_LEVEL_INFO, " polled: awake, its other polls in this run counted");
    else if (event->type == DEVICE_EVENT_INTERVIEW_FAILED)
        coreActorLogDevice(event->device, DC_LOG_LEVEL_WARN, " did not answer its interview");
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

    if (!Device_NextDeadline(&s_coreActor.devices, nowMs, &atMs))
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

/* Binding rounds start only once the model knows the coordinator: the log says when. */
static void coreActorLogCoordinator(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "coordinator ");
    coreActorPutIeee(&line, s_coreActor.model.coordinator);
    U_sstream_put_str(&line.ss, " known: devices with resources are bound to it");
    DcLog_LineEnd(&line);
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
                                   Device_OnIndication(&s_coreActor.devices, &indication, nowMs), nowMs);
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
            coreActorLogCoordinator();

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

static DcStatus coreActorDeleteJob(SqlDb *db, void *context)
{
    return ModelKeep_Delete(db, *(const uint64_t *)context);
}

/* The next deleted device's rows to the store, one at a time. */
static void coreActorDeleteNext(void)
{
    if (s_coreActor.isDeleting || s_coreActor.deleteCount == 0 || !s_coreActor.isKeeping)
        return;

    s_coreActor.deleteJob.context = &s_coreActor.deletes[0];

    if (Store_Submit(RT_ACTOR_MODEL, MODEL_ACTOR_TAG_DELETE, &s_coreActor.deleteJob) == DC_OK)
        s_coreActor.isDeleting = 1;
}

static DcStatus coreActorSaveJob(SqlDb *db, void *context)
{
    const CoreActorSave *save = (const CoreActorSave *)context;
    DcStatus status = DC_OK;

    if (save->hasDevice)
        status = ModelKeep_Write(db, &save->device);

    if (status == DC_OK && (save->items.count > 0 || save->items.ownCount > 0))
        status = ModelKeep_WriteItems(db, &save->items);

    return status;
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

        if (s_coreActor.isItemsDue[i])
            (void)Model_StoreItems(&s_coreActor.model, device, s_coreActor.isFlushing, &save->items);

        s_coreActor.isSaveDue[i] = 0;
        s_coreActor.isItemsDue[i] = save->items.count == MODEL_KEEP_ITEMS_WRITE_MAX;

        if (!save->hasDevice && save->items.count == 0 && save->items.ownCount == 0)
            continue;

        if (Store_Submit(RT_ACTOR_MODEL, MODEL_ACTOR_TAG_SAVE, &s_coreActor.saveJob) != DC_OK)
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
}

static void coreActorLogPolls(void);

/* Stopping: the stop is reported once nothing is left to keep. */
static void coreActorFlushed(void)
{
    DcLogLine line;

    if (!s_coreActor.isFlushing || s_coreActor.isSaving)
        return;

    s_coreActor.isFlushing = 0;
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "items kept: ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.itemsStored);
    U_sstream_put_str(&line.ss, " in the run, the last at the stop; restored at the start ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.itemsRestored);
    DcLog_LineEnd(&line);
    coreActorLogPolls();
    Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.stopTag, LIFECYCLE_STOPPED);
}

static void coreActorLogKept(DcStatus status)
{
    const ModelKept *kept = &s_coreActor.kept;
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
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.devicesRestoredPart);
    U_sstream_put_str(&line.ss, " to interview), ");
    U_sstream_put_ulonglong(&line.ss, kept->groupCount);
    U_sstream_put_str(&line.ss, " groups, ");
    U_sstream_put_ulonglong(&line.ss, kept->nodeCount);
    U_sstream_put_str(&line.ss, " network nodes; unreadable ");
    U_sstream_put_ulonglong(&line.ss, kept->unreadable);
    U_sstream_put_str(&line.ss, ", no room ");
    U_sstream_put_ulonglong(&line.ss, kept->dropped + kept->nodesDropped + kept->groupsDropped);

    if (s_coreActor.devices.isNodesListed && !s_coreActor.devices.isNodeMissed)
        U_sstream_put_str(&line.ss, "; every node known");

    DcLog_LineEnd(&line);
}

static void coreActorLogRefusal(const char *what, uint32_t count)
{
    DcAtomStats atoms;
    DcLogLine line;

    DcAtoms_Stats(s_coreActor.model.atoms, &atoms);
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
static void coreActorLogRefusals(void)
{
    const Model *model = &s_coreActor.model;
    CoreActorRefusals *logged = &s_coreActor.logged;

    if (model->stats.stringsRefused != logged->names)
    {
        logged->names = model->stats.stringsRefused;
        coreActorLogRefusal("a device's manufacturer or model the atom table refused: it matches no DDF", logged->names);
    }

    if (model->groups.overlong != logged->groupsOverlong)
    {
        logged->groupsOverlong = model->groups.overlong;
        coreActorLogRefusal("a config/group too long for its 64 octets, left as it is", logged->groupsOverlong);
    }

    if (model->groups.refused != logged->groupsRefused)
    {
        logged->groupsRefused = model->groups.refused;
        coreActorLogRefusal("a group config/group names had no room", logged->groupsRefused);
    }
}

/* The children's polls and the Default Responses of the run, at its end: each device's first is logged as it comes. */
static void coreActorLogPolls(void)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "children's polls in this run: ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.polls);
    U_sstream_put_str(&line.ss, ", of children not known ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.pollsUnknown);
    DcLog_LineEnd(&line);

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_ZCL_SERVER);
    U_sstream_put_str(&line.ss, "Default Responses in this run: SUCCESS ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.defaultSuccess);
    U_sstream_put_str(&line.ss, ", UNSUP_COMMAND ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.defaultUnsupported);
    U_sstream_put_str(&line.ss, ", UNSUPPORTED_CLUSTER ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.defaultNoCluster);
    U_sstream_put_str(&line.ss, ", MALFORMED_COMMAND ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.defaultMalformed);
    U_sstream_put_str(&line.ss, ", to senders not known ");
    U_sstream_put_ulonglong(&line.ss, s_coreActor.model.stats.defaultNotSent);
    DcLog_LineEnd(&line);
}

/* The store's answer: the load that the start waits for, or a save. */
static void coreActorOnJobDone(uint16_t tag, DcStatus status, uint32_t nowMs)
{
    if (tag == MODEL_ACTOR_TAG_LOAD && s_coreActor.isLoading)
    {
        s_coreActor.isLoading = 0;

        if (status == DC_OK)
        {
            Model_RestoreGroups(&s_coreActor.model, s_coreActor.kept.groups, s_coreActor.kept.groupCount);
            Model_RestoreLights(&s_coreActor.model, &s_coreActor.kept.lights);
            Device_Restore(&s_coreActor.devices, s_coreActor.kept.devices, s_coreActor.kept.count, nowMs);
            Device_RestoreNodes(&s_coreActor.devices, s_coreActor.kept.nodes, s_coreActor.kept.nodeCount);

            /* a device or node of the file left out would be taken for one the network does not know */
            if (s_coreActor.kept.dropped == 0 && s_coreActor.kept.unreadable == 0 &&
                s_coreActor.kept.nodesDropped == 0)
                Device_KnowAllNodes(&s_coreActor.devices);
        }

        coreActorLogKept(status);
        Lifecycle_Report(RT_ACTOR_MODEL, s_coreActor.startTag, LIFECYCLE_STARTED);
        return;
    }

    if (tag == MODEL_ACTOR_TAG_DELETE)
    {
        if (status != DC_OK)
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a deleted device's rows could not be deleted from zll.db");

        s_coreActor.isDeleting = 0;
        s_coreActor.deleteCount--;
        Dc_memmove(&s_coreActor.deletes[0], &s_coreActor.deletes[1], s_coreActor.deleteCount * sizeof(uint64_t));
        coreActorDeleteNext();
        return;
    }

    if (tag != MODEL_ACTOR_TAG_SAVE)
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
        s_coreActor.isKeeping = Store_Submit(RT_ACTOR_MODEL, MODEL_ACTOR_TAG_LOAD, &s_coreActor.loadJob) == DC_OK;
        s_coreActor.isLoading = s_coreActor.isKeeping;

        if (!s_coreActor.isKeeping)
        {
            DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store took no load: devices are not kept in this run");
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
    coreActorLogRefusals();
    coreActorArm(nowMs);
    coreActorSaveNext();
    return status;
}

DcStatus CoreActor_Init(const DdfIndex *ddf, uint32_t ddfStatusMask, const DdfGeneric *generic, DcAtoms *atoms)
{
    ModelSink sink;
    DeviceSink deviceSink;
    ZclServerSink serverSink;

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
    serverSink.context = 0;
    ZclServer_Init(&s_coreActor.zclServer, &s_coreActor.model, &serverSink);
    Device_SetDdf(&s_coreActor.devices, ddf, ddfStatusMask);
    Device_SetCommands(&s_coreActor.devices, generic);
    s_coreActor.loadJob.run = coreActorLoadJob;
    s_coreActor.loadJob.context = &s_coreActor.kept;
    s_coreActor.saveJob.run = coreActorSaveJob;
    s_coreActor.deleteJob.run = coreActorDeleteJob;
    s_coreActor.saveJob.context = &s_coreActor.lent;
    Model_SetWallClock(&s_coreActor.model, Pl_WallClockMs());
    AM_INIT_ACTOR(&s_coreActor.actor, RT_ACTOR_MODEL, coreActorOnMessage);
    return Rt_RegisterActor(&s_coreActor.actor, RT_QUEUE_CORE);
}

const Model *CoreActor_Model(void)
{
    return &s_coreActor.model;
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

DcStatus CoreActor_Delete(uint64_t ieee)
{
    uint32_t nowMs = coreActorNowMs();
    const ModelDevice *device = Model_DeviceOf(&s_coreActor.model, ieee);
    struct am_message *msg;
    NetForget forget;
    uint32_t index;
    DcLogLine line;

    if (!device && !Device_IsLearned(&s_coreActor.devices, ieee))
        return DC_ERR_NOT_FOUND;

    if (device && s_coreActor.deleteCount >= CORE_ACTOR_DELETES_MAX)
        return DC_ERR_NO_SPACE;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);

    if (device)
    {
        index = Model_IndexOf(&s_coreActor.model, device);
        coreActorPutDevice(&line, device);
        U_sstream_put_str(&line.ss, " deleted: asked to leave, its rows deleted, its link key forgotten");
        (void)Device_Delete(&s_coreActor.devices, ieee, nowMs);
        ZclServer_Forget(&s_coreActor.zclServer, index);
        s_coreActor.isSaveDue[index] = 0;
        s_coreActor.isItemsDue[index] = 0;
        s_coreActor.deletes[s_coreActor.deleteCount++] = ieee;
        coreActorDeleteNext();
    }
    else
    {
        U_sstream_put_str(&line.ss, "device 0x");
        U_sstream_put_hex_u64(&line.ss, ieee, 16, 1);
        U_sstream_put_str(&line.ss, " deleted, known to the network alone: its link key forgotten");
        Device_Unlearn(&s_coreActor.devices, ieee);
    }

    DcLog_LineEnd(&line);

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

void CoreActor_SetPermitOnUp(uint8_t seconds)
{
    s_coreActor.permitOnUp = seconds;
}

DcStatus CoreActor_PermitJoin(uint8_t seconds)
{
    uint32_t nowMs = coreActorNowMs();
    struct am_message *msg;
    NetPermitJoin permit;
    DcLogLine line;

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
    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);

    if (seconds == 0)
    {
        U_sstream_put_str(&line.ss, "joining closed");
    }
    else
    {
        U_sstream_put_str(&line.ss, "joining open for ");
        U_sstream_put_ulonglong(&line.ss, seconds);
        U_sstream_put_str(&line.ss, " s");
    }

    DcLog_LineEnd(&line);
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

DcStatus CoreActor_Cancel(uint32_t id)
{
    uint32_t nowMs = coreActorNowMs();
    DcStatus status = Device_Cancel(&s_coreActor.devices, id, nowMs);

    coreActorArm(nowMs);
    return status;
}

DcStatus CoreActor_Pin(uint64_t ieee, int isPinned, int32_t x, int32_t y)
{
    const ModelDevice *found = Model_DeviceOf(&s_coreActor.model, ieee);
    ModelDevice *device;

    if (!found)
        return DC_ERR_NOT_FOUND;

    device = &s_coreActor.model.devices[found - s_coreActor.model.devices];

    if (isPinned && (x < -MODEL_KEEP_PIN_MAX || x > MODEL_KEEP_PIN_MAX || y < -MODEL_KEEP_PIN_MAX || y > MODEL_KEEP_PIN_MAX))
        return DC_ERR_INVALID;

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
