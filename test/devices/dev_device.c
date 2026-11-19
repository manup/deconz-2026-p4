/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include <string.h>
#include "dev_device.h"

#define DEV_PROFILE_HA 0x0104
#define DEV_ZCL_UNSUPPORTED_CLUSTER 0xc3
#define DEV_REPORT_NEVER 0xffff         /* a maximum interval of 0xffff: no periodic report (2.5.7.1.6) */
#define DEV_MS_PER_SECOND 1000u

/* Octets written into a buffer of the caller's; a write past its end marks it and writes nothing. */
typedef struct DevWriter
{
    uint8_t *out;
    uint32_t length;
    uint32_t capacity;
    int hasOverflowed;
} DevWriter;

/* A ZCL frame for the device, its header read (Figure 2-2). */
typedef struct DevFrame
{
    const Aps_Indication *indication;
    uint8_t frameControl;
    uint16_t manufacturerCode;
    uint8_t sequence;
    uint8_t command;
    const uint8_t *payload;
    uint32_t payloadLength;
} DevFrame;

static void devWriterInit(DevWriter *writer, uint8_t *out, uint32_t capacity)
{
    writer->out = out;
    writer->length = 0;
    writer->capacity = capacity;
    writer->hasOverflowed = 0;
}

static void devPutU8(DevWriter *writer, uint8_t value)
{
    if (writer->length >= writer->capacity)
    {
        writer->hasOverflowed = 1;
        return;
    }

    writer->out[writer->length] = value;
    writer->length++;
}

static void devPutU16(DevWriter *writer, uint16_t value)
{
    devPutU8(writer, (uint8_t)value);
    devPutU8(writer, (uint8_t)(value >> 8));
}

static void devPutBytes(DevWriter *writer, const uint8_t *bytes, uint32_t length)
{
    uint32_t i;

    for (i = 0; i < length; i++)
        devPutU8(writer, bytes[i]);
}

static uint16_t devGetU16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | (bytes[1] << 8));
}

/* The octets of a reportable change for an analog type, 0 for a discrete one (Table 2-18). */
static uint32_t devAnalogLength(uint8_t type)
{
    if (type >= 0x20 && type <= 0x2f)
        return (uint32_t)(type & 0x07) + 1;

    if (type == 0x38)
        return 2;

    if (type == 0x39 || (type >= 0xe0 && type <= 0xe2))
        return 4;

    if (type == 0x3a)
        return 8;

    return 0;
}

static DevCluster *devCluster(DevDevice *device, uint8_t endpoint, uint16_t clusterId)
{
    uint32_t i;

    for (i = 0; i < device->profile.clusterCount; i++)
    {
        if (device->profile.clusters[i].endpoint == endpoint && device->profile.clusters[i].id == clusterId)
            return &device->profile.clusters[i];
    }

    return 0;
}

static DevAttribute *devAttributeOf(DevCluster *cluster, uint16_t attributeId)
{
    uint32_t i;

    for (i = 0; i < cluster->attributeCount; i++)
    {
        if (cluster->attributes[i].id == attributeId)
            return &cluster->attributes[i];
    }

    return 0;
}

static int devHasEndpoint(const DevDevice *device, uint8_t endpoint)
{
    uint32_t i;

    for (i = 0; i < device->profile.endpointCount; i++)
    {
        if (device->profile.endpoints[i].endpoint == endpoint)
            return 1;
    }

    return 0;
}

static uint16_t devNextTag(DevDevice *device)
{
    device->nextTag++;

    if (device->nextTag == 0 || device->nextTag == ZB_STACK_TAG_DEVICE_OBJECT)
        device->nextTag = 1;

    return device->nextTag;
}

static void devSend(DevDevice *device, Aps_ApsdeReq *request)
{
    request->profileId = DEV_PROFILE_HA;
    request->txOptions = APS_TX_OPTION_ACK;
    request->tag = devNextTag(device);

    if (Zb_StackApsRequest(&device->stack, request) != ZB_OK)
        device->stats.sendsRefused++;
}

