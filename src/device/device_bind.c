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

DC_STATIC_ASSERT(device_bind_outwaits_held, NET_HELD_TIMEOUT_MS + NET_HELD_MARGIN_MS <= BIND_ROUND_CONFIRM_WITHIN_MS);

static void deviceBindHandle(Devices *devices, ModelDevice *device, const BindRoundEvent *event);

static uint32_t deviceBindRunning(const Devices *devices)
{
    const Model *model = devices->model;
    uint32_t running = 0;
    uint32_t i;

    for (i = 0; i < MODEL_DEVICE_MAX; i++)
    {
        if (model->devices[i].isUsed && BindRound_IsRunning(&devices->states[i].bind))
            running++;
    }

    return running;
}

/* What the round's action notes, counted and told. */
static void deviceBindNotes(Devices *devices, ModelDevice *device, const BindRoundNotes *notes)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    DeviceEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.device = device;
    event.ieee = device->ieee;

    if (notes->isBound)
    {
        model->stats.bindingsMade++;
        event.type = DEVICE_EVENT_BOUND;
        event.binding = &state->bind.bindings[notes->binding];

        if (devices->sink.event)
            devices->sink.event(devices->sink.context, &event);
    }

    if (notes->configured != 0)
    {
        model->stats.reportsConfigured += notes->configured;
        event.type = DEVICE_EVENT_REPORTING;
        event.binding = &state->bind.bindings[notes->binding];
        event.count = notes->configured;

        if (devices->sink.event)
            devices->sink.event(devices->sink.context, &event);
    }

    model->stats.reportsVerified += notes->verified;
    event.binding = 0;
    event.count = 0;

    if (notes->isUnbound || notes->isUnbindRefused)
    {
        event.type = DEVICE_EVENT_UNBOUND;
        event.stray = notes->unbound;

        if (notes->isUnbound)
            model->stats.bindingsRemoved++;

        if (notes->isUnbindRefused)
        {
            model->stats.unbindsRefused++;
            event.type = DEVICE_EVENT_UNBIND_REFUSED;
        }

        if (devices->sink.event)
            devices->sink.event(devices->sink.context, &event);
    }

    if (notes->isRoundDone)
    {
        model->stats.bindingRoundsDone++;
        state->bindFailures = 0;
        event.type = DEVICE_EVENT_BINDINGS_CHECKED;
        event.count = BindRound_CheckedInRound(&state->bind);

        if (devices->sink.event)
            devices->sink.event(devices->sink.context, &event);
    }

    if (notes->isRoundFailed)
    {
        model->stats.bindingRoundsFailed++;
        state->bindFailures++;
        event.type = DEVICE_EVENT_BINDINGS_FAILED;

        /* told once, not at each try again */
        if (state->bindFailures == 1 && devices->sink.event)
            devices->sink.event(devices->sink.context, &event);
    }
}

