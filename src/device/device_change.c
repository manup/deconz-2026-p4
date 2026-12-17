/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model.h"
#include "dc_mem.h"
#include "device_parse.h"
#include "device_tag.h"
#include "device.h"
#include "device_inner.h"

#define DEVICE_ITEM_TEXT_CAP 160         /* an item's value as text, ModelItem_Text's */

/* Requests: their state changes, a device's sent one at a time. */

static uint32_t deviceSlotOf(const Devices *devices, const DeviceChange *change)
{
    return (uint32_t)(change - devices->changes);
}

static ModelResource *deviceChangeResource(Devices *devices, const DeviceChange *change)
{
    Model *model = devices->model;
    const ModelDevice *device = &model->devices[change->device];

    return &model->resources[device->firstResource + change->resource];
}

static ModelItem *deviceChangeItem(Devices *devices, const DeviceChange *change, uint32_t target)
{
    Model *model = devices->model;

    return &model->items[deviceChangeResource(devices, change)->firstItem + change->items[target]];
}

/* Two items at the same value: of one type and the same text, which is what deCONZ v2's
   verifyItemChange comes to for the types items have. */
static int deviceItemEquals(const ModelItem *a, const ModelItem *b)
{
    char textA[DEVICE_ITEM_TEXT_CAP];
    char textB[DEVICE_ITEM_TEXT_CAP];
    uint32_t lengthA = ModelItem_Text(a, textA, sizeof(textA));
    uint32_t lengthB = ModelItem_Text(b, textB, sizeof(textB));

    return a->type == b->type && lengthA == lengthB && Dc_memcmp(textA, textB, lengthA) == 0;
}

/* The change's end, counted and told; then it is forgotten. */
static void deviceChangeDone(Devices *devices, DeviceChange *change)
{
    Model *model = devices->model;
    ModelDevice *device = &model->devices[change->device];
    DeviceEvent event;
    DeviceState *state;

    state = Device_StateOf(devices, device);

    if (state->changeSending == deviceSlotOf(devices, change) + 1)
        state->changeSending = 0;

    if (change->stateChange.result == STATE_CHANGE_FINISHED)
        model->stats.requestsFinished++;
    else if (change->stateChange.result == STATE_CHANGE_CANCELLED)
        model->stats.requestsCancelled++;
    else if (change->stateChange.result == STATE_CHANGE_REPLACED)
        model->stats.requestsReplaced++;
    else
        model->stats.requestsFailed++;

    if (devices->sink.event)
    {
        Dc_memset(&event, 0, sizeof(event));
        event.type = DEVICE_EVENT_CHANGE_HANDLED;
        event.device = device;
        event.ieee = device->ieee;
        event.change = change;
        devices->sink.event(devices->sink.context, &event);
    }

    Dc_memset(change, 0, sizeof(*change));
}

static void deviceChangeApply(Devices *devices, DeviceChange *change, const StateChangeEvent *event);

void DeviceChange_Event(Devices *devices, DeviceChange *change, StateChangeEventType type, uint32_t nowMs)
{
    StateChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = nowMs;
    deviceChangeApply(devices, change, &event);
}

static void deviceChangeEnd(Devices *devices, DeviceChange *change, StateChangeResult result, uint32_t nowMs)
{
    StateChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = STATE_CHANGE_EV_END;
    event.nowMs = nowMs;
    event.result = result;
    deviceChangeApply(devices, change, &event);
}

/* A command's frame, without an APS acknowledgement. */
static void deviceChangeSendFrame(Devices *devices, DeviceChange *change, uint32_t index, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device = &model->devices[change->device];
    DeviceCommandFrame *send = &change->sends[index];
    ZigbeeApsDataRequest apsReq;
    DeviceState *state;

    state = Device_StateOf(devices, device);
    state->changeStep++;
    Apsde_ZclUnicast(&apsReq, device->networkAddress, send->endpoint, send->cluster, 0);
    send->sequence = Apsde_NextZclSequence(devices->apsde);
    apsReq.asduLength = (uint16_t)ZclCodec_Command(send->frameControl, send->mf, (uint8_t)send->sequence,
                                                send->command, send->payload, send->length, apsReq.asdu, ZIGBEE_ASDU_MAX);

    if (apsReq.dstEndpoint != DDF_EP_AUTO && apsReq.dstEndpoint != DDF_EP_ANY && apsReq.asduLength > 0 &&
        Apsde_DataRequest(devices->apsde, APSDE_OWNER_DEVICE_MACHINE,
                        DeviceTag_Make(change->device, DEVICE_TAG_CHANGE, state->changeStep), &apsReq) == DC_OK)
    {
        state->changeSending = deviceSlotOf(devices, change) + 1;
        model->stats.commandsSent++;
        return;
    }

    model->stats.requestsRefused++;
    DeviceChange_Event(devices, change, STATE_CHANGE_EV_NOT_CONFIRMED, nowMs);
}

/* A target's write to its function's endpoint, the sub-device's when it names none, APS
   acknowledged but a plain zcl:cmd's; or its read, as a read's. */
