/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */


#include "dc_mem.h"
#include "device.h"
#include "device_inner.h"
#include "device_parse.h"
#include "device_tag.h"

/* a read held for a save leaves the network before the read would send it again */
DC_STATIC_ASSERT(device_read_outwaits_held, NET_HELD_TIMEOUT_MS + NET_HELD_MARGIN_MS <= ITEM_READ_CONFIRM_WITHIN_MS);

/* The sub-device whose items hold the model's item at index. */
static const ModelResource *deviceResourceOfItem(const Devices *devices, const ModelDevice *device, uint32_t index)
{
    const Model *model = devices->model;
    const ModelResource *resource;
    uint32_t r;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];

        if (index >= resource->firstItem && index - resource->firstItem < resource->itemCount)
            return resource;
    }

    return 0;
}

/* An item's Read Attributes, as legacy's readZclAttribute sends it: to its function's
   endpoint, the sub-device's when it names none, without an APS acknowledgement. */
static void deviceReadSend(Devices *devices, ModelDevice *device, const ItemReadAction *action, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    const ModelResource *resource = deviceResourceOfItem(devices, device, action->item);
    const DdfFunction *itemFn = &devices->items[action->item].ddf->read;
    const DdfFunction *fn = Device_FrameFunction(devices, itemFn, 0);
    uint8_t payload[NET_ASDU_MAX];
    DcStatus status;
    NetDataRequest request;
    ItemReadEvent busy;
    uint32_t length = 0;
    uint16_t mf = 0;

    Dc_memset(&request, 0, sizeof(request));

    /* a scripted function whose file reads nothing: the visit skips it, so this is never reached */
    if (!fn)
        fn = itemFn;

    request.tag = DeviceTag_Make(Model_IndexOf(model, device), DEVICE_TAG_READ, action->step);
    request.isResent = 1;
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.dstEndpoint = DDF_EP_AUTO;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = ZCL_PROFILE_HA;
    request.clusterId = fn->cluster;

    if (fn->hasEp)
        request.dstEndpoint = fn->ep;

    if (request.dstEndpoint == DDF_EP_AUTO && resource)
        request.dstEndpoint = resource->endpoint;

    if (fn->hasMf)
        mf = fn->mf;

    state->readSequence = Device_NextSequence(devices);

    if (fn->fn == DDF_FN_ZCL_CMD)
    {
        /* legacy's sendZclCommand: the function's frame, its payload the eval's hex text; a scripted
           function's its file's frame and read script; none without the item's sub-device */
        if (!resource)
            status = DC_ERR_NOT_FOUND;
        else if (itemFn->fn == DDF_FN_SCRIPTED)
            status = DeviceParse_ScriptedRead(devices, device, (ModelResource *)resource, &model->items[action->item],
                                              itemFn, fn, state->readSequence, payload, sizeof(payload), &length);
        else
            status = DeviceParse_CommandText(devices, device, (ModelResource *)resource, &model->items[action->item],
                                             fn, payload, sizeof(payload), &length);

        if (status == DC_OK)
            request.asduLength = (uint16_t)ZclCodec_Command(Device_CommandControl(fn), mf, state->readSequence,
                                                            (uint8_t)fn->cmd, payload, length, request.asdu,
                                                            NET_ASDU_MAX);
    }
    else
    {
        request.asduLength = (uint16_t)ZclCodec_ReadItem(state->readSequence, mf, fn->at, fn->atCount, request.asdu,
                                                         NET_ASDU_MAX);
    }

    /* an endpoint still not known is no read: as legacy's, which enqueues nothing */
    if (request.dstEndpoint != DDF_EP_AUTO && request.dstEndpoint != DDF_EP_ANY && request.asduLength > 0 &&
        Device_Send(devices, &request) == DC_OK)
    {
        model->stats.readsSent++;
        return;
    }

    model->stats.requestsRefused++;
    Dc_memset(&busy, 0, sizeof(busy));
    busy.type = ITEM_READ_EV_BUSY;
    busy.nowMs = nowMs;
    busy.step = action->step;
    DeviceRead_Handle(devices, device, &busy);
}

static void deviceReadAct(Devices *devices, ModelDevice *device, const ItemReadAction *action, uint32_t nowMs)
{
    Model *model = devices->model;

    if (action->notes.isAnswered)
    {
        model->stats.readsAnswered++;
        devices->items[action->notes.item].isAnswered = 1;
        devices->items[action->notes.item].isReadForced = 0;
        devices->items[action->notes.item].answeredAtMs = nowMs;
    }

    if (action->notes.isUnsupported)
    {
        devices->items[action->notes.item].isUnsupported = 1;
        model->stats.attributesUnsupported++;
    }

    /* a read asked now, given up, waits for its interval as any other */
    if (action->notes.isGivenUp)
    {
        model->stats.readsGivenUp++;
        devices->items[action->notes.item].isReadForced = 0;
    }

    if (action->notes.isVisitDone && devices->visiting == Model_IndexOf(model, device) + 1)
        devices->visiting = 0;

    if (action->type == ITEM_READ_ACT_SEND)
        deviceReadSend(devices, device, action, nowMs);
}

void DeviceRead_Handle(Devices *devices, ModelDevice *device, const ItemReadEvent *event)
{
    DeviceState *state = Device_StateOf(devices, device);
    ItemReadAction action;

    ItemRead_Handle(&state->read, event, &action);
    deviceReadAct(devices, device, &action, event->nowMs);
}

/* A visit of the device's items due, while fewer requests wait than legacy allows and
   none of its own runs; 1 when one started. */
