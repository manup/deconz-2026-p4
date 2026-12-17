/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "core_log.h"
#include "u_sstream_ex.h"
#include "zcl_codec.h"

static void coreLogPutIeee(DcLogLine *line, uint64_t ieee)
{
    U_sstream_put_str(&line->ss, "0x");
    U_sstream_put_hex_u64(&line->ss, ieee, 16, 1);
}

static void coreLogPutDevice(DcLogLine *line, const ModelDevice *device)
{
    U_sstream_put_str(&line->ss, "device ");
    coreLogPutIeee(line, device->ieee);
    U_sstream_put_str(&line->ss, " at 0x");
    U_sstream_put_hex_u64(&line->ss, device->networkAddress, 4, 1);
}

static void coreLogPutDeviceItem(DcLogLine *line, const DcAtoms *atoms, const ModelDevice *device,
                                 const ModelResource *resource, const ModelItem *item)
{
    coreLogPutDevice(line, device);
    U_sstream_put_str(&line->ss, " ");
    U_sstream_put_str(&line->ss, DcAtoms_Text(atoms, resource->type).text);
    U_sstream_put_str(&line->ss, " ");
    U_sstream_put_str(&line->ss, DcAtoms_Text(atoms, item->def->name).text);
}

static void coreLogPutItemValue(DcLogLine *line, const ModelItem *item)
{
    char text[MODEL_ITEM_TEXT_MAX];

    (void)ModelItem_Text(item, text, sizeof(text));
    U_sstream_put_str(&line->ss, " = ");
    U_sstream_put_str(&line->ss, text);
}

static void coreLogPutClusterOfEndpoint(DcLogLine *line, uint16_t cluster, uint8_t endpoint)
{
    U_sstream_put_str(&line->ss, " cluster 0x");
    U_sstream_put_hex_u64(&line->ss, cluster, 4, 1);
    U_sstream_put_str(&line->ss, " of endpoint 0x");
    U_sstream_put_hex_u64(&line->ss, endpoint, 2, 1);
}

static void coreLogPutSubDeviceTypes(DcLogLine *line, const DcAtoms *atoms, const DdfDevice *ddf)
{
    uint32_t i;

    if (!ddf)
        return;

    U_sstream_put_str(&line->ss, ":");

    for (i = 0; i < ddf->subDeviceCount; i++)
    {
        U_sstream_put_str(&line->ss, " ");
        U_sstream_put_str(&line->ss, DcAtoms_Text(atoms, ddf->subDevices[i].type).text);
    }
}

static void coreLogPutDdf(DcLogLine *line, const Devices *devices, const ModelDevice *device)
{
    const DeviceState *state = Device_StateOfConst(devices, device);

    if (!state->isMatched)
        return;

    if (state->ddf.hasChoice)
    {
        U_sstream_put_str(&line->ss, ", DDF ");
        U_sstream_put_str(&line->ss, DdfIndex_Path(devices->ddfIndex, state->ddf.chosen));

        if (DdfIndex_MatchExpr(devices->ddfIndex, state->ddf.chosen))
            U_sstream_put_str(&line->ss, " (its matchexpr true)");
    }
    else
    {
        U_sstream_put_str(&line->ss, ", no DDF");
    }

    if (state->ddf.scriptsFalse != 0)
    {
        U_sstream_put_str(&line->ss, ", ");
        U_sstream_put_ulonglong(&line->ss, state->ddf.scriptsFalse);
        U_sstream_put_str(&line->ss, " left out by their matchexpr");
    }

    if (state->ddf.refused != 0)
    {
        U_sstream_put_str(&line->ss, ", ");
        U_sstream_put_ulonglong(&line->ss, state->ddf.refused);
        U_sstream_put_str(&line->ss, " left out, not compiled");
    }
}