static void deviceChangeSend(Devices *devices, DeviceChange *change, const StateChangeAction *action, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device = &model->devices[change->device];
    ModelResource *resource = deviceChangeResource(devices, change);
    ModelItem *item = deviceChangeItem(devices, change, action->target);
    ModelItem *payloadItem = item;
    const DdfFunction *itemFn = &Device_DdfItem(devices, item)->write;
    const DdfFunction *fn;
    uint8_t value[ZIGBEE_ASDU_MAX];
    uint8_t sequence;
    DcStatus status;
    uint32_t length = 0;
    ZigbeeApsDataRequest apsReq;
    uint16_t mf = 0;
    DeviceState *state;

    if (action->type == STATE_CHANGE_ACT_READ)
        itemFn = &Device_DdfItem(devices, item)->read;

    /* a scripted function's frame is its file's; its write was checked to have one, its read to be readable */
    fn = Device_FrameFunction(devices, itemFn, action->type == STATE_CHANGE_ACT_WRITE);

    if (!fn)
    {
        model->stats.requestsRefused++;
        DeviceChange_Event(devices, change, STATE_CHANGE_EV_NOT_CONFIRMED, nowMs);
        return;
    }

    state = Device_StateOf(devices, device);
    state->changeStep++;
    Apsde_ZclUnicast(&apsReq, device->networkAddress, DDF_EP_AUTO, fn->cluster, 0);

    if (fn->hasEp)
        apsReq.dstEndpoint = fn->ep;

    if (apsReq.dstEndpoint == DDF_EP_AUTO)
        apsReq.dstEndpoint = resource->endpoint;

    if (fn->hasMf)
        mf = fn->mf;

    if (fn->fn == DDF_FN_ZCL_CMD)
    {
        /* for a write and a read alike: the write's Item the copy at its target */
        if (action->type == STATE_CHANGE_ACT_WRITE)
            payloadItem = &change->targets[action->target];

        sequence = Apsde_NextZclSequence(devices->apsde);

        /* a scripted function's write is acknowledged, as every write but zcl:cmd's */
        if (itemFn->fn == DDF_FN_SCRIPTED && action->type == STATE_CHANGE_ACT_WRITE)
        {
            apsReq.txOptions = ZIGBEE_TX_OPTION_ACK;
            status = DeviceParse_ScriptedWrite(devices, device, resource, payloadItem, itemFn, fn, sequence, value,
                                               sizeof(value), &length);
        }
        else if (itemFn->fn == DDF_FN_SCRIPTED)
        {
            status = DeviceParse_ScriptedRead(devices, device, resource, payloadItem, itemFn, fn, sequence, value,
                                              sizeof(value), &length);
        }
        else
        {
            status = DeviceParse_CommandText(devices, device, resource, payloadItem, fn, value, sizeof(value), &length);
        }

        if (status == DC_OK)
        {
            apsReq.asduLength = (uint16_t)ZclCodec_Command(Device_CommandControl(fn), mf, sequence, (uint8_t)fn->cmd,
                                                        value, length, apsReq.asdu, ZIGBEE_ASDU_MAX);
        }
        else if (action->type == STATE_CHANGE_ACT_WRITE)
        {
            model->stats.writesRefused++;
            deviceChangeEnd(devices, change, STATE_CHANGE_REFUSED, nowMs);
            return;
        }
    }
    else if (action->type == STATE_CHANGE_ACT_WRITE)
    {
        /* the items its eval reads may have changed since the change was checked */
        if (DeviceParse_WriteValue(devices, device, resource, &change->targets[action->target], fn, value,
                                  sizeof(value), &length) != DC_OK)
        {
            model->stats.writesRefused++;
            deviceChangeEnd(devices, change, STATE_CHANGE_REFUSED, nowMs);
            return;
        }

        apsReq.txOptions = ZIGBEE_TX_OPTION_ACK;
        change->sequences[action->target] = Apsde_NextZclSequence(devices->apsde);
        apsReq.asduLength = (uint16_t)ZclCodec_WriteAttribute((uint8_t)change->sequences[action->target], mf,
                                                           fn->at[0], fn->dt, value, length, apsReq.asdu, ZIGBEE_ASDU_MAX);
    }
    else
    {
        apsReq.asduLength = (uint16_t)ZclCodec_ReadAttributesMfr(Apsde_NextZclSequence(devices->apsde), mf, fn->at, fn->atCount, apsReq.asdu,
                                                     ZIGBEE_ASDU_MAX);
    }

    if (apsReq.dstEndpoint != DDF_EP_AUTO && apsReq.dstEndpoint != DDF_EP_ANY && apsReq.asduLength > 0 &&
        Apsde_DataRequest(devices->apsde, APSDE_OWNER_DEVICE_MACHINE,
                        DeviceTag_Make(change->device, DEVICE_TAG_CHANGE, state->changeStep), &apsReq) == DC_OK)
    {
        state->changeSending = deviceSlotOf(devices, change) + 1;

        if (action->type == STATE_CHANGE_ACT_WRITE)
            model->stats.writesSent++;

        return;
    }

    model->stats.requestsRefused++;
    DeviceChange_Event(devices, change, STATE_CHANGE_EV_NOT_CONFIRMED, nowMs);
}

static void deviceChangeApply(Devices *devices, DeviceChange *change, const StateChangeEvent *event)
{
    Model *model = devices->model;
    ModelDevice *device = &model->devices[change->device];
    StateChangeAction action;
    DeviceState *state;

    StateChange_Handle(&change->stateChange, event, &action);

    /* a send's confirm no longer waited for: by its deadline, or its change's end */
    state = Device_StateOf(devices, device);

    if (!StateChange_IsSending(&change->stateChange) && state->changeSending == deviceSlotOf(devices, change) + 1)
        state->changeSending = 0;

    if (action.isDone)
    {
        deviceChangeDone(devices, change);
        return;
    }

    if (action.type == STATE_CHANGE_ACT_SEND)
        deviceChangeSendFrame(devices, change, action.target, event->nowMs);
    else if (action.type != STATE_CHANGE_ACT_NONE)
        deviceChangeSend(devices, change, &action, event->nowMs);
}

/* The network takes a frame for the device: it is up, fewer than APSDE_REQUESTS_OUT_MAX
   requests wait, none of the device's own is out, and the device listens: its receiver on
   and reachable, or a sleeper heard within DEVICE_AWAKE_MS. */
static int deviceMaySend(const Devices *devices, const ModelDevice *device, uint32_t nowMs)
{
    const DeviceState *state = Device_StateOfConst(devices, device);

    if (!devices->hasReadTick || Apsde_IsBusy(devices->apsde) || state->changeSending != 0 ||
        device->resourceCount == 0)
        return 0;

    if ((device->capability & MODEL_CAPABILITY_RX_ON) != 0)
        return !device->isUnreachable;

    return device->isHeard && nowMs - device->heardMs < DEVICE_AWAKE_MS;
}

void DeviceChange_Turn(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    Model *model = devices->model;
    uint32_t index = Model_IndexOf(model, device);
    DeviceChange *oldest = 0;
    DeviceChange *change;
    uint32_t i;

    if (!deviceMaySend(devices, device, nowMs))
        return;

    for (i = 0; i < DEVICE_CHANGE_MAX; i++)
    {
        change = &devices->changes[i];

        if (change->id != 0 && change->device == index && StateChange_WantsTurn(&change->stateChange) &&
            (!oldest || change->id < oldest->id))
            oldest = change;
    }

    if (oldest)
        DeviceChange_Event(devices, oldest, STATE_CHANGE_EV_TURN, nowMs);
}

void DeviceChange_Tick(Devices *devices, uint32_t nowMs)
{
    Model *model = devices->model;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed)
            DeviceChange_Turn(devices, &model->devices[i], nowMs);
    }
}

