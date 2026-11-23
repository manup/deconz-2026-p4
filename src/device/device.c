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

/* a device's slot fits a request's tag */
typedef char deviceTagFits[1 - 2 * (MODEL_DEVICE_MAX > DEVICE_TAG_DEVICE_MAX)];

#define DEVICE_CLUSTER_POWER_CONFIG 0x0001

/* Time passed deadline at nowMs, across the wrap of a 32-bit millisecond clock. */
int Device_IsDue(uint32_t deadlineMs, uint32_t nowMs)
{
    return (int32_t)(nowMs - deadlineMs) >= 0;
}

/* The request to the network, counted while its confirm is out, as legacy counts its
   unconfirmed APS requests. */
/* The next ZCL sequence number of a read or a request's frame. */
uint8_t Device_NextSequence(Model *model)
{
    model->zclSequence++;
    return model->zclSequence;
}

DcStatus Device_Send(Model *model, const NetDataRequest *request)
{
    if (!model->sink.request || model->sink.request(model->sink.context, request) != DC_OK)
        return DC_ERR_NO_SPACE;

    model->requestsOut++;
    return DC_OK;
}

static int modelIsRunning(const ModelDevice *device)
{
    uint32_t atMs;

    return Interview_Deadline(&device->interview, &atMs);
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
void Device_Learn(Model *model, uint64_t ieee)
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
uint8_t Device_UnknownMask(Model *model, const ZdpCodecBindTable *table)
{
    const ZdpCodecBindRecord *record;
    uint8_t mask = 0;
    uint32_t i;

    if (!model->isNodesListed || model->isNodeMissed)
        return 0;

    for (i = 0; i < table->recordCount && i < 8; i++)
    {
        record = &table->records[i];

        if (record->dstMode == ZDP_CODEC_BIND_IEEE && record->dstIeee != model->coordinator &&
            !Model_ByIeee(model, record->dstIeee) && !modelIsLearned(model, record->dstIeee))
            mask = (uint8_t)(mask | (1u << i));
    }

    return mask;
}

/* A device's resources and items out of the pools, the later ones moved down. */
void Device_ReleaseResources(Model *model, ModelDevice *device)
{
    uint32_t first = device->firstResource;
    uint32_t count = device->resourceCount;
    uint32_t firstItem;
    uint32_t items = 0;
    uint32_t i;

    if (count == 0)
        return;

    DeviceRequest_EndAll(model, device, MODEL_CHANGE_GONE, 0);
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

    if (model->visiting == Model_IndexOf(model, device) + 1)
        model->visiting = 0;
}

uint64_t Device_LittleEndian(const uint8_t *value, uint32_t length)
{
    uint64_t n = 0;
    uint32_t i;

    for (i = length; i > 0; i--)
        n = (n << 8) | value[i - 1];

    return n;
}

void Device_SetCommands(Model *model, const DdfGeneric *generic)
{
    model->generic = generic;
}

void Device_SetDdf(Model *model, const DdfIndex *ddf, uint32_t statusMask)
{
    model->ddf = ddf;
    model->ddfStatusMask = statusMask;
}

void Device_OnState(Model *model, const NetInfo *info, uint32_t nowMs)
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
            DeviceRequest_Event(model, request, MODEL_CHANGE_EV_NOT_SENT, nowMs);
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
            DeviceBind_Start(model, &model->devices[i], nowMs);
    }

    /* a kept device not interviewed whole, as legacy's init state asks one its core can reach */
    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        ModelDevice *device = &model->devices[i];

        if (device->isUsed && device->isKept && device->interview.state == INTERVIEW_IDLE &&
            (device->capability & MODEL_CAPABILITY_RX_ON) != 0)
            DeviceInterview_Start(model, device, nowMs);
    }
}

void Device_OnJoined(Model *model, const NetJoined *joined, uint32_t nowMs)
{
    ModelDevice *device = Model_ByIeee(model, joined->ieee);
    ModelDevice *other = Model_ByAddress(model, joined->networkAddress);

    /* an address another device held is now this one's */
    if (other && other != device)
        other->networkAddress = 0xffff;

    if (!device)
    {
        device = Model_Add(model, joined->ieee);

        if (!device)
        {
            model->stats.tableRefused++;
            model->isNodeMissed = 1;
            Model_Tell(model, MODEL_EVENT_TABLE_FULL, 0, joined->ieee);
            return;
        }

        device->networkAddress = joined->networkAddress;
        device->capability = joined->capability;
        device->isAnnounced = 1;
        device->isHeard = 1;
        Model_Tell(model, MODEL_EVENT_ADDED, device, device->ieee);
        DeviceInterview_Start(model, device, nowMs);
        return;
    }

    device->networkAddress = joined->networkAddress;
    device->capability = joined->capability;
    device->isAnnounced = 1;
    device->isHeard = 1;
    Model_Tell(model, MODEL_EVENT_ANNOUNCED, device, device->ieee);
    DeviceInterview_Start(model, device, nowMs);

    /* as legacy's device starts over at an announcement: its bindings checked afresh, every report read back */
    if (device->resourceCount > 0)
        DeviceBind_Start(model, device, nowMs);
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

    device = Model_ByIeee(model, ieee);

    if (device)
    {
        device->networkAddress = address;
        Model_Tell(model, MODEL_EVENT_ADDRESS, device, ieee);
        return device;
    }

    device = Model_Add(model, ieee);

    if (!device)
    {
        model->stats.tableRefused++;
        model->isNodeMissed = 1;
        return 0;
    }

    device->networkAddress = address;
    model->stats.devicesHeard++;
    Model_Tell(model, MODEL_EVENT_HEARD, device, ieee);
    return device;
}

