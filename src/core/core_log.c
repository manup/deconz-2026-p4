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
#include "dc_log.h"
#include "u_sstream_ex.h"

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

/* What the chosen DDF makes of the device: its sub-devices, by type. */
static void coreLogPutCompiled(DcLogLine *line, const DcAtoms *atoms, const DdfDevice *ddf)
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
    coreLogPutCompiled(line, model->atoms, Device_StateOfConst(devices, device)->ddfDevice);
}

/* What its interview, or the earlier run that kept it, holds of the device. */
static void coreLogInterviewed(const Devices *devices, const ModelDevice *device, const char *how)
{
    DcLogLine line;
    uint32_t i;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    coreLogPutDevice(&line, device);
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
        U_sstream_put_str(&line.ss, DcAtoms_Text(devices->model->atoms, device->manufacturer).text);
        U_sstream_put_str(&line.ss, "\" \"");
        U_sstream_put_str(&line.ss, DcAtoms_Text(devices->model->atoms, device->model).text);
        U_sstream_put_str(&line.ss, "\"");
    }

    coreLogPutDdf(&line, devices, device);
    DcLog_LineEnd(&line);
}

/* An item a DDF script set: changed at info, the same value again at debug. Items hold no key. */
static void coreLogItem(const Model *model, const ModelEvent *event)
{
    char text[MODEL_ITEM_TEXT_MAX];
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    if (event->type == MODEL_EVENT_ITEM_SET)
        level = DC_LOG_LEVEL_DEBUG;

    (void)ModelItem_Text(event->item, text, sizeof(text));
    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreLogPutDevice(&line, event->device);
    U_sstream_put_str(&line.ss, " ");
    U_sstream_put_str(&line.ss, DcAtoms_Text(model->atoms, event->resource->type).text);
    U_sstream_put_str(&line.ss, " ");
    U_sstream_put_str(&line.ss, DcAtoms_Text(model->atoms, event->item->def->name).text);
    U_sstream_put_str(&line.ss, " = ");
    U_sstream_put_str(&line.ss, text);

    if (event->type == MODEL_EVENT_ITEM_SET)
        U_sstream_put_str(&line.ss, " (unchanged)");

    DcLog_LineEnd(&line);
}

/* a request's results in words, by StateChange's codes */
static const char *const s_changeResults[] = { "open", "finished", "failed", "refused", "cancelled", "replaced",
                                                 "gone" };

