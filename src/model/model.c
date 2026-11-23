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
#include "model_parse.h"

#define MODEL_TX_ACK 0x04               /* APS acknowledged (Table 2-2's TxOptions) */
#define MODEL_PROFILE_ZDP 0x0000
#define MODEL_PROFILE_HA 0x0104
#define MODEL_CLUSTER_BASIC 0x0000
#define MODEL_CLUSTER_POWER_CONFIG 0x0001
#define MODEL_ATTR_MANUFACTURER 0x0004
#define MODEL_ATTR_MODEL 0x0005
#define MODEL_ZDP_RESPONSE 0x8000
/* A request's tag: the device's slot + 1 in its top 7 bits, what asked in the next 2, the
   low 7 bits of its step in the rest, so a confirm finds its machine at once and one of
   an older step is told apart. */
#define MODEL_TAG_INTERVIEW 0u
#define MODEL_TAG_BIND 1u
#define MODEL_TAG_READ 2u
#define MODEL_TAG_CHANGE 3u             /* a request's state change: its writes and its reads */
#define MODEL_ITEM_TEXT_CAP 160         /* an item's value as text, ModelItem_Text's */
#define MODEL_TAG_STEP_MASK 0x7fu
#define MODEL_TAG_ANSWER 0x7fu          /* the index field of an answer to a device, its index in the low bits: no machine waits */
#define MODEL_CLUSTER_OTA 0x0019
#define MODEL_OTA_QUERY_NEXT_IMAGE 0x01 /* the request, client to server (ZCL 11.13.4) */
#define MODEL_OTA_QUERY_NEXT_IMAGE_RESPONSE 0x02
#define MODEL_OTA_ATTR_FILE_VERSION 0x0002  /* its type the 32-bit unsigned, MODEL_ZCL_TYPE_UINT32 */
#define MODEL_ZCL_TYPE_UINT32 0x23
#define MODEL_OTA_NO_IMAGE_AVAILABLE 0x98
#define MODEL_OTA_ABORT 0x95
#define MODEL_SENSOR_MODE_SCENES 1      /* legacy's Sensor::ModeScenes: an attr/mode it does not keep */
#define MODEL_VENDOR_BUSCH_JAEGER 0x112e    /* answered ABORT, as legacy's OTA plugin answers it */

static const uint16_t s_basicAttributes[] = { MODEL_ATTR_MANUFACTURER, MODEL_ATTR_MODEL };

/* what model_keep.h keeps fits the model's table and an atom's text */
typedef char modelKeepFits[1 - 2 * (MODEL_KEEP_DEVICE_MAX != MODEL_DEVICE_MAX || MODEL_KEEP_NAME_MAX < DC_ATOM_LENGTH_MAX)];

static uint16_t modelTag(uint32_t index, uint32_t kind, uint32_t step)
{
    return (uint16_t)(((index + 1) << 9) | (kind << 7) | (step & MODEL_TAG_STEP_MASK));
}

/* 1 when tag is of the step's request */
static int modelTagIsStep(uint16_t tag, uint32_t step)
{
    return (tag & MODEL_TAG_STEP_MASK) == (step & MODEL_TAG_STEP_MASK);
}

/* Time passed deadline at nowMs, across the wrap of a 32-bit millisecond clock. */
static int modelIsDue(uint32_t deadlineMs, uint32_t nowMs)
{
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

static uint32_t modelIndexOf(const Model *model, const ModelDevice *device)
{
    return (uint32_t)(device - model->devices);
}

/* The request to the network, counted while its confirm is out, as legacy counts its
   unconfirmed APS requests. */
/* The next ZCL sequence number of a read or a request's frame. */
static uint8_t modelNextSequence(Model *model)
{
    model->zclSequence++;
    return model->zclSequence;
}

static DcStatus modelRequest(Model *model, const NetDataRequest *request)
{
    if (!model->sink.request || model->sink.request(model->sink.context, request) != DC_OK)
        return DC_ERR_NO_SPACE;

    model->requestsOut++;
    return DC_OK;
}

static ModelDevice *modelByIeee(Model *model, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].ieee == ieee)
            return &model->devices[i];
    }

    return 0;
}

static ModelDevice *modelByAddress(Model *model, uint16_t networkAddress)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].networkAddress == networkAddress)
            return &model->devices[i];
    }

    return 0;
}

static ModelDevice *modelAdd(Model *model, uint64_t ieee)
{
    ModelDevice *device;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        if (device->isUsed)
            continue;

        Dc_memset(device, 0, sizeof(*device));
        device->isUsed = 1;
        device->ieee = ieee;
        Interview_Init(&device->interview);
        return device;
    }

    return 0;
}

static void modelTell(Model *model, ModelEventType type, const ModelDevice *device, uint64_t ieee)
{
    ModelEvent event;

    if (!model->sink.event)
        return;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.device = device;
    event.ieee = ieee;
    model->sink.event(model->sink.context, &event);
}

static int modelIsRunning(const ModelDevice *device)
{
    uint32_t atMs;

    return Interview_Deadline(&device->interview, &atMs);
}

static void modelHandle(Model *model, ModelDevice *device, const InterviewEvent *event);

/* The request an action names, on its way to the network. */
static void modelSend(Model *model, ModelDevice *device, const InterviewAction *action, uint32_t nowMs)
{
    const ModelMatchRead *read;
    NetDataRequest request;
    InterviewEvent busy;
    uint8_t sequence = (uint8_t)action->step;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = modelTag(modelIndexOf(model, device), MODEL_TAG_INTERVIEW, action->step);
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.profileId = MODEL_PROFILE_ZDP;
    request.txOptions = MODEL_TX_ACK;

    switch (action->request)
    {
    case INTERVIEW_REQ_NODE_DESC:
        request.clusterId = MODEL_ZDP_NODE_DESC_REQ;
        request.asduLength = (uint16_t)ModelZdp_NodeDescReq(sequence, device->networkAddress, request.asdu,
                                                            NET_ASDU_MAX);
        device->awaitedCluster = MODEL_ZDP_NODE_DESC_RSP;
        break;

    case INTERVIEW_REQ_ACTIVE_EP:
        request.clusterId = MODEL_ZDP_ACTIVE_EP_REQ;
        request.asduLength = (uint16_t)ModelZdp_ActiveEpReq(sequence, device->networkAddress, request.asdu,
                                                            NET_ASDU_MAX);
        device->awaitedCluster = MODEL_ZDP_ACTIVE_EP_RSP;
        break;

    case INTERVIEW_REQ_SIMPLE_DESC:
        request.clusterId = MODEL_ZDP_SIMPLE_DESC_REQ;
        request.asduLength = (uint16_t)ModelZdp_SimpleDescReq(sequence, device->networkAddress,
                                                              device->endpoints[action->endpointIndex], request.asdu,
                                                              NET_ASDU_MAX);
        device->awaitedCluster = MODEL_ZDP_SIMPLE_DESC_RSP;
        break;

    case INTERVIEW_REQ_READ:
        read = &device->matchReads[action->readIndex];
        request.dstEndpoint = read->endpoint;
        request.srcEndpoint = MODEL_ENDPOINT;
        request.profileId = MODEL_PROFILE_HA;
        request.clusterId = read->cluster;
        request.asduLength = (uint16_t)ModelZcl_ReadItem(sequence, read->mf, &read->attribute, 1, request.asdu,
                                                         NET_ASDU_MAX);
        device->awaitedCluster = read->cluster;
        break;

    default:
        request.dstEndpoint = device->basicEndpoint;
        request.srcEndpoint = MODEL_ENDPOINT;
        request.profileId = MODEL_PROFILE_HA;
        request.clusterId = MODEL_CLUSTER_BASIC;
        request.asduLength = (uint16_t)ModelZcl_ReadAttributes(sequence, s_basicAttributes, 2, request.asdu,
                                                               NET_ASDU_MAX);
        device->awaitedCluster = MODEL_CLUSTER_BASIC;
        break;
    }

    if (modelRequest(model, &request) == DC_OK)
        return;

    /* nothing left: tried again as the network's own full table would be */
    model->stats.requestsRefused++;
    Dc_memset(&busy, 0, sizeof(busy));
    busy.type = INTERVIEW_EV_BUSY;
    busy.nowMs = nowMs;
    busy.step = action->step;
    modelHandle(model, device, &busy);
}

static void modelStartWaiting(Model *model, uint32_t nowMs);

static uint32_t modelBindRunning(const Model *model)
{
    uint32_t running = 0;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && ModelBind_IsRunning(&model->devices[i].bind))
            running++;
    }

    return running;
}

static void modelBindHandle(Model *model, ModelDevice *device, const ModelBindEvent *event);

/* What the round's action notes, counted and told. */
static void modelBindNotes(Model *model, ModelDevice *device, const ModelBindNotes *notes)
{
    ModelEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.device = device;
    event.ieee = device->ieee;

    if (notes->isBound)
    {
        model->stats.bindingsMade++;
        event.type = MODEL_EVENT_BOUND;
        event.binding = &device->bind.bindings[notes->binding];

        if (model->sink.event)
            model->sink.event(model->sink.context, &event);
    }

    if (notes->configured != 0)
    {
        model->stats.reportsConfigured += notes->configured;
        event.type = MODEL_EVENT_REPORTING;
        event.binding = &device->bind.bindings[notes->binding];
        event.count = notes->configured;

        if (model->sink.event)
            model->sink.event(model->sink.context, &event);
    }

    model->stats.reportsVerified += notes->verified;
    event.binding = 0;
    event.count = 0;

    if (notes->isUnbound || notes->isUnbindRefused)
    {
        event.type = MODEL_EVENT_UNBOUND;
        event.stray = notes->unbound;

        if (notes->isUnbound)
            model->stats.bindingsRemoved++;

        if (notes->isUnbindRefused)
        {
            model->stats.unbindsRefused++;
            event.type = MODEL_EVENT_UNBIND_REFUSED;
        }

        if (model->sink.event)
            model->sink.event(model->sink.context, &event);
    }

    if (notes->isRoundDone)
    {
        model->stats.bindingRounds++;
        device->bindFailures = 0;
        event.type = MODEL_EVENT_BINDINGS_CHECKED;
        event.count = ModelBind_CheckedInRound(&device->bind);

        if (model->sink.event)
            model->sink.event(model->sink.context, &event);
    }

    if (notes->isRoundFailed)
    {
        model->stats.bindingRoundsFailed++;
        device->bindFailures++;
        event.type = MODEL_EVENT_BINDINGS_FAILED;

        /* told once, not at each try again */
        if (device->bindFailures == 1 && model->sink.event)
            model->sink.event(model->sink.context, &event);
    }
}