static void coreLogPutResources(DcLogLine *line, const Devices *devices, const ModelDevice *device)
{
    const Model *model = devices->model;
    uint32_t items = 0;
    uint32_t i;

    for (i = 0; i < device->resourceCount; i++)
        items += model->resources[device->firstResource + i].itemCount;

    U_sstream_put_str(&line->ss, " has its resources: ");
    U_sstream_put_ulonglong(&line->ss, device->resourceCount);
    U_sstream_put_str(&line->ss, " sub-devices, ");
    U_sstream_put_ulonglong(&line->ss, items);
    U_sstream_put_str(&line->ss, " items");
    coreLogPutSubDeviceTypes(line, model->atoms, Device_StateOfConst(devices, device)->ddfDevice);
}

static int coreLogLineDevice(DcLogLine *line, DcLogLevel level, const ModelDevice *device, const char *what)
{
    DcLog_LineBegin(line, level, DC_LOG_COMP_CORE);
    coreLogPutDevice(line, device);
    U_sstream_put_str(&line->ss, what);
    return 1;
}

static int coreLogLineDeviceSummary(DcLogLine *line, const Devices *devices, const ModelDevice *device,
                                    const char *how)
{
    const DcAtoms *atoms = devices->model->atoms;
    uint32_t i;

    coreLogLineDevice(line, DC_LOG_LEVEL_INFO, device, how);
    U_sstream_put_str(&line->ss, ": endpoints");

    for (i = 0; i < device->endpointCount; i++)
    {
        U_sstream_put_str(&line->ss, " ");
        U_sstream_put_hex_u64(&line->ss, device->endpoints[i], 2, 1);
    }

    if (device->endpointCount == 0)
        U_sstream_put_str(&line->ss, " none");

    if (device->basicEndpoint == 0)
    {
        U_sstream_put_str(&line->ss, ", no Basic");
    }
    else
    {
        U_sstream_put_str(&line->ss, ", \"");
        U_sstream_put_str(&line->ss, DcAtoms_Text(atoms, device->manufacturer).text);
        U_sstream_put_str(&line->ss, "\" \"");
        U_sstream_put_str(&line->ss, DcAtoms_Text(atoms, device->model).text);
        U_sstream_put_str(&line->ss, "\"");
    }

    coreLogPutDdf(line, devices, device);
    return 1;
}

static int coreLogLineVirtualItem(DcLogLine *line, const Model *model, const ModelEvent *event)
{
    if (!event->item || event->type == MODEL_EVENT_ITEM_SET)
        return 0;

    DcLog_LineBegin(line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line->ss, "virtual sensor ");
    U_sstream_put_ulonglong(&line->ss, event->virtualId);
    U_sstream_put_str(&line->ss, " ");
    U_sstream_put_str(&line->ss, DcAtoms_Text(model->atoms, event->item->def->name).text);
    coreLogPutItemValue(line, event->item);
    return 1;
}

static int coreLogLineItem(DcLogLine *line, const Model *model, const ModelEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;

    if (event->type == MODEL_EVENT_ITEM_SET)
        level = DC_LOG_LEVEL_DEBUG;

    DcLog_LineBegin(line, level, DC_LOG_COMP_CORE);
    coreLogPutDeviceItem(line, model->atoms, event->device, event->resource, event->item);
    coreLogPutItemValue(line, event->item);

    if (event->type == MODEL_EVENT_ITEM_SET)
        U_sstream_put_str(&line->ss, " (unchanged)");

    return 1;
}

static int coreLogLineRestored(DcLogLine *line, const Devices *devices, const ModelDevice *device)
{
    if (Device_StateOfConst(devices, device)->interview.state == INTERVIEW_DONE)
        return coreLogLineDeviceSummary(line, devices, device, " kept");

    return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, device,
                             " kept from an earlier run, too little of it to match a DDF: interviewed again, a "
                             "sleeping device once it is heard");
}

static int coreLogLineUnreachable(DcLogLine *line, const ModelDevice *device)
{
    coreLogLineDevice(line, DC_LOG_LEVEL_WARN, device, " not reachable: ");
    U_sstream_put_ulonglong(&line->ss, DEVICE_UNREACHABLE_AFTER + 1);
    U_sstream_put_str(&line->ss, " requests failed in a row; not read until heard");
    return 1;
}