static void coreLogRequest(const DeviceEvent *event)
{
    const StateChange *change = &event->request->change;
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;
    uint32_t t;

    if (change->result == STATE_CHANGE_FAILED || change->result == STATE_CHANGE_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreLogPutDevice(&line, event->device);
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
    U_sstream_put_ulonglong(&line.ss, change->sendsSent);
    U_sstream_put_str(&line.ss, ", writes ");
    U_sstream_put_ulonglong(&line.ss, change->writesSent);
    U_sstream_put_str(&line.ss, ", reads ");
    U_sstream_put_ulonglong(&line.ss, change->reads);
    DcLog_LineEnd(&line);
}

/* A binding made, its reports configured, or a round's end. */
static void coreLogBinding(const Devices *devices, const DeviceEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;

    if (event->type == DEVICE_EVENT_BINDINGS_FAILED || event->type == DEVICE_EVENT_UNBIND_REFUSED)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreLogPutDevice(&line, event->device);

    if (event->type == DEVICE_EVENT_UNBOUND || event->type == DEVICE_EVENT_UNBIND_REFUSED)
    {
        U_sstream_put_str(&line.ss, " cluster 0x");
        U_sstream_put_hex_u64(&line.ss, event->stray.clusterId, 4, 1);
        U_sstream_put_str(&line.ss, " of endpoint 0x");
        U_sstream_put_hex_u64(&line.ss, event->stray.srcEndpoint, 2, 1);

        if (event->stray.dstMode == ZDP_ADDR_MODE_GROUP)
        {
            U_sstream_put_str(&line.ss, " to group ");
            U_sstream_put_ulonglong(&line.ss, event->stray.group);
        }
        else if (event->stray.dstIeee != devices->model->coordinator)
        {
            U_sstream_put_str(&line.ss, " to ");
            coreLogPutIeee(&line, event->stray.dstIeee);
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
        U_sstream_put_ulonglong(&line.ss, Device_StateOfConst(devices, event->device)->bind.round);
        U_sstream_put_str(&line.ss, ": reports checked ");
        U_sstream_put_ulonglong(&line.ss, event->count);
    }
    else
    {
        U_sstream_put_str(&line.ss, " binding round failed: tried again, told once until one is done");
    }

    DcLog_LineEnd(&line);
}

static void coreLogDevice(const ModelDevice *device, DcLogLevel level, const char *what)
{
    DcLogLine line;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreLogPutDevice(&line, device);
    U_sstream_put_str(&line.ss, what);
    DcLog_LineEnd(&line);
}

void CoreLog_ModelEvent(const Devices *devices, const ModelEvent *event)
{
    DcLogLevel level = DC_LOG_LEVEL_INFO;
    DcLogLine line;
    char text[MODEL_ITEM_TEXT_MAX];

    /* a virtual sensor's, of no device: its id and item */
    if (event->virtualId != 0)
    {
        if (!event->item || event->type == MODEL_EVENT_ITEM_SET)
            return;

        (void)ModelItem_Text(event->item, text, sizeof(text));
        DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "virtual sensor ");
        U_sstream_put_ulonglong(&line.ss, event->virtualId);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(devices->model->atoms, event->item->def->name).text);
        U_sstream_put_str(&line.ss, " = ");
        U_sstream_put_str(&line.ss, text);
        DcLog_LineEnd(&line);
        return;
    }

    if (event->type == MODEL_EVENT_RESTORED && Device_StateOfConst(devices, event->device)->interview.state == INTERVIEW_DONE)
    {
        coreLogInterviewed(devices, event->device, " kept");
        return;
    }

    if (event->type == MODEL_EVENT_TABLE_FULL)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "no room for device ");
        coreLogPutIeee(&line, event->ieee);
        DcLog_LineEnd(&line);
        return;
    }

    if (event->type == MODEL_EVENT_ITEM_SET || event->type == MODEL_EVENT_ITEM_CHANGED)
    {
        coreLogItem(devices->model, event);
        return;
    }

    /* the deletion's own line tells it, with its rows and link key */
    if (event->type == MODEL_EVENT_DELETED)
        return;

    if (event->type == MODEL_EVENT_UNREACHABLE)
        level = DC_LOG_LEVEL_WARN;

    DcLog_LineBegin(&line, level, DC_LOG_COMP_MODEL);
    coreLogPutDevice(&line, event->device);

    if (event->type == MODEL_EVENT_ADDED)
        U_sstream_put_str(&line.ss, " announced: interviewing");
    else if (event->type == MODEL_EVENT_RESOURCES)
        coreLogPutResources(&line, devices, event->device);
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

void CoreLog_DeviceEvent(const Devices *devices, const DeviceEvent *event)
{
    DcLogLine line;

    if (event->type == DEVICE_EVENT_INTERVIEWED)
    {
        coreLogInterviewed(devices, event->device, " interviewed");
        return;
    }

    if (event->type == DEVICE_EVENT_SCRIPT_ERROR)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        coreLogPutDevice(&line, event->device);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(devices->model->atoms, event->resource->type).text);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(devices->model->atoms, event->item->def->name).text);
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

    if (event->type == DEVICE_EVENT_MOVE_REFUSED)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        coreLogPutDevice(&line, event->device);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(devices->model->atoms, event->resource->type).text);
        U_sstream_put_str(&line.ss, " ");
        U_sstream_put_str(&line.ss, DcAtoms_Text(devices->model->atoms, event->item->def->name).text);
        U_sstream_put_str(&line.ss, " not moved by its offset: past what it takes, left as it was");
        DcLog_LineEnd(&line);
        return;
    }

    if (event->type >= DEVICE_EVENT_BOUND && event->type <= DEVICE_EVENT_UNBIND_REFUSED)
    {
        coreLogBinding(devices, event);
        return;
    }

    if (event->type == DEVICE_EVENT_REQUEST_HANDLED)
    {
        coreLogRequest(event);
        return;
    }

    if (event->type == DEVICE_EVENT_ANNOUNCED && Device_StateOfConst(devices, event->device)->interview.state == INTERVIEW_DONE)
        coreLogDevice(event->device, DC_LOG_LEVEL_INFO, " announced again: already interviewed");
    else if (event->type == DEVICE_EVENT_ANNOUNCED)
        coreLogDevice(event->device, DC_LOG_LEVEL_INFO, " announced again");
    else if (event->type == DEVICE_EVENT_HEARD)
        coreLogDevice(event->device, DC_LOG_LEVEL_INFO, " heard without an announcement: interviewing");
    else if (event->type == DEVICE_EVENT_POLLED)
        coreLogDevice(event->device, DC_LOG_LEVEL_INFO, " polled: awake, its other polls in this run counted");
    else if (event->type == DEVICE_EVENT_INTERVIEW_FAILED)
        coreLogDevice(event->device, DC_LOG_LEVEL_WARN, " did not answer its interview");
}