/* A response to a frame, back to the endpoint it came from, sent from srcEndpoint. */
static void devAnswerFrom(DevDevice *device, const DevFrame *frame, const uint8_t *asdu, uint32_t length,
                          uint8_t srcEndpoint)
{
    Aps_ApsdeReq request;

    memset(&request, 0, sizeof(request));
    request.dstAddrMode = APS_ADDR_MODE_SHORT;
    request.dstAddress = frame->indication->srcAddress;
    request.dstEndpoint = frame->indication->srcEndpoint;
    request.srcEndpoint = srcEndpoint;
    request.clusterId = frame->indication->clusterId;
    request.asdu = asdu;
    request.asduLength = length;
    devSend(device, &request);
    device->stats.answers++;
}

static void devAnswer(DevDevice *device, const DevFrame *frame, const uint8_t *asdu, uint32_t length)
{
    devAnswerFrom(device, frame, asdu, length, frame->indication->dstEndpoint);
}

/* A response about reporting from the endpoint the quirks name, its sequence number moved
   by sequenceOffset: the header's octet after the frame control and any manufacturer code. */
static void devAnswerReporting(DevDevice *device, const DevFrame *frame, uint8_t *asdu, uint32_t length,
                               uint8_t sequenceOffset)
{
    uint32_t sequenceAt = 1;
    uint8_t srcEndpoint = frame->indication->dstEndpoint;

    if (frame->frameControl & DEV_ZCL_FC_MANUFACTURER)
        sequenceAt = 3;

    if (length > sequenceAt)
        asdu[sequenceAt] = (uint8_t)(asdu[sequenceAt] + sequenceOffset);

    if (device->quirks.reportingEndpoint != 0)
        srcEndpoint = device->quirks.reportingEndpoint;

    devAnswerFrom(device, frame, asdu, length, srcEndpoint);
}

/* The header of an answer: the frame's kind and manufacturer, server to client, no default response. */
static void devPutAnswerHeader(DevWriter *writer, const DevFrame *frame, uint8_t command)
{
    uint8_t frameControl = DEV_ZCL_FC_SERVER_TO_CLIENT | DEV_ZCL_FC_NO_DEFAULT_RESPONSE;

    frameControl |= (uint8_t)(frame->frameControl & (DEV_ZCL_FC_CLUSTER | DEV_ZCL_FC_MANUFACTURER));
    devPutU8(writer, frameControl);

    if (frame->frameControl & DEV_ZCL_FC_MANUFACTURER)
        devPutU16(writer, frame->manufacturerCode);

    devPutU8(writer, frame->sequence);
    devPutU8(writer, command);
}

/* 2.5.12: sent for a command that has no response of its own, unless the sender asked
   for none and it succeeded. */
static void devDefaultResponseOf(DevDevice *device, const DevFrame *frame, uint8_t status, uint8_t srcEndpoint)
{
    uint8_t asdu[DEV_ASDU_MAX];
    DevWriter writer;

    devWriterInit(&writer, asdu, DEV_ASDU_MAX);
    devPutAnswerHeader(&writer, frame, DEV_ZCL_DEFAULT_RESPONSE);
    writer.out[0] &= (uint8_t)~DEV_ZCL_FC_CLUSTER;
    devPutU8(&writer, frame->command);
    devPutU8(&writer, status);
    devAnswerFrom(device, frame, asdu, writer.length, srcEndpoint);
}

static void devDefaultResponse(DevDevice *device, const DevFrame *frame, uint8_t status)
{
    if (status == DEV_ZCL_SUCCESS && (frame->frameControl & DEV_ZCL_FC_NO_DEFAULT_RESPONSE))
        return;

    devDefaultResponseOf(device, frame, status, frame->indication->dstEndpoint);
}