static int coreLogLineHidden(DcLogLine *line, const ModelEvent *event)
{
    DcLog_LineBegin(line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line->ss, "sensor ");
    U_sstream_put_ulonglong(&line->ss, event->resource->restId);
    U_sstream_put_str(&line->ss, " of ");
    coreLogPutDevice(line, event->device);
    U_sstream_put_str(&line->ss, " deleted alone: its row deleted, the device kept");
    return 1;
}

static int coreLogLineTableFull(DcLogLine *line, uint64_t ieee)
{
    DcLog_LineBegin(line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line->ss, "no room for device ");
    coreLogPutIeee(line, ieee);
    return 1;
}

static int coreLogLineOtaVersion(DcLogLine *line, const ModelDevice *device)
{
    coreLogLineDevice(line, DC_LOG_LEVEL_INFO, device, " OTA version 0x");
    U_sstream_put_hex_u64(&line->ss, device->otaVersion, 8, 1);
    return 1;
}

int CoreLogLine_ModelEvent(DcLogLine *line, const Devices *devices, const ModelEvent *event)
{
    if (event->virtualId != 0)
        return coreLogLineVirtualItem(line, devices->model, event);

    switch (event->type)
    {
    case MODEL_EVENT_ADDED:
        return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device, " announced: interviewing");
    case MODEL_EVENT_TABLE_FULL:
        return coreLogLineTableFull(line, event->ieee);
    case MODEL_EVENT_RESOURCES:
        coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device, "");
        coreLogPutResources(line, devices, event->device);
        return 1;
    case MODEL_EVENT_ITEM_SET:
    case MODEL_EVENT_ITEM_CHANGED:
        return coreLogLineItem(line, devices->model, event);
    case MODEL_EVENT_RESTORED:
        return coreLogLineRestored(line, devices, event->device);
    case MODEL_EVENT_ADDRESS:
        return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device, " has a new network address");
    case MODEL_EVENT_UNREACHABLE:
        return coreLogLineUnreachable(line, event->device);
    case MODEL_EVENT_REACHABLE:
        return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device, " heard: reachable again");
    case MODEL_EVENT_OTA_VERSION:
        return coreLogLineOtaVersion(line, event->device);
    case MODEL_EVENT_HIDDEN:
        return coreLogLineHidden(line, event);
    case MODEL_EVENT_DELETED:
        return 0;
    }

    return 0;
}