void CoreLog_DefaultResponse(const ZclServerEvent *event)
{
    DcLogLine line;
    const char *word = "MALFORMED_COMMAND";

    if (event->status == ZCL_STATUS_SUCCESS)
        word = "SUCCESS";
    else if (event->status == ZCL_STATUS_UNSUP_COMMAND)
        word = "UNSUP_COMMAND";
    else if (event->status == ZCL_STATUS_UNSUPPORTED_CLUSTER)
        word = "UNSUPPORTED_CLUSTER";

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_ZCL_SERVER);
    coreLogPutDevice(&line, event->device);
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

void CoreLog_Coordinator(const Model *model)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "coordinator ");
    coreLogPutIeee(&line, model->coordinator);
    U_sstream_put_str(&line.ss, " known: devices with resources are bound to it");
    DcLog_LineEnd(&line);
}

void CoreLog_LoadRefused(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store refused the load job");
}

void CoreLog_JobFailed(CoreDbSyncResult result)
{
    if (result == CORE_DB_SYNC_DELETE_FAILED)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a deleted device's or sensor's rows could not be deleted from zll.db");

    if (result == CORE_DB_SYNC_SAVE_FAILED)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a row could not be written to zll.db");
}

void CoreLog_SaveRefusedAtStop(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "the store refused a save job at the stop: rows not written");
}

void CoreLog_ForgetLinkKeyNotSent(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "network 0 not told to forget a deleted device's link key");
}

void CoreLog_TimerRefused(void)
{
    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "no timer for the core's deadlines");
}

void CoreLog_AlarmPanel(uint8_t panel)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "alarm system 1 ");
    U_sstream_put_str(&line.ss, Alarm_PanelName(panel));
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
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, text);
}

void CoreLog_KeypadArmRefused(uint8_t armNotification)
{
    if (armNotification == ZCL_IAS_ACE_ARM_NOTIFICATION_NOT_READY_TO_ARM)
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "a keypad's arm answered not ready: it is in no alarm system");
        return;
    }

    DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "alarm system 1: a keypad's arm refused, its code not the system's");
}

static void coreLogAlarmRestored(const CoreDbLoadReport *report)
{
    DcLogLine line;

    if (report->alarmRowsNotRestored > 0)
    {
        DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
        U_sstream_put_str(&line.ss, "alarm system 1: rows not restored: ");
        U_sstream_put_ulonglong(&line.ss, report->alarmRowsNotRestored);
        DcLog_LineEnd(&line);
    }

    if (report->alarmStart == ALARM_START_NO_DB)
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL,
                   "alarm system 1: made as new, zll.db not loaded: its rows are not written");
}