void DeviceChange_Confirm(Devices *devices, ModelDevice *device, const ZigbeeApsDataConfirm *confirm, uint32_t nowMs)
{
    DeviceState *state = Device_StateOf(devices, device);
    DeviceChange *change;
    StateChangeEventType type = STATE_CHANGE_EV_NOT_CONFIRMED;

    /* one of a change cancelled, or of a send whose confirm was given up on */
    if (state->changeSending == 0 || !DeviceTag_IsStep(confirm->tag, state->changeStep))
    {
        devices->model->stats.requestConfirmsLate++;
        return;
    }

    change = &devices->changes[state->changeSending - 1];
    state->changeSending = 0;

    if (confirm->status == ZIGBEE_CONFIRM_SUCCESS)
        type = STATE_CHANGE_EV_CONFIRMED;

    DeviceChange_Event(devices, change, type, nowMs);
    DeviceChange_Turn(devices, device, nowMs);
}

void DeviceChange_Heard(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    Model *model = devices->model;
    uint32_t index = Model_IndexOf(model, device);
    StateChangeEvent event;
    DeviceChange *change;
    ModelItem *item;
    uint32_t i;
    uint32_t t;

    for (i = 0; i < DEVICE_CHANGE_MAX; i++)
    {
        change = &devices->changes[i];

        for (t = 0; change->id != 0 && change->device == index && t < change->count; t++)
        {
            item = deviceChangeItem(devices, change, t);

            if (item->heardCount == change->heardCounts[t])
                continue;

            change->heardCounts[t] = item->heardCount;
            Dc_memset(&event, 0, sizeof(event));
            event.type = STATE_CHANGE_EV_HEARD;
            event.nowMs = nowMs;
            event.target = t;
            event.isSynced = deviceItemEquals(item, &change->targets[t]);
            deviceChangeApply(devices, change, &event);
        }
    }
}

void DeviceChange_OnIndication(Devices *devices, ModelDevice *device, const ZigbeeApsDataIndication *indication, uint32_t nowMs)
{
    Model *model = devices->model;
    uint32_t index = Model_IndexOf(model, device);
    StateChangeEvent event;
    ZclCodecHeader header;
    DeviceChange *change;
    const DdfFunction *fn;
    const uint8_t *payload;
    uint32_t length;
    uint8_t status;
    uint32_t i;
    uint32_t t;

    if (indication->profileId != ZCL_PROFILE_HA ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        (header.frameControl & ZCL_FC_CLUSTER_SPECIFIC) != 0)
        return;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    /* a command's: of its frame's cluster, sequence number and command */
    for (i = 0; header.command == ZCL_CMD_DEFAULT_RESPONSE && length >= 2 && i < DEVICE_CHANGE_MAX; i++)
    {
        change = &devices->changes[i];

        for (t = 0; change->id != 0 && change->device == index && t < change->sendCount; t++)
        {
            if (change->sends[t].cluster != indication->clusterId ||
                change->sends[t].sequence != header.sequence || change->sends[t].command != payload[0])
                continue;

            change->sends[t].sequence = 0xffff;
            Dc_memset(&event, 0, sizeof(event));
            event.type = STATE_CHANGE_EV_SEND_STATUS;
            event.nowMs = nowMs;
            event.target = t;
            event.status = payload[1];
            deviceChangeApply(devices, change, &event);
        }
    }

    if (header.command != ZCL_CMD_WRITE_ATTRIBUTES_RESPONSE &&
        (header.command != ZCL_CMD_DEFAULT_RESPONSE || length < 2 || payload[0] != ZCL_CMD_WRITE_ATTRIBUTES))
        return;

    for (i = 0; i < DEVICE_CHANGE_MAX; i++)
    {
        change = &devices->changes[i];

        for (t = 0; change->id != 0 && change->device == index && t < change->count; t++)
        {
            fn = &Device_DdfItem(devices, deviceChangeItem(devices, change, t))->write;

            /* a target a command's frame sets is never written: its sequence number is none */
            if (fn->cluster != indication->clusterId || change->sequences[t] != header.sequence ||
                change->stateChange.targets[t].isBySend)
                continue;

            status = payload[1];

            if (header.command == ZCL_CMD_WRITE_ATTRIBUTES_RESPONSE &&
                ZclCodec_ParseWriteAttributesRsp(payload, length, fn->at[0], &status) != DC_OK)
                continue;

            change->sequences[t] = 0xffff;
            Dc_memset(&event, 0, sizeof(event));
            event.type = STATE_CHANGE_EV_WRITTEN;
            event.nowMs = nowMs;
            event.target = t;
            event.status = status;
            deviceChangeApply(devices, change, &event);
        }
    }
}

void DeviceChange_EndAll(Devices *devices, ModelDevice *device, StateChangeResult result, uint32_t nowMs)
{
    Model *model = devices->model;
    uint32_t index = Model_IndexOf(model, device);
    uint32_t i;

    for (i = 0; i < DEVICE_CHANGE_MAX; i++)
    {
        if (devices->changes[i].id != 0 && devices->changes[i].device == index)
            deviceChangeEnd(devices, &devices->changes[i], result, nowMs);
    }
}

/* An item a change may set: its write a zcl:attr of one attribute with a dt and an eval;
   or a zcl:cmd of a cluster, whose eval, when it has one, compiled. */
static int deviceIsWritable(const Devices *devices, const ModelItem *item)
{
    const DdfFunction *fn = &Device_DdfItem(devices, item)->write;
    const DdfFunction *frame;

    /* a scripted function: its item's own eval, and its file's write frame and script */
    if (fn->fn == DDF_FN_SCRIPTED)
    {
        frame = Device_FrameFunction(devices, fn, 1);
        return fn->program != 0 && frame && frame->program != 0;
    }

    if (fn->fn == DDF_FN_ZCL_CMD)
        return fn->hasCluster && (fn->program != 0 || (!fn->eval && !fn->script));

    return fn->fn == DDF_FN_ZCL_ATTR && fn->hasCluster && fn->atCount == 1 && fn->hasDt && fn->program != 0;
}

/* The function's value of item, as it is to be written: a zcl:attr's value of its dt, a zcl:cmd's payload. */
static DcStatus deviceWriteBytes(Devices *devices, ModelDevice *device, ModelResource *resource, ModelItem *item,
                                 const DdfFunction *fn, uint8_t *out, uint32_t cap, uint32_t *length)
{
    if (fn->fn == DDF_FN_SCRIPTED)
        return DeviceParse_ScriptedWrite(devices, device, resource, item, fn, Device_FrameFunction(devices, fn, 1), 0,
                                         out, cap, length);

    if (fn->fn == DDF_FN_ZCL_CMD)
        return DeviceParse_CommandText(devices, device, resource, item, fn, out, cap, length);

    return DeviceParse_WriteValue(devices, device, resource, item, fn, out, cap, length);
}

