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

#define DEVICE_ATTR_MANUFACTURER 0x0004
#define DEVICE_ATTR_MODEL 0x0005
static const uint16_t s_basicAttributes[] = { DEVICE_ATTR_MANUFACTURER, DEVICE_ATTR_MODEL };

/* The request an action names, on its way to the network. */
static void modelSend(Model *model, ModelDevice *device, const InterviewAction *action, uint32_t nowMs)
{
    const ModelMatchRead *read;
    NetDataRequest request;
    InterviewEvent busy;
    uint8_t sequence = (uint8_t)action->step;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = DeviceTag_Make(Model_IndexOf(model, device), DEVICE_TAG_INTERVIEW, action->step);
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.profileId = DEVICE_PROFILE_ZDP;
    request.txOptions = DEVICE_TX_ACK;

    switch (action->request)
    {
    case INTERVIEW_REQ_NODE_DESC:
        request.clusterId = ZDP_CODEC_NODE_DESC_REQ;
        request.asduLength = (uint16_t)ZdpCodec_NodeDescReq(sequence, device->networkAddress, request.asdu,
                                                            NET_ASDU_MAX);
        device->awaitedCluster = ZDP_CODEC_NODE_DESC_RSP;
        break;

    case INTERVIEW_REQ_ACTIVE_EP:
        request.clusterId = ZDP_CODEC_ACTIVE_EP_REQ;
        request.asduLength = (uint16_t)ZdpCodec_ActiveEpReq(sequence, device->networkAddress, request.asdu,
                                                            NET_ASDU_MAX);
        device->awaitedCluster = ZDP_CODEC_ACTIVE_EP_RSP;
        break;

    case INTERVIEW_REQ_SIMPLE_DESC:
        request.clusterId = ZDP_CODEC_SIMPLE_DESC_REQ;
        request.asduLength = (uint16_t)ZdpCodec_SimpleDescReq(sequence, device->networkAddress,
                                                              device->endpoints[action->endpointIndex], request.asdu,
                                                              NET_ASDU_MAX);
        device->awaitedCluster = ZDP_CODEC_SIMPLE_DESC_RSP;
        break;

    case INTERVIEW_REQ_READ:
        read = &device->matchReads[action->readIndex];
        request.dstEndpoint = read->endpoint;
        request.srcEndpoint = MODEL_ENDPOINT;
        request.profileId = DEVICE_PROFILE_HA;
        request.clusterId = read->cluster;
        request.asduLength = (uint16_t)ZclCodec_ReadItem(sequence, read->mf, &read->attribute, 1, request.asdu,
                                                         NET_ASDU_MAX);
        device->awaitedCluster = read->cluster;
        break;

    default:
        request.dstEndpoint = device->basicEndpoint;
        request.srcEndpoint = MODEL_ENDPOINT;
        request.profileId = DEVICE_PROFILE_HA;
        request.clusterId = DEVICE_CLUSTER_BASIC;
        request.asduLength = (uint16_t)ZclCodec_ReadAttributes(sequence, s_basicAttributes, 2, request.asdu,
                                                               NET_ASDU_MAX);
        device->awaitedCluster = DEVICE_CLUSTER_BASIC;
        break;
    }

    if (Device_Send(model, &request) == DC_OK)
        return;

    /* nothing left: tried again as the network's own full table would be */
    model->stats.requestsRefused++;
    Dc_memset(&busy, 0, sizeof(busy));
    busy.type = INTERVIEW_EV_BUSY;
    busy.nowMs = nowMs;
    busy.step = action->step;
    DeviceInterview_Handle(model, device, &busy);
}

static void modelFinish(Model *model, ModelDevice *device, ModelEventType type, uint32_t nowMs)
{
    model->running--;

    if (type == MODEL_EVENT_INTERVIEWED)
    {
        device->isKept = 0;
        DeviceMatch_Match(model, device);
    }

    Model_Tell(model, type, device, device->ieee);

    if (type == MODEL_EVENT_INTERVIEWED && device->isMatched)
        Model_MakeResources(model, device, 0, nowMs);

    if (type == MODEL_EVENT_INTERVIEWED)
        DeviceBind_Start(model, device, nowMs);

    DeviceInterview_StartWaiting(model, nowMs);
}