/* The request a round's action names, on its way to the network. */
static void modelBindSend(Model *model, ModelDevice *device, const ModelBindAction *action, uint32_t nowMs)
{
    const ModelBindEntry *entry = &device->bind.bindings[action->binding];
    uint16_t ids[MODEL_ZCL_REPORTING_MAX];
    NetDataRequest request;
    ModelBindEvent busy;
    uint8_t sequence = (uint8_t)action->step;
    uint32_t i;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = modelTag(modelIndexOf(model, device), MODEL_TAG_BIND, action->step);
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.profileId = MODEL_PROFILE_ZDP;
    request.txOptions = MODEL_TX_ACK;

    switch (action->request)
    {
    case MODEL_BIND_REQ_MGMT_BIND:
        request.clusterId = MODEL_ZDP_MGMT_BIND_REQ;
        request.asduLength = (uint16_t)ModelZdp_MgmtBindReq(sequence, action->startIndex, request.asdu, NET_ASDU_MAX);
        break;

    case MODEL_BIND_REQ_UNBIND:
        request.clusterId = MODEL_ZDP_UNBIND_REQ;

        if (action->stray.dstMode == MODEL_ZDP_BIND_GROUP)
            request.asduLength = (uint16_t)ModelZdp_BindGroupReq(sequence, device->ieee, action->stray.srcEndpoint,
                                                                 action->stray.clusterId, action->stray.group,
                                                                 request.asdu, NET_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ModelZdp_UnbindReq(sequence, device->ieee, action->stray.srcEndpoint,
                                                              action->stray.clusterId, action->stray.dstIeee,
                                                              action->stray.dstEndpoint, request.asdu, NET_ASDU_MAX);

        break;

    case MODEL_BIND_REQ_BIND:
        request.clusterId = MODEL_ZDP_BIND_REQ;

        if (entry->isGroupcast)
            request.asduLength = (uint16_t)ModelZdp_BindGroupReq(sequence, device->ieee, entry->ddf->srcEp,
                                                                 entry->ddf->cluster, entry->group, request.asdu,
                                                                 NET_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ModelZdp_BindReq(sequence, device->ieee, entry->ddf->srcEp,
                                                            entry->ddf->cluster, device->bind.coordinator,
                                                            entry->dstEndpoint, request.asdu, NET_ASDU_MAX);

        break;

    default:
        request.dstEndpoint = entry->ddf->srcEp;
        request.srcEndpoint = MODEL_ENDPOINT;
        request.profileId = MODEL_PROFILE_HA;
        request.clusterId = entry->ddf->cluster;

        for (i = 0; i < action->recordCount; i++)
            ids[i] = action->records[i].attributeId;

        if (action->request == MODEL_BIND_REQ_READ_CONFIG)
            request.asduLength = (uint16_t)ModelZcl_ReadReportingConfig(sequence, action->manufacturerCode, ids,
                                                                        action->recordCount, request.asdu,
                                                                        NET_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ModelZcl_ConfigureReporting(sequence, action->manufacturerCode,
                                                                       action->records, action->recordCount,
                                                                       request.asdu, NET_ASDU_MAX);

        break;
    }

    if (modelRequest(model, &request) == DC_OK)
        return;

    model->stats.requestsRefused++;
    Dc_memset(&busy, 0, sizeof(busy));
    busy.type = MODEL_BIND_EV_BUSY;
    busy.nowMs = nowMs;
    busy.step = action->step;
    modelBindHandle(model, device, &busy);
}

static void modelBindHandle(Model *model, ModelDevice *device, const ModelBindEvent *event)
{
    ModelBindAction action;

    ModelBind_Handle(&device->bind, event, &action);
    modelBindNotes(model, device, &action.notes);

    if (action.type == MODEL_BIND_ACT_SEND)
        modelBindSend(model, device, &action, event->nowMs);
}

/* A deadline of the device's round, or it was heard: due rounds start while fewer run at once. */
static void modelBindTell(Model *model, ModelDevice *device, ModelBindEventType type, uint32_t nowMs)
{
    ModelBindEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = nowMs;
    event.step = device->bind.step;
    event.isAtCapacity = modelBindRunning(model) >= MODEL_BINDINGS_AT_ONCE;
    modelBindHandle(model, device, &event);
}

/* A first round for a device with resources, once the coordinator is known. */
static void modelBindStart(Model *model, ModelDevice *device, uint32_t nowMs)
{
    if (!device->ddfDevice || model->coordinator == 0)
        return;

    device->bind.isRxOn = (device->capability & MODEL_CAPABILITY_RX_ON) != 0;
    ModelBind_Start(&device->bind, model->coordinator, nowMs, device->isHeard);
    modelBindTell(model, device, MODEL_BIND_EV_DEADLINE, nowMs);
}

static void modelReadHandle(Model *model, ModelDevice *device, const ModelReadEvent *event);

/* The sub-device whose items hold the model's item at index. */
static const ModelResource *modelResourceOfItem(const Model *model, const ModelDevice *device, uint32_t index)
{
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
static void modelReadSend(Model *model, ModelDevice *device, const ModelReadAction *action, uint32_t nowMs)
{
    const ModelItem *item = &model->items[action->item];
    const ModelResource *resource = modelResourceOfItem(model, device, action->item);
    const DdfFunction *fn = &item->ddf->read;
    NetDataRequest request;
    ModelReadEvent busy;
    uint16_t mf = 0;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = modelTag(modelIndexOf(model, device), MODEL_TAG_READ, action->step);
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.dstEndpoint = DDF_EP_AUTO;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = MODEL_PROFILE_HA;
    request.clusterId = fn->cluster;

    if (fn->hasEp)
        request.dstEndpoint = fn->ep;

    if (request.dstEndpoint == DDF_EP_AUTO && resource)
        request.dstEndpoint = resource->endpoint;

    if (fn->hasMf)
        mf = fn->mf;

    device->readSequence = modelNextSequence(model);
    request.asduLength = (uint16_t)ModelZcl_ReadItem(device->readSequence, mf, fn->at, fn->atCount, request.asdu,
                                                     NET_ASDU_MAX);

    /* an endpoint still not known is no read: as legacy's, which enqueues nothing */
    if (request.dstEndpoint != DDF_EP_AUTO && request.dstEndpoint != DDF_EP_ANY && request.asduLength > 0 &&
        modelRequest(model, &request) == DC_OK)
    {
        model->stats.readsSent++;
        return;
    }

    model->stats.requestsRefused++;
    Dc_memset(&busy, 0, sizeof(busy));
    busy.type = MODEL_READ_EV_BUSY;
    busy.nowMs = nowMs;
    busy.step = action->step;
    modelReadHandle(model, device, &busy);
}

static void modelReadAct(Model *model, ModelDevice *device, const ModelReadAction *action, uint32_t nowMs)
{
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

    if (action->notes.isVisitDone && model->visiting == modelIndexOf(model, device) + 1)
        model->visiting = 0;

    if (action->type == MODEL_READ_ACT_SEND)
        modelReadSend(model, device, action, nowMs);
}

static void modelReadHandle(Model *model, ModelDevice *device, const ModelReadEvent *event)
{
    ModelReadAction action;

    ModelRead_Handle(&device->read, event, &action);
    modelReadAct(model, device, &action, event->nowMs);
}

/* A visit of the device's items due, while fewer requests wait than legacy allows and
   none of its own runs; 1 when one started. */
static int modelReadVisit(Model *model, ModelDevice *device, uint32_t nowMs)
{
    uint32_t items[MODEL_READ_QUEUE_MAX + 1];
    ModelReadAction action;
    const ModelResource *resource;
    uint32_t count = 0;
    uint32_t r;
    uint32_t i;

    if (device->resourceCount == 0 || ModelRead_IsRunning(&device->read) || model->requestsOut >= MODEL_REQUESTS_OUT_MAX)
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

    device->read.isRxOn = (device->capability & MODEL_CAPABILITY_RX_ON) != 0;
    ModelRead_Visit(&device->read, items, count, nowMs, &action);
    modelReadAct(model, device, &action, nowMs);
    return ModelRead_IsRunning(&device->read);
}

/* A response to the read waited for: of its cluster and sequence number, a Read
   Attributes Response or a Default Response. Its value was set by the item's parse. */
static void modelReadAnswer(Model *model, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    const ModelReadEntry *entry = &device->read.queue[device->read.head];
    const DdfFunction *fn = &model->items[entry->item].ddf->read;
    ModelZclAttribute attribute;
    ModelZclHeader header;
    ModelReadEvent event;
    const uint8_t *payload;
    uint32_t length;
    uint32_t offset = 0;

    if (!ModelRead_IsWaiting(&device->read) || indication->profileId != MODEL_PROFILE_HA ||
        indication->clusterId != fn->cluster ||
        ModelZcl_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != device->readSequence || (header.frameControl & MODEL_ZCL_FC_CLUSTER) != 0)
        return;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;
    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_READ_EV_ANSWERED;
    event.nowMs = nowMs;
    event.step = device->read.step;

    if (header.command == MODEL_ZCL_READ_ATTRIBUTES_RESPONSE)
    {
        while (ModelZcl_NextAttribute(payload, length, 1, &offset, &attribute) == DC_OK)
        {
            if (attribute.attributeId == fn->at[0] && attribute.status == MODEL_ZCL_UNSUPPORTED_ATTRIBUTE)
                event.isUnsupported = 1;
        }
    }
    else if (header.command == MODEL_ZCL_DEFAULT_RESPONSE && length >= 2 && payload[0] == MODEL_ZCL_READ_ATTRIBUTES)
    {
        /* a Default Response to another command, a request's write, is no answer to the read */
        event.isUnsupported = payload[1] == MODEL_ZCL_UNSUPPORTED_ATTRIBUTE;
    }
    else
    {
        return;
    }

    modelReadHandle(model, device, &event);
}

static void modelReadConfirm(Model *model, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs)
{
    ModelReadEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = device->read.step;

    if (!modelTagIsStep(confirm->tag, device->read.step))
        event.step = device->read.step + 1;

    event.type = MODEL_READ_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = MODEL_READ_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE)
        event.type = MODEL_READ_EV_BUSY;

    modelReadHandle(model, device, &event);
}

/* Heard: reachable again, and when the frame says it is awake, its items due read now,
   as legacy's poll states take REventAwake. */
static void modelReadHeard(Model *model, ModelDevice *device, int isAwake, uint32_t nowMs)
{
    ModelRead_Heard(&device->read);

    if (device->isUnreachable)
    {
        device->isUnreachable = 0;
        device->confirmsFailed = 0;
        modelTell(model, MODEL_EVENT_REACHABLE, device, device->ieee);
    }

    if (isAwake && model->hasReadTick)
        (void)modelReadVisit(model, device, nowMs);
}

/* The device tick: a device each MODEL_READ_TICK_MS, round robin, one whose receiver is
   on and that is reachable, as legacy's DT_PollNextIdleDevice visits them; a sleeper is
   visited when it is awake. */
static void modelReadTick(Model *model, uint32_t nowMs)
{
    ModelDevice *device;
    uint32_t i;

    if (!model->hasReadTick || !modelIsDue(model->readAtMs, nowMs))
        return;

    model->readAtMs = nowMs + MODEL_READ_TICK_MS;

    if (model->requestsOut >= MODEL_REQUESTS_OUT_MAX ||
        (model->visiting != 0 && nowMs - model->visitStartMs < MODEL_READ_VISIT_MS))
        return;

    model->visiting = 0;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[model->readIter % MODEL_DEVICE_MAX];
        model->readIter = (model->readIter + 1) % MODEL_DEVICE_MAX;

        if (!device->isUsed || device->resourceCount == 0)
            continue;

        if ((device->capability & MODEL_CAPABILITY_RX_ON) != 0 && !device->isUnreachable &&
            modelReadVisit(model, device, nowMs))
        {
            model->visiting = modelIndexOf(model, device) + 1;
            model->visitStartMs = nowMs;
        }

        return;
    }
}

/* Requests: their state changes, a device's sent one at a time. */

static uint32_t modelSlotOf(const Model *model, const ModelRequest *request)
{
    return (uint32_t)(request - model->requests);
}

static ModelResource *modelRequestResource(Model *model, const ModelRequest *request)
{
    const ModelDevice *device = &model->devices[request->device];

    return &model->resources[device->firstResource + request->resource];
}

static ModelItem *modelRequestItem(Model *model, const ModelRequest *request, uint32_t target)
{
    return &model->items[modelRequestResource(model, request)->firstItem + request->items[target]];
}

/* Two items at the same value: their values as the log writes them, which is what a
   QVariant's comparison in legacy's verifyItemChange comes to for the types items have. */
static int modelItemEquals(const ModelItem *a, const ModelItem *b)
{
    char textA[MODEL_ITEM_TEXT_CAP];
    char textB[MODEL_ITEM_TEXT_CAP];
    uint32_t lengthA = ModelItem_Text(a, textA, sizeof(textA));
    uint32_t lengthB = ModelItem_Text(b, textB, sizeof(textB));

    return a->type == b->type && lengthA == lengthB && Dc_memcmp(textA, textB, lengthA) == 0;
}

/* The request's end, counted and told; then it is forgotten. */
static void modelRequestDone(Model *model, ModelRequest *request)
{
    ModelDevice *device = &model->devices[request->device];
    ModelEvent event;

    if (device->changeSending == modelSlotOf(model, request) + 1)
        device->changeSending = 0;

    if (request->change.result == MODEL_CHANGE_FINISHED)
        model->stats.requestsFinished++;
    else if (request->change.result == MODEL_CHANGE_CANCELLED)
        model->stats.requestsCancelled++;
    else if (request->change.result == MODEL_CHANGE_REPLACED)
        model->stats.requestsReplaced++;
    else
        model->stats.requestsFailed++;

    if (model->sink.event)
    {
        Dc_memset(&event, 0, sizeof(event));
        event.type = MODEL_EVENT_REQUEST_HANDLED;
        event.device = device;
        event.ieee = device->ieee;
        event.request = request;
        model->sink.event(model->sink.context, &event);
    }

    Dc_memset(request, 0, sizeof(*request));
}

static void modelChangeApply(Model *model, ModelRequest *request, const ModelChangeEvent *event);

static void modelChangeEvent(Model *model, ModelRequest *request, ModelChangeEventType type, uint32_t nowMs)
{
    ModelChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = nowMs;
    modelChangeApply(model, request, &event);
}

static void modelChangeEnd(Model *model, ModelRequest *request, ModelChangeResult result, uint32_t nowMs)
{
    ModelChangeEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = MODEL_CHANGE_EV_END;
    event.nowMs = nowMs;
    event.result = result;
    modelChangeApply(model, request, &event);
}

/* A command's frame, as legacy's ZCL_SendCommand sends one: without an APS acknowledgement. */
static void modelChangeSendFrame(Model *model, ModelRequest *request, uint32_t index, uint32_t nowMs)
{
    ModelDevice *device = &model->devices[request->device];
    ModelSend *send = &request->sends[index];
    NetDataRequest net;

    device->changeStep++;
    Dc_memset(&net, 0, sizeof(net));
    net.tag = modelTag(request->device, MODEL_TAG_CHANGE, device->changeStep);
    net.dstAddrMode = NET_ADDR_MODE_NWK;
    net.dstAddress = device->networkAddress;
    net.dstEndpoint = send->endpoint;
    net.srcEndpoint = MODEL_ENDPOINT;
    net.profileId = MODEL_PROFILE_HA;
    net.clusterId = send->cluster;
    send->sequence = modelNextSequence(model);
    net.asduLength = (uint16_t)ModelZcl_Command(send->frameControl, send->mf, (uint8_t)send->sequence,
                                                send->command, send->payload, send->length, net.asdu, NET_ASDU_MAX);

    if (net.dstEndpoint != DDF_EP_AUTO && net.dstEndpoint != DDF_EP_ANY && net.asduLength > 0 &&
        modelRequest(model, &net) == DC_OK)
    {
        device->changeSending = modelSlotOf(model, request) + 1;
        model->stats.commandsSent++;
        return;
    }

    model->stats.requestsRefused++;
    modelChangeEvent(model, request, MODEL_CHANGE_EV_NOT_SENT, nowMs);
}

/* A target's write, as legacy's ZCL_WriteAttribute sends one: APS acknowledged, to its
   function's endpoint, the sub-device's when it names none; or its read, as a read's. */
static void modelChangeSend(Model *model, ModelRequest *request, const ModelChangeAction *action, uint32_t nowMs)
{
    ModelDevice *device = &model->devices[request->device];
    ModelResource *resource = modelRequestResource(model, request);
    ModelItem *item = modelRequestItem(model, request, action->target);
    const DdfFunction *fn = &item->ddf->write;
    uint8_t value[MODEL_ZCL_VALUE_MAX];
    uint32_t length = 0;
    NetDataRequest net;
    uint16_t mf = 0;

    if (action->type == MODEL_CHANGE_ACT_READ)
        fn = &item->ddf->read;

    device->changeStep++;
    Dc_memset(&net, 0, sizeof(net));
    net.tag = modelTag(request->device, MODEL_TAG_CHANGE, device->changeStep);
    net.dstAddrMode = NET_ADDR_MODE_NWK;
    net.dstAddress = device->networkAddress;
    net.dstEndpoint = DDF_EP_AUTO;
    net.srcEndpoint = MODEL_ENDPOINT;
    net.profileId = MODEL_PROFILE_HA;
    net.clusterId = fn->cluster;

    if (fn->hasEp)
        net.dstEndpoint = fn->ep;

    if (net.dstEndpoint == DDF_EP_AUTO)
        net.dstEndpoint = resource->endpoint;

    if (fn->hasMf)
        mf = fn->mf;

    if (action->type == MODEL_CHANGE_ACT_WRITE)
    {
        /* the items its eval reads may have changed since the request was checked */
        if (ModelParse_WriteValue(model, device, resource, &request->targets[action->target], fn, value,
                                  sizeof(value), &length) != DC_OK)
        {
            model->stats.writesRefused++;
            modelChangeEnd(model, request, MODEL_CHANGE_REFUSED, nowMs);
            return;
        }

        net.txOptions = MODEL_TX_ACK;
        request->sequences[action->target] = modelNextSequence(model);
        net.asduLength = (uint16_t)ModelZcl_WriteAttribute((uint8_t)request->sequences[action->target], mf,
                                                           fn->at[0], fn->dt, value, length, net.asdu, NET_ASDU_MAX);
    }
    else
    {
        net.asduLength = (uint16_t)ModelZcl_ReadItem(modelNextSequence(model), mf, fn->at, fn->atCount, net.asdu,
                                                     NET_ASDU_MAX);
    }

    if (net.dstEndpoint != DDF_EP_AUTO && net.dstEndpoint != DDF_EP_ANY && net.asduLength > 0 &&
        modelRequest(model, &net) == DC_OK)
    {
        device->changeSending = modelSlotOf(model, request) + 1;

        if (action->type == MODEL_CHANGE_ACT_WRITE)
            model->stats.writesSent++;

        return;
    }

    model->stats.requestsRefused++;
    modelChangeEvent(model, request, MODEL_CHANGE_EV_NOT_SENT, nowMs);
}

static void modelChangeApply(Model *model, ModelRequest *request, const ModelChangeEvent *event)
{
    ModelDevice *device = &model->devices[request->device];
    ModelChangeAction action;

    ModelChange_Handle(&request->change, event, &action);

    /* a send's confirm no longer waited for: by its deadline, or its change's end */
    if (!ModelChange_IsSending(&request->change) && device->changeSending == modelSlotOf(model, request) + 1)
        device->changeSending = 0;

    if (action.isDone)
    {
        modelRequestDone(model, request);
        return;
    }

    if (action.type == MODEL_CHANGE_ACT_SEND)
        modelChangeSendFrame(model, request, action.target, event->nowMs);
    else if (action.type != MODEL_CHANGE_ACT_NONE)
        modelChangeSend(model, request, &action, event->nowMs);
}

/* The network takes a frame for the device: it is up, fewer requests wait than legacy
   allows, none of the device's own is out, and the device listens: its receiver on and
   reachable, or a sleeper heard within MODEL_AWAKE_MS. */
static int modelMaySend(const Model *model, const ModelDevice *device, uint32_t nowMs)
{
    if (!model->hasReadTick || model->requestsOut >= MODEL_REQUESTS_OUT_MAX || device->changeSending != 0 ||
        device->resourceCount == 0)
        return 0;

    if ((device->capability & MODEL_CAPABILITY_RX_ON) != 0)
        return !device->isUnreachable;

    return device->isHeard && nowMs - device->heardMs < MODEL_AWAKE_MS;
}

/* The device's oldest request that wants to send, sent, when the device may be sent to. */
static void modelChangeTurn(Model *model, ModelDevice *device, uint32_t nowMs)
{
    uint32_t index = modelIndexOf(model, device);
    ModelRequest *oldest = 0;
    ModelRequest *request;
    uint32_t i;

    if (!modelMaySend(model, device, nowMs))
        return;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        if (request->id != 0 && request->device == index && ModelChange_WantsTurn(&request->change) &&
            (!oldest || request->id < oldest->id))
            oldest = request;
    }

    if (oldest)
        modelChangeEvent(model, oldest, MODEL_CHANGE_EV_TURN, nowMs);
}

static void modelChangeTick(Model *model, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed)
            modelChangeTurn(model, &model->devices[i], nowMs);
    }
}