/* Heard, so awake: one not interviewed yet, or whose interview failed, is asked now, as legacy's init
   state asks on an awake event. */
static void modelAwake(Model *model, ModelDevice *device, uint32_t nowMs)
{
    device->isHeard = 1;
    device->heardMs = nowMs;

    if (device->interview.state == INTERVIEW_IDLE || device->interview.state == INTERVIEW_FAILED)
        DeviceInterview_Start(model, device, nowMs);
}

void Device_OnIndication(Model *model, const NetDataIndication *indication, uint32_t nowMs)
{
    ModelDevice *device = Model_ByAddress(model, indication->srcAddress);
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
    DeviceRead_Heard(model, device, 0, nowMs);
    Dc_memset(&event, 0, sizeof(event));
    event.type = INTERVIEW_EV_ANSWER;
    event.nowMs = nowMs;
    event.step = device->interview.step;

    /* a device profile answer is a response cluster (0x8000 set); Basic's is no device profile frame */
    if (modelIsRunning(device) && indication->clusterId == device->awaitedCluster)
    {
        if (indication->profileId == DEVICE_PROFILE_ZDP && (device->awaitedCluster & DEVICE_ZDP_RESPONSE) != 0)
            isAnswer = DeviceInterview_ReadZdp(model, device, indication, &event);
        else if (indication->profileId != DEVICE_PROFILE_ZDP && device->interview.state == INTERVIEW_READ)
            isAnswer = DeviceMatch_ReadItem(model, device, indication, &event);
        else if (indication->profileId != DEVICE_PROFILE_ZDP && device->awaitedCluster == DEVICE_CLUSTER_BASIC)
            isAnswer = DeviceInterview_ReadBasic(model, device, indication, &event);
    }

    isOta = DeviceMatch_OtaFrame(model, device, indication, nowMs);

    if (!isAnswer && device->resourceCount == 0)
    {
        if (!isOta)
            model->stats.answersUnmatched++;

        return;
    }

    if (isAnswer)
        DeviceInterview_Handle(model, device, &event);

    if (!isAnswer && ModelBind_IsRunning(&device->bind))
        (void)DeviceBind_Answer(model, device, indication, nowMs);

    isAwake = DeviceParse_Indication(model, device, indication, nowMs);

    if (!isAnswer)
        DeviceRead_Answer(model, device, indication, nowMs);

    /* a request's verdicts: the device's answer to its write, and the values it set */
    DeviceRequest_Answer(model, device, indication, nowMs);
    DeviceRequest_Heard(model, device, nowMs);

    /* a device heard is awake: a round due while its receiver slept starts now */
    DeviceBind_Tell(model, device, MODEL_BIND_EV_AWAKE, nowMs);

    /* heard, it may be sent to: a sleeper's request goes now, before its reads */
    DeviceRequest_Turn(model, device, nowMs);

    /* legacy's awake for reads: an item marked awake set, or Power Configuration's frame */
    if (isAwake || (indication->profileId == DEVICE_PROFILE_HA && indication->clusterId == DEVICE_CLUSTER_POWER_CONFIG))
        DeviceRead_Heard(model, device, 1, nowMs);
}

void Device_OnPolled(Model *model, const NetPolled *polled, uint32_t nowMs)
{
    ModelDevice *device = Model_ByAddress(model, polled->networkAddress);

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
        Model_Tell(model, MODEL_EVENT_POLLED, device, device->ieee);
    }

    modelAwake(model, device, nowMs);
    DeviceBind_Tell(model, device, MODEL_BIND_EV_AWAKE, nowMs);
    DeviceRequest_Turn(model, device, nowMs);
    DeviceRead_Heard(model, device, 1, nowMs);
}

