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

/* The sub-device whose items hold the model's item at index. */
static const ModelResource *modelResourceOfItem(const Devices *devices, const ModelDevice *device, uint32_t index)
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
static void modelReadSend(Devices *devices, ModelDevice *device, const ModelReadAction *action, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    const ModelItem *item = &model->items[action->item];
    const ModelResource *resource = modelResourceOfItem(devices, device, action->item);
    const DdfFunction *fn = &item->ddf->read;
    NetDataRequest request;
    ModelReadEvent busy;
    uint16_t mf = 0;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = DeviceTag_Make(Model_IndexOf(model, device), DEVICE_TAG_READ, action->step);
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.dstEndpoint = DDF_EP_AUTO;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = DEVICE_PROFILE_HA;
    request.clusterId = fn->cluster;

    if (fn->hasEp)
        request.dstEndpoint = fn->ep;

    if (request.dstEndpoint == DDF_EP_AUTO && resource)
        request.dstEndpoint = resource->endpoint;

    if (fn->hasMf)
        mf = fn->mf;

    state->readSequence = Device_NextSequence(devices);
    request.asduLength = (uint16_t)ZclCodec_ReadItem(state->readSequence, mf, fn->at, fn->atCount, request.asdu,
                                                     NET_ASDU_MAX);

    /* an endpoint still not known is no read: as legacy's, which enqueues nothing */
    if (request.dstEndpoint != DDF_EP_AUTO && request.dstEndpoint != DDF_EP_ANY && request.asduLength > 0 &&
        Device_Send(devices, &request) == DC_OK)
    {
        model->stats.readsSent++;
        return;
    }

    model->stats.requestsRefused++;
    Dc_memset(&busy, 0, sizeof(busy));
    busy.type = MODEL_READ_EV_BUSY;
    busy.nowMs = nowMs;
    busy.step = action->step;
    DeviceRead_Handle(devices, device, &busy);
}

static void modelReadAct(Devices *devices, ModelDevice *device, const ModelReadAction *action, uint32_t nowMs)
{
    Model *model = devices->model;

    if (action->notes.isAnswered)
    {
        model->stats.readsAnswered++;
        model->items[action->notes.item].isAnswered = 1;
        model->items[action->notes.item].answeredAtMs = nowMs;
    }

    if (action->notes.isUnsupported)
    {
        model->items[action->notes.item].isUnsupported = 1;
        model->stats.attributesUnsupported++;
    }

    if (action->notes.isGivenUp)
        model->stats.readsGivenUp++;

    if (action->notes.isVisitDone && devices->visiting == Model_IndexOf(model, device) + 1)
        devices->visiting = 0;

    if (action->type == MODEL_READ_ACT_SEND)
        modelReadSend(devices, device, action, nowMs);
}

void DeviceRead_Handle(Devices *devices, ModelDevice *device, const ModelReadEvent *event)
{
    DeviceState *state = Device_StateOf(devices, device);
    ModelReadAction action;

    ModelRead_Handle(&state->read, event, &action);
    modelReadAct(devices, device, &action, event->nowMs);
}

/* A visit of the device's items due, while fewer requests wait than legacy allows and
   none of its own runs; 1 when one started. */
static int modelReadVisit(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    uint32_t items[MODEL_READ_QUEUE_MAX + 1];
    ModelReadAction action;
    const ModelResource *resource;
    uint32_t count = 0;
    uint32_t r;
    uint32_t i;

    if (device->resourceCount == 0 || ModelRead_IsRunning(&state->read) || devices->requestsOut >= DEVICE_REQUESTS_OUT_MAX)
        return 0;

    for (r = 0; r < device->resourceCount && count <= MODEL_READ_QUEUE_MAX; r++)
    {
        resource = &model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount && count <= MODEL_READ_QUEUE_MAX; i++)
        {
            if (ModelRead_IsDue(&model->items[resource->firstItem + i], nowMs))
                items[count++] = resource->firstItem + i;
        }
    }

    state->read.isRxOn = (device->capability & MODEL_CAPABILITY_RX_ON) != 0;
    ModelRead_Visit(&state->read, items, count, nowMs, &action);
    modelReadAct(devices, device, &action, nowMs);
    return ModelRead_IsRunning(&state->read);
}

/* A response to the read waited for: of its cluster and sequence number, a Read
   Attributes Response or a Default Response. Its value was set by the item's parse. */
void DeviceRead_Answer(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    const ModelReadEntry *entry = &state->read.queue[state->read.head];
    const DdfFunction *fn = &model->items[entry->item].ddf->read;
    ZclCodecAttribute attribute;
    ZclCodecHeader header;
    ModelReadEvent event;
    const uint8_t *payload;
    uint32_t length;
    uint32_t offset = 0;

    if (!ModelRead_IsWaiting(&state->read) || indication->profileId != DEVICE_PROFILE_HA ||
        indication->clusterId != fn->cluster ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != state->readSequence || (header.frameControl & ZCL_CODEC_FC_CLUSTER) != 0)
        return;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;
    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_READ_EV_ANSWERED;
    event.nowMs = nowMs;
    event.step = state->read.step;

    if (header.command == ZCL_CODEC_READ_ATTRIBUTES_RESPONSE)
    {
        while (ZclCodec_NextAttribute(payload, length, 1, &offset, &attribute) == DC_OK)
        {
            if (attribute.attributeId == fn->at[0] && attribute.status == ZCL_CODEC_UNSUPPORTED_ATTRIBUTE)
                event.isUnsupported = 1;
        }
    }
    else if (header.command == ZCL_CODEC_DEFAULT_RESPONSE && length >= 2 && payload[0] == ZCL_CODEC_READ_ATTRIBUTES)
    {
        /* a Default Response to another command, a request's write, is no answer to the read */
        event.isUnsupported = payload[1] == ZCL_CODEC_UNSUPPORTED_ATTRIBUTE;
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
    ModelReadEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = state->read.step;

    if (!DeviceTag_IsStep(confirm->tag, state->read.step))
        event.step = state->read.step + 1;

    event.type = MODEL_READ_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = MODEL_READ_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE)
        event.type = MODEL_READ_EV_BUSY;

    DeviceRead_Handle(devices, device, &event);
}

/* Heard: reachable again, and when the frame says it is awake, its items due read now,
   as legacy's poll states take REventAwake. */
void DeviceRead_Heard(Devices *devices, ModelDevice *device, int isAwake, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);

    ModelRead_Heard(&state->read);

    if (device->isUnreachable)
    {
        device->isUnreachable = 0;
        state->confirmsFailed = 0;
        Model_Tell(model, MODEL_EVENT_REACHABLE, device, device->ieee);
    }

    if (isAwake && devices->hasReadTick)
        (void)modelReadVisit(devices, device, nowMs);
}

/* The device tick: a device each DEVICE_READ_TICK_MS, round robin, one whose receiver is
   on and that is reachable, as legacy's DT_PollNextIdleDevice visits them; a sleeper is
   visited when it is awake. */
void DeviceRead_Tick(Devices *devices, uint32_t nowMs)
{
    Model *model = devices->model;
    ModelDevice *device;
    uint32_t i;

    if (!devices->hasReadTick || !Device_IsDue(devices->readAtMs, nowMs))
        return;

    devices->readAtMs = nowMs + DEVICE_READ_TICK_MS;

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
            modelReadVisit(devices, device, nowMs))
        {
            devices->visiting = Model_IndexOf(model, device) + 1;
            devices->visitStartMs = nowMs;
        }

        return;
    }
}