static void modelChangeConfirm(Model *model, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs)
{
    ModelRequest *request;
    ModelChangeEventType type = MODEL_CHANGE_EV_NOT_SENT;

    /* one of a request cancelled, or of a send whose confirm was given up on */
    if (device->changeSending == 0 || !modelTagIsStep(confirm->tag, device->changeStep))
        return;

    request = &model->requests[device->changeSending - 1];
    device->changeSending = 0;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        type = MODEL_CHANGE_EV_CONFIRMED;

    modelChangeEvent(model, request, type, nowMs);
    modelChangeTurn(model, device, nowMs);
}

/* The device's items set from it since a request looked last: each a verdict on its target. */
static void modelChangeHeard(Model *model, ModelDevice *device, uint32_t nowMs)
{
    uint32_t index = modelIndexOf(model, device);
    ModelChangeEvent event;
    ModelRequest *request;
    ModelItem *item;
    uint32_t i;
    uint32_t t;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == index && t < request->count; t++)
        {
            item = modelRequestItem(model, request, t);

            if (item->heardCount == request->heardCounts[t])
                continue;

            request->heardCounts[t] = item->heardCount;
            Dc_memset(&event, 0, sizeof(event));
            event.type = MODEL_CHANGE_EV_HEARD;
            event.nowMs = nowMs;
            event.target = t;
            event.isSynced = modelItemEquals(item, &request->targets[t]);
            modelChangeApply(model, request, &event);
        }
    }
}

/* A Write Attributes Response, or a Default Response to a Write Attributes, of a
   target's cluster and its last write's sequence number: the device's status for it. */
static void modelChangeAnswer(Model *model, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    uint32_t index = modelIndexOf(model, device);
    ModelChangeEvent event;
    ModelZclHeader header;
    ModelRequest *request;
    const DdfFunction *fn;
    const uint8_t *payload;
    uint32_t length;
    uint8_t status;
    uint32_t i;
    uint32_t t;

    if (indication->profileId != MODEL_PROFILE_HA ||
        ModelZcl_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        (header.frameControl & MODEL_ZCL_FC_CLUSTER) != 0)
        return;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    /* a command's: of its frame's cluster, sequence number and command */
    for (i = 0; header.command == MODEL_ZCL_DEFAULT_RESPONSE && length >= 2 && i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == index && t < request->sendCount; t++)
        {
            if (request->sends[t].cluster != indication->clusterId ||
                request->sends[t].sequence != header.sequence || request->sends[t].command != payload[0])
                continue;

            request->sends[t].sequence = 0xffff;
            Dc_memset(&event, 0, sizeof(event));
            event.type = MODEL_CHANGE_EV_SEND_STATUS;
            event.nowMs = nowMs;
            event.target = t;
            event.status = payload[1];
            modelChangeApply(model, request, &event);
        }
    }

    if (header.command != MODEL_ZCL_WRITE_ATTRIBUTES_RESPONSE &&
        (header.command != MODEL_ZCL_DEFAULT_RESPONSE || length < 2 || payload[0] != MODEL_ZCL_WRITE_ATTRIBUTES))
        return;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == index && t < request->count; t++)
        {
            fn = &modelRequestItem(model, request, t)->ddf->write;

            /* a target a command's frame sets is never written: its sequence number is none */
            if (fn->cluster != indication->clusterId || request->sequences[t] != header.sequence ||
                request->change.targets[t].isBySend)
                continue;

            status = payload[1];

            if (header.command == MODEL_ZCL_WRITE_ATTRIBUTES_RESPONSE &&
                ModelZcl_WriteStatus(payload, length, fn->at[0], &status) != DC_OK)
                continue;

            request->sequences[t] = 0xffff;
            Dc_memset(&event, 0, sizeof(event));
            event.type = MODEL_CHANGE_EV_WRITTEN;
            event.nowMs = nowMs;
            event.target = t;
            event.status = status;
            modelChangeApply(model, request, &event);
        }
    }
}

/* Every open request of the device ended with result. */
static void modelRequestsEnd(Model *model, ModelDevice *device, ModelChangeResult result, uint32_t nowMs)
{
    uint32_t index = modelIndexOf(model, device);
    uint32_t i;

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id != 0 && model->requests[i].device == index)
            modelChangeEnd(model, &model->requests[i], result, nowMs);
    }
}

/* An item a request may set: its write a zcl:attr of one attribute with a dt and an eval,
   as legacy's writeZclAttribute takes no other. */
static int modelIsWritable(const ModelItem *item)
{
    const DdfFunction *fn = &item->ddf->write;

    return fn->fn == DDF_FN_ZCL_ATTR && fn->hasCluster && fn->atCount == 1 && fn->hasDt && fn->program != 0;
}

static int modelItemIndexNamed(const Model *model, const ModelResource *resource, const char *name, uint32_t *index)
{
    DcAtom atom;
    uint32_t i;

    if (!name || DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK ||
        atom == 0)
        return 0;

    for (i = 0; i < resource->itemCount; i++)
    {
        if (model->items[resource->firstItem + i].ddf->name == atom)
        {
            *index = i;
            return 1;
        }
    }

    return 0;
}

static int modelIsSameRequest(const ModelRequest *a, const ModelRequest *b)
{
    uint32_t t;

    if (a->device != b->device || a->resource != b->resource || a->count != b->count)
        return 0;

    for (t = 0; t < a->count; t++)
    {
        if (a->items[t] != b->items[t])
            return 0;
    }

    return 1;
}

/* The request's targets checked, each against its item and its write; *refusal when one
   is refused. */
static ModelRefusal modelRequestCheck(Model *model, ModelDevice *device, ModelResource *resource,
                                      const ModelTarget *targets, uint32_t count, ModelRequest *made,
                                      uint32_t *refused)
{
    uint8_t value[MODEL_ZCL_VALUE_MAX];
    const ModelItem *item;
    uint32_t length;
    uint32_t index;
    uint32_t i;
    uint32_t t;

    for (i = 0; i < count; i++)
    {
        *refused = i;

        if (!modelItemIndexNamed(model, resource, targets[i].name, &index))
            return MODEL_REFUSED_NO_ITEM;

        item = &model->items[resource->firstItem + index];

        if (!modelIsWritable(item))
            return MODEL_REFUSED_NOT_WRITABLE;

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

        if (ModelItem_Set(&made->targets[t], &targets[i].value) == MODEL_ITEM_REFUSED ||
            ModelParse_WriteValue(model, device, resource, &made->targets[t], &item->ddf->write, value, sizeof(value),
                                  &length) != DC_OK)
            return MODEL_REFUSED_INVALID_VALUE;
    }

    return MODEL_REFUSED_NONE;
}

#define MODEL_SUB_ITEMS_MAX 128         /* a sub-device's items a command's expressions see as they are to be */

/* Commands: the generic ones a sub-device is offered, as its DDF changes them (ddf-commands.md §6). */

static const DdfCommand *modelEntryOf(const DdfSubDevice *sub, DcAtom name)
{
    uint32_t i;

    for (i = 0; i < sub->commandCount; i++)
    {
        if (sub->commands[i].name == name)
            return &sub->commands[i];
    }

    return 0;
}

static int modelHasItem(const DdfSubDevice *sub, DcAtom name)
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
static void modelCommandMerge(const DdfCommand *generic, const DdfCommand *entry, DdfCommand *out)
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
   when it names none; one the DDF names, unless it takes it away. */
static int modelIsOffered(const DdfSubDevice *sub, const DdfCommand *command, int isNamed)
{
    uint32_t i;

    if (command->isDisabled)
        return 0;

    if (isNamed)
        return 1;

    for (i = 0; command->hasRequires && i < command->requiresCount; i++)
    {
        if (!modelHasItem(sub, command->requires[i]))
            return 0;
    }

    for (i = 0; !command->hasRequires && i < command->targetCount; i++)
    {
        if (!modelHasItem(sub, command->targets[i].item))
            return 0;
    }

    return 1;
}

static const DdfSubDevice *modelSubDeviceOf(const Model *model, const ModelDevice *device, uint32_t resource)
{
    if (!device || resource >= device->resourceCount)
        return 0;

    return model->resources[device->firstResource + resource].ddf;
}

int Model_CommandAt(const Model *model, const ModelDevice *device, uint32_t resource, uint32_t index,
                    DdfCommand *out)
{
    const DdfSubDevice *sub = modelSubDeviceOf(model, device, resource);
    const DdfCommand *entry;
    uint32_t n = 0;
    uint32_t i;

    if (!sub)
        return 0;

    for (i = 0; model->generic && i < model->generic->commandCount; i++)
    {
        entry = modelEntryOf(sub, model->generic->commands[i].name);
        modelCommandMerge(&model->generic->commands[i], entry, out);

        if (!modelIsOffered(sub, out, entry != 0))
            continue;

        if (n == index)
            return 1;

        n++;
    }

    /* the DDF's own, of names no generic command has */
    for (i = 0; i < sub->commandCount; i++)
    {
        if (model->generic && DdfGeneric_Command(model->generic, sub->commands[i].name))
            continue;

        modelCommandMerge(0, &sub->commands[i], out);

        if (!modelIsOffered(sub, out, 1))
            continue;

        if (n == index)
            return 1;

        n++;
    }

    return 0;
}

int Model_CommandOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name,
                    DdfCommand *out)
{
    const DdfSubDevice *sub = modelSubDeviceOf(model, device, resource);
    const DdfCommand *generic = 0;
    const DdfCommand *entry;
    DcAtom atom;

    if (!sub || !name || DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK ||
        atom == 0)
        return 0;

    if (model->generic)
        generic = DdfGeneric_Command(model->generic, atom);

    entry = modelEntryOf(sub, atom);

    if (!generic && !entry)
        return 0;

    modelCommandMerge(generic, entry, out);
    return modelIsOffered(sub, out, entry != 0);
}

/* What a request asks: its items' targets, or its commands. */
typedef struct ModelAsk
{
    const ModelTarget *targets;
    const ModelCommandIn *commands;
    uint32_t count;
    int isVerifyFirst;
} ModelAsk;

/* Each item of the sub-device as it is to be: the target of its newest open request. */
static void modelExpected(Model *model, const ModelRequest *made, ModelItem **expected, uint32_t count)
{
    uint32_t ids[MODEL_SUB_ITEMS_MAX];
    ModelRequest *request;
    uint32_t index;
    uint32_t i;
    uint32_t t;

    Dc_memset(expected, 0, count * sizeof(expected[0]));
    Dc_memset(ids, 0, sizeof(ids));

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        request = &model->requests[i];

        for (t = 0; request->id != 0 && request->device == made->device && request->resource == made->resource &&
                    t < request->count; t++)
        {
            index = request->items[t];

            if (index < count && request->id > ids[index])
            {
                ids[index] = request->id;
                expected[index] = &request->targets[t];
            }
        }
    }
}