static int deviceItemIndexNamed(const Devices *devices, const ModelResource *resource, DcStr name, uint32_t *index)
{
    const Model *model = devices->model;
    DcAtom atom;
    uint32_t i;

    if (name.length == 0 || DcAtoms_Find(model->atoms, name, &atom) != DC_OK || atom == 0)
        return 0;

    for (i = 0; i < resource->itemCount; i++)
    {
        if (model->items[resource->firstItem + i].def->name == atom)
        {
            *index = i;
            return 1;
        }
    }

    return 0;
}

static int deviceIsSameRequest(const DeviceChange *a, const DeviceChange *b)
{
    uint32_t t;

    /* a change of sends alone holds no item another could take over */
    if (a->device != b->device || a->resource != b->resource || a->count != b->count || a->count == 0)
        return 0;

    for (t = 0; t < a->count; t++)
    {
        if (a->items[t] != b->items[t])
            return 0;
    }

    return 1;
}

/* Two requests of commands that move the same state: a target item or a send's cluster in
   common. The earlier, its target undone by the later, would send again over it. */
static int deviceIsOverlapping(const DeviceChange *a, const DeviceChange *b)
{
    uint32_t i;
    uint32_t j;

    if (a->device != b->device || a->resource != b->resource || a->sendCount == 0 || b->sendCount == 0)
        return 0;

    for (i = 0; i < a->count; i++)
    {
        for (j = 0; j < b->count; j++)
        {
            if (a->items[i] == b->items[j])
                return 1;
        }
    }

    for (i = 0; i < a->sendCount; i++)
    {
        for (j = 0; j < b->sendCount; j++)
        {
            if (a->sends[i].cluster == b->sends[j].cluster)
                return 1;
        }
    }

    return 0;
}

/* The change's targets checked, each against its item and its write; the refusal, with
   the target refused in *refused, when one is. */
static DeviceRefusal deviceChangeCheck(Devices *devices, ModelDevice *device, ModelResource *resource,
                                      const DeviceTarget *targets, uint32_t count, DeviceChange *made,
                                      uint32_t *refused)
{
    Model *model = devices->model;
    uint8_t value[ZIGBEE_ASDU_MAX];
    const ModelItem *item;
    uint32_t length;
    uint32_t index;
    uint32_t i;
    uint32_t t;

    for (i = 0; i < count; i++)
    {
        *refused = i;

        if (!deviceItemIndexNamed(devices, resource, targets[i].name, &index))
            return DEVICE_REFUSED_NO_ITEM;

        item = &model->items[resource->firstItem + index];

        if (!deviceIsWritable(devices, item))
            return DEVICE_REFUSED_NOT_WRITABLE;

        /* a later target of the same item takes the earlier's place */
        for (t = 0; t < made->count && made->items[t] != index; t++)
        {
        }

        if (t == made->count)
            made->count++;

        made->items[t] = index;
        made->targets[t] = *item;
        made->heardCounts[t] = item->heardCount;
        made->sequences[t] = 0xffff;

        if (DeviceParse_Set(&made->targets[t], &targets[i].value) == MODEL_ITEM_REFUSED ||
            deviceWriteBytes(devices, device, resource, &made->targets[t], &Device_DdfItem(devices, item)->write,
                             value, sizeof(value), &length) != DC_OK)
            return DEVICE_REFUSED_INVALID_VALUE;
    }

    return DEVICE_REFUSED_NONE;
}

#define DEVICE_SUB_ITEMS_MAX 128         /* a sub-device's items a command's expressions see as they are to be */

/* Commands: the generic ones a sub-device is offered, as its DDF changes them. */

static const DdfCommand *deviceEntryOf(const DdfSubDevice *sub, DcAtom name)
{
    uint32_t i;

    for (i = 0; i < sub->commandCount; i++)
    {
        if (sub->commands[i].name == name)
            return &sub->commands[i];
    }

    return 0;
}

static int deviceHasItem(const DdfSubDevice *sub, DcAtom name)
{
    uint32_t i;

    for (i = 0; i < sub->itemCount; i++)
    {
        if (sub->items[i].name == name)
            return 1;
    }

    return 0;
}

/* The generic command, each field the entry gives taking its place whole. */
static void deviceCommandMerge(const DdfCommand *generic, const DdfCommand *entry, DdfCommand *out)
{
    Dc_memset(out, 0, sizeof(*out));

    if (generic)
        *out = *generic;

    if (!entry)
        return;

    out->name = entry->name;
    out->isDisabled = entry->isDisabled;

    if (entry->description)
        out->description = entry->description;

    if (entry->hasParams)
    {
        out->hasParams = 1;
        out->paramCount = entry->paramCount;
        Dc_memcpy(out->params, entry->params, sizeof(out->params));
    }

    if (entry->hasTargets)
    {
        out->hasTargets = 1;
        out->targetCount = entry->targetCount;
        Dc_memcpy(out->targets, entry->targets, sizeof(out->targets));
    }

    if (entry->hasRequires)
    {
        out->hasRequires = 1;
        out->requiresCount = entry->requiresCount;
        Dc_memcpy(out->requires, entry->requires, sizeof(out->requires));
    }

    if (entry->hasClusters)
    {
        out->hasClusters = 1;
        out->clusterCount = entry->clusterCount;
        Dc_memcpy(out->clusters, entry->clusters, sizeof(out->clusters));
    }

    if (entry->hasSend)
    {
        out->hasSend = 1;
        out->send = entry->send;
        out->payload = entry->payload;
    }

    if (entry->hasStateTimeout)
    {
        out->hasStateTimeout = 1;
        out->stateTimeout = entry->stateTimeout;
    }

    if (entry->hasChangeTimeout)
    {
        out->hasChangeTimeout = 1;
        out->changeTimeout = entry->changeTimeout;
    }
}

/* A generic command is offered when the sub-device has its required items, its targets'
   when it names none, and its endpoint the clusters it requires; one the DDF names, unless it
   takes it away. */