/* The request a round's action names, on its way to the network. */
static void deviceBindSend(Devices *devices, ModelDevice *device, const BindRoundAction *action, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);
    const BindRoundEntry *entry = &state->bind.bindings[action->binding];
    uint16_t ids[ZCL_CODEC_REPORTING_MAX];
    NetDataRequest request;
    BindRoundEvent busy;
    uint8_t sequence = (uint8_t)action->step;
    uint32_t i;

    Dc_memset(&request, 0, sizeof(request));
    request.tag = DeviceTag_Make(Model_IndexOf(model, device), DEVICE_TAG_BIND, action->step);
    request.isResent = 1;
    request.dstAddrMode = NET_ADDR_MODE_NWK;
    request.dstAddress = device->networkAddress;
    request.profileId = ZDP_PROFILE;
    request.txOptions = NET_TX_OPTION_ACK;

    switch (action->request)
    {
    case BIND_ROUND_REQ_MGMT_BIND:
        request.clusterId = ZDP_MGMT_BIND_REQ;
        request.asduLength = (uint16_t)ZdpCodec_MgmtBindReq(sequence, action->startIndex, request.asdu, NET_ASDU_MAX);
        break;

    case BIND_ROUND_REQ_UNBIND:
        request.clusterId = ZDP_UNBIND_REQ;

        if (action->stray.dstMode == ZDP_ADDR_MODE_GROUP)
            request.asduLength = (uint16_t)ZdpCodec_BindGroupReq(sequence, device->ieee, action->stray.srcEndpoint,
                                                                 action->stray.clusterId, action->stray.group,
                                                                 request.asdu, NET_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ZdpCodec_UnbindReq(sequence, device->ieee, action->stray.srcEndpoint,
                                                              action->stray.clusterId, action->stray.dstIeee,
                                                              action->stray.dstEndpoint, request.asdu, NET_ASDU_MAX);

        break;

    case BIND_ROUND_REQ_BIND:
        request.clusterId = ZDP_BIND_REQ;

        if (entry->isGroupcast)
            request.asduLength = (uint16_t)ZdpCodec_BindGroupReq(sequence, device->ieee, entry->ddf->srcEp,
                                                                 entry->ddf->cluster, entry->group, request.asdu,
                                                                 NET_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ZdpCodec_BindReq(sequence, device->ieee, entry->ddf->srcEp,
                                                            entry->ddf->cluster, state->bind.coordinator,
                                                            entry->dstEndpoint, request.asdu, NET_ASDU_MAX);

        break;

    default:
        request.dstEndpoint = entry->ddf->srcEp;
        request.srcEndpoint = MODEL_ENDPOINT;
        request.profileId = ZCL_PROFILE_HA;
        request.clusterId = entry->ddf->cluster;

        for (i = 0; i < action->recordCount; i++)
            ids[i] = action->records[i].attributeId;

        if (action->request == BIND_ROUND_REQ_READ_CONFIG)
            request.asduLength = (uint16_t)ZclCodec_ReadReportingConfig(sequence, action->manufacturerCode, ids,
                                                                        action->recordCount, request.asdu,
                                                                        NET_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ZclCodec_ConfigureReporting(sequence, action->manufacturerCode,
                                                                       action->records, action->recordCount,
                                                                       request.asdu, NET_ASDU_MAX);

        break;
    }

    if (Device_Send(devices, &request) == DC_OK)
        return;

    model->stats.requestsRefused++;
    Dc_memset(&busy, 0, sizeof(busy));
    busy.type = BIND_ROUND_EV_BUSY;
    busy.nowMs = nowMs;
    busy.step = action->step;
    deviceBindHandle(devices, device, &busy);
}

static void deviceBindHandle(Devices *devices, ModelDevice *device, const BindRoundEvent *event)
{
    DeviceState *state = Device_StateOf(devices, device);
    BindRoundAction action;

    BindRound_Handle(&state->bind, event, &action);
    deviceBindNotes(devices, device, &action.notes);

    if (action.type == BIND_ROUND_ACT_SEND)
        deviceBindSend(devices, device, &action, event->nowMs);
}

/* A deadline of the device's round, or it was heard: due rounds start while fewer run at once. */
void DeviceBind_Tell(Devices *devices, ModelDevice *device, BindRoundEventType type, uint32_t nowMs)
{
    DeviceState *state = Device_StateOf(devices, device);
    BindRoundEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.type = type;
    event.nowMs = nowMs;
    event.step = state->bind.step;
    event.isAtCapacity = deviceBindRunning(devices) >= DEVICE_BINDINGS_AT_ONCE;
    deviceBindHandle(devices, device, &event);
}

/* A first round for a device with resources, once the coordinator is known. */
void DeviceBind_Start(Devices *devices, ModelDevice *device, uint32_t nowMs)
{
    Model *model = devices->model;
    DeviceState *state = Device_StateOf(devices, device);

    if (!state->ddfDevice || model->coordinator == 0)
        return;

    state->bind.isRxOn = (device->capability & MODEL_CAPABILITY_RX_ON) != 0;
    BindRound_Start(&state->bind, model->coordinator, nowMs, device->isHeard);
    DeviceBind_Tell(devices, device, BIND_ROUND_EV_DEADLINE, nowMs);
}

/* An answer to the round's request; 0 when it is none. */
int DeviceBind_Answer(Devices *devices, ModelDevice *device, const NetDataIndication *indication, uint32_t nowMs)
{
    Model *model = devices->model;
    const BindRound *bind = &Device_StateOf(devices, device)->bind;
    const BindRoundEntry *entry = &bind->bindings[bind->bindingIter];
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX];
    ZdpCodecBindTable table;
    ZclCodecHeader header;
    BindRoundEvent event;
    const uint8_t *payload;
    uint32_t length;
    uint8_t sequence;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = bind->step;

    if (indication->profileId == ZDP_PROFILE)
    {
        if (bind->state == BIND_ROUND_READ_TABLE && indication->clusterId == ZDP_MGMT_BIND_RSP &&
            ZdpCodec_ParseBindTable(indication->asdu, indication->asduLength, &table) == DC_OK &&
            table.sequence == (uint8_t)bind->step)
        {
            if (table.isMalformed)
                model->stats.answersMalformed++;

            event.type = BIND_ROUND_EV_TABLE;
            event.table = &table;
            event.unknownMask = Device_UnknownMask(devices, &table);
        }
        /* legacy takes any ZDP response of the sequence number for a Bind_rsp or an Unbind_rsp */
        else if (bind->state == BIND_ROUND_CREATE && (indication->clusterId & ZDP_RESPONSE) != 0 &&
                 ZdpCodec_ParseStatus(indication->asdu, indication->asduLength, &sequence, &event.status) == DC_OK &&
                 sequence == (uint8_t)bind->step)
        {
            event.type = BIND_ROUND_EV_BOUND;
        }
        else if (bind->state == BIND_ROUND_REMOVE && (indication->clusterId & ZDP_RESPONSE) != 0 &&
                 ZdpCodec_ParseStatus(indication->asdu, indication->asduLength, &sequence, &event.status) == DC_OK &&
                 sequence == (uint8_t)bind->step)
        {
            event.type = BIND_ROUND_EV_UNBOUND;
        }
        else
        {
            return 0;
        }

        deviceBindHandle(devices, device, &event);
        return 1;
    }

    if ((bind->state != BIND_ROUND_READ_CONFIG && bind->state != BIND_ROUND_CONFIGURE) ||
        ZclCodec_ParseHeader(indication->asdu, indication->asduLength, &header) != DC_OK ||
        (header.frameControl & ZCL_FC_CLUSTER_SPECIFIC) != 0)
        return 0;

    payload = indication->asdu + header.payloadOffset;
    length = indication->asduLength - header.payloadOffset;

    /* legacy takes a Read Reporting Configuration Response of any sequence number and
       endpoint, and a Configure Reporting Response by its sequence number alone. p4 asks
       the first for its cluster as well, or an On/Off record could pass for a Metering
       one of the same attribute. */
    if (bind->state == BIND_ROUND_READ_CONFIG && header.command == ZCL_CMD_READ_REPORTING_CONFIGURATION_RESPONSE &&
        indication->clusterId == entry->ddf->cluster)
    {
        event.type = BIND_ROUND_EV_CONFIG;
        event.manufacturerCode = header.manufacturerCode;
        event.recordCount = ZclCodec_ParseReportingConfig(payload, length, records, ZCL_CODEC_REPORTING_MAX);
        event.records = records;
    }
    else if (header.sequence != (uint8_t)bind->step)
    {
        return 0;
    }
    else if (bind->state == BIND_ROUND_READ_CONFIG && header.command == ZCL_CMD_DEFAULT_RESPONSE && length >= 2 &&
             payload[0] == ZCL_CMD_READ_REPORTING_CONFIGURATION && payload[1] != ZCL_STATUS_SUCCESS)
    {
        /* a device that cannot read its configuration back: no record is as the DDF has it,
           so the reports are configured; legacy waits this out and fails every round */
        event.type = BIND_ROUND_EV_CONFIG;
        event.manufacturerCode = bind->manufacturerCode;
    }
    else if (bind->state == BIND_ROUND_CONFIGURE && header.command == ZCL_CMD_CONFIGURE_REPORTING_RESPONSE &&
             length >= 1)
    {
        event.type = BIND_ROUND_EV_CONFIGURED;
        event.status = payload[0];
    }
    else if (bind->state == BIND_ROUND_CONFIGURE && header.command == ZCL_CMD_DEFAULT_RESPONSE && length >= 2 &&
             payload[0] == ZCL_CMD_CONFIGURE_REPORTING)
    {
        event.type = BIND_ROUND_EV_CONFIGURED;
        event.status = payload[1];
    }
    else
    {
        return 0;
    }

    deviceBindHandle(devices, device, &event);
    return 1;
}

void DeviceBind_Confirm(Devices *devices, ModelDevice *device, const NetDataConfirm *confirm, uint32_t nowMs)
{
    DeviceState *state = Device_StateOf(devices, device);
    BindRoundEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = state->bind.step;

    /* one of an older step is handed on as one, for the round to count */
    if (!DeviceTag_IsStep(confirm->tag, state->bind.step))
        event.step = state->bind.step + 1;

    event.type = BIND_ROUND_EV_NOT_SENT;

    if (confirm->status == NET_CONFIRM_SUCCESS)
        event.type = BIND_ROUND_EV_CONFIRMED;
    else if (confirm->status == NET_CONFIRM_NO_SPACE || confirm->status == NET_CONFIRM_HELD)
        event.type = BIND_ROUND_EV_BUSY;

    deviceBindHandle(devices, device, &event);
}