/* Its parameters' values, in the command's order: the request's, or else their defaults,
   each of its type and in its range. */
static ModelRefusal modelCommandParams(Model *model, const DdfCommand *command, const ModelCommandIn *in,
                                       JsValue *values)
{
    const DdfParam *param;
    const char *type;
    uint8_t isGiven[DDF_COMMAND_PARAM_MAX];
    uint32_t i;
    uint32_t j;

    Dc_memset(isGiven, 0, sizeof(isGiven));

    for (i = 0; i < in->paramCount; i++)
    {
        for (j = 0; j < command->paramCount; j++)
        {
            if (in->params[i].name &&
                Dc_streq(DcAtoms_Text(model->atoms, command->params[j].name).text, in->params[i].name))
                break;
        }

        if (j == command->paramCount)
            return MODEL_REFUSED_NO_PARAM;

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
            return MODEL_REFUSED_NO_PARAM;

        if (Dc_streq(type, "Bool"))
        {
            if (values[j].type != JS_BOOL)
                return MODEL_REFUSED_NO_PARAM;
        }
        else if (Dc_streq(type, "String") || Dc_streq(type, "TimePattern"))
        {
            if (values[j].type != JS_STRING)
                return MODEL_REFUSED_NO_PARAM;
        }
        else if (values[j].type != JS_NUMBER || Js_IsNaN(values[j].number) ||
                 (!Dc_streq(type, "Double") && values[j].number != (double)(int64_t)values[j].number) ||
                 (param->hasRange && (values[j].number < (double)param->rangeMin ||
                                      values[j].number > (double)param->rangeMax)))
        {
            return MODEL_REFUSED_NO_PARAM;
        }
    }

    return MODEL_REFUSED_NONE;
}

/* A command's send as a frame of the request's, its payload made now. */
static ModelRefusal modelCommandSend(Model *model, ModelDevice *device, ModelResource *resource,
                                     const DdfCommand *command, ModelCommandScope *scope, ModelSend *send)
{
    const DdfFunction *fn = &command->send;
    uint32_t length = 0;
    DcStatus status;

    if (fn->fn != DDF_FN_ZCL_CMD || !fn->hasCluster || !fn->hasCmd || fn->cmd == DDF_CMD_ANY)
        return MODEL_REFUSED_NO_SEND;

    status = ModelParse_CommandPayload(model, device, resource, scope, send->payload, sizeof(send->payload),
                                       &length);

    if (status == DC_ERR_NOT_FOUND)
        return MODEL_REFUSED_NOT_KNOWN;

    if (status != DC_OK)
        return MODEL_REFUSED_INVALID_VALUE;

    send->length = (uint8_t)length;
    send->cluster = fn->cluster;
    send->command = (uint8_t)fn->cmd;
    send->sequence = 0xffff;
    send->endpoint = resource->endpoint;

    if (fn->hasEp && fn->ep != DDF_EP_AUTO)
        send->endpoint = fn->ep;

    if (fn->hasMf)
        send->mf = fn->mf;

    /* as legacy's ZCL_SendCommand: the cluster's own, no default response asked for, or the DDF's own */
    send->frameControl = MODEL_ZCL_FC_CLUSTER | MODEL_ZCL_FC_NO_DEFAULT_RESPONSE;

    if (fn->hasMf && fn->mf != 0)
        send->frameControl |= MODEL_ZCL_FC_MANUFACTURER;

    if (fn->hasFc)
        send->frameControl = fn->fc;

    return MODEL_REFUSED_NONE;
}

/* A request's commands checked and made: their targets, from the items as they are to
   be, and their frames; *spec what its change is made of. */
static ModelRefusal modelCommandsCheck(Model *model, ModelDevice *device, ModelResource *resource,
                                       const ModelAsk *ask, ModelRequest *made, ModelChangeSpec *spec,
                                       uint32_t *refused)
{
    ModelItem *expected[MODEL_SUB_ITEMS_MAX];
    JsValue params[DDF_COMMAND_PARAM_MAX];
    ModelCommandScope scope;
    DdfCommand command;
    ModelItem value;
    const ModelItem *item;
    ModelRefusal refusal;
    DcStatus status;
    uint32_t expectedCount = resource->itemCount;
    uint32_t index;
    uint32_t i;
    uint32_t k;
    uint32_t t;

    if (expectedCount > MODEL_SUB_ITEMS_MAX)
        expectedCount = MODEL_SUB_ITEMS_MAX;

    modelExpected(model, made, expected, expectedCount);

    for (i = 0; i < ask->count; i++)
    {
        *refused = i;

        if (!Model_CommandOf(model, device, made->resource, ask->commands[i].name, &command))
            return MODEL_REFUSED_NO_COMMAND;

        if (command.targetCount == 0)
            return MODEL_REFUSED_NO_TARGETS;

        refusal = modelCommandParams(model, &command, &ask->commands[i], params);

        if (refusal != MODEL_REFUSED_NONE)
            return refusal;

        Dc_memset(&scope, 0, sizeof(scope));
        scope.command = &command;
        scope.params = params;
        scope.expected = expected;
        scope.expectedCount = expectedCount;

        for (k = 0; k < command.targetCount; k++)
        {
            for (index = 0; index < resource->itemCount &&
                            model->items[resource->firstItem + index].ddf->name != command.targets[k].item; index++)
            {
            }

            if (index == resource->itemCount)
                return MODEL_REFUSED_NO_ITEM;

            item = &model->items[resource->firstItem + index];

            if (!command.hasSend && !modelIsWritable(item))
                return MODEL_REFUSED_NOT_WRITABLE;

            /* a later command's target of the same item takes the earlier's place; this
           request's targets are what its later commands and its send see */
            for (t = 0; t < made->count && made->items[t] != index; t++)
            {
            }

            if (t == MODEL_CHANGE_TARGET_MAX)
                return MODEL_REFUSED_COUNT;

            value = *item;
            status = ModelParse_CommandTarget(model, device, resource, index, &command.targets[k], &scope, &value);

            if (status == DC_ERR_NOT_FOUND)
                return MODEL_REFUSED_NOT_KNOWN;

            if (status != DC_OK)
                return MODEL_REFUSED_INVALID_VALUE;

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
            if (made->sendCount == MODEL_CHANGE_SEND_MAX)
                return MODEL_REFUSED_COUNT;

            refusal = modelCommandSend(model, device, resource, &command, &scope, &made->sends[made->sendCount]);

            if (refusal != MODEL_REFUSED_NONE)
                return refusal;

            made->sendCount++;
        }

        /* the longest timeouts of its commands, as of a request's items */
        if (command.hasStateTimeout && command.stateTimeout * 1000u > spec->stateMs)
            spec->stateMs = command.stateTimeout * 1000u;

        if (command.hasChangeTimeout && command.changeTimeout * 1000u > spec->changeMs)
            spec->changeMs = command.changeTimeout * 1000u;
    }

    spec->sendCount = made->sendCount;
    return MODEL_REFUSED_NONE;
}

static uint32_t modelRequestMake(Model *model, uint64_t ieee, uint32_t resourceIndex, const ModelAsk *ask,
                                 uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused)
{
    ModelRequest made;
    ModelChangeSpec spec;
    ModelDevice *device = modelByIeee(model, ieee);
    ModelResource *resource;
    const ModelItem *item;
    uint32_t slot = MODEL_REQUEST_MAX;
    uint32_t max = MODEL_CHANGE_TARGET_MAX;
    uint32_t i;
    uint32_t t;

    *refusal = MODEL_REFUSED_NONE;
    *refused = 0;

    if (ask->commands)
        max = MODEL_REQUEST_COMMAND_MAX;

    if (!device || device->resourceCount == 0)
        *refusal = MODEL_REFUSED_NO_DEVICE;
    else if (resourceIndex >= device->resourceCount)
        *refusal = MODEL_REFUSED_NO_RESOURCE;
    else if (ask->count == 0 || ask->count > max)
        *refusal = MODEL_REFUSED_COUNT;

    if (*refusal != MODEL_REFUSED_NONE)
    {
        model->stats.requestsInvalid++;
        return 0;
    }

    resource = &model->resources[device->firstResource + resourceIndex];
    Dc_memset(&made, 0, sizeof(made));
    Dc_memset(&spec, 0, sizeof(spec));
    made.device = modelIndexOf(model, device);
    made.resource = resourceIndex;

    if (ask->commands)
        *refusal = modelCommandsCheck(model, device, resource, ask, &made, &spec, refused);
    else
        *refusal = modelRequestCheck(model, device, resource, ask->targets, ask->count, &made, refused);

    if (*refusal != MODEL_REFUSED_NONE)
    {
        model->stats.requestsInvalid++;
        return 0;
    }

    /* an open request of the same items in the same order gives way, as legacy's equal state change */
    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id != 0 && modelIsSameRequest(&model->requests[i], &made))
            modelChangeEnd(model, &model->requests[i], MODEL_CHANGE_REPLACED, nowMs);
    }

    for (i = 0; i < MODEL_REQUEST_MAX && slot == MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id == 0)
            slot = i;
    }

    if (slot == MODEL_REQUEST_MAX)
    {
        *refusal = MODEL_REFUSED_FULL;
        model->stats.requestsInvalid++;
        return 0;
    }

    /* the longest of its written targets' timeouts, each its write function's or legacy's */
    for (t = 0; t < made.count; t++)
    {
        item = &model->items[resource->firstItem + made.items[t]];
        spec.isReadable[t] = item->ddf->read.fn == DDF_FN_ZCL_ATTR && item->ddf->read.hasCluster &&
                             item->ddf->read.atCount > 0;

        if (!spec.isBySend[t] && item->ddf->write.stateTimeout * 1000u > spec.stateMs)
            spec.stateMs = item->ddf->write.stateTimeout * 1000u;

        if (!spec.isBySend[t] && item->ddf->write.changeTimeout * 1000u > spec.changeMs)
            spec.changeMs = item->ddf->write.changeTimeout * 1000u;
    }

    model->requestId++;

    if (model->requestId == 0)
        model->requestId++;

    made.id = model->requestId;
    made.madeMs = nowMs;
    spec.targetCount = made.count;
    spec.isVerifyFirst = ask->isVerifyFirst;
    ModelChange_Start(&made.change, &spec, nowMs);
    model->requests[slot] = made;
    model->stats.requestsMade++;
    modelChangeTurn(model, device, nowMs);
    return made.id;
}

static int modelIsLearned(const Model *model, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < model->learnedCount; i++)
    {
        if (model->learned[i] == ieee)
            return 1;
    }

    return 0;
}

/* A node known though the table holds no device of it; one that finds no room ends the removal of bindings to unknown nodes. */
static void modelLearn(Model *model, uint64_t ieee)
{
    if (ieee == 0 || modelIsLearned(model, ieee))
        return;

    if (model->learnedCount >= MODEL_LEARNED_MAX)
    {
        model->isNodeMissed = 1;
        return;
    }

    model->learned[model->learnedCount] = ieee;
    model->learnedCount++;
}

/* The table's records to a device the network does not know, while every node is known. */
static uint8_t modelUnknownMask(Model *model, const ModelZdpBindTable *table)
{
    const ModelZdpBindRecord *record;
    uint8_t mask = 0;
    uint32_t i;

    if (!model->isNodesListed || model->isNodeMissed)
        return 0;

    for (i = 0; i < table->recordCount && i < 8; i++)
    {
        record = &table->records[i];

        if (record->dstMode == MODEL_ZDP_BIND_IEEE && record->dstIeee != model->coordinator &&
            !modelByIeee(model, record->dstIeee) && !modelIsLearned(model, record->dstIeee))
            mask = (uint8_t)(mask | (1u << i));
    }

    return mask;
}

/* An answer to the round's request; 0 when it is none. */
static int modelBindAnswer(Model *model, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    const ModelBind *bind = &device->bind;
    const ModelBindEntry *entry = &bind->bindings[bind->bindingIter];
    ModelZclReporting records[MODEL_ZCL_REPORTING_MAX];
    ModelZdpBindTable table;
    ModelZclHeader header;
    ModelBindEvent event;
    const uint8_t *payload;
    uint32_t length;
    uint8_t sequence;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = bind->step;

    if (indication->profileId == MODEL_PROFILE_ZDP)
    {
        if (bind->state == MODEL_BIND_READ_TABLE && indication->clusterId == MODEL_ZDP_MGMT_BIND_RSP &&
            ModelZdp_ParseBindTable(indication->asdu, indication->asduLength, &table) == DC_OK &&
            table.sequence == (uint8_t)bind->step)
        {
            if (table.isMalformed)
                model->stats.answersMalformed++;

            event.type = MODEL_BIND_EV_TABLE;
            event.table = &table;
            event.unknownMask = modelUnknownMask(model, &table);
        }
        /* legacy takes any ZDP response of the sequence number for a Bind_rsp or an Unbind_rsp */
        else if (bind->state == MODEL_BIND_CREATE && (indication->clusterId & MODEL_ZDP_RESPONSE) != 0 &&
                 ModelZdp_ParseStatus(indication->asdu, indication->asduLength, &sequence, &event.status) == DC_OK &&
                 sequence == (uint8_t)bind->step)
        {
            event.type = MODEL_BIND_EV_BOUND;
        }
        else if (bind->state == MODEL_BIND_REMOVE && (indication->clusterId & MODEL_ZDP_RESPONSE) != 0 &&
                 ModelZdp_ParseStatus(indication->asdu, indication->asduLength, &sequence, &event.status) == DC_OK &&
                 sequence == (uint8_t)bind->step)
        {
            event.type = MODEL_BIND_EV_UNBOUND;
        }
        else
        {
            return 0;
        }

        modelBindHandle(model, device, &event);
        return 1;
    }

    if ((bind->state != MODEL_BIND_READ_CONFIG && bind->state != MODEL_BIND_CONFIGURE) ||
        ModelZcl_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        (header.frameControl & MODEL_ZCL_FC_CLUSTER) != 0)
        return 0;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    /* legacy takes a Read Reporting Configuration Response of any sequence number and
       endpoint, and a Configure Reporting Response by its sequence number alone. p4 asks
       the first for its cluster as well, or an On/Off record could pass for a Metering
       one of the same attribute (docs/internals/binding-parity.md). */
    if (bind->state == MODEL_BIND_READ_CONFIG && header.command == MODEL_ZCL_READ_REPORTING_CONFIG_RESPONSE &&
        indication->clusterId == entry->ddf->cluster)
    {
        event.type = MODEL_BIND_EV_CONFIG;
        event.manufacturerCode = header.manufacturerCode;
        event.recordCount = ModelZcl_ParseReportingConfig(payload, length, records, MODEL_ZCL_REPORTING_MAX);
        event.records = records;
    }
    else if (header.sequence != (uint8_t)bind->step)
    {
        return 0;
    }
    else if (bind->state == MODEL_BIND_READ_CONFIG && header.command == MODEL_ZCL_DEFAULT_RESPONSE && length >= 2 &&
             payload[0] == MODEL_ZCL_READ_REPORTING_CONFIG && payload[1] != MODEL_ZCL_SUCCESS)
    {
        /* a device that cannot read its configuration back: no record is as the DDF has it,
           so the reports are configured; legacy waits this out and fails every round */
        event.type = MODEL_BIND_EV_CONFIG;
        event.manufacturerCode = bind->manufacturerCode;
    }
    else if (bind->state == MODEL_BIND_CONFIGURE && header.command == MODEL_ZCL_CONFIGURE_REPORTING_RESPONSE &&
             length >= 1)
    {
        event.type = MODEL_BIND_EV_CONFIGURED;
        event.status = payload[0];
    }
    else if (bind->state == MODEL_BIND_CONFIGURE && header.command == MODEL_ZCL_DEFAULT_RESPONSE && length >= 2 &&
             payload[0] == MODEL_ZCL_CONFIGURE_REPORTING)
    {
        event.type = MODEL_BIND_EV_CONFIGURED;
        event.status = payload[1];
    }
    else
    {
        return 0;
    }

    modelBindHandle(model, device, &event);
    return 1;
}