static int coreLogLineRequest(DcLogLine *line, const DeviceEvent *event)
{
    const StateChange *change = &event->change->stateChange;
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    uint32_t t;

    if (change->result == STATE_CHANGE_FAILED || change->result == STATE_CHANGE_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    coreLogLineDevice(line, level, event->device, " request ");
    U_sstream_put_ulonglong(&line->ss, event->change->id);
    U_sstream_put_str(&line->ss, " ");
    U_sstream_put_str(&line->ss, StateChange_ResultName((StateChangeResult)change->result));

    if (change->result == STATE_CHANGE_REFUSED)
    {
        for (t = 0; t < change->targetCount; t++)
        {
            if (change->targets[t].status == 0)
                continue;

            U_sstream_put_str(&line->ss, " status 0x");
            U_sstream_put_hex_u64(&line->ss, change->targets[t].status, 2, 1);
        }
    }

    U_sstream_put_str(&line->ss, ", sends ");
    U_sstream_put_ulonglong(&line->ss, change->sendsSent);
    U_sstream_put_str(&line->ss, ", writes ");
    U_sstream_put_ulonglong(&line->ss, change->writesSent);
    U_sstream_put_str(&line->ss, ", reads ");
    U_sstream_put_ulonglong(&line->ss, change->reads);
    return 1;
}

static void coreLogPutStrayTarget(DcLogLine *line, const Model *model, const BindRoundStray *stray)
{
    if (stray->dstMode == ZDP_ADDR_MODE_GROUP)
    {
        U_sstream_put_str(&line->ss, " to group ");
        U_sstream_put_ulonglong(&line->ss, stray->group);
        return;
    }

    if (stray->dstIeee == model->coordinator)
    {
        U_sstream_put_str(&line->ss, " to the coordinator's 0x");
        U_sstream_put_hex_u64(&line->ss, stray->dstEndpoint, 2, 1);
        return;
    }

    U_sstream_put_str(&line->ss, " to device ");
    coreLogPutIeee(line, stray->dstIeee);
    U_sstream_put_str(&line->ss, " endpoint 0x");
    U_sstream_put_hex_u64(&line->ss, stray->dstEndpoint, 2, 1);
}

static int coreLogLineStray(DcLogLine *line, const Model *model, const DeviceEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;

    if (event->type == DEVICE_EVENT_UNBIND_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    coreLogLineDevice(line, level, event->device, "");
    coreLogPutClusterOfEndpoint(line, event->stray.clusterId, event->stray.srcEndpoint);
    coreLogPutStrayTarget(line, model, &event->stray);

    if (event->type == DEVICE_EVENT_UNBOUND)
        U_sstream_put_str(&line->ss, " unbound: its DDF, config/group or the network no longer names it");
    else
        U_sstream_put_str(&line->ss, " not unbound: the device refused, asked again next round");

    return 1;
}

static int coreLogLineBindingEntry(DcLogLine *line, const DeviceEvent *event)
{
    const BindRoundEntry *binding = event->binding;

    coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device, "");
    coreLogPutClusterOfEndpoint(line, binding->ddf->cluster, binding->ddf->srcEp);

    if (event->type == DEVICE_EVENT_REPORTING)
    {
        U_sstream_put_str(&line->ss, " reports configured: ");
        U_sstream_put_ulonglong(&line->ss, event->count);
        return 1;
    }

    if (!binding->isGroupcast)
    {
        U_sstream_put_str(&line->ss, " bound to the coordinator");
        return 1;
    }

    U_sstream_put_str(&line->ss, " bound to group ");
    U_sstream_put_ulonglong(&line->ss, binding->group);
    return 1;
}

static int coreLogLineBindingsChecked(DcLogLine *line, const Devices *devices, const DeviceEvent *event)
{
    coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device, " bindings checked, round ");
    U_sstream_put_ulonglong(&line->ss, Device_StateOfConst(devices, event->device)->bind.round);
    U_sstream_put_str(&line->ss, ": reports checked ");
    U_sstream_put_ulonglong(&line->ss, event->count);
    return 1;
}

static int coreLogLineScriptError(DcLogLine *line, const Model *model, const DeviceEvent *event)
{
    DcLog_LineBegin(line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    coreLogPutDeviceItem(line, model->atoms, event->device, event->resource, event->item);
    U_sstream_put_str(&line->ss, " script failed: ");
    U_sstream_put_str(&line->ss, Js_ErrorName(event->error->kind));

    if (event->error->message)
    {
        U_sstream_put_str(&line->ss, ": ");
        U_sstream_put_str(&line->ss, event->error->message);
    }

    U_sstream_put_str(&line->ss, " (logged once per item in this run)");
    return 1;
}

static int coreLogLineMoveRefused(DcLogLine *line, const Model *model, const DeviceEvent *event)
{
    DcLog_LineBegin(line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    coreLogPutDeviceItem(line, model->atoms, event->device, event->resource, event->item);
    U_sstream_put_str(&line->ss, " not moved by its offset: past what it takes, left as it was");
    return 1;
}

static int coreLogLineAnnounced(DcLogLine *line, const Devices *devices, const ModelDevice *device)
{
    if (Device_StateOfConst(devices, device)->interview.state == INTERVIEW_DONE)
        return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, device, " announced again: already interviewed");

    return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, device, " announced again");
}