void Device_OnConfirm(Model *model, const NetDataConfirm *confirm, uint32_t nowMs)
{
    DeviceTagParts tag;
    ModelDevice *device;
    InterviewEvent event;

    DeviceTag_Read(confirm->tag, &tag);

    /* every confirm is of a request the model sent */
    if (model->requestsOut > 0)
        model->requestsOut--;

    if (tag.slot == 0 || tag.slot > MODEL_DEVICE_MAX || !model->devices[tag.slot - 1].isUsed)
    {
        model->stats.confirmsUnmatched++;
        return;
    }

    device = &model->devices[tag.slot - 1];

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
        Model_Tell(model, MODEL_EVENT_UNREACHABLE, device, device->ieee);
    }

    if (tag.isAnswer)
        return;

    if (tag.kind == DEVICE_TAG_BIND)
    {
        DeviceBind_Confirm(model, device, confirm, nowMs);
        return;
    }

    if (tag.kind == DEVICE_TAG_READ)
    {
        DeviceRead_Confirm(model, device, confirm, nowMs);
        return;
    }

    if (tag.kind == DEVICE_TAG_CHANGE)
    {
        DeviceRequest_Confirm(model, device, confirm, nowMs);
        return;
    }

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = device->interview.step;

    /* a confirm of an older step is handed on as one, for the interview to count */
    if (!DeviceTag_IsStep(confirm->tag, device->interview.step))
        event.step = device->interview.step + 1;

    event.type = INTERVIEW_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = INTERVIEW_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE)
        event.type = INTERVIEW_EV_BUSY;

    DeviceInterview_Handle(model, device, &event);
}

void Device_OnLeft(Model *model, const NetLeft *left, uint32_t nowMs)
{
    ModelDevice *device = Model_ByIeee(model, left->ieee);

    /* one that comes back keeps what is known of it; a parent's report is informative only */
    if (!device || left->rejoin || left->reported)
        return;

    if (modelIsRunning(device))
        model->running--;

    /* still known for the rest of the run, as legacy's core keeps the node: a binding to a
       light that was reset is not removed before it rejoins */
    Device_Learn(model, device->ieee);
    Device_ReleaseResources(model, device);
    Dc_memset(device, 0, sizeof(*device));
    DeviceInterview_StartWaiting(model, nowMs);
}

void Device_OnAddress(Model *model, const NetAddressChange *address)
{
    ModelDevice *device = Model_ByIeee(model, address->ieee);

    /* a node the network learnt is known, whether or not the table holds it */
    if (!device && address->reason != NET_ADDRESS_CONFLICT)
        Device_Learn(model, address->ieee);

    if (!device || address->reason == NET_ADDRESS_CONFLICT || device->networkAddress == address->networkAddress)
        return;

    device->networkAddress = address->networkAddress;
    Model_Tell(model, MODEL_EVENT_ADDRESS, device, device->ieee);
}

void Device_Turn(Model *model, uint32_t nowMs)
{
    ModelReadEvent readEvent;
    InterviewEvent event;
    ModelDevice *device;
    uint32_t atMs;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        device = &model->devices[i];

        if (device->isUsed && ModelBind_Deadline(&device->bind, &atMs) && Device_IsDue(atMs, nowMs))
            DeviceBind_Tell(model, device, MODEL_BIND_EV_DEADLINE, nowMs);

        if (device->isUsed && ModelRead_Deadline(&device->read, &atMs) && Device_IsDue(atMs, nowMs))
        {
            Dc_memset(&readEvent, 0, sizeof(readEvent));
            readEvent.type = MODEL_READ_EV_DEADLINE;
            readEvent.nowMs = nowMs;
            DeviceRead_Handle(model, device, &readEvent);
        }

        if (!device->isUsed || !Interview_Deadline(&device->interview, &atMs) || !Device_IsDue(atMs, nowMs))
            continue;

        Dc_memset(&event, 0, sizeof(event));
        event.type = INTERVIEW_EV_DEADLINE;
        event.nowMs = nowMs;
        event.step = device->interview.step;
        DeviceInterview_Handle(model, device, &event);
    }

    for (i = 0; i < MODEL_REQUEST_MAX; i++)
    {
        ModelRequest *request = &model->requests[i];

        if (request->id != 0 && ModelChange_Deadline(&request->change, &atMs) && Device_IsDue(atMs, nowMs))
            DeviceRequest_Event(model, request, MODEL_CHANGE_EV_DEADLINE, nowMs);
    }

    /* a user waits for a request, not for a read: requests are sent first */
    DeviceRequest_Tick(model, nowMs);
    DeviceRead_Tick(model, nowMs);
}

int Device_NextDeadline(const Model *model, uint32_t nowMs, uint32_t *atMs)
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

void Device_RestoreNodes(Model *model, const uint64_t *ieees, uint32_t count)
{
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (!Model_ByIeee(model, ieees[i]))
            Device_Learn(model, ieees[i]);
    }
}

void Device_KnowAllNodes(Model *model)
{
    model->isNodesListed = 1;
}
