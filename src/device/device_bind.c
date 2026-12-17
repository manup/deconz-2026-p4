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
    ZigbeeApsDataRequest request;
    BindRoundEvent busy;
    uint8_t sequence;
    uint32_t i;

    switch (action->request)
    {
    case BIND_ROUND_REQ_MGMT_BIND:
        sequence = Apsde_NextZdpSequence(devices->apsde);
        Apsde_ZdpUnicast(&request, device->networkAddress, ZDP_MGMT_BIND_REQ);
        request.asduLength = (uint16_t)ZdpCodec_MgmtBindReq(sequence, action->startIndex, request.asdu, ZIGBEE_ASDU_MAX);
        break;

    case BIND_ROUND_REQ_UNBIND:
        sequence = Apsde_NextZdpSequence(devices->apsde);
        Apsde_ZdpUnicast(&request, device->networkAddress, ZDP_UNBIND_REQ);

        if (action->stray.dstMode == ZDP_ADDR_MODE_GROUP)
            request.asduLength = (uint16_t)ZdpCodec_BindGroupReq(sequence, device->ieee, action->stray.srcEndpoint,
                                                                 action->stray.clusterId, action->stray.group,
                                                                 request.asdu, ZIGBEE_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ZdpCodec_UnbindReq(sequence, device->ieee, action->stray.srcEndpoint,
                                                              action->stray.clusterId, action->stray.dstIeee,
                                                              action->stray.dstEndpoint, request.asdu, ZIGBEE_ASDU_MAX);

        break;

    case BIND_ROUND_REQ_BIND:
        sequence = Apsde_NextZdpSequence(devices->apsde);
        Apsde_ZdpUnicast(&request, device->networkAddress, ZDP_BIND_REQ);

        if (entry->isGroupcast)
            request.asduLength = (uint16_t)ZdpCodec_BindGroupReq(sequence, device->ieee, entry->ddf->srcEp,
                                                                 entry->ddf->cluster, entry->group, request.asdu,
                                                                 ZIGBEE_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ZdpCodec_BindReq(sequence, device->ieee, entry->ddf->srcEp,
                                                            entry->ddf->cluster, state->bind.coordinator,
                                                            entry->dstEndpoint, request.asdu, ZIGBEE_ASDU_MAX);

        break;

    default:
        sequence = Apsde_NextZclSequence(devices->apsde);
        Apsde_ZclUnicast(&request, device->networkAddress, entry->ddf->srcEp, entry->ddf->cluster, 1);

        for (i = 0; i < action->recordCount; i++)
            ids[i] = action->records[i].attributeId;

        if (action->request == BIND_ROUND_REQ_READ_CONFIG)
            request.asduLength = (uint16_t)ZclCodec_ReadReportingConfig(sequence, action->manufacturerCode, ids,
                                                                        action->recordCount, request.asdu,
                                                                        ZIGBEE_ASDU_MAX);
        else
            request.asduLength = (uint16_t)ZclCodec_ConfigureReporting(sequence, action->manufacturerCode,
                                                                       action->records, action->recordCount,
                                                                       request.asdu, ZIGBEE_ASDU_MAX);

        break;
    }

    state->bindSequence = sequence;

    if (Apsde_DataRequest(devices->apsde, APSDE_OWNER_DEVICE_MACHINE,
                        DeviceTag_Make(Model_IndexOf(model, device), DEVICE_TAG_BIND, action->step),
                        &request) == DC_OK)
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

int DeviceBind_OnIndication(Devices *devices, ModelDevice *device, const ZigbeeApsDataIndication *indication, uint32_t nowMs)
{
    Model *model = devices->model;
    const BindRound *bind = &Device_StateOf(devices, device)->bind;
    uint8_t asked = Device_StateOf(devices, device)->bindSequence;
    const BindRoundEntry *entry = &bind->bindings[bind->bindingIter];
    ZclCodecReporting records[ZCL_CODEC_REPORTING_MAX];
    ZdpCodecMgmtBindRsp table;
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
            ZdpCodec_ParseMgmtBindRsp(indication->asdu, indication->asduLength, &table) == DC_OK &&
            table.sequence == asked)
        {
            if (table.isMalformed)
                model->stats.answersMalformed++;

            event.type = BIND_ROUND_EV_TABLE;
            event.table = &table;
            event.unknownMask = Device_UnknownMask(devices, &table);
        }
        else if (bind->state == BIND_ROUND_CREATE && (indication->clusterId & ZDP_RESPONSE) != 0 &&
                 ZdpCodec_ParseBindRsp(indication->asdu, indication->asduLength, &sequence, &event.status) == DC_OK &&
                 sequence == asked)
        {
            event.type = BIND_ROUND_EV_BOUND;
        }
        else if (bind->state == BIND_ROUND_REMOVE && (indication->clusterId & ZDP_RESPONSE) != 0 &&
                 ZdpCodec_ParseBindRsp(indication->asdu, indication->asduLength, &sequence, &event.status) == DC_OK &&
                 sequence == asked)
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

    if (bind->state == BIND_ROUND_READ_CONFIG && header.command == ZCL_CMD_READ_REPORTING_CONFIGURATION_RESPONSE &&
        indication->clusterId == entry->ddf->cluster)
    {
        event.type = BIND_ROUND_EV_CONFIG;
        event.manufacturerCode = header.manufacturerCode;
        event.recordCount = ZclCodec_ParseReadReportingConfigRsp(payload, length, records, ZCL_CODEC_REPORTING_MAX);
        event.records = records;
    }
    else if (header.sequence != asked)
    {
        return 0;
    }
    else if (bind->state == BIND_ROUND_READ_CONFIG && header.command == ZCL_CMD_DEFAULT_RESPONSE && length >= 2 &&
             payload[0] == ZCL_CMD_READ_REPORTING_CONFIGURATION && payload[1] != ZCL_STATUS_SUCCESS)
    {
        /* a device that cannot read its configuration back: no record is as the DDF has it,
           so the reports are configured */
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

void DeviceBind_Confirm(Devices *devices, ModelDevice *device, const ZigbeeApsDataConfirm *confirm, uint32_t nowMs)
{
    DeviceState *state = Device_StateOf(devices, device);
    BindRoundEvent event;

    Dc_memset(&event, 0, sizeof(event));
    event.nowMs = nowMs;
    event.step = state->bind.step;

    /* one of an older step is handed on as one, for the round to count */
    if (!DeviceTag_IsStep(confirm->tag, state->bind.step))
        event.step = state->bind.step + 1;

    event.type = BIND_ROUND_EV_NOT_CONFIRMED;

    if (confirm->status == ZIGBEE_CONFIRM_SUCCESS)
        event.type = BIND_ROUND_EV_CONFIRMED;
    else if (confirm->status == ZIGBEE_CONFIRM_NO_SPACE)
        event.type = BIND_ROUND_EV_BUSY;

    deviceBindHandle(devices, device, &event);
}