/* 2.5.1 and 2.5.2: a record per identifier asked, in the order asked. */
static void devReadAttributes(DevDevice *device, DevCluster *cluster, const DevFrame *frame)
{
    uint8_t asdu[DEV_ASDU_MAX];
    DevWriter writer;
    DevAttribute *attribute;
    uint32_t mark;
    uint32_t offset;
    uint16_t id;

    devWriterInit(&writer, asdu, DEV_ASDU_MAX);
    devPutAnswerHeader(&writer, frame, DEV_ZCL_READ_ATTRIBUTES_RESPONSE);

    for (offset = 0; offset + 2 <= frame->payloadLength; offset += 2)
    {
        id = devGetU16(frame->payload + offset);
        attribute = devAttributeOf(cluster, id);
        mark = writer.length;
        devPutU16(&writer, id);

        if (!attribute)
        {
            devPutU8(&writer, DEV_ZCL_UNSUPPORTED_ATTRIBUTE);
        }
        else
        {
            devPutU8(&writer, DEV_ZCL_SUCCESS);
            devPutU8(&writer, attribute->type);
            devPutBytes(&writer, attribute->value, attribute->length);
        }

        /* the records that fit are sent, as a device with a short frame does */
        if (writer.hasOverflowed)
        {
            writer.length = mark;
            break;
        }
    }

    devAnswer(device, frame, asdu, writer.length);
}

/* The octets of a value of type at value, avail there: the analog types, the discrete
   ones (boolean, data, bitmaps, enumerations) and a character string; 0 when not known
   or cut short. */
static uint32_t devValueLength(uint8_t type, const uint8_t *value, uint32_t avail)
{
    uint32_t length = devAnalogLength(type);

    if (type == 0x10 || type == 0x30)
        length = 1;
    else if (type == 0x31)
        length = 2;
    else if (type >= 0x08 && type <= 0x1f)
        length = (uint32_t)(type & 0x07) + 1;
    else if (type == DEV_ZCL_STRING && avail > 0)
        length = (uint32_t)value[0] + 1;

    if (length == 0 || length > avail)
        return 0;

    return length;
}

/* 2.5.3 and 2.5.5: each record's value taken when the attribute is the cluster's and of its
   type; the answer is one SUCCESS when every record was, else a status record for each
   that was not. */
static void devWriteAttributes(DevDevice *device, DevCluster *cluster, const DevFrame *frame)
{
    uint8_t asdu[DEV_ASDU_MAX];
    DevWriter writer;
    DevAttribute *attribute;
    uint32_t offset = 0;
    uint32_t length;
    uint32_t failed = 0;
    uint8_t status;
    uint8_t type;
    uint16_t id;

    devWriterInit(&writer, asdu, DEV_ASDU_MAX);
    devPutAnswerHeader(&writer, frame, DEV_ZCL_WRITE_ATTRIBUTES_RESPONSE);

    while (offset + 3 <= frame->payloadLength)
    {
        id = devGetU16(frame->payload + offset);
        type = frame->payload[offset + 2];
        length = devValueLength(type, frame->payload + offset + 3, frame->payloadLength - offset - 3);

        if (length == 0)
        {
            device->stats.unsupported++;
            devDefaultResponse(device, frame, DEV_ZCL_MALFORMED_COMMAND);
            return;
        }

        attribute = devAttributeOf(cluster, id);
        status = DEV_ZCL_SUCCESS;

        if (!attribute)
            status = DEV_ZCL_UNSUPPORTED_ATTRIBUTE;
        else if (attribute->type != type)
            status = DEV_ZCL_INVALID_DATA_TYPE;
        else if (device->quirks.refusesWrite && device->quirks.refusedAttribute == id)
            status = DEV_ZCL_INVALID_VALUE;
        else
            (void)Dev_SetValue(attribute, frame->payload + offset + 3, length);

        if (status != DEV_ZCL_SUCCESS)
        {
            failed++;
            devPutU8(&writer, status);
            devPutU16(&writer, id);
        }

        offset += 3 + length;
    }

    device->stats.writes++;

    if (failed == 0)
        devPutU8(&writer, DEV_ZCL_SUCCESS);

    devAnswer(device, frame, asdu, writer.length);
}