static ModelItem *modelItemNamed(Model *model, const ModelResource *resource, DcAtom name)
{
    uint32_t i;

    for (i = 0; name != 0 && i < resource->itemCount; i++)
    {
        if (model->items[resource->firstItem + i].ddf->name == name)
            return &model->items[resource->firstItem + i];
    }

    return 0;
}

/* A kept sub-device's config/group, when it had one. */
static DcStr modelKeptConfigGroup(const ModelKeptDevice *kept, const ModelResource *resource)
{
    const ModelKeptSub *sub;
    uint32_t i;

    for (i = 0; kept && i < kept->subCount; i++)
    {
        sub = &kept->subs[i];

        if (sub->endpoint == resource->endpoint && sub->hasCluster == resource->ddf->hasCluster &&
            (!sub->hasCluster || sub->cluster == resource->ddf->cluster) && DC_TEXT_GET(sub->configGroup).length > 0)
            return DC_TEXT_GET(sub->configGroup);
    }

    return DcStr_Make("", 0);
}

/* Each sub-device's config/group, kept or its default, allocated as legacy's
   DEV_AllocateGroup does; the groupcast bindings take the first sub-device's, as legacy's
   binding check takes them. The name a group gets is the device's model until the REST
   API names sub-devices. */
static void modelAllocateGroups(Model *model, ModelDevice *device, const ModelKeptDevice *kept)
{
    char value[MODEL_GROUP_TEXT_MAX];
    uint16_t groups[MODEL_GROUP_LIST_MAX];
    const ModelResource *resource;
    const char *defaultValue;
    DcStr from;
    ModelItem *item;
    JsValue text;
    uint32_t count;
    uint32_t i;
    int hasGroups = 0;

    for (i = 0; i < device->resourceCount; i++)
    {
        resource = &model->resources[device->firstResource + i];
        item = modelItemNamed(model, resource, model->names.configGroup);

        if (!item)
            continue;

        defaultValue = 0;

        if (item->ddf->defaultValue.kind == DDF_VALUE_STRING)
            defaultValue = item->ddf->defaultValue.text;

        from = modelKeptConfigGroup(kept, resource);

        if (from.length == 0 && item->isSet && item->type == MODEL_ITEM_STRING)
            from = DC_TEXT_GET(item->text);

        /* never cut: a list longer than its text is left as it is, as one that would not fit rewritten */
        if (from.length >= MODEL_GROUP_TEXT_MAX)
        {
            model->groups.overlong++;
            continue;
        }

        Dc_memcpy(value, from.text, from.length);
        value[from.length] = '\0';

        (void)ModelGroups_Allocate(&model->groups, device->ieee, defaultValue,
                                   DcAtoms_Text(model->atoms, device->model).text, value);
        text = Js_StaticString(value, Dc_strnlen(value, MODEL_GROUP_TEXT_MAX));
        (void)ModelItem_Set(item, &text);

        if (!hasGroups)
        {
            hasGroups = 1;
            count = ModelGroups_Parse(value, groups);
            ModelBind_SetGroups(&device->bind, groups, count);
        }
    }
}

/* Legacy's storeDelay for a changed state/ item: 30 minutes on Linux on ARM (its
   ARCH_ARM), else 10; three quarters of the item's refresh interval when that is longer. */
static int64_t modelStoreDelayS(const ModelItem *item)
{
#if defined(__linux__) && !defined(__x86_64__) && !defined(__i386__)
    int64_t delayS = 1800;
#else
    int64_t delayS = 600;
#endif

    if (item->ddf->refreshInterval > 0 && item->ddf->refreshInterval > delayS)
        delayS = (int64_t)item->ddf->refreshInterval * 3 / 4;

    return delayS;
}

/* 1 when the item is one legacy keeps: of a type it writes as text, and not one it skips
   (state/presence, attr/mode in scenes mode); config/group is the device save's. */
static int modelIsKeptType(const Model *model, const ModelItem *item)
{
    DcStr name = DcAtoms_Text(model->atoms, item->ddf->name);

    if (item->type != MODEL_ITEM_BOOL && item->type != MODEL_ITEM_INTEGER && item->type != MODEL_ITEM_INTEGER64 &&
        item->type != MODEL_ITEM_REAL && item->type != MODEL_ITEM_STRING)
        return 0;

    if (item->ddf->name == model->names.configGroup || DcStr_Equal(name, DC_STR("state/presence")))
        return 0;

    return !(DcStr_Equal(name, DC_STR("attr/mode")) && item->number == MODEL_SENSOR_MODE_SCENES);
}

/* A kept item's sub-device and name are the resource's and the item's. */
static int modelIsKeptItem(const Model *model, const ModelKeptItem *kept, const ModelResource *resource,
                           const ModelItem *item)
{
    return kept->endpoint == resource->endpoint && kept->hasCluster == resource->ddf->hasCluster &&
           (!kept->hasCluster || kept->cluster == resource->ddf->cluster) &&
           DcStr_Equal(DC_TEXT_GET(kept->name), DcAtoms_Text(model->atoms, item->ddf->name));
}

/* The kept items' values, as legacy's DEV_InitDeviceDescriptionItem gives them back: each
   non-static item of a row set through the setter from its text, as heard at the row's
   time, and not due to be kept. config/group is the groups' to set (modelAllocateGroups). */
static void modelRestoreItems(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs)
{
    const ModelResource *resource;
    const ModelKeptItem *row;
    ModelItem *item;
    JsValue text;
    int64_t ageMs;
    uint32_t r;
    uint32_t i;
    uint32_t k;

    for (k = 0; kept && kept->items && k < kept->itemCount; k++)
    {
        row = &kept->items[k];

        for (r = 0; r < device->resourceCount; r++)
        {
            resource = &model->resources[device->firstResource + r];

            for (i = 0; i < resource->itemCount; i++)
            {
                item = &model->items[resource->firstItem + i];

                if (!modelIsKeptItem(model, row, resource, item) || item->ddf->isStatic ||
                    item->ddf->name == model->names.configGroup)
                    continue;

                text = Js_StaticString((const char *)DC_TEXT_GET(row->value).text, DC_TEXT_GET(row->value).length);

                if (ModelItem_Set(item, &text) == MODEL_ITEM_REFUSED)
                    continue;

                /* its age at most what the millisecond clock spans: an item older is read at once */
                ageMs = 0;

                if (model->wallMs != 0 && (int64_t)(model->wallMs / 1000u) > row->timestampS)
                    ageMs = ((int64_t)(model->wallMs / 1000u) - row->timestampS) * 1000;

                if (ageMs > 0x7fffffff)
                    ageMs = 0x7fffffff;

                item->isHeard = 1;
                item->heardAtMs = nowMs - (uint32_t)ageMs;
                item->isRestored = 1;
                item->hasStored = 1;
                item->storedAtS = row->timestampS;
                item->changedAtS = row->timestampS;
                item->isStoreDue = 0;
                item->isChangedSinceKept = 0;
                model->stats.itemsRestored++;
            }
        }
    }
}

/* The resources of a device matched without doubt, one a sub-device, packed after the others'. */
static void modelMakeResources(Model *model, ModelDevice *device, const ModelKeptDevice *kept, uint32_t nowMs)
{
    const DdfDevice *ddf;
    const DdfSubDevice *sub;
    ModelResource *resource;
    uint32_t items = 0;
    uint32_t i;
    uint32_t j;

    if (!device->ddf.hasChoice || device->resourceCount > 0)
        return;

    ddf = model->ddf->entries[device->ddf.chosen].device;

    if (!ddf)
        return;

    for (i = 0; i < ddf->subDeviceCount; i++)
        items += ddf->subDevices[i].itemCount;

    if (model->resourceCount + ddf->subDeviceCount > MODEL_RESOURCE_MAX || model->itemCount + items > MODEL_ITEM_MAX)
    {
        model->stats.resourcesRefused++;
        return;
    }

    device->ddfDevice = ddf;
    device->firstResource = model->resourceCount;
    device->resourceCount = ddf->subDeviceCount;

    for (i = 0; i < ddf->subDeviceCount; i++)
    {
        sub = &ddf->subDevices[i];
        resource = &model->resources[model->resourceCount];
        model->resourceCount++;
        resource->ddf = sub;
        resource->endpoint = sub->endpoint;
        resource->firstItem = model->itemCount;
        resource->itemCount = sub->itemCount;

        for (j = 0; j < sub->itemCount; j++)
        {
            ModelItem_Init(&model->items[model->itemCount], &sub->items[j], model->atoms);
            model->itemCount++;
        }
    }

    ModelBind_Init(&device->bind, ddf, device->ieee, (device->capability & MODEL_CAPABILITY_RX_ON) != 0);
    ModelRead_Init(&device->read, (device->capability & MODEL_CAPABILITY_RX_ON) != 0);
    model->stats.bindingsNotMade += device->bind.dropped;
    modelRestoreItems(model, device, kept, nowMs);
    modelAllocateGroups(model, device, kept);
    modelTell(model, MODEL_EVENT_RESOURCES, device, device->ieee);
}

/* A device's resources and items out of the pools, the later ones moved down. */
static void modelReleaseResources(Model *model, ModelDevice *device)
{
    uint32_t first = device->firstResource;
    uint32_t count = device->resourceCount;
    uint32_t firstItem;
    uint32_t items = 0;
    uint32_t i;

    if (count == 0)
        return;

    modelRequestsEnd(model, device, MODEL_CHANGE_GONE, 0);
    firstItem = model->resources[first].firstItem;

    for (i = 0; i < count; i++)
        items += model->resources[first + i].itemCount;

    for (i = first + count; i < model->resourceCount; i++)
    {
        model->resources[i - count] = model->resources[i];
        model->resources[i - count].firstItem -= items;
    }

    for (i = firstItem + items; i < model->itemCount; i++)
        model->items[i - items] = model->items[i];

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].resourceCount > 0 && model->devices[i].firstResource > first)
        {
            model->devices[i].firstResource -= count;
            ModelRead_Moved(&model->devices[i].read, firstItem, items);
        }
    }

    model->resourceCount -= count;
    model->itemCount -= items;
    device->resourceCount = 0;
    device->ddfDevice = 0;
    ModelRead_Init(&device->read, (device->capability & MODEL_CAPABILITY_RX_ON) != 0);

    if (model->visiting == modelIndexOf(model, device) + 1)
        model->visiting = 0;
}

typedef struct ModelMatchRun
{
    Model *model;
    ModelDevice *device;
} ModelMatchRun;

static int modelMatchTest(void *context, uint32_t entry)
{
    ModelMatchRun *run = (ModelMatchRun *)context;
    const DdfDevice *ddf = run->model->ddf->entries[entry].device;
    const JsProgram *program = 0;

    if (ddf)
        program = ddf->matchExpr;

    return ModelParse_MatchExpr(run->model, run->device, program);
}

/* The DDFs asked for the device's manufacturer and model, when it named both, each
   matchexpr evaluated against the device as it is now. */
static void modelMatch(Model *model, ModelDevice *device)
{
    ModelMatchRun run;

    if (!model->ddf || device->manufacturer == 0 || device->model == 0)
        return;

    run.model = model;
    run.device = device;
    DdfIndex_MatchAtoms(model->ddf, device->manufacturer, device->model, model->ddfStatusMask, modelMatchTest, &run,
                        &device->ddf);
    device->isMatched = 1;
}

static void modelFinish(Model *model, ModelDevice *device, ModelEventType type, uint32_t nowMs)
{
    model->running--;

    if (type == MODEL_EVENT_INTERVIEWED)
    {
        device->isKept = 0;
        modelMatch(model, device);
    }

    modelTell(model, type, device, device->ieee);

    if (type == MODEL_EVENT_INTERVIEWED && device->isMatched)
        modelMakeResources(model, device, 0, nowMs);

    if (type == MODEL_EVENT_INTERVIEWED)
        modelBindStart(model, device, nowMs);

    modelStartWaiting(model, nowMs);
}

static void modelHandle(Model *model, ModelDevice *device, const InterviewEvent *event)
{
    InterviewAction action;

    Interview_Handle(&device->interview, event, &action);

    switch (action.type)
    {
    case INTERVIEW_ACT_SEND:
        modelSend(model, device, &action, event->nowMs);
        break;

    case INTERVIEW_ACT_DONE:
        modelFinish(model, device, MODEL_EVENT_INTERVIEWED, event->nowMs);
        break;

    case INTERVIEW_ACT_FAILED:
        modelFinish(model, device, MODEL_EVENT_INTERVIEW_FAILED, event->nowMs);
        break;

    default:
        break;
    }
}