void CoreLog_DbLoaded(const CoreDbLoadReport *report)
{
    DcLogLine line;

    coreLogAlarmRestored(report);

    if (report->load != CORE_DB_LOAD_LOADED)
    {
        DcLog_Text(DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL, "zll.db not loaded: no kept device is known, no row is written");
        return;
    }

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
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

static void coreLogRefusal(const Model *model, const char *what, uint32_t count)
{
    DcAtomStats atoms;
    DcLogLine line;

    DcAtoms_Stats(model->atoms, &atoms);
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

void CoreLog_Refusals(const Model *model, CoreLogRefusals *logged)
{
    if (model->stats.stringsRefused != logged->names)
    {
        logged->names = model->stats.stringsRefused;
        coreLogRefusal(model, "a device's manufacturer or model the atom table refused: it matches no DDF", logged->names);
    }

    if (model->groups.overlong != logged->groupsOverlong)
    {
        logged->groupsOverlong = model->groups.overlong;
        coreLogRefusal(model, "a config/group too long for its 64 octets, left as it is", logged->groupsOverlong);
    }

    if (model->groups.refused != logged->groupsRefused)
    {
        logged->groupsRefused = model->groups.refused;
        coreLogRefusal(model, "a group config/group names had no room", logged->groupsRefused);
    }
}

static const char *coreLogLoadRefusal(DdfLoadState state)
{
    if (state == DDF_LOAD_UNREADABLE)
        return "its file cannot be read";

    if (state == DDF_LOAD_CHANGED)
        return "its file changed since the start";

    if (state == DDF_LOAD_FULL)
        return "the DDF arena is full";

    return "the compile refused it";
}

static void coreLogCompile(const DdfLoad *load, uint32_t entry)
{
    const DdfLoadEntry *loaded = DdfLoad_Entry(load, entry);
    DcLogLine line;

    if (loaded->state == DDF_LOAD_COMPILED && loaded->scriptsRefused == 0 && loaded->functionsUnknown == 0)
        return;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_WARN, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "DDF ");

    if (load->index->entries[entry].location == DDF_LOCATION_USER)
        U_sstream_put_str(&line.ss, "of the user's ");

    U_sstream_put_str(&line.ss, DdfIndex_Path(load->index, entry));

    if (loaded->state != DDF_LOAD_COMPILED)
    {
        U_sstream_put_str(&line.ss, " not compiled, left out of the match: ");
        U_sstream_put_str(&line.ss, coreLogLoadRefusal((DdfLoadState)loaded->state));

        if (loaded->refusal)
        {
            U_sstream_put_str(&line.ss, ": ");
            U_sstream_put_str(&line.ss, loaded->refusal);
        }

        DcLog_LineEnd(&line);
        return;
    }

    U_sstream_put_str(&line.ss, " compiled");

    if (loaded->scriptsRefused != 0)
    {
        U_sstream_put_str(&line.ss, "; JavaScript not compiled: ");
        U_sstream_put_ulonglong(&line.ss, loaded->scriptsRefused);

        if (loaded->scriptRefusal)
        {
            U_sstream_put_str(&line.ss, ", the first: ");
            U_sstream_put_str(&line.ss, loaded->scriptRefusal);
        }
    }

    if (loaded->functionsUnknown != 0)
    {
        U_sstream_put_str(&line.ss, "; functions neither native nor of a function file: ");
        U_sstream_put_ulonglong(&line.ss, loaded->functionsUnknown);
        U_sstream_put_str(&line.ss, ", their items not parsed, read or written");
    }

    DcLog_LineEnd(&line);
}

void CoreLog_Compiles(const DdfLoad *load, CoreLogRefusals *logged)
{
    if (!load)
        return;

    while (logged->ddfsLogged < load->triedCount)
    {
        coreLogCompile(load, load->tried[logged->ddfsLogged]);
        logged->ddfsLogged++;
    }
}

void CoreLog_Deleted(const ModelDevice *device, uint64_t ieee)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);

    if (device)
    {
        coreLogPutDevice(&line, device);
        U_sstream_put_str(&line.ss, " deleted: asked to leave, its rows deleted, its link key forgotten");
    }
    else
    {
        U_sstream_put_str(&line.ss, "device ");
        coreLogPutIeee(&line, ieee);
        U_sstream_put_str(&line.ss, " deleted, known to the network alone: its link key forgotten");
    }

    DcLog_LineEnd(&line);
}

void CoreLog_PermitJoin(uint8_t seconds)
{
    DcLogLine line;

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
}

void CoreLog_Stopped(const Model *model)
{
    DcLogLine line;

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
    U_sstream_put_str(&line.ss, "items kept: ");
    U_sstream_put_ulonglong(&line.ss, model->stats.itemsStored);
    U_sstream_put_str(&line.ss, " in the run, the last at the stop; restored at the start ");
    U_sstream_put_ulonglong(&line.ss, model->stats.itemsRestored);
    DcLog_LineEnd(&line);

    DcLog_LineBegin(&line, DC_LOG_LEVEL_INFO, DC_LOG_COMP_MODEL);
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