int CoreLogLine_DeviceEvent(DcLogLine *line, const Devices *devices, const DeviceEvent *event)
{
    switch (event->type)
    {
    case DEVICE_EVENT_INTERVIEWED:
        return coreLogLineDeviceSummary(line, devices, event->device, " interviewed");
    case DEVICE_EVENT_INTERVIEW_FAILED:
        return coreLogLineDevice(line, DC_LOG_LEVEL_WARN, event->device, " did not answer its interview");
    case DEVICE_EVENT_ANNOUNCED:
        return coreLogLineAnnounced(line, devices, event->device);
    case DEVICE_EVENT_BOUND:
    case DEVICE_EVENT_REPORTING:
        return coreLogLineBindingEntry(line, event);
    case DEVICE_EVENT_BINDINGS_CHECKED:
        return coreLogLineBindingsChecked(line, devices, event);
    case DEVICE_EVENT_BINDINGS_FAILED:
        return coreLogLineDevice(line, DC_LOG_LEVEL_WARN, event->device,
                                 " binding round failed after one that succeeded: tried again");
    case DEVICE_EVENT_UNBOUND:
    case DEVICE_EVENT_UNBIND_REFUSED:
        return coreLogLineStray(line, devices->model, event);
    case DEVICE_EVENT_HEARD:
        return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device,
                                 " heard without an announcement: interviewing");
    case DEVICE_EVENT_POLLED:
        return coreLogLineDevice(line, DC_LOG_LEVEL_INFO, event->device,
                                 " polled for the first time in this run; later polls only counted");
    case DEVICE_EVENT_SCRIPT_ERROR:
        return coreLogLineScriptError(line, devices->model, event);
    case DEVICE_EVENT_CHANGE_HANDLED:
        return coreLogLineRequest(line, event);
    case DEVICE_EVENT_MOVE_REFUSED:
        return coreLogLineMoveRefused(line, devices->model, event);
    }

    return 0;
}

static int coreLogIsCompiledWhole(const DdfLoadEntry *loaded)
{
    if (loaded->state != DDF_LOAD_COMPILED)
        return 0;

    return loaded->scriptsRefused == 0 && loaded->functionsUnknown == 0;
}

static void coreLogPutNotCompiled(DcLogLine *line, const DdfLoadEntry *loaded)
{
    U_sstream_put_str(&line->ss, " not compiled, left out of the match: ");
    U_sstream_put_str(&line->ss, DdfLoad_RefusalText((DdfLoadState)loaded->state));

    if (!loaded->refusal)
        return;

    U_sstream_put_str(&line->ss, ": ");
    U_sstream_put_str(&line->ss, loaded->refusal);
}

static void coreLogPutCompiledWithout(DcLogLine *line, const DdfLoadEntry *loaded)
{
    U_sstream_put_str(&line->ss, " compiled");

    if (loaded->scriptsRefused != 0)
    {
        U_sstream_put_str(&line->ss, "; JavaScript not compiled: ");
        U_sstream_put_ulonglong(&line->ss, loaded->scriptsRefused);

        if (loaded->scriptRefusal)
        {
            U_sstream_put_str(&line->ss, ", the first: ");
            U_sstream_put_str(&line->ss, loaded->scriptRefusal);
        }
    }

    if (loaded->functionsUnknown != 0)
    {
        U_sstream_put_str(&line->ss, "; functions neither native nor of a function file: ");
        U_sstream_put_ulonglong(&line->ss, loaded->functionsUnknown);
        U_sstream_put_str(&line->ss, ", their items not parsed, read or written");
    }
}

int CoreLogLine_DdfTried(DcLogLine *line, const DdfLoad *load, uint32_t entry)
{
    const DdfLoadEntry *loaded = DdfLoad_Entry(load, entry);

    if (coreLogIsCompiledWhole(loaded))
        return 0;

    DcLog_LineBegin(line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line->ss, "DDF ");

    if (DdfIndex_IsUser(load->index, entry))
        U_sstream_put_str(&line->ss, "of the user's ");

    U_sstream_put_str(&line->ss, DdfIndex_Path(load->index, entry));

    if (loaded->state == DDF_LOAD_COMPILED)
        coreLogPutCompiledWithout(line, loaded);
    else
        coreLogPutNotCompiled(line, loaded);

    return 1;
}