/* An interview for device, now or once fewer run at once; none for one answered in full. */
static void modelStart(Model *model, ModelDevice *device, uint32_t nowMs)
{
    InterviewEvent event;

    if (device->interview.state != INTERVIEW_IDLE && device->interview.state != INTERVIEW_FAILED)
        return;

    if (model->running >= MODEL_INTERVIEWS_AT_ONCE)
    {
        device->isWaiting = 1;
        return;
    }

    device->isWaiting = 0;
    device->endpointCount = 0;
    device->simpleCount = 0;
    device->basicEndpoint = 0;
    model->running++;
    Dc_memset(&event, 0, sizeof(event));
    event.type = INTERVIEW_EV_START;
    event.nowMs = nowMs;
    modelHandle(model, device, &event);
}

static void modelStartWaiting(Model *model, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX && model->running < MODEL_INTERVIEWS_AT_ONCE; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].isWaiting)
            modelStart(model, &model->devices[i], nowMs);
    }
}

static int modelServesBasic(const ModelSimpleDesc *desc)
{
    uint32_t i;

    for (i = 0; i < desc->inputCount; i++)
    {
        if (desc->inputClusters[i] == MODEL_CLUSTER_BASIC)
            return 1;
    }

    return 0;
}

/* A device profile answer to the current step; 0 when it is not that answer. */
static int modelReadZdp(Model *model, ModelDevice *device, const NetDataIndication *indication, InterviewEvent *event)
{
    ModelZdpHeader header;
    ModelSimpleDesc desc;
    DcStatus status = DC_OK;
    uint32_t index = device->interview.endpointIndex;

    if (ModelZdp_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != (uint8_t)device->interview.step)
        return 0;

    if (header.status != MODEL_ZDP_SUCCESS)
        return 1;

    if (indication->clusterId == MODEL_ZDP_NODE_DESC_RSP)
    {
        status = ModelZdp_ParseNodeDesc(indication->asdu, indication->asduLength, device->nodeDesc);
        device->hasNodeDesc = status == DC_OK;

        /* the node descriptor's MAC capability flags, for a device heard before it announced */
        if (device->hasNodeDesc && !device->isAnnounced)
            device->capability = device->nodeDesc[2];
    }
    else if (indication->clusterId == MODEL_ZDP_ACTIVE_EP_RSP)
    {
        status = ModelZdp_ParseActiveEp(indication->asdu, indication->asduLength, device->endpoints,
                                        &device->endpointCount);
        event->endpointCount = device->endpointCount;
    }
    else
    {
        status = ModelZdp_ParseSimpleDesc(indication->asdu, indication->asduLength, &desc);

        if (status == DC_OK && (index >= device->endpointCount || desc.endpoint != device->endpoints[index]))
            status = DC_ERR_INVALID;

        if (status == DC_OK)
        {
            device->simple[index] = desc;
            device->simpleCount = index + 1;
            event->servesBasic = modelServesBasic(&desc);

            if (event->servesBasic && device->basicEndpoint == 0)
                device->basicEndpoint = desc.endpoint;
        }
    }

    if (status != DC_OK)
    {
        model->stats.answersMalformed++;
        return 1;
    }

    event->isSuccess = 1;
    return 1;
}

/* A name as the atom it is; none when the table refuses it, counted. */
static DcAtom modelName(Model *model, DcStr text)
{
    DcAtom atom = 0;

    if (DcAtoms_Add(model->atoms, text, &atom) != DC_OK)
        model->stats.stringsRefused++;

    return atom;
}

/* A Basic string as legacy's attr/ item takes it: Item.val = Attr.val, which trims it. */
static DcAtom modelKeepString(Model *model, const ModelZclRecord *record)
{
    char text[MODEL_ZCL_TEXT_MAX];

    if (!ModelZcl_StringOf(record, text, sizeof(text)))
        return 0;

    return modelName(model, ModelItem_Trimmed(DcStr_Bounded(text, sizeof(text))));
}

static uint64_t modelLittleEndian(const uint8_t *value, uint32_t length)
{
    uint64_t n = 0;
    uint32_t i;

    for (i = length; i > 0; i--)
        n = (n << 8) | value[i - 1];

    return n;
}

/* The first endpoint serving the cluster as a server, the hint's when it does, as legacy's
   DEV_ResolveDestinationEndpoint resolves endpoint 0 without a frame control; 0: none. */
static uint8_t modelServerEndpoint(const ModelDevice *device, uint8_t hint, uint16_t cluster)
{
    uint8_t endpoint = 0;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < device->simpleCount; i++)
    {
        for (j = 0; j < device->simple[i].inputCount; j++)
        {
            if (device->simple[i].inputClusters[j] != cluster)
                continue;

            if (device->simple[i].endpoint == hint)
                return hint;

            if (endpoint == 0)
                endpoint = device->simple[i].endpoint;
        }
    }

    return endpoint;
}

/* One item a matchexpr reads, by its generic item's read function, once. */
static void modelAddMatchRead(Model *model, ModelDevice *device, DcAtom name)
{
    const DdfItem *item = DdfGeneric_Item(model->generic, name);
    const DdfFunction *fn;
    ModelMatchRead *read;
    uint8_t hint = 0;
    uint32_t i;

    if (!item)
        return;

    fn = &item->read;

    if (fn->fn != DDF_FN_ZCL_ATTR || !fn->hasCluster || fn->atCount == 0)
        return;

    for (i = 0; i < device->matchReadCount; i++)
    {
        if (device->matchReads[i].name == name)
            return;
    }

    if (fn->hasEp && fn->ep != DDF_EP_AUTO && fn->ep != DDF_EP_ANY)
        hint = fn->ep;

    if (modelServerEndpoint(device, hint, fn->cluster) == 0)
        return;

    if (device->matchReadCount >= MODEL_MATCH_READ_MAX)
    {
        model->stats.matchReadsDropped++;
        return;
    }

    read = &device->matchReads[device->matchReadCount];
    device->matchReadCount++;
    read->name = name;
    read->endpoint = modelServerEndpoint(device, hint, fn->cluster);
    read->cluster = fn->cluster;
    read->attribute = fn->at[0];
    read->mf = 0;

    if (fn->hasMf)
        read->mf = fn->mf;
}

/* What the interview reads before the match (docs/internals/interview-parity.md): the
   device's own zone type, when a matchexpr of a DDF of its manufacturer and model names
   it, where it serves IAS Zone. Its OTA version is not read: it comes with its Query Next
   Image Request (modelOtaFrame). */
static void modelMatchReads(Model *model, ModelDevice *device)
{
    const DdfDevice *ddf;
    DdfMatch match;
    uint32_t i;
    uint32_t j;

    device->matchReadCount = 0;

    if (!model->ddf || !model->generic || device->manufacturer == 0 || device->model == 0)
        return;

    DdfIndex_MatchAtoms(model->ddf, device->manufacturer, device->model, model->ddfStatusMask, 0, 0, &match);

    for (i = 0; i < match.count; i++)
    {
        ddf = model->ddf->entries[match.candidates[i]].device;

        for (j = 0; ddf && j < ddf->matchItemCount; j++)
        {
            if (ddf->matchItems[j] == model->names.zoneType)
                modelAddMatchRead(model, device, ddf->matchItems[j]);
        }
    }
}

/* A zone type read before the match, set on the device's own item and kept with its endpoint. */
static void modelTakeMatchValue(Model *model, ModelDevice *device, const ModelMatchRead *read, uint64_t value)
{
    model->stats.matchReadsValued++;
    device->zoneType = (uint16_t)value;
    device->hasZoneType = device->zoneType != 0;
    device->zoneTypeEndpoint = read->endpoint;
}

/* The Read Attributes Response of the Basic step; 0 when it is not that answer. */
static int modelReadBasic(Model *model, ModelDevice *device, const NetDataIndication *indication,
                          InterviewEvent *event)
{
    ModelZclRecord records[MODEL_ZCL_RECORD_MAX];
    ModelZclHeader header;
    uint32_t count = 0;
    uint32_t i;

    if (indication->srcEndpoint != device->basicEndpoint ||
        ModelZcl_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != (uint8_t)device->interview.step || header.command != MODEL_ZCL_READ_ATTRIBUTES_RESPONSE ||
        (header.frameControl & (MODEL_ZCL_FC_CLUSTER | MODEL_ZCL_FC_MANUFACTURER)) != 0)
        return 0;

    if (ModelZcl_ParseReadResponse(indication->asdu + header.payloadOffset,
                                   indication->asduLength - header.payloadOffset, records, MODEL_ZCL_RECORD_MAX,
                                   &count) != DC_OK)
    {
        model->stats.answersMalformed++;
        return 1;
    }

    for (i = 0; i < count; i++)
    {
        if (records[i].attributeId == MODEL_ATTR_MANUFACTURER)
            device->manufacturer = modelKeepString(model, &records[i]);
        else if (records[i].attributeId == MODEL_ATTR_MODEL)
            device->model = modelKeepString(model, &records[i]);
    }

    /* an attribute it does not have is an answer too: Basic's step is over */
    modelMatchReads(model, device);
    event->isSuccess = 1;
    event->readCount = device->matchReadCount;
    return 1;
}

/* The answer to a read before the match: the attribute's value, or a refusal, which is
   an answer too and leaves the item as it was. */
static int modelReadMatchItem(Model *model, ModelDevice *device, const NetDataIndication *indication,
                              InterviewEvent *event)
{
    const ModelMatchRead *read = &device->matchReads[device->interview.readIndex];
    ModelZclRecord records[MODEL_ZCL_RECORD_MAX];
    const uint8_t *payload;
    ModelZclHeader header;
    uint32_t length;
    uint32_t count = 0;
    uint32_t i;

    if (indication->srcEndpoint != read->endpoint ||
        ModelZcl_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != (uint8_t)device->interview.step || (header.frameControl & MODEL_ZCL_FC_CLUSTER) != 0)
        return 0;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;
    event->isSuccess = 1;

    if (header.command == MODEL_ZCL_DEFAULT_RESPONSE && length >= 2 && payload[0] == MODEL_ZCL_READ_ATTRIBUTES)
        return 1;

    if (header.command != MODEL_ZCL_READ_ATTRIBUTES_RESPONSE)
        return 0;

    if (ModelZcl_ParseReadResponse(payload, length, records, MODEL_ZCL_RECORD_MAX, &count) != DC_OK)
    {
        model->stats.answersMalformed++;
        event->isSuccess = 0;
        return 1;
    }

    for (i = 0; i < count; i++)
    {
        if (records[i].attributeId == read->attribute && records[i].status == 0 && records[i].length <= 8)
            modelTakeMatchValue(model, device, read, modelLittleEndian(records[i].value, records[i].length));
    }

    return 1;
}

void Model_Init(Model *model, const ModelSink *sink, DcAtoms *atoms)
{
    Dc_memset(model, 0, sizeof(*model));
    model->sink = *sink;
    model->atoms = atoms;
    (void)DcAtoms_Add(atoms, DC_STR("config/group"), &model->names.configGroup);
    (void)DcAtoms_Add(atoms, DC_STR("attr/zonetype"), &model->names.zoneType);
    (void)DcAtoms_Add(atoms, DC_STR("attr/otaversion"), &model->names.otaVersion);
    (void)Arena_Init(&model->scratch, model->scratchStorage, sizeof(model->scratchStorage));
}

void Model_SetCommands(Model *model, const DdfGeneric *generic)
{
    model->generic = generic;
}

void Model_SetDdf(Model *model, const DdfIndex *ddf, uint32_t statusMask)
{
    model->ddf = ddf;
    model->ddfStatusMask = statusMask;
}

void Model_OnState(Model *model, const NetInfo *info, uint32_t nowMs)
{
    uint32_t i;

    model->network = *info;

    /* the device tick runs while the network is up, its first visit a while after; down,
       the network has confirmed what it held, and a confirm lost on its way is not
       waited for any more */
    if (info->state != NET_STATE_UP)
    {
        model->hasReadTick = 0;
        model->requestsOut = 0;

        for (i = 0; i < MODEL_DEVICE_MAX; i++)
        {
            ModelDevice *device = &model->devices[i];
            ModelRequest *request;

            if (!device->isUsed || device->changeSending == 0)
                continue;

            request = &model->requests[device->changeSending - 1];
            device->changeSending = 0;
            modelChangeEvent(model, request, MODEL_CHANGE_EV_NOT_SENT, nowMs);
        }
    }
    else if (!model->hasReadTick)
    {
        model->hasReadTick = 1;
        model->readAtMs = nowMs + MODEL_READ_BOOT_MS;
    }

    if (info->state != NET_STATE_UP || info->ieee == 0 || model->coordinator == info->ieee)
        return;

    model->coordinator = info->ieee;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].bind.state == MODEL_BIND_OFF)
            modelBindStart(model, &model->devices[i], nowMs);
    }

    /* a kept device not interviewed whole, as legacy's init state asks one its core can reach */
    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        ModelDevice *device = &model->devices[i];

        if (device->isUsed && device->isKept && device->interview.state == INTERVIEW_IDLE &&
            (device->capability & MODEL_CAPABILITY_RX_ON) != 0)
            modelStart(model, device, nowMs);
    }
}

void Model_OnJoined(Model *model, const NetJoined *joined, uint32_t nowMs)
{
    ModelDevice *device = modelByIeee(model, joined->ieee);
    ModelDevice *other = modelByAddress(model, joined->networkAddress);

    /* an address another device held is now this one's */
    if (other && other != device)
        other->networkAddress = 0xffff;

    if (!device)
    {
        device = modelAdd(model, joined->ieee);

        if (!device)
        {
            model->stats.tableRefused++;
            model->isNodeMissed = 1;
            modelTell(model, MODEL_EVENT_TABLE_FULL, 0, joined->ieee);
            return;
        }

        device->networkAddress = joined->networkAddress;
        device->capability = joined->capability;
        device->isAnnounced = 1;
        device->isHeard = 1;
        modelTell(model, MODEL_EVENT_ADDED, device, device->ieee);
        modelStart(model, device, nowMs);
        return;
    }

    device->networkAddress = joined->networkAddress;
    device->capability = joined->capability;
    device->isAnnounced = 1;
    device->isHeard = 1;
    modelTell(model, MODEL_EVENT_ANNOUNCED, device, device->ieee);
    modelStart(model, device, nowMs);

    /* as legacy's device starts over at an announcement: its bindings checked afresh, every report read back */
    if (device->resourceCount > 0)
        modelBindStart(model, device, nowMs);
}