/* 2.5.7 and 2.5.8: each record of a reported attribute takes its intervals; the answer is
   one SUCCESS when every record did, else a status record for each that did not. */
static void devConfigureReporting(DevDevice *device, DevCluster *cluster, const DevFrame *frame)
{
    uint8_t asdu[DEV_ASDU_MAX];
    DevWriter writer;
    DevAttribute *attribute;
    const uint8_t *record;
    uint32_t offset = 0;
    uint32_t recordLength;
    uint32_t failures = 0;
    uint32_t statusAt;
    uint8_t direction;
    uint8_t status;
    uint16_t id;

    devWriterInit(&writer, asdu, DEV_ASDU_MAX);
    devPutAnswerHeader(&writer, frame, DEV_ZCL_CONFIGURE_REPORTING_RESPONSE);

    while (offset + 3 <= frame->payloadLength)
    {
        record = frame->payload + offset;
        direction = record[0];
        id = devGetU16(record + 1);

        /* a record of attributes reported to the device: an identifier and a timeout */
        if (direction != 0)
        {
            offset += 5;
            devPutU8(&writer, DEV_ZCL_UNSUP_GENERAL_COMMAND);
            devPutU8(&writer, direction);
            devPutU16(&writer, id);
            failures++;
            continue;
        }

        if (offset + 8 > frame->payloadLength)
            break;

        recordLength = 8 + devAnalogLength(record[3]);
        attribute = devAttributeOf(cluster, id);
        status = DEV_ZCL_SUCCESS;

        if (!attribute)
            status = DEV_ZCL_UNSUPPORTED_ATTRIBUTE;
        else if (attribute->type != record[3])
            status = DEV_ZCL_INVALID_DATA_TYPE;

        if (status == DEV_ZCL_SUCCESS && offset + recordLength > frame->payloadLength)
            break;

        if (status == DEV_ZCL_SUCCESS)
        {
            attribute->isReported = 1;
            attribute->minSeconds = devGetU16(record + 4);
            attribute->maxSeconds = devGetU16(record + 6);
            attribute->changeLength = (uint8_t)(recordLength - 8);
            memcpy(attribute->change, record + 8, recordLength - 8);
            attribute->reportedAtMs = device->nowMs;
            attribute->hasChanged = 1;
        }
        else
        {
            devPutU8(&writer, status);
            devPutU8(&writer, direction);
            devPutU16(&writer, id);
            failures++;
        }

        offset += recordLength;
    }

    if (failures == 0)
        devPutU8(&writer, DEV_ZCL_SUCCESS);

    device->stats.configureFrames++;

    /* the response's first status, the octet after its header, in a Default Response sent
       though none was asked for */
    if (device->quirks.configuresByDefaultResponse)
    {
        statusAt = 3;

        if (frame->frameControl & DEV_ZCL_FC_MANUFACTURER)
            statusAt = 5;

        devDefaultResponseOf(device, frame, asdu[statusAt], frame->indication->dstEndpoint);
        return;
    }

    devAnswerReporting(device, frame, asdu, writer.length, 0);
}

/* 2.5.9 and 2.5.10: a record per one asked, its configuration as Configure Reporting left
   it; NOT_FOUND for an attribute that has none, as the specification has it. */