static int deviceIsOffered(const Devices *devices, const ModelDevice *device, uint32_t resource,
                           const DdfSubDevice *sub, const DdfCommand *command, int isNamed)
{
    uint8_t endpoint = devices->model->resources[device->firstResource + resource].endpoint;
    uint32_t i;

    if (command->isDisabled)
        return 0;

    if (isNamed)
        return 1;

    for (i = 0; i < command->clusterCount; i++)
    {
        if (!Model_ServesAt(device, endpoint, command->clusters[i]))
            return 0;
    }

    for (i = 0; command->hasRequires && i < command->requiresCount; i++)
    {
        if (!deviceHasItem(sub, command->requires[i]))
            return 0;
    }

    for (i = 0; !command->hasRequires && i < command->targetCount; i++)
    {
        if (!deviceHasItem(sub, command->targets[i].item))
            return 0;
    }

    return 1;
}

static const DdfSubDevice *deviceSubDeviceOf(const Devices *devices, const ModelDevice *device, uint32_t resource)
{
    if (!device || resource >= device->resourceCount)
        return 0;

    return devices->subDevices[device->firstResource + resource];
}

int Device_CommandAt(const Devices *devices, const ModelDevice *device, uint32_t resource, uint32_t index,
                    DdfCommand *out)
{
    const DdfSubDevice *sub = deviceSubDeviceOf(devices, device, resource);
    const DdfCommand *entry;
    uint32_t n = 0;
    uint32_t i;

    if (!sub)
        return 0;

    for (i = 0; devices->generic && i < devices->generic->commandCount; i++)
    {
        entry = deviceEntryOf(sub, devices->generic->commands[i].name);
        deviceCommandMerge(&devices->generic->commands[i], entry, out);

        if (!deviceIsOffered(devices, device, resource, sub, out, entry != 0))
            continue;

        if (n == index)
            return 1;

        n++;
    }

    /* the DDF's own, of names no generic command has */
    for (i = 0; i < sub->commandCount; i++)
    {
        if (devices->generic && DdfGeneric_Command(devices->generic, sub->commands[i].name))
            continue;

        deviceCommandMerge(0, &sub->commands[i], out);

        if (!deviceIsOffered(devices, device, resource, sub, out, 1))
            continue;

        if (n == index)
            return 1;

        n++;
    }

    return 0;
}

int Device_CommandOf(const Devices *devices, const ModelDevice *device, uint32_t resource, DcStr name,
                    DdfCommand *out)
{
    const Model *model = devices->model;
    const DdfSubDevice *sub = deviceSubDeviceOf(devices, device, resource);
    const DdfCommand *generic = 0;
    const DdfCommand *entry;
    DcAtom atom;

    if (!sub || name.length == 0 || DcAtoms_Find(model->atoms, name, &atom) != DC_OK || atom == 0)
        return 0;

    if (devices->generic)
        generic = DdfGeneric_Command(devices->generic, atom);

    entry = deviceEntryOf(sub, atom);

    if (!generic && !entry)
        return 0;

    deviceCommandMerge(generic, entry, out);
    return deviceIsOffered(devices, device, resource, sub, out, entry != 0);
}

/* What a change asks: its items' targets, or its commands. */
typedef struct DeviceAsk
{
    const DeviceTarget *targets;
    const DeviceCommandIn *commands;
    uint32_t count;
    int isVerifyFirst;
} DeviceAsk;

/* Each item of the sub-device as it is to be: the target of its newest open change. */
static void deviceExpected(Devices *devices, const DeviceChange *made, ModelItem **expected, uint32_t count)
{
    uint32_t ids[DEVICE_SUB_ITEMS_MAX];
    DeviceChange *change;
    uint32_t index;
    uint32_t i;
    uint32_t t;

    Dc_memset(expected, 0, count * sizeof(expected[0]));
    Dc_memset(ids, 0, sizeof(ids));

    for (i = 0; i < DEVICE_CHANGE_MAX; i++)
    {
        change = &devices->changes[i];

        for (t = 0; change->id != 0 && change->device == made->device && change->resource == made->resource &&
                    t < change->count; t++)
        {
            index = change->items[t];

            if (index < count && change->id > ids[index])
            {
                ids[index] = change->id;
                expected[index] = &change->targets[t];
            }
        }
    }
}

/* Its parameters' values, in the command's order: the change's, or else their defaults,
   each of its type, an integer whole and within its datatype, and in its range. */
static DeviceRefusal deviceCommandParams(Devices *devices, const DdfCommand *command, const DeviceCommandIn *in,
                                       JsValue *values)
{
    Model *model = devices->model;
    const DdfParam *param;
    const char *type;
    uint8_t isGiven[DDF_COMMAND_PARAM_MAX];
    int64_t min;
    int64_t max;
    double number;
    uint32_t i;
    uint32_t j;

    Dc_memset(isGiven, 0, sizeof(isGiven));

    for (i = 0; i < in->paramCount; i++)
    {
        for (j = 0; j < command->paramCount; j++)
        {
            if (DcStr_Equal(DcAtoms_Text(model->atoms, command->params[j].name), in->params[i].name))
                break;
        }

        if (j == command->paramCount)
            return DEVICE_REFUSED_NO_PARAM;

        isGiven[j] = 1;
        values[j] = in->params[i].value;
    }

    for (j = 0; j < command->paramCount; j++)
    {
        param = &command->params[j];
        type = DcAtoms_Text(model->atoms, param->datatype).text;

        if (!isGiven[j] && param->defaultValue.kind == DDF_VALUE_BOOL)
            values[j] = Js_Bool(param->defaultValue.number != 0);
        else if (!isGiven[j] && param->defaultValue.kind == DDF_VALUE_NUMBER)
            values[j] = Js_Number((double)param->defaultValue.number);
        else if (!isGiven[j] && param->defaultValue.kind == DDF_VALUE_STRING)
            values[j] = Js_StaticString(param->defaultValue.text, Dc_strnlen(param->defaultValue.text, 0xffffu));
        else if (!isGiven[j])
            return DEVICE_REFUSED_NO_PARAM;

        if (Dc_streq(type, "Bool"))
        {
            if (values[j].type != JS_BOOL)
                return DEVICE_REFUSED_NO_PARAM;
        }
        else if (Dc_streq(type, "String") || Dc_streq(type, "TimePattern"))
        {
            if (values[j].type != JS_STRING)
                return DEVICE_REFUSED_NO_PARAM;
        }
        else
        {
            number = values[j].number;

            /* not finite, outside its datatype, then not whole: each refused before it is cast */
            if (values[j].type != JS_NUMBER || Js_IsNaN(number) || Js_IsNaN(number - number))
                return DEVICE_REFUSED_NO_PARAM;

            if (ModelItem_BoundsOf(type, &min, &max) &&
                (number < (double)min || number >= (double)max + 1.0 || number != (double)(int64_t)number))
                return DEVICE_REFUSED_NO_PARAM;

            if (param->hasRange && (number < (double)param->rangeMin || number > (double)param->rangeMax))
                return DEVICE_REFUSED_NO_PARAM;
        }
    }

    return DEVICE_REFUSED_NONE;
}