/* A frame or a poll from an address no device of the table holds, whose sender the network knows by its
   IEEE address, ieee: a device it holds at another address, or one it does not hold yet, which enters
   it, as a node legacy's core adds becomes a device (docs/internals/interview-parity.md). 0 for one the
   network does not know either, ieee 0. */
static ModelDevice *modelHeard(Model *model, uint16_t address, uint64_t ieee)
{
    ModelDevice *device;

    if (ieee == 0 || ieee == model->coordinator)
        return 0;

    device = modelByIeee(model, ieee);

    if (device)
    {
        device->networkAddress = address;
        modelTell(model, MODEL_EVENT_ADDRESS, device, ieee);
        return device;
    }

    device = modelAdd(model, ieee);

    if (!device)
    {
        model->stats.tableRefused++;
        model->isNodeMissed = 1;
        return 0;
    }

    device->networkAddress = address;
    model->stats.devicesHeard++;
    modelTell(model, MODEL_EVENT_HEARD, device, ieee);
    return device;
}

/* Heard, so awake: one not interviewed yet, or whose interview failed, is asked now, as legacy's init
   state asks on an awake event. */
static void modelAwake(Model *model, ModelDevice *device, uint32_t nowMs)
{
    device->isHeard = 1;
    device->heardMs = nowMs;

    if (device->interview.state == INTERVIEW_IDLE || device->interview.state == INTERVIEW_FAILED)
        modelStart(model, device, nowMs);
}

/* The answer to a Query Next Image Request, as legacy's OTA plugin gives it when it has no
   image, as p4 never has: no image, or abort to Busch-Jaeger's; to the endpoint and
   profile it came from, with its sequence number. */
static void modelOtaAnswer(Model *model, ModelDevice *device, const NetDataIndication *indication, uint8_t sequence,
                           uint16_t manufacturer)
{
    NetDataRequest request;
    uint8_t status = MODEL_OTA_NO_IMAGE_AVAILABLE;

    if (manufacturer == MODEL_VENDOR_BUSCH_JAEGER)
        status = MODEL_OTA_ABORT;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = (uint16_t)((MODEL_TAG_ANSWER << 9) | modelIndexOf(model, device));
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.dstEndpoint = indication->srcEndpoint;
    request.srcEndpoint = MODEL_ENDPOINT;
    request.profileId = indication->profileId;
    request.clusterId = MODEL_CLUSTER_OTA;
    request.txOptions = MODEL_TX_ACK;
    request.asduLength = (uint16_t)ModelZcl_Command(MODEL_ZCL_FC_CLUSTER | MODEL_ZCL_FC_SERVER_TO_CLIENT |
                                                        MODEL_ZCL_FC_NO_DEFAULT_RESPONSE,
                                                    0, sequence, MODEL_OTA_QUERY_NEXT_IMAGE_RESPONSE, &status, 1,
                                                    request.asdu, NET_ASDU_MAX);
    model->stats.otaQueries++;

    if (modelRequest(model, &request) != DC_OK)
        model->stats.requestsRefused++;
}

/* The values of the device's items heard, to be given to the same items of the same
   sub-devices of its new resources, as legacy's reload reads them back from zll.db. */
static void modelCarryItems(Model *model, const ModelDevice *device, ModelKeptDevice *remade)
{
    const ModelResource *resource;
    const ModelItem *item;
    ModelKeptItem *kept;
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    uint32_t length;
    uint32_t r;
    uint32_t i;

    remade->items = model->remadeItems;
    remade->itemCount = 0;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount && remade->itemCount < MODEL_KEEP_ITEMS_WRITE_MAX; i++)
        {
            item = &model->items[resource->firstItem + i];

            if (!item->isHeard || !modelIsKeptType(model, item))
                continue;

            length = ModelItem_Text(item, value, sizeof(value));
            kept = &model->remadeItems[remade->itemCount];
            Dc_memset(kept, 0, sizeof(*kept));
            kept->endpoint = resource->endpoint;
            kept->hasCluster = resource->ddf->hasCluster;
            kept->cluster = resource->ddf->cluster;
            kept->timestampS = item->changedAtS;
            (void)DC_TEXT_SET(kept->name, DcAtoms_Text(model->atoms, item->ddf->name));
            (void)DC_TEXT_SET(kept->value, DcStr_Make(value, length));
            remade->itemCount++;
        }
    }
}

/* The DDF asked again, as legacy's REventDDFReload asks it when the OTA version of a device
   with a DDF changed: another chosen, its resources are made again from it, its groups kept. */
static void modelRematch(Model *model, ModelDevice *device, uint32_t nowMs)
{
    int hadChoice = device->ddf.hasChoice;
    uint32_t chosen = device->ddf.chosen;
    int isKept;

    if (device->resourceCount == 0)
        return;

    modelMatch(model, device);

    if (device->ddf.hasChoice == hadChoice && device->ddf.chosen == chosen)
        return;

    isKept = Model_Keep(model, device, &model->remade);

    if (isKept)
        modelCarryItems(model, device, &model->remade);

    modelReleaseResources(model, device);
    model->stats.ddfsRematched++;

    if (isKept)
        modelMakeResources(model, device, &model->remade, nowMs);
    else
        modelMakeResources(model, device, 0, nowMs);

    modelBindStart(model, device, nowMs);
}

/* An OTA version from the device: told and kept once in a run, and when it changed the DDF
   asked again. */
static void modelTakeOtaVersion(Model *model, ModelDevice *device, uint8_t endpoint, uint32_t version,
                                uint32_t nowMs)
{
    int isChanged = device->otaVersion != version;

    if (!isChanged && device->otaVersionEndpoint != 0)
        return;

    device->otaVersion = version;
    device->otaVersionEndpoint = endpoint;
    modelTell(model, MODEL_EVENT_OTA_VERSION, device, device->ieee);

    if (isChanged)
        modelRematch(model, device, nowMs);
}

/* The device's OTA version from the frames that carry it, as legacy's de_otau takes it: a
   Query Next Image Request, which is answered, or a Read Attributes Response of its current
   file version; a version of 0 is none. 1 when the frame was one of them. */
static int modelOtaFrame(Model *model, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    ModelZclRecord records[MODEL_ZCL_RECORD_MAX];
    ModelZclHeader header;
    const uint8_t *payload;
    uint32_t length;
    uint32_t count = 0;
    uint32_t version = 0;
    uint32_t i;

    if (indication->profileId == MODEL_PROFILE_ZDP || indication->clusterId != MODEL_CLUSTER_OTA ||
        ModelZcl_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK)
        return 0;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    if ((header.frameControl & (MODEL_ZCL_FC_CLUSTER | MODEL_ZCL_FC_SERVER_TO_CLIENT)) == MODEL_ZCL_FC_CLUSTER &&
        header.command == MODEL_OTA_QUERY_NEXT_IMAGE)
    {
        /* field control, manufacturer, image type, file version, and a hardware version when the field says so */
        if (length == 9 || length == 11)
            modelOtaAnswer(model, device, indication, header.sequence, (uint16_t)modelLittleEndian(payload + 1, 2));

        if (length >= 9 && ((payload[0] & 0x01) == 0 || length >= 11))
            version = (uint32_t)modelLittleEndian(payload + 5, 4);
    }
    else if ((header.frameControl & MODEL_ZCL_FC_CLUSTER) == 0 && header.command == MODEL_ZCL_READ_ATTRIBUTES_RESPONSE &&
             ModelZcl_ParseReadResponse(payload, length, records, MODEL_ZCL_RECORD_MAX, &count) == DC_OK)
    {
        for (i = 0; i < count; i++)
        {
            if (records[i].attributeId == MODEL_OTA_ATTR_FILE_VERSION && records[i].status == 0 &&
                records[i].type == MODEL_ZCL_TYPE_UINT32 && records[i].length == 4)
                version = (uint32_t)modelLittleEndian(records[i].value, 4);
        }
    }
    else
    {
        return 0;
    }

    if (version != 0)
        modelTakeOtaVersion(model, device, indication->srcEndpoint, version, nowMs);

    return 1;
}

void Model_OnIndication(Model *model, const NetDataIndication *indication, uint32_t nowMs)
{
    ModelDevice *device = modelByAddress(model, indication->srcAddress);
    InterviewEvent event;
    int isAnswer = 0;
    int isOta;
    int isAwake;

    if (!device && indication->srcAddrMode == NET_ADDR_MODE_IEEE)
        device = modelHeard(model, indication->srcAddress, indication->srcExtAddress);

    if (!device)
    {
        model->stats.indicationsUnknown++;
        return;
    }

    device->framesIn++;
    modelAwake(model, device, nowMs);
    modelReadHeard(model, device, 0, nowMs);
    Dc_memset(&event, 0, sizeof(event));
    event.type = INTERVIEW_EV_ANSWER;
    event.nowMs = nowMs;
    event.step = device->interview.step;

    /* a device profile answer is a response cluster (0x8000 set); Basic's is no device profile frame */
    if (modelIsRunning(device) && indication->clusterId == device->awaitedCluster)
    {
        if (indication->profileId == MODEL_PROFILE_ZDP && (device->awaitedCluster & MODEL_ZDP_RESPONSE) != 0)
            isAnswer = modelReadZdp(model, device, indication, &event);
        else if (indication->profileId != MODEL_PROFILE_ZDP && device->interview.state == INTERVIEW_READ)
            isAnswer = modelReadMatchItem(model, device, indication, &event);
        else if (indication->profileId != MODEL_PROFILE_ZDP && device->awaitedCluster == MODEL_CLUSTER_BASIC)
            isAnswer = modelReadBasic(model, device, indication, &event);
    }

    isOta = modelOtaFrame(model, device, indication, nowMs);

    if (!isAnswer && device->resourceCount == 0)
    {
        if (!isOta)
            model->stats.answersUnmatched++;

        return;
    }

    if (isAnswer)
        modelHandle(model, device, &event);

    if (!isAnswer && ModelBind_IsRunning(&device->bind))
        (void)modelBindAnswer(model, device, indication, nowMs);

    isAwake = ModelParse_Indication(model, device, indication, nowMs);

    if (!isAnswer)
        modelReadAnswer(model, device, indication, nowMs);

    /* a request's verdicts: the device's answer to its write, and the values it set */
    modelChangeAnswer(model, device, indication, nowMs);
    modelChangeHeard(model, device, nowMs);

    /* a device heard is awake: a round due while its receiver slept starts now */
    modelBindTell(model, device, MODEL_BIND_EV_AWAKE, nowMs);

    /* heard, it may be sent to: a sleeper's request goes now, before its reads */
    modelChangeTurn(model, device, nowMs);

    /* legacy's awake for reads: an item marked awake set, or Power Configuration's frame */
    if (isAwake || (indication->profileId == MODEL_PROFILE_HA && indication->clusterId == MODEL_CLUSTER_POWER_CONFIG))
        modelReadHeard(model, device, 1, nowMs);
}

void Model_OnPolled(Model *model, const NetPolled *polled, uint32_t nowMs)
{
    ModelDevice *device = modelByAddress(model, polled->networkAddress);

    if (!device)
        device = modelHeard(model, polled->networkAddress, polled->ieee);

    if (!device)
    {
        model->stats.pollsUnknown++;
        return;
    }

    model->stats.polls++;

    if (!device->isPolled)
    {
        device->isPolled = 1;
        modelTell(model, MODEL_EVENT_POLLED, device, device->ieee);
    }

    modelAwake(model, device, nowMs);
    modelBindTell(model, device, MODEL_BIND_EV_AWAKE, nowMs);
    modelChangeTurn(model, device, nowMs);
    modelReadHeard(model, device, 1, nowMs);
}

static void modelBindConfirm(Model *model, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs)
{
    ModelBindEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = device->bind.step;

    /* one of an older step is handed on as one, for the round to count */
    if (!modelTagIsStep(confirm->tag, device->bind.step))
        event.step = device->bind.step + 1;

    event.type = MODEL_BIND_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = MODEL_BIND_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE)
        event.type = MODEL_BIND_EV_BUSY;

    modelBindHandle(model, device, &event);
}

void Model_OnConfirm(Model *model, const NetDataConfirm *confirm, uint32_t nowMs)
{
    uint32_t index = (uint32_t)(confirm->tag >> 9);
    uint32_t kind = (uint32_t)(confirm->tag >> 7) & 3u;
    int isAnswer = index == MODEL_TAG_ANSWER;
    ModelDevice *device;
    InterviewEvent event;

    if (isAnswer)
        index = (uint32_t)(confirm->tag & MODEL_TAG_STEP_MASK) + 1;

    /* every confirm is of a request the model sent */
    if (model->requestsOut > 0)
        model->requestsOut--;

    if (index == 0 || index > MODEL_DEVICE_MAX || !model->devices[index - 1].isUsed)
    {
        model->stats.confirmsUnmatched++;
        return;
    }

    device = &model->devices[index - 1];

    /* sent, well or not; one the network never sent is no frame of it */
    if (confirm->status == NET_CONFIRM_SUCCESS)
        device->framesOut++;
    else if (confirm->status == NET_CONFIRM_FAILED || confirm->status == NET_CONFIRM_TIMEOUT)
    {
        device->framesOut++;
        device->framesFailed++;
    }

    /* legacy's idle state: more than MaxIdleApsConfirmErrors failed in a row, and the
       device is not reachable; any confirm that went well starts the count again */
    if (confirm->status == NET_CONFIRM_SUCCESS)
        device->confirmsFailed = 0;
    else if (confirm->status == NET_CONFIRM_FAILED || confirm->status == NET_CONFIRM_TIMEOUT)
        device->confirmsFailed++;

    if (device->confirmsFailed > MODEL_UNREACHABLE_AFTER && !device->isUnreachable)
    {
        device->isUnreachable = 1;
        device->confirmsFailed = 0;
        model->stats.devicesUnreachable++;
        modelTell(model, MODEL_EVENT_UNREACHABLE, device, device->ieee);
    }

    if (isAnswer)
        return;

    if (kind == MODEL_TAG_BIND)
    {
        modelBindConfirm(model, device, confirm, nowMs);
        return;
    }

    if (kind == MODEL_TAG_READ)
    {
        modelReadConfirm(model, device, confirm, nowMs);
        return;
    }

    if (kind == MODEL_TAG_CHANGE)
    {
        modelChangeConfirm(model, device, confirm, nowMs);
        return;
    }

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = device->interview.step;

    /* a confirm of an older step is handed on as one, for the interview to count */
    if (!modelTagIsStep(confirm->tag, device->interview.step))
        event.step = device->interview.step + 1;

    event.type = INTERVIEW_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = INTERVIEW_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE)
        event.type = INTERVIEW_EV_BUSY;

    modelHandle(model, device, &event);
}