static void devReadReportingConfig(DevDevice *device, DevCluster *cluster, const DevFrame *frame)
{
    uint8_t asdu[DEV_ASDU_MAX];
    DevWriter writer;
    DevAttribute *attribute;
    uint32_t offset;
    uint32_t mark;
    uint8_t direction;
    uint16_t id;

    devWriterInit(&writer, asdu, DEV_ASDU_MAX);
    devPutAnswerHeader(&writer, frame, DEV_ZCL_READ_REPORTING_CONFIG_RESPONSE);

    for (offset = 0; offset + 3 <= frame->payloadLength; offset += 3)
    {
        direction = frame->payload[offset];
        id = devGetU16(frame->payload + offset + 1);
        attribute = devAttributeOf(cluster, id);
        mark = writer.length;

        if (!attribute || direction != 0)
        {
            devPutU8(&writer, DEV_ZCL_UNSUPPORTED_ATTRIBUTE);
            devPutU8(&writer, direction);
            devPutU16(&writer, id);
        }
        else if (!attribute->isReported)
        {
            devPutU8(&writer, DEV_ZCL_NOT_FOUND);
            devPutU8(&writer, direction);
            devPutU16(&writer, id);
        }
        else
        {
            devPutU8(&writer, DEV_ZCL_SUCCESS);
            devPutU8(&writer, direction);
            devPutU16(&writer, id);
            devPutU8(&writer, attribute->type);
            devPutU16(&writer, attribute->minSeconds);
            devPutU16(&writer, attribute->maxSeconds);
            devPutBytes(&writer, attribute->change, attribute->changeLength);
        }

        if (writer.hasOverflowed)
        {
            writer.length = mark;
            break;
        }
    }

    device->stats.configReads++;
    devAnswerReporting(device, frame, asdu, writer.length, device->quirks.readSequenceOffset);
}

static void devGlobalCommand(DevDevice *device, DevCluster *cluster, const DevFrame *frame)
{
    switch (frame->command)
    {
    case DEV_ZCL_READ_ATTRIBUTES:
        devReadAttributes(device, cluster, frame);
        break;

    case DEV_ZCL_WRITE_ATTRIBUTES:
        devWriteAttributes(device, cluster, frame);
        break;

    case DEV_ZCL_CONFIGURE_REPORTING:
        devConfigureReporting(device, cluster, frame);
        break;

    case DEV_ZCL_READ_REPORTING_CONFIG:
        if (device->quirks.refusesReportingRead)
        {
            device->stats.unsupported++;
            devDefaultResponse(device, frame, DEV_ZCL_UNSUP_GENERAL_COMMAND);
            break;
        }

        devReadReportingConfig(device, cluster, frame);
        break;

    default:
        device->stats.unsupported++;
        devDefaultResponse(device, frame, DEV_ZCL_UNSUP_GENERAL_COMMAND);
        break;
    }
}

/* Figure 2-2 off an indication: 0 when it is too short for its own header. */
static int devParseFrame(const Aps_Indication *indication, DevFrame *frame)
{
    uint32_t headerLength = 3;

    if (indication->asduLength < 3)
        return 0;

    memset(frame, 0, sizeof(*frame));
    frame->indication = indication;
    frame->frameControl = indication->asdu[0];

    if (frame->frameControl & DEV_ZCL_FC_MANUFACTURER)
    {
        if (indication->asduLength < 5)
            return 0;

        frame->manufacturerCode = devGetU16(indication->asdu + 1);
        headerLength = 5;
    }

    frame->sequence = indication->asdu[headerLength - 2];
    frame->command = indication->asdu[headerLength - 1];
    frame->payload = indication->asdu + headerLength;
    frame->payloadLength = indication->asduLength - headerLength;
    return 1;
}

static void devHandleFrame(DevDevice *device, const Aps_Indication *indication)
{
    DevCluster *cluster;
    DevFrame frame;
    uint8_t status;

    if (indication->profileId == 0x0000 || !devHasEndpoint(device, indication->dstEndpoint))
        return;

    if (!devParseFrame(indication, &frame))
        return;

    device->stats.framesIn++;
    cluster = devCluster(device, indication->dstEndpoint, indication->clusterId);

    if (!cluster)
    {
        device->stats.unsupported++;
        devDefaultResponse(device, &frame, DEV_ZCL_UNSUPPORTED_CLUSTER);
        return;
    }

    /* no profile speaks a manufacturer's own commands yet */
    if (frame.frameControl & DEV_ZCL_FC_MANUFACTURER)
    {
        device->stats.unsupported++;
        status = DEV_ZCL_UNSUP_GENERAL_COMMAND;

        if (frame.frameControl & DEV_ZCL_FC_CLUSTER)
            status = DEV_ZCL_UNSUP_CLUSTER_COMMAND;

        devDefaultResponse(device, &frame, status);
        return;
    }

    if (!(frame.frameControl & DEV_ZCL_FC_CLUSTER))
    {
        devGlobalCommand(device, cluster, &frame);
        return;
    }

    status = DEV_ZCL_UNSUP_CLUSTER_COMMAND;

    if (device->profile.command)
        status = device->profile.command(device, cluster, frame.command, frame.payload, frame.payloadLength);

    if (status == DEV_ZCL_UNSUP_CLUSTER_COMMAND)
        device->stats.unsupported++;

    devDefaultResponse(device, &frame, status);
}