/* A command's send as a frame of the change's, its payload made now. */
static DeviceRefusal deviceCommandSend(Devices *devices, ModelDevice *device, ModelResource *resource,
                                     const DdfCommand *command, DeviceCommandScope *scope, DeviceCommandFrame *send)
{
    const DdfFunction *fn = &command->send;
    uint32_t length = 0;
    DcStatus status;

    if (fn->fn != DDF_FN_ZCL_CMD || !fn->hasCluster || !fn->hasCmd || fn->cmd == DDF_CMD_ANY)
        return DEVICE_REFUSED_NO_SEND;

    status = DeviceParse_CommandPayload(devices, device, resource, scope, send->payload, sizeof(send->payload),
                                       &length);

    if (status == DC_ERR_NOT_FOUND)
        return DEVICE_REFUSED_NOT_KNOWN;

    if (status != DC_OK)
        return DEVICE_REFUSED_INVALID_VALUE;

    send->length = (uint8_t)length;
    send->cluster = fn->cluster;
    send->command = (uint8_t)fn->cmd;
    send->sequence = 0xffff;
    send->endpoint = resource->endpoint;

    if (fn->hasEp && fn->ep != DDF_EP_AUTO)
        send->endpoint = fn->ep;

    if (fn->hasMf)
        send->mf = fn->mf;

    send->frameControl = ZCL_FC_CLUSTER_SPECIFIC | ZCL_FC_DISABLE_DEFAULT_RESPONSE;

    if (fn->hasMf && fn->mf != 0)
        send->frameControl |= ZCL_FC_MANUFACTURER_SPECIFIC;

    if (fn->hasFc)
        send->frameControl = fn->fc;

    return DEVICE_REFUSED_NONE;
}

/* A move's targets judged once its transition is over: a parameter transitiontime, in
   tenths of a second, makes the wait after the sends the transition and a second when
   that is longer than the state timeout, and the change's timeout as much longer as two
   transitions, so that a move sent again is judged too. */
static void deviceTransitionWait(const Devices *devices, const DdfCommand *command, const JsValue *params,
                                 StateChangeSpec *spec)
{
    uint32_t ms;
    uint32_t i;

    for (i = 0; i < command->paramCount; i++)
    {
        if (!Dc_streq(DcAtoms_Text(devices->model->atoms, command->params[i].name).text, "transitiontime") ||
            params[i].type != JS_NUMBER)
            continue;

        ms = (uint32_t)params[i].number * 100u + DEVICE_TRANSITION_SETTLE_MS;

        if (ms <= STATE_CHANGE_STATE_MS || ms <= spec->moveMs)
            continue;

        spec->moveMs = ms;

        if (2u * ms + STATE_CHANGE_TIMEOUT_MS > spec->changeMs)
            spec->changeMs = 2u * ms + STATE_CHANGE_TIMEOUT_MS;
    }
}

/* A change's commands checked and made: their targets, from the items as they are to
   be, and their frames; *spec what its change is made of. */
static DeviceRefusal deviceCommandsCheck(Devices *devices, ModelDevice *device, ModelResource *resource,
                                       const DeviceAsk *ask, DeviceChange *made, StateChangeSpec *spec,
                                       uint32_t *refused)
{
    Model *model = devices->model;

    ModelItem *expected[DEVICE_SUB_ITEMS_MAX];
    JsValue params[DDF_COMMAND_PARAM_MAX];
    DeviceCommandScope scope;
    DdfCommand command;
    ModelItem value;
    const ModelItem *item;
    DeviceRefusal refusal;
    DcStatus status;
    uint32_t expectedCount = resource->itemCount;
    uint32_t index;
    uint32_t i;
    uint32_t k;
    uint32_t t;

    if (expectedCount > DEVICE_SUB_ITEMS_MAX)
        expectedCount = DEVICE_SUB_ITEMS_MAX;

    deviceExpected(devices, made, expected, expectedCount);

    for (i = 0; i < ask->count; i++)
    {
        *refused = i;

        if (!Device_CommandOf(devices, device, made->resource, ask->commands[i].name, &command))
            return DEVICE_REFUSED_NO_COMMAND;

        /* one of a send alone is done once its frame is confirmed */
        if (command.targetCount == 0 && !command.hasSend)
            return DEVICE_REFUSED_NO_TARGETS;

        refusal = deviceCommandParams(devices, &command, &ask->commands[i], params);

        if (refusal != DEVICE_REFUSED_NONE)
            return refusal;

        deviceTransitionWait(devices, &command, params, spec);

        Dc_memset(&scope, 0, sizeof(scope));
        scope.command = &command;
        scope.params = params;
        scope.expected = expected;
        scope.expectedCount = expectedCount;

        for (k = 0; k < command.targetCount; k++)
        {
            for (index = 0; index < resource->itemCount &&
                            model->items[resource->firstItem + index].def->name != command.targets[k].item; index++)
            {
            }

            if (index == resource->itemCount)
                return DEVICE_REFUSED_NO_ITEM;

            item = &model->items[resource->firstItem + index];

            if (!command.hasSend && !deviceIsWritable(devices, item))
                return DEVICE_REFUSED_NOT_WRITABLE;

            /* a later command's target of the same item takes the earlier's place; this
               change's targets are what its later commands and its send see */
            for (t = 0; t < made->count && made->items[t] != index; t++)
            {
            }

            if (t == STATE_CHANGE_TARGET_MAX)
                return DEVICE_REFUSED_COUNT;

            value = *item;
            status = DeviceParse_CommandTarget(devices, device, resource, index, &command.targets[k], &scope, &value);

            if (status == DC_ERR_NOT_FOUND)
                return DEVICE_REFUSED_NOT_KNOWN;

            if (status != DC_OK)
                return DEVICE_REFUSED_INVALID_VALUE;

            if (t == made->count)
                made->count++;

            made->items[t] = index;
            made->targets[t] = value;
            made->heardCounts[t] = item->heardCount;
            made->sequences[t] = 0xffff;
            spec->isBySend[t] = command.hasSend;

            if (k == 0)
                scope.sendItem = index;

            if (index < expectedCount)
                expected[index] = &made->targets[t];
        }

        if (command.hasSend)
        {
            if (made->sendCount == STATE_CHANGE_SEND_MAX)
                return DEVICE_REFUSED_COUNT;

            refusal = deviceCommandSend(devices, device, resource, &command, &scope, &made->sends[made->sendCount]);

            if (refusal != DEVICE_REFUSED_NONE)
                return refusal;

            made->sendCount++;
        }

        /* the longest timeouts of its commands, as of a change's items */
        if (command.hasStateTimeout && command.stateTimeout * 1000u > spec->stateTimeoutMs)
            spec->stateTimeoutMs = command.stateTimeout * 1000u;

        if (command.hasChangeTimeout && command.changeTimeout * 1000u > spec->changeMs)
            spec->changeMs = command.changeTimeout * 1000u;
    }

    spec->sendCount = made->sendCount;
    return DEVICE_REFUSED_NONE;
}