static int deviceReadVisit(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    uint32_t items[ITEM_READ_QUEUE_MAX + 1];
    ItemReadAction action;
    const ModelResource *resource;
    const DeviceItem *beside;
    uint32_t count = 0;
    uint32_t r;
    uint32_t i;

    if (device->resourceCount == 0 || ItemRead_IsRunning(&state->read) || devices->requestsOut >= DEVICE_REQUESTS_OUT_MAX)
        return 0;

    for (r = 0; r < device->resourceCount && count <= ITEM_READ_QUEUE_MAX; r++)
    {
        resource = &model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount && count <= ITEM_READ_QUEUE_MAX; i++)
        {
            beside = &devices->items[resource->firstItem + i];

            if (ItemRead_IsDue(&model->items[resource->firstItem + i], beside, nowMs) &&
                Device_FrameFunction(devices, &beside->ddf->read, 0))
            {
                items[count] = resource->firstItem + i;
                count++;
            }
        }
    }

    state->read.isRxOn = (device->capability & MODEL_CAPABILITY_RX_ON) != 0;
    ItemRead_Visit(&state->read, items, count, nowMs, &action);
    deviceReadAct(devices, device, &action, nowMs);
    return ItemRead_IsRunning(&state->read);
}

/* A response to the read waited for: of its cluster and sequence number, a Read
   Attributes Response or a Default Response. Its value was set by the item's parse. */
void DeviceRead_Answer(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    DeviceState *state = Device_StateOf(devices, device);
    const ItemReadEntry *entry = &state->read.queue[state->read.head];
    const DdfFunction *fn = Device_FrameFunction(devices, &devices->items[entry->item].ddf->read, 0);
    ZclCodecAttribute attribute;
    ZclCodecHeader header;
    ItemReadEvent event;
    const uint8_t *payload;
    uint32_t length;
    uint32_t offset = 0;

    if (!fn || !ItemRead_IsWaiting(&state->read) || indication->profileId != ZCL_PROFILE_HA ||
        indication->clusterId != fn->cluster ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        (header.sequence != state->readSequence && !fn->isNoSeq))
        return;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;
    Dc_memset(&event, 0, sizeof(event));
    event.type = ITEM_READ_EV_ANSWERED;
    event.nowMs = nowMs;
    event.step = state->read.step;

    /* legacy's response event: a cluster command server to client answers, its status taken as SUCCESS */
    if (header.frameControl & ZCL_FC_CLUSTER_SPECIFIC)
    {
        if (fn->fn != DDF_FN_ZCL_CMD || !(header.frameControl & ZCL_FC_SERVER_TO_CLIENT))
            return;
    }
    else if (header.command == ZCL_CMD_READ_ATTRIBUTES_RESPONSE)
    {
        while (ZclCodec_NextAttribute(payload, length, 1, &offset, &attribute) == DC_OK)
        {
            if (attribute.attributeId == fn->at[0] && attribute.status == ZCL_STATUS_UNSUPPORTED_ATTRIBUTE)
                event.isUnsupported = 1;
        }
    }
    else if (header.command == ZCL_CMD_DEFAULT_RESPONSE && length >= 2 && payload[0] == ZCL_CMD_READ_ATTRIBUTES)
    {
        /* a Default Response to another command, a request's write, is no answer to the read */
        event.isUnsupported = payload[1] == ZCL_STATUS_UNSUPPORTED_ATTRIBUTE;
    }
    else
    {
        return;
    }

    DeviceRead_Handle(devices, device, &event);
}

void DeviceRead_Confirm(Devices *devices, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs)
{
    DeviceState *state = Device_StateOf(devices, device);
    ItemReadEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = state->read.step;

    if (!DeviceTag_IsStep(confirm->tag, state->read.step))
        event.step = state->read.step + 1;

    event.type = ITEM_READ_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = ITEM_READ_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE)
        event.type = ITEM_READ_EV_BUSY;
    else if (confirm->status == NET_CONFIRM_HELD)
        event.type = ITEM_READ_EV_HELD;

    DeviceRead_Handle(devices, device, &event);
}

/* Heard: reachable again, and when the frame says it is awake, its items due read now,
   as legacy's poll states take REventAwake. */
void DeviceRead_Heard(Devices *devices, ModelDevice *device, int isAwake, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);

    ItemRead_Heard(&state->read);

    if (device->isUnreachable)
    {
        device->isUnreachable = 0;
        state->confirmsFailed = 0;
        Model_Tell(model, MODEL_EVENT_REACHABLE, device, device->ieee);
    }

    if (isAwake && devices->hasReadTick)
        (void)deviceReadVisit(devices, device, nowMs);
}

/* The device tick: a device each DEVICE_READ_TICK_MS, round robin, one whose receiver is
   on and that is reachable, as legacy's DT_PollNextIdleDevice visits them; a sleeper is
   visited when it is awake. */
void DeviceRead_Tick(Devices *devices, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device;
    uint32_t i;

    if (!devices->hasReadTick || !Device_IsDue(devices->nextVisitMs, nowMs))
        return;

    devices->nextVisitMs = nowMs + DEVICE_READ_TICK_MS;

    if (devices->requestsOut >= DEVICE_REQUESTS_OUT_MAX ||
        (devices->visiting != 0 && nowMs - devices->visitStartMs < DEVICE_READ_VISIT_MS))
        return;

    devices->visiting = 0;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[devices->readIter % MODEL_DEVICE_MAX];
        devices->readIter = (devices->readIter + 1) % MODEL_DEVICE_MAX;

        if (!device->isUsed || device->resourceCount == 0)
            continue;

        if ((device->capability & MODEL_CAPABILITY_RX_ON) != 0 && !device->isUnreachable &&
            deviceReadVisit(devices, device, nowMs))
        {
            devices->visiting = Model_IndexOf(model, device) + 1;
            devices->visitStartMs = nowMs;
        }

        return;
    }
}