void CoreLog_ModelEvent(const Devices *devices, const ModelEvent *event)
{
    DcLogLine line;

    if (CoreLogLine_ModelEvent(&line, devices, event))
        DcLog_LineEnd(&line);
}

void CoreLog_DeviceEvent(const Devices *devices, const DeviceEvent *event)
{
    DcLogLine line;

    if (CoreLogLine_DeviceEvent(&line, devices, event))
        DcLog_LineEnd(&line);
}

void CoreLog_DdfTried(const DdfLoad *load, uint32_t entry)
{
    DcLogLine line;

    if (CoreLogLine_DdfTried(&line, load, entry))
        DcLog_LineEnd(&line);
}

void CoreLog_DefaultResponse(const ZclServerEvent *event)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_ZCL_SERVER);
    coreLogPutDevice(&line, event->device);
    U_sstream_put_str(&line.ss, " answered with a Default Response ");
    U_sstream_put_str(&line.ss, ZclCodec_StatusName(event->status));
    U_sstream_put_str(&line.ss, ": cluster 0x");
    U_sstream_put_hex_u64(&line.ss, event->cluster, 4, 1);

    if (event->isClusterCommand)
        U_sstream_put_str(&line.ss, ", its command 0x");
    else
        U_sstream_put_str(&line.ss, ", general command 0x");

    U_sstream_put_hex_u64(&line.ss, event->command, 2, 1);
    U_sstream_put_str(&line.ss, "; later ones of this status in this run only counted");
    DcLog_LineEnd(&line);
}

void CoreLog_Coordinator(const Model *model)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "coordinator ");
    coreLogPutIeee(&line, model->coordinator);
    U_sstream_put_str(&line.ss, " known: devices with resources are bound to it");
    DcLog_LineEnd(&line);
}

void CoreLog_LoadRefused(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE, "the store refused the load job");
}

static const char *coreLogRowKindName(CoreDbSyncRowKind kind)
{
    switch (kind)
    {
    case CORE_DB_SYNC_ROW_DEVICE_DELETE:
        return "a deleted device's rows";
    case CORE_DB_SYNC_ROW_SENSOR_DELETE:
        return "a deleted sensor's row";
    case CORE_DB_SYNC_ROW_DEVICE_AND_ITEMS:
        return "a device's rows";
    case CORE_DB_SYNC_ROW_RULE:
        return "a rule's row";
    case CORE_DB_SYNC_ROW_SCHEDULE:
        return "a schedule's row";
    case CORE_DB_SYNC_ROW_RESOURCE_LINK:
        return "a resource link's row";
    case CORE_DB_SYNC_ROW_ALARM:
        return "an alarm system's row";
    case CORE_DB_SYNC_ROW_SCENE:
        return "a scene's row";
    case CORE_DB_SYNC_ROW_GROUP:
        return "a group's row";
    case CORE_DB_SYNC_ROW_COORDINATOR_PIN:
        return "the coordinator's pin";
    case CORE_DB_SYNC_ROW_VIRTUAL_SENSOR:
        return "a virtual sensor's row";
    case CORE_DB_SYNC_ROW_NONE:
        break;
    }

    return "a row";
}

void CoreLog_SaveFailed(CoreDbSyncRowKind kind, DcStatus status)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, coreLogRowKindName(kind));
    U_sstream_put_str(&line.ss, " not written to zll.db, status ");
    U_sstream_put_longlong(&line.ss, (long long)status);
    U_sstream_put_str(&line.ss, ": a device's rows and deletes tried again every ");
    U_sstream_put_ulonglong(&line.ss, CORE_DB_SYNC_RETRY_AFTER_MS / 1000u);
    U_sstream_put_str(&line.ss, " s, another row once it changes; later failures only counted");
    DcLog_LineEnd(&line);
}

void CoreLog_SavedAgain(void)
{
    DcLog_Text(DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE, "zll.db written again after failed saves");
}

void CoreLog_SaveRefusedAtStop(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE, "the store refused a save job at the stop: submitted again shortly");
}

void CoreLog_ForgetLinkKeyNotSent(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE, "network 0 not told to forget a deleted device's link key");
}