static uint32_t deviceChangeMake(Devices *devices, uint64_t ieee, uint32_t resourceIndex, const DeviceAsk *ask,
                                  uint32_t nowMs, DeviceRefusal *refusal, uint32_t *refused)
{
    Model *model = devices->model;
    DeviceChange made;
    StateChangeSpec spec;
    ModelDevice *device = Model_ByIeee(model, ieee);
    ModelResource *resource;
    const DdfItem *ddfItem;
    uint32_t slot = DEVICE_CHANGE_MAX;
    uint32_t max = STATE_CHANGE_TARGET_MAX;
    uint32_t i;
    uint32_t t;

    *refusal = DEVICE_REFUSED_NONE;
    *refused = 0;

    if (ask->commands)
        max = DEVICE_CHANGE_COMMAND_MAX;

    if (!device || device->resourceCount == 0)
        *refusal = DEVICE_REFUSED_NO_DEVICE;
    else if (resourceIndex >= device->resourceCount)
        *refusal = DEVICE_REFUSED_NO_RESOURCE;
    else if (ask->count == 0 || ask->count > max)
        *refusal = DEVICE_REFUSED_COUNT;

    if (*refusal != DEVICE_REFUSED_NONE)
    {
        model->stats.requestsInvalid++;
        return 0;
    }

    resource = &model->resources[device->firstResource + resourceIndex];
    Dc_memset(&made, 0, sizeof(made));
    Dc_memset(&spec, 0, sizeof(spec));
    made.device = Model_IndexOf(model, device);
    made.resource = resourceIndex;

    if (ask->commands)
        *refusal = deviceCommandsCheck(devices, device, resource, ask, &made, &spec, refused);
    else
        *refusal = deviceChangeCheck(devices, device, resource, ask->targets, ask->count, &made, refused);

    if (*refusal != DEVICE_REFUSED_NONE)
    {
        model->stats.requestsInvalid++;
        return 0;
    }

    /* an open change of the same items in the same order gives way; of commands, one that
       moves the same state gives up what it would verify: once its frames are out it is
       replaced, before that they still go, in order */
    for (i = 0; i < DEVICE_CHANGE_MAX; i++)
    {
        if (devices->changes[i].id == 0)
            continue;

        if (deviceIsSameRequest(&devices->changes[i], &made) ||
            (deviceIsOverlapping(&devices->changes[i], &made) &&
             StateChange_IsSentOnce(&devices->changes[i].stateChange)))
        {
            deviceChangeEnd(devices, &devices->changes[i], STATE_CHANGE_REPLACED, nowMs);
        }
        else if (deviceIsOverlapping(&devices->changes[i], &made))
        {
            devices->changes[i].count = 0;
            StateChange_DropTargets(&devices->changes[i].stateChange);
        }
    }

    for (i = 0; i < DEVICE_CHANGE_MAX && slot == DEVICE_CHANGE_MAX; i++)
    {
        if (devices->changes[i].id == 0)
            slot = i;
    }

    if (slot == DEVICE_CHANGE_MAX)
    {
        *refusal = DEVICE_REFUSED_FULL;
        model->stats.requestsInvalid++;
        return 0;
    }

    /* the longest of its written targets' timeouts, each its write function's or the default */
    for (t = 0; t < made.count; t++)
    {
        ddfItem = Device_DdfItem(devices, &model->items[resource->firstItem + made.items[t]]);
        spec.isReadable[t] = (ddfItem->read.fn == DDF_FN_SCRIPTED &&
                              Device_FrameFunction(devices, &ddfItem->read, 0) != 0) ||
                             (ddfItem->read.hasCluster &&
                              (ddfItem->read.fn == DDF_FN_ZCL_CMD ||
                               (ddfItem->read.fn == DDF_FN_ZCL_ATTR && ddfItem->read.atCount > 0)));

        if (!spec.isBySend[t] && ddfItem->write.stateTimeout * 1000u > spec.stateTimeoutMs)
            spec.stateTimeoutMs = ddfItem->write.stateTimeout * 1000u;

        if (!spec.isBySend[t] && ddfItem->write.changeTimeout * 1000u > spec.changeMs)
            spec.changeMs = ddfItem->write.changeTimeout * 1000u;
    }

    devices->lastChangeId++;

    if (devices->lastChangeId == 0)
        devices->lastChangeId++;

    made.id = devices->lastChangeId;
    made.madeMs = nowMs;
    spec.targetCount = made.count;
    spec.isVerifyFirst = ask->isVerifyFirst;
    StateChange_Start(&made.stateChange, &spec, nowMs);
    devices->changes[slot] = made;
    model->stats.requestsMade++;
    DeviceChange_Turn(devices, device, nowMs);
    return made.id;
}

uint32_t Device_Change(Devices *devices, uint64_t ieee, uint32_t resource, const DeviceTarget *targets, uint32_t count,
                       uint32_t nowMs, DeviceRefusal *refusal, uint32_t *refused)
{
    DeviceAsk ask;

    Dc_memset(&ask, 0, sizeof(ask));
    ask.targets = targets;
    ask.count = count;
    return deviceChangeMake(devices, ieee, resource, &ask, nowMs, refusal, refused);
}

uint32_t Device_ChangeByCommands(Devices *devices, uint64_t ieee, uint32_t resource, const DeviceCommandIn *commands,
                               uint32_t count, uint32_t nowMs, DeviceRefusal *refusal, uint32_t *refused)
{
    DeviceAsk ask;

    Dc_memset(&ask, 0, sizeof(ask));
    ask.commands = commands;
    ask.count = count;
    return deviceChangeMake(devices, ieee, resource, &ask, nowMs, refusal, refused);
}