void DeviceInterview_Handle(Model *model, ModelDevice *device, const InterviewEvent *event)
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
void DeviceInterview_Start(Model *model, ModelDevice *device, uint32_t nowMs)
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
    DeviceInterview_Handle(model, device, &event);
}

void DeviceInterview_StartWaiting(Model *model, uint32_t nowMs)
{
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX && model->running < MODEL_INTERVIEWS_AT_ONCE; i++)
    {
        if (model->devices[i].isUsed && model->devices[i].isWaiting)
            DeviceInterview_Start(model, &model->devices[i], nowMs);
    }
}

int Model_ServesBasic(const ZdpSimpleDesc *desc)
{
    uint32_t i;

    for (i = 0; i < desc->inputCount; i++)
    {
        if (desc->inputClusters[i] == DEVICE_CLUSTER_BASIC)
            return 1;
    }

    return 0;
}

/* A device profile answer to the current step; 0 when it is not that answer. */
int DeviceInterview_ReadZdp(Model *model, ModelDevice *device, const NetDataIndication *indication, InterviewEvent *event)
{
    ZdpCodecHeader header;
    ZdpSimpleDesc desc;
    DcStatus status = DC_OK;
    uint32_t index = device->interview.endpointIndex;

    if (ZdpCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != (uint8_t)device->interview.step)
        return 0;

    if (header.status != ZDP_CODEC_SUCCESS)
        return 1;

    if (indication->clusterId == ZDP_CODEC_NODE_DESC_RSP)
    {
        status = ZdpCodec_ParseNodeDesc(indication->asdu, indication->asduLength, device->nodeDesc);
        device->hasNodeDesc = status == DC_OK;

        /* the node descriptor's MAC capability flags, for a device heard before it announced */
        if (device->hasNodeDesc && !device->isAnnounced)
            device->capability = device->nodeDesc[2];
    }
    else if (indication->clusterId == ZDP_CODEC_ACTIVE_EP_RSP)
    {
        status = ZdpCodec_ParseActiveEp(indication->asdu, indication->asduLength, device->endpoints,
                                        &device->endpointCount);
        event->endpointCount = device->endpointCount;
    }
    else
    {
        status = ZdpCodec_ParseSimpleDesc(indication->asdu, indication->asduLength, &desc);

        if (status == DC_OK && (index >= device->endpointCount || desc.endpoint != device->endpoints[index]))
            status = DC_ERR_INVALID;

        if (status == DC_OK)
        {
            device->simple[index] = desc;
            device->simpleCount = index + 1;
            event->servesBasic = Model_ServesBasic(&desc);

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

/* A Basic string as legacy's attr/ item takes it: Item.val = Attr.val, which trims it. */
static DcAtom modelKeepString(Model *model, const ZclCodecRecord *record)
{
    char text[ZCL_CODEC_TEXT_MAX];

    if (!ZclCodec_StringOf(record, text, sizeof(text)))
        return 0;

    return Model_Name(model, ModelItem_Trimmed(DcStr_Bounded(text, sizeof(text))));
}

/* The Read Attributes Response of the Basic step; 0 when it is not that answer. */
int DeviceInterview_ReadBasic(Model *model, ModelDevice *device, const NetDataIndication *indication,
                          InterviewEvent *event)
{
    ZclCodecRecord records[ZCL_CODEC_RECORD_MAX];
    ZclCodecHeader header;
    uint32_t count = 0;
    uint32_t i;

    if (indication->srcEndpoint != device->basicEndpoint ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        header.sequence != (uint8_t)device->interview.step || header.command != ZCL_CODEC_READ_ATTRIBUTES_RESPONSE ||
        (header.frameControl & (ZCL_CODEC_FC_CLUSTER | ZCL_CODEC_FC_MANUFACTURER)) != 0)
        return 0;

    if (ZclCodec_ParseReadResponse(indication->asdu + header.payloadOffset,
                                   indication->asduLength - header.payloadOffset, records, ZCL_CODEC_RECORD_MAX,
                                   &count) != DC_OK)
    {
        model->stats.answersMalformed++;
        return 1;
    }

    for (i = 0; i < count; i++)
    {
        if (records[i].attributeId == DEVICE_ATTR_MANUFACTURER)
            device->manufacturer = modelKeepString(model, &records[i]);
        else if (records[i].attributeId == DEVICE_ATTR_MODEL)
            device->model = modelKeepString(model, &records[i]);
    }

    /* an attribute it does not have is an answer too: Basic's step is over */
    DeviceMatch_Reads(model, device);
    event->isSuccess = 1;
    event->readCount = device->matchReadCount;
    return 1;
}

/* A kept device's descriptors and names, as its interview would have left them. */

static void modelTakeKept(Model *model, ModelDevice *device, const ModelKeptDevice *kept)
{
    uint32_t i;

    device->networkAddress = kept->networkAddress;
    device->isKept = 1;
    device->hasNodeDesc = kept->hasNodeDesc;
    Dc_memcpy(device->nodeDesc, kept->nodeDesc, ZDP_CODEC_NODE_DESC_LEN);

    /* the node descriptor's MAC capability flags (Figure 2-34), as the announcement carries them */
    if (kept->hasNodeDesc)
        device->capability = kept->nodeDesc[2];

    device->simpleCount = kept->simpleCount;
    device->endpointCount = kept->simpleCount;

    for (i = 0; i < kept->simpleCount; i++)
    {
        device->simple[i] = kept->simple[i];
        device->endpoints[i] = kept->simple[i].endpoint;

        if (device->basicEndpoint == 0 && Model_ServesBasic(&kept->simple[i]))
            device->basicEndpoint = kept->simple[i].endpoint;
    }

    /* trimmed as Basic's are: p4 kept names untrimmed before 2026-11-16, legacy never did */
    device->manufacturer = Model_Name(model, ModelItem_Trimmed(DC_TEXT_GET(kept->manufacturer)));
    device->model = Model_Name(model, ModelItem_Trimmed(DC_TEXT_GET(kept->model)));
    device->otaVersion = kept->otaVersion;
    device->zoneType = kept->zoneType;
    device->hasZoneType = kept->zoneType != 0;
}

void Device_Restore(Model *model, const ModelKeptDevice *kept, uint32_t count, uint32_t nowMs)
{
    ModelDevice *device;
    uint32_t i;

    for (i = 0; i < count; i++)
    {
        if (Model_ByIeee(model, kept[i].ieee))
        {
            model->stats.devicesKeptHeard++;
            continue;
        }

        device = Model_Add(model, kept[i].ieee);

        if (!device)
        {
            model->stats.tableRefused++;
            model->isNodeMissed = 1;
            Model_Tell(model, MODEL_EVENT_TABLE_FULL, 0, kept[i].ieee);
            continue;
        }

        modelTakeKept(model, device, &kept[i]);
        model->stats.devicesRestored++;

        /* without them it is interviewed: a receiver-on one once the network is up, a sleeper when it is heard */
        if (!device->hasNodeDesc || device->simpleCount == 0 || device->manufacturer == 0 || device->model == 0)
        {
            model->stats.devicesRestoredPart++;
            Model_Tell(model, MODEL_EVENT_RESTORED, device, device->ieee);
            continue;
        }

        Interview_Restore(&device->interview);
        DeviceMatch_Match(model, device);
        Model_Tell(model, MODEL_EVENT_RESTORED, device, device->ieee);

        if (device->isMatched)
            Model_MakeResources(model, device, &kept[i], nowMs);

        DeviceBind_Start(model, device, nowMs);
    }
}