void CoreLog_TimerRefused(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE, "no timer for the core's deadlines");
}

void CoreLog_AlarmPanel(uint8_t panel)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "alarm system 1 ");
    U_sstream_put_strn(&line.ss, Alarm_PanelName(panel).text, Alarm_PanelName(panel).length);
    DcLog_LineEnd(&line);
}

static const char *coreLogAlarmRefusalText(AlarmRefusal refusal)
{
    switch (refusal)
    {
    case ALARM_REFUSED_CODE:
        return "alarm system 1: refused, the code is not the system's";
    case ALARM_REFUSED_NO_HASH:
        return "alarm system 1: its code not set, no scrypt hash text could be made of it";
    case ALARM_REFUSED_FULL:
        return "alarm system 1: a device refused, its devices full";
    case ALARM_REFUSED_TOO_LONG:
        return "alarm system 1: a device refused, its uniqueid too long";
    case ALARM_REFUSED_NONE:
        break;
    }

    return 0;
}

void CoreLog_AlarmRefused(AlarmRefusal refusal)
{
    const char *text = coreLogAlarmRefusalText(refusal);

    if (text)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE, text);
}

void CoreLog_KeypadArmRefused(uint8_t armNotification)
{
    if (armNotification == ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM)
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE,
                   "a keypad's arm answered not ready: the keypad is in no alarm system, or its arm mode unknown");
        return;
    }

    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE,
               "alarm system 1: a keypad's arm refused, its code cut short or not the system's");
}

static void coreLogAlarmRestored(const CoreDbSyncLoadReport *report)
{
    DcLogLine line;

    if (report->alarmRowsNotRestored > 0)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
        U_sstream_put_str(&line.ss, "alarm system 1: rows not restored: ");
        U_sstream_put_ulonglong(&line.ss, report->alarmRowsNotRestored);
        DcLog_LineEnd(&line);
    }

}

void CoreLog_DbLoaded(const CoreDbSyncLoadReport *report)
{
    DcLogLine line;

    coreLogAlarmRestored(report);

    if (report->load != CORE_DB_SYNC_LOAD_LOADED)
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE,
                   "zll.db not loaded: no kept device is known, alarm system 1 made as new, no row is written");
        return;
    }

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "kept: ");
    U_sstream_put_ulonglong(&line.ss, report->devices);
    U_sstream_put_str(&line.ss, " devices (");
    U_sstream_put_ulonglong(&line.ss, report->devicesToInterview);
    U_sstream_put_str(&line.ss, " to interview), ");
    U_sstream_put_ulonglong(&line.ss, report->groups);
    U_sstream_put_str(&line.ss, " groups, ");
    U_sstream_put_ulonglong(&line.ss, report->nodes);
    U_sstream_put_str(&line.ss, " network nodes; unreadable ");
    U_sstream_put_ulonglong(&line.ss, report->unreadable);
    U_sstream_put_str(&line.ss, ", no room ");
    U_sstream_put_ulonglong(&line.ss, report->noRoom);

    if (report->rulesNotRestored != 0 || report->schedulesNotRestored != 0)
    {
        U_sstream_put_str(&line.ss, "; not taken back: ");
        U_sstream_put_ulonglong(&line.ss, report->rulesNotRestored);
        U_sstream_put_str(&line.ss, " rules, ");
        U_sstream_put_ulonglong(&line.ss, report->schedulesNotRestored);
        U_sstream_put_str(&line.ss, " schedules");
    }

    if (report->isEveryNodeKnown)
        U_sstream_put_str(&line.ss, "; every node known");

    DcLog_LineEnd(&line);
}

static void coreLogCountGrew(const char *what, uint32_t count)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, what);
    U_sstream_put_str(&line.ss, " (");
    U_sstream_put_ulonglong(&line.ss, count);
    U_sstream_put_str(&line.ss, " so far)");
    DcLog_LineEnd(&line);
}