const ModelItem *Device_ItemToBe(const Devices *devices, const ModelDevice *device, uint32_t resource,
                                 const ModelItem *item)
{
    const Model *model = devices->model;
    const ModelItem *toBe = item;
    const ModelResource *sub;
    const DeviceChange *change;
    uint32_t newest = 0;
    uint32_t index;
    uint32_t i;
    uint32_t t;

    if (!device || !item || resource >= device->resourceCount)
        return item;

    sub = &model->resources[device->firstResource + resource];

    /* an item the sub-device reads from its device, the cascade's, is none of its requests' */
    if (item < &model->items[sub->firstItem] || item >= &model->items[sub->firstItem + sub->itemCount])
        return item;

    index = (uint32_t)(item - &model->items[sub->firstItem]);

    for (i = 0; i < DEVICE_CHANGE_MAX; i++)
    {
        change = &devices->changes[i];

        for (t = 0; change->id != 0 && change->device == Model_IndexOf(model, device) &&
                    change->resource == resource && t < change->count; t++)
        {
            if (change->items[t] == index && change->id > newest)
            {
                newest = change->id;
                toBe = &change->targets[t];
            }
        }
    }

    return toBe;
}

const DeviceChange *Device_ChangeOf(const Devices *devices, uint32_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < DEVICE_CHANGE_MAX; i++)
    {
        if (devices->changes[i].id == id)
            return &devices->changes[i];
    }

    return 0;
}

DcStatus Device_Cancel(Devices *devices, uint32_t id, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; id != 0 && i < DEVICE_CHANGE_MAX; i++)
    {
        if (devices->changes[i].id == id)
        {
            deviceChangeEnd(devices, &devices->changes[i], STATE_CHANGE_CANCELLED, nowMs);
            return DC_OK;
        }
    }

    return DC_ERR_NOT_FOUND;
}

/* the first of members offered the command of name, its sub-device in *sub; 0 when none is; *anyDevice
   1 when one of them is a device with resources */
static ModelDevice *deviceGroupMemberOf(Devices *devices, const DeviceGroupMember *members, uint32_t memberCount,
                                        DcStr name, ModelResource **sub, int *anyDevice)
{
    Model *model = devices->model;
    ModelDevice *device;
    DdfCommand offered;
    uint32_t i;

    for (i = 0; i < memberCount; i++)
    {
        device = Model_ByIeee(model, members[i].ieee);

        if (!device || members[i].resource >= device->resourceCount)
            continue;

        *anyDevice = 1;

        if (Device_CommandOf(devices, device, members[i].resource, name, &offered))
        {
            *sub = &model->resources[device->firstResource + members[i].resource];
            return device;
        }
    }

    return 0;
}

DeviceRefusal Device_GroupCommands(Devices *devices, uint16_t address, const DeviceGroupMember *members,
                                  uint32_t memberCount, const DeviceCommandIn *commands, uint32_t count,
                                  uint32_t *refused)
{
    Model *model = devices->model;
    ModelDevice *makers[STATE_CHANGE_SEND_MAX];
    DeviceCommandFrame sends[STATE_CHANGE_SEND_MAX];
    JsValue params[DDF_COMMAND_PARAM_MAX];
    DeviceCommandScope scope;
    const DdfCommand *generic;
    ModelResource *sub = 0;
    ZigbeeApsDataRequest apsReq;
    DeviceRefusal refusal;
    int anyDevice = 0;
    DcAtom atom;
    uint32_t index;
    uint32_t i;

    *refused = 0;

    if (count > STATE_CHANGE_SEND_MAX)
        return DEVICE_REFUSED_COUNT;

    for (i = 0; i < count; i++)
    {
        *refused = i;
        generic = 0;

        if (devices->generic && DcAtoms_Find(model->atoms, commands[i].name, &atom) == DC_OK)
            generic = DdfGeneric_Command(devices->generic, atom);

        if (!generic)
            return DEVICE_REFUSED_NO_COMMAND;

        makers[i] = deviceGroupMemberOf(devices, members, memberCount, commands[i].name, &sub, &anyDevice);

        if (!makers[i])
            continue;

        /* the generic command's frame, as every member takes it: a device's own entry may be
           its quirk, no other member's */
        if (!generic->hasSend)
            return DEVICE_REFUSED_NO_SEND;

        refusal = deviceCommandParams(devices, generic, &commands[i], params);

        if (refusal != DEVICE_REFUSED_NONE)
            return refusal;

        Dc_memset(&scope, 0, sizeof(scope));
        scope.command = generic;
        scope.params = params;

        if (generic->targetCount > 0 &&
            deviceItemIndexNamed(devices, sub, DcAtoms_Text(model->atoms, generic->targets[0].item), &index))
            scope.sendItem = index;

        refusal = deviceCommandSend(devices, makers[i], sub, generic, &scope, &sends[i]);

        if (refusal != DEVICE_REFUSED_NONE)
            return refusal;
    }

    if (!anyDevice)
        return DEVICE_REFUSED_NO_DEVICE;

    for (i = 0; i < count; i++)
    {
        if (!makers[i])
            continue;

        *refused = i;
        Apsde_ZclGroupcast(&apsReq, address, sends[i].cluster);
        apsReq.asduLength = (uint16_t)ZclCodec_Command(sends[i].frameControl, sends[i].mf,
                                                    Apsde_NextZclSequence(devices->apsde), sends[i].command,
                                                    sends[i].payload, sends[i].length, apsReq.asdu, ZIGBEE_ASDU_MAX);

        if (apsReq.asduLength == 0 || Apsde_DataRequest(devices->apsde, APSDE_OWNER_NONE, 0, &apsReq) != DC_OK)
        {
            model->stats.requestsRefused++;
            return DEVICE_REFUSED_NOT_SENT;
        }

        model->stats.commandsSent++;
    }

    return DEVICE_REFUSED_NONE;
}

int Device_ReadNow(Devices *devices, uint64_t ieee, uint32_t resource, const char *name)
{
    Model *model = devices->model;
    ModelDevice *device = Model_ByIeee(model, ieee);
    const ModelResource *sub;
    DeviceItem *beside;
    uint32_t index;

    if (!device || resource >= device->resourceCount)
        return 0;

    sub = &model->resources[device->firstResource + resource];

    if (!deviceItemIndexNamed(devices, sub, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &index))
        return 0;

    beside = &devices->items[sub->firstItem + index];

    if (!beside->ddf || !Device_FrameFunction(devices, &beside->ddf->read, 0))
        return 0;

    beside->isReadForced = 1;
    return 1;
}