/* 2.5.11: one attribute in a report, through the device's bindings, as real devices send them. */
static void devReport(DevDevice *device, const DevCluster *cluster, DevAttribute *attribute, uint32_t nowMs)
{
    uint8_t asdu[DEV_ASDU_MAX];
    DevWriter writer;
    Aps_ApsdeReq request;

    devWriterInit(&writer, asdu, DEV_ASDU_MAX);
    devPutU8(&writer, DEV_ZCL_FC_SERVER_TO_CLIENT | DEV_ZCL_FC_NO_DEFAULT_RESPONSE);
    devPutU8(&writer, device->sequence);
    device->sequence++;
    devPutU8(&writer, DEV_ZCL_REPORT_ATTRIBUTES);
    devPutU16(&writer, attribute->id);
    devPutU8(&writer, attribute->type);
    devPutBytes(&writer, attribute->value, attribute->length);

    memset(&request, 0, sizeof(request));
    request.dstAddrMode = APS_ADDR_MODE_NONE;
    request.srcEndpoint = cluster->endpoint;
    request.clusterId = cluster->id;
    request.asdu = asdu;
    request.asduLength = writer.length;
    devSend(device, &request);

    attribute->reportedAtMs = nowMs;
    attribute->hasChanged = 0;
    device->stats.reports++;
}

static int devReportIsDue(const DevAttribute *attribute, uint32_t nowMs)
{
    uint32_t sinceMs = nowMs - attribute->reportedAtMs;

    if (!attribute->isReported)
        return 0;

    if (attribute->hasChanged && sinceMs >= attribute->minSeconds * DEV_MS_PER_SECOND)
        return 1;

    if (attribute->maxSeconds == 0 || attribute->maxSeconds == DEV_REPORT_NEVER)
        return 0;

    return sinceMs >= attribute->maxSeconds * DEV_MS_PER_SECOND;
}

static void devReportDue(DevDevice *device, uint32_t nowMs)
{
    DevCluster *cluster;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < device->profile.clusterCount; i++)
    {
        cluster = &device->profile.clusters[i];

        for (j = 0; j < cluster->attributeCount; j++)
        {
            if (devReportIsDue(&cluster->attributes[j], nowMs))
                devReport(device, cluster, &cluster->attributes[j], nowMs);
        }
    }
}

DcStatus Dev_Start(DevDevice *device, const DevProfile *profile, const DevStart *start)
{
    Zb_StackConfig cfg;
    uint32_t i;

    if (profile->endpointCount > DEV_ENDPOINT_MAX || profile->clusterCount > DEV_CLUSTER_MAX)
        return DC_ERR_INVALID;

    memset(device, 0, sizeof(*device));
    device->profile = *profile;
    device->isOnOwnRadio = start->radio != 0;

    if (profile->role == ZB_STACK_END_DEVICE)
        Zb_StackEndDeviceDefaults(&cfg);
    else
        Zb_StackRouterDefaults(&cfg);

    /* a simulated router does not open the network it joins, as router 2 on the bench */
    cfg.permitSeconds = 0;
    cfg.channelMask = start->channelMask;
    cfg.extendedPanId = start->extendedPanId;
    cfg.state = start->state;
    cfg.channel = start->channel;
    cfg.announceAfterRestore = start->announceAfterRestore;
    cfg.keepJoinedLinkKey = start->keepJoinedLinkKey;
    cfg.sleepy = start->sleepy;
    cfg.pollIntervalMs = start->pollIntervalMs;
    cfg.path = start->path;
    cfg.baud = start->baud;
    cfg.radio = start->radio;
    cfg.entropy = start->entropy;
    cfg.entropyContext = start->entropyContext;
    cfg.manufacturerCode = profile->manufacturerCode;
    cfg.endpointCount = profile->endpointCount;

    for (i = 0; i < profile->endpointCount; i++)
        cfg.endpoints[i] = profile->endpoints[i];

    if (start->radio)
        cfg.scanAttempts = 1;

    if (Zb_StackStart(&device->stack, &cfg) != ZB_OK)
        return DC_ERR_INVALID;

    return DC_OK;
}