static void coreLogStringsRefused(const Model *model, uint32_t count)
{
    DcAtomStats atoms;
    DcLogLine line;

    DcAtoms_Stats(model->atoms, &atoms);
    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "a device's manufacturer or model the atom table refused: it matches no DDF (");
    U_sstream_put_ulonglong(&line.ss, count);
    U_sstream_put_str(&line.ss, " so far; atoms ");
    U_sstream_put_ulonglong(&line.ss, atoms.count);
    U_sstream_put_str(&line.ss, ", ");
    U_sstream_put_ulonglong(&line.ss, atoms.poolUsed);
    U_sstream_put_str(&line.ss, " bytes)");
    DcLog_LineEnd(&line);
}

static void coreLogGroupsOverlong(uint32_t count)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "a config/group longer than its ");
    U_sstream_put_ulonglong(&line.ss, MODEL_GROUP_TEXT_MAX);
    U_sstream_put_str(&line.ss, " octets, left as it is (");
    U_sstream_put_ulonglong(&line.ss, count);
    U_sstream_put_str(&line.ss, " so far)");
    DcLog_LineEnd(&line);
}

void CoreLog_Refusals(const Model *model, CoreLogRefusalsLogged *logged)
{
    if (model->stats.stringsRefused != logged->stringsRefused)
    {
        logged->stringsRefused = model->stats.stringsRefused;
        coreLogStringsRefused(model, logged->stringsRefused);
    }

    if (model->groups.overlong != logged->groupsOverlong)
    {
        logged->groupsOverlong = model->groups.overlong;
        coreLogGroupsOverlong(logged->groupsOverlong);
    }

    if (model->groups.refused != logged->groupsRefused)
    {
        logged->groupsRefused = model->groups.refused;
        coreLogCountGrew("a group a config/group names could not be made: the group table is full",
                         logged->groupsRefused);
    }
}

void CoreLog_DeviceDeleted(const ModelDevice *device)
{
    DcLogLine line;

    coreLogLineDevice(&line, DC_LOG_LEVEL_INFO, device, " deleted: asked to leave, its rows deleted, its link key forgotten");
    DcLog_LineEnd(&line);
}

void CoreLog_NodeDeleted(uint64_t ieee)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "device ");
    coreLogPutIeee(&line, ieee);
    U_sstream_put_str(&line.ss, " deleted, known to the network alone: its link key forgotten");
    DcLog_LineEnd(&line);
}

void CoreLog_PermitJoin(uint8_t seconds)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);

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
}

void CoreLog_Stopped(const Model *model)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "items kept: ");
    U_sstream_put_ulonglong(&line.ss, model->stats.itemsStored);
    U_sstream_put_str(&line.ss, " in the run, the last at the stop; restored at the start ");
    U_sstream_put_ulonglong(&line.ss, model->stats.itemsRestored);
    DcLog_LineEnd(&line);

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_CORE);
    U_sstream_put_str(&line.ss, "children's polls in this run: ");
    U_sstream_put_ulonglong(&line.ss, model->stats.polls);
    U_sstream_put_str(&line.ss, ", of children not known ");
    U_sstream_put_ulonglong(&line.ss, model->stats.pollsUnknown);
    DcLog_LineEnd(&line);

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_ZCL_SERVER);
    U_sstream_put_str(&line.ss, "Default Responses in this run: SUCCESS ");
    U_sstream_put_ulonglong(&line.ss, model->stats.defaultSuccess);
    U_sstream_put_str(&line.ss, ", UNSUP_COMMAND ");
    U_sstream_put_ulonglong(&line.ss, model->stats.defaultUnsupported);
    U_sstream_put_str(&line.ss, ", UNSUPPORTED_CLUSTER ");
    U_sstream_put_ulonglong(&line.ss, model->stats.defaultNoCluster);
    U_sstream_put_str(&line.ss, ", MALFORMED_COMMAND ");
    U_sstream_put_ulonglong(&line.ss, model->stats.defaultMalformed);
    U_sstream_put_str(&line.ss, ", to senders not known ");
    U_sstream_put_ulonglong(&line.ss, model->stats.defaultNotSent);
    DcLog_LineEnd(&line);
}