void Model_OnLeft(Model *model, const NetLeft *left, uint32_t nowMs)
{
    ModelDevice *device = modelByIeee(model, left->ieee);

    /* one that comes back keeps what is known of it; a parent's report is informative only */
    if (!device || left->rejoin || left->reported)
        return;

    if (modelIsRunning(device))
        model->running--;

    /* still known for the rest of the run, as legacy's core keeps the node: a binding to a
       light that was reset is not removed before it rejoins */
    modelLearn(model, device->ieee);
    modelReleaseResources(model, device);
    Dc_memset(device, 0, sizeof(*device));
    modelStartWaiting(model, nowMs);
}

void Model_OnAddress(Model *model, const NetAddressChange *address)
{
    ModelDevice *device = modelByIeee(model, address->ieee);

    /* a node the network learnt is known, whether or not the table holds it */
    if (!device && address->reason != NET_ADDRESS_CONFLICT)
        modelLearn(model, address->ieee);

    if (!device || address->reason == NET_ADDRESS_CONFLICT || device->networkAddress == address->networkAddress)
        return;

    device->networkAddress = address->networkAddress;
    modelTell(model, MODEL_EVENT_ADDRESS, device, device->ieee);
}

/* A kept device's descriptors and names, as its interview would have left them. */

static void modelTakeKept(Model *model, ModelDevice *device, const ModelKeptDevice *kept)
{
    uint32_t i;

    device->networkAddress = kept->networkAddress;
    device->isKept = 1;
    device->hasNodeDesc = kept->hasNodeDesc;
    Dc_memcpy(device->nodeDesc, kept->nodeDesc, MODEL_NODE_DESC_LEN);

    /* the node descriptor's MAC capability flags (Figure 2-34), as the announcement carries them */
    if (kept->hasNodeDesc)
        device->capability = kept->nodeDesc[2];

    device->simpleCount = kept->simpleCount;
    device->endpointCount = kept->simpleCount;

    for (i = 0; i < kept->simpleCount; i++)
    {
        device->simple[i] = kept->simple[i];
        device->endpoints[i] = kept->simple[i].endpoint;

        if (device->basicEndpoint == 0 && modelServesBasic(&kept->simple[i]))
            device->basicEndpoint = kept->simple[i].endpoint;
    }

    /* trimmed as Basic's are: p4 kept names untrimmed before 2026-11-16, legacy never did */
    device->manufacturer = modelName(model, ModelItem_Trimmed(DC_TEXT_GET(kept->manufacturer)));
    device->model = modelName(model, ModelItem_Trimmed(DC_TEXT_GET(kept->model)));
    device->otaVersion = kept->otaVersion;
    device->zoneType = kept->zoneType;
    device->hasZoneType = kept->zoneType != 0;
}

void Model_Restore(Model *model, const ModelKeptDevice *kept, uint32_t count, uint32_t nowMs)
{
    ModelDevice *device;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (modelByIeee(model, kept[i].ieee))
        {
            model->stats.devicesKeptHeard++;
            continue;
        }

        device = modelAdd(model, kept[i].ieee);

        if (!device)
        {
            model->stats.tableRefused++;
            model->isNodeMissed = 1;
            modelTell(model, MODEL_EVENT_TABLE_FULL, 0, kept[i].ieee);
            continue;
        }

        modelTakeKept(model, device, &kept[i]);
        model->stats.devicesRestored++;

        /* without them it is interviewed: a receiver-on one once the network is up, a sleeper when it is heard */
        if (!device->hasNodeDesc || device->simpleCount == 0 || device->manufacturer == 0 || device->model == 0)
        {
            model->stats.devicesRestoredPart++;
            modelTell(model, MODEL_EVENT_RESTORED, device, device->ieee);
            continue;
        }

        Interview_Restore(&device->interview);
        modelMatch(model, device);
        modelTell(model, MODEL_EVENT_RESTORED, device, device->ieee);

        if (device->isMatched)
            modelMakeResources(model, device, &kept[i], nowMs);

        modelBindStart(model, device, nowMs);
    }
}

void Model_RestoreNodes(Model *model, const uint64_t *ieees, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (!modelByIeee(model, ieees[i]))
            modelLearn(model, ieees[i]);
    }
}

void Model_KnowAllNodes(Model *model)
{
    model->isNodesListed = 1;
}

void Model_RestoreGroups(Model *model, const ModelGroup *groups, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
        (void)ModelGroups_Add(&model->groups, &groups[i]);
}

int Model_Keep(const Model *model, const ModelDevice *device, ModelKeptDevice *out)
{
    const ModelResource *resource;
    const ModelItem *item;
    uint32_t i;
    uint32_t j;

    if (!device->isUsed || device->interview.state != INTERVIEW_DONE || !device->hasNodeDesc)
        return 0;

    Dc_memset(out, 0, sizeof(*out));
    out->ieee = device->ieee;
    out->networkAddress = device->networkAddress;
    out->hasNodeDesc = 1;
    Dc_memcpy(out->nodeDesc, device->nodeDesc, MODEL_NODE_DESC_LEN);
    out->simpleCount = device->simpleCount;

    for (i = 0; i < device->simpleCount; i++)
        out->simple[i] = device->simple[i];

    (void)DC_TEXT_SET(out->manufacturer, DcAtoms_Text(model->atoms, device->manufacturer));
    (void)DC_TEXT_SET(out->model, DcAtoms_Text(model->atoms, device->model));
    out->otaVersion = device->otaVersion;
    out->otaVersionEndpoint = device->otaVersionEndpoint;
    out->zoneType = device->zoneType;
    out->zoneTypeEndpoint = device->zoneTypeEndpoint;

    for (i = 0; i < device->resourceCount && i < MODEL_KEEP_SUB_MAX; i++)
    {
        resource = &model->resources[device->firstResource + i];
        out->subs[i].endpoint = resource->endpoint;
        out->subs[i].hasCluster = resource->ddf->hasCluster;
        out->subs[i].cluster = resource->ddf->cluster;
        out->subCount++;

        for (j = 0; j < resource->itemCount; j++)
        {
            item = &model->items[resource->firstItem + j];

            /* a text too long for the list was never allocated, and is not kept */
            if (item->ddf->name == model->names.configGroup && item->isSet && item->type == MODEL_ITEM_STRING)
                (void)DC_TEXT_SET(out->subs[i].configGroup, DC_TEXT_GET(item->text));
        }
    }

    out->groupCount = ModelGroups_OfDevice(&model->groups, device->ieee, out->groups, MODEL_KEEP_GROUPS_MAX);
    return 1;
}

void Model_SetWallClock(Model *model, uint64_t wallMs)
{
    model->wallMs = wallMs;
}

uint32_t Model_StoreItems(Model *model, ModelDevice *device, int isFlush, ModelKeptItems *out)
{
    const ModelResource *resource;
    ModelKeptItem *kept;
    ModelItem *item;
    char value[MODEL_KEEP_ITEM_VALUE_MAX];
    uint32_t length;
    uint32_t r;
    uint32_t i;

    out->ieee = device->ieee;
    out->count = 0;

    for (r = 0; r < device->resourceCount; r++)
    {
        resource = &model->resources[device->firstResource + r];

        for (i = 0; i < resource->itemCount; i++)
        {
            item = &model->items[resource->firstItem + i];

            if (!item->isStoreDue || !modelIsKeptType(model, item))
                continue;

            /* its row holds the same: legacy would write its time again after the delay, p4 does not */
            if (item->hasStored && !item->isChangedSinceKept)
            {
                item->isStoreDue = 0;
                continue;
            }

            /* a changed state/ item waits until it changes after its delay, as legacy's does */
            if (!isFlush && item->hasStored && DcAtoms_Text(model->atoms, item->ddf->name).text[0] == 's' &&
                item->changedAtS - item->storedAtS < modelStoreDelayS(item))
                continue;

            if (out->count >= MODEL_KEEP_ITEMS_WRITE_MAX)
                return out->count;

            length = ModelItem_Text(item, value, sizeof(value));
            kept = &out->items[out->count];
            Dc_memset(kept, 0, sizeof(*kept));
            kept->endpoint = resource->endpoint;
            kept->hasCluster = resource->ddf->hasCluster;
            kept->cluster = resource->ddf->cluster;
            kept->timestampS = item->changedAtS;
            (void)DC_TEXT_SET(kept->name, DcAtoms_Text(model->atoms, item->ddf->name));
            (void)DC_TEXT_SET(kept->value, DcStr_Make(value, length));
            out->count++;
            item->isStoreDue = 0;
            item->isChangedSinceKept = 0;
            item->hasStored = 1;
            item->storedAtS = item->changedAtS;
            model->stats.itemsStored++;
        }
    }

    return out->count;
}

void Model_Turn(Model *model, uint32_t nowMs)
{
    ModelReadEvent readEvent;
    InterviewEvent event;
    ModelDevice *device;
    uint32_t atMs;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        if (device->isUsed && ModelBind_Deadline(&device->bind, &atMs) && modelIsDue(atMs, nowMs))
            modelBindTell(model, device, MODEL_BIND_EV_DEADLINE, nowMs);

        if (device->isUsed && ModelRead_Deadline(&device->read, &atMs) && modelIsDue(atMs, nowMs))
        {
            Dc_memset(&readEvent, 0, sizeof(readEvent));
            readEvent.type = MODEL_READ_EV_DEADLINE;
            readEvent.nowMs = nowMs;
            modelReadHandle(model, device, &readEvent);
        }

        if (!device->isUsed || !Interview_Deadline(&device->interview, &atMs) || !modelIsDue(atMs, nowMs))
            continue;

        Dc_memset(&event, 0, sizeof(event));
        event.type = INTERVIEW_EV_DEADLINE;
        event.nowMs = nowMs;
        event.step = device->interview.step;
        modelHandle(model, device, &event);
    }

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        ModelRequest *request = &model->requests[i];

        if (request->id != 0 && ModelChange_Deadline(&request->change, &atMs) && modelIsDue(atMs, nowMs))
            modelChangeEvent(model, request, MODEL_CHANGE_EV_DEADLINE, nowMs);
    }

    /* a user waits for a request, not for a read: requests are sent first */
    modelChangeTick(model, nowMs);
    modelReadTick(model, nowMs);
}

int Model_NextDeadline(const Model *model, uint32_t nowMs, uint32_t *atMs)
{
    uint32_t earliest = 0;
    uint32_t deadline;
    int hasOne = 0;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && ModelBind_Deadline(&model->devices[i].bind, &deadline))
        {
            if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
                earliest = deadline;

            hasOne = 1;
        }

        if (model->devices[i].isUsed && ModelRead_Deadline(&model->devices[i].read, &deadline))
        {
            if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
                earliest = deadline;

            hasOne = 1;
        }

        if (!model->devices[i].isUsed || !Interview_Deadline(&model->devices[i].interview, &deadline))
            continue;

        if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
            earliest = deadline;

        hasOne = 1;
    }

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id == 0 || !ModelChange_Deadline(&model->requests[i].change, &deadline))
            continue;

        if (!hasOne || (int32_t)(deadline - nowMs) < (int32_t)(earliest - nowMs))
            earliest = deadline;

        hasOne = 1;
    }

    if (model->hasReadTick && (!hasOne || (int32_t)(model->readAtMs - nowMs) < (int32_t)(earliest - nowMs)))
    {
        earliest = model->readAtMs;
        hasOne = 1;
    }

    if (hasOne)
        *atMs = earliest;

    return hasOne;
}

const ModelDevice *Model_DeviceOf(const Model *model, uint64_t ieee)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].ieee == ieee)
            return &model->devices[i];
    }

    return 0;
}

const ModelItem *Model_ItemOf(const Model *model, const ModelDevice *device, uint32_t resource, const char *name)
{
    const ModelResource *r;
    DcAtom atom;
    uint32_t i;

    /* a name no DDF has is no atom, and none is made for it */
    if (DcAtoms_Find(model->atoms, DcStr_Bounded(name, DC_ATOM_LENGTH_MAX + 1), &atom) != DC_OK || atom == 0)
        return 0;

    if (resource >= device->resourceCount)
        return 0;

    r = &model->resources[device->firstResource + resource];

    for (i = 0; i < r->itemCount; i++)
    {
        if (model->items[r->firstItem + i].ddf->name == atom)
            return &model->items[r->firstItem + i];
    }

    return 0;
}

uint32_t Model_Request(Model *model, uint64_t ieee, uint32_t resource, const ModelTarget *targets, uint32_t count,
                       uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused)
{
    ModelAsk ask;

    Dc_memset(&ask, 0, sizeof(ask));
    ask.targets = targets;
    ask.count = count;
    return modelRequestMake(model, ieee, resource, &ask, nowMs, refusal, refused);
}

uint32_t Model_RequestCommands(Model *model, uint64_t ieee, uint32_t resource, const ModelCommandIn *commands,
                               uint32_t count, uint32_t nowMs, ModelRefusal *refusal, uint32_t *refused)
{
    ModelAsk ask;

    Dc_memset(&ask, 0, sizeof(ask));
    ask.commands = commands;
    ask.count = count;
    return modelRequestMake(model, ieee, resource, &ask, nowMs, refusal, refused);
}

const ModelRequest *Model_RequestOf(const Model *model, uint32_t id)
{
    uint32_t i;

    for (i = 0; id != 0 && i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id == id)
            return &model->requests[i];
    }

    return 0;
}

DcStatus Model_Cancel(Model *model, uint32_t id, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; id != 0 && i < MODEL_REQUEST_MAX; i++)
    {
        if (model->requests[i].id == id)
        {
            modelChangeEnd(model, &model->requests[i], MODEL_CHANGE_CANCELLED, nowMs);
            return DC_OK;
        }
    }

    return DC_ERR_NOT_FOUND;
}