static void devHandleEvent(DevDevice *device, const Zb_StackEvent *event)
{
    if (event->type == ZB_EVENT_NETWORK_UP)
    {
        device->isUp = 1;
        device->networkAddress = event->network.networkAddress;
        device->channel = event->network.channel;
        device->ieee = event->network.ieee;
    }
    else if (event->type == ZB_EVENT_NETWORK_FAILED)
    {
        device->hasFailed = 1;
    }
    else if (event->type == ZB_EVENT_STOPPED)
    {
        device->isUp = 0;
        device->isStopped = 1;
    }
    else if (event->type == ZB_EVENT_DATA)
    {
        devHandleFrame(device, &event->data);
    }
    else if (event->type == ZB_EVENT_SENT && (event->sent.status != ZB_OK || event->sent.apsStatus != APS_STATUS_SUCCESS))
    {
        device->stats.sendsFailed++;
        device->stats.lastApsStatus = event->sent.apsStatus;
    }
}

void Dev_Turn(DevDevice *device, uint32_t nowMs, uint32_t waitMs)
{
    Zb_StackEvent event;

    device->nowMs = nowMs;

    if (device->isOnOwnRadio)
        Zb_StackTurn(&device->stack, nowMs);
    else if (Zb_StackNextEvent(&device->stack, &event, waitMs))
        devHandleEvent(device, &event);

    while (Zb_StackPollEvent(&device->stack, &event))
        devHandleEvent(device, &event);

    if (device->isUp)
        devReportDue(device, nowMs);
}

void Dev_Stop(DevDevice *device)
{
    Zb_StackStop(&device->stack);
}

DevAttribute *Dev_Attribute(DevDevice *device, uint8_t endpoint, uint16_t clusterId, uint16_t attributeId)
{
    DevCluster *cluster = devCluster(device, endpoint, clusterId);

    if (!cluster)
        return 0;

    return devAttributeOf(cluster, attributeId);
}

DcStatus Dev_SetValue(DevAttribute *attribute, const uint8_t *value, uint32_t length)
{
    if (length > DEV_VALUE_MAX)
        return DC_ERR_INVALID;

    if (length != attribute->length || memcmp(value, attribute->value, length) != 0)
        attribute->hasChanged = 1;

    memcpy(attribute->value, value, length);
    attribute->length = (uint8_t)length;
    return DC_OK;
}

void Dev_InitAttribute(DevAttribute *attribute, uint16_t id, uint8_t type, const uint8_t *value, uint32_t length)
{
    memset(attribute, 0, sizeof(*attribute));
    attribute->id = id;
    attribute->type = type;

    if (length > DEV_VALUE_MAX)
        length = DEV_VALUE_MAX;

    memcpy(attribute->value, value, length);
    attribute->length = (uint8_t)length;
}

void Dev_InitString(DevAttribute *attribute, uint16_t id, const char *text)
{
    uint8_t value[DEV_VALUE_MAX];
    uint32_t length = (uint32_t)strlen(text);

    if (length > DEV_VALUE_MAX - 1)
        length = DEV_VALUE_MAX - 1;

    value[0] = (uint8_t)length;
    memcpy(value + 1, text, length);
    Dev_InitAttribute(attribute, id, DEV_ZCL_STRING, value, length + 1);
}
