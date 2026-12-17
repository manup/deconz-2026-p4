/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "actor/message_rw.h"
#include "dc_mem.h"
#include "zigbee_msg.h"

/* DC_OK when every field read cleanly and nothing is left over. */
static DcStatus zigbeeMsgEnd(const struct am_message *msg)
{
    if (msg->status != AM_MSG_STATUS_OK || msg->pos != msg->size)
        return DC_ERR_INVALID;

    return DC_OK;
}

/* The ASDU blob into asdu; 0 when it is longer than ZIGBEE_ASDU_MAX. */
static int zigbeeMsgGetAsdu(struct am_message *msg, uint8_t *asdu, uint16_t *length)
{
    am_blob blob;

    blob = AM_MessageGetBlob(msg);

    if (blob.size > ZIGBEE_ASDU_MAX)
        return 0;

    Dc_memcpy(asdu, blob.data, blob.size);
    *length = (uint16_t)blob.size;
    return 1;
}

static int zigbeeMsgValidAddrMode(uint8_t mode)
{
    return mode == ZIGBEE_ADDR_MODE_GROUP || mode == ZIGBEE_ADDR_MODE_NWK || mode == ZIGBEE_ADDR_MODE_IEEE;
}

void ZigbeeMsg_PutApsDataRequest(struct am_message *msg, const ZigbeeApsDataRequest *request)
{
    AM_MessagePutU32(msg, request->tag);
    AM_MessagePutU8(msg, request->dstAddrMode);
    AM_MessagePutU16(msg, request->dstAddress);
    AM_MessagePutU64(msg, request->dstExtAddress);
    AM_MessagePutU8(msg, request->dstEndpoint);
    AM_MessagePutU8(msg, request->srcEndpoint);
    AM_MessagePutU16(msg, request->profileId);
    AM_MessagePutU16(msg, request->clusterId);
    AM_MessagePutU8(msg, request->txOptions);
    AM_MessagePutU8(msg, request->radius);
    AM_MessagePutBlob(msg, request->asduLength, (unsigned char *)request->asdu);
}

DcStatus ZigbeeMsg_GetApsDataRequest(struct am_message *msg, ZigbeeApsDataRequest *request)
{
    request->tag = AM_MessageGetU32(msg);
    request->dstAddrMode = AM_MessageGetU8(msg);
    request->dstAddress = AM_MessageGetU16(msg);
    request->dstExtAddress = AM_MessageGetU64(msg);
    request->dstEndpoint = AM_MessageGetU8(msg);
    request->srcEndpoint = AM_MessageGetU8(msg);
    request->profileId = AM_MessageGetU16(msg);
    request->clusterId = AM_MessageGetU16(msg);
    request->txOptions = AM_MessageGetU8(msg);
    request->radius = AM_MessageGetU8(msg);

    if (!zigbeeMsgGetAsdu(msg, request->asdu, &request->asduLength))
        return DC_ERR_INVALID;

    if (!zigbeeMsgValidAddrMode(request->dstAddrMode))
        return DC_ERR_INVALID;

    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutPermitJoin(struct am_message *msg, const ZigbeePermitJoin *permit)
{
    AM_MessagePutU16(msg, permit->tag);
    AM_MessagePutU8(msg, permit->seconds);
}

DcStatus ZigbeeMsg_GetPermitJoin(struct am_message *msg, ZigbeePermitJoin *permit)
{
    permit->tag = AM_MessageGetU16(msg);
    permit->seconds = AM_MessageGetU8(msg);
    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutForgetLinkKey(struct am_message *msg, const ZigbeeForgetLinkKey *forget)
{
    AM_MessagePutU16(msg, forget->tag);
    AM_MessagePutU64(msg, forget->ieee);
}

DcStatus ZigbeeMsg_GetForgetLinkKey(struct am_message *msg, ZigbeeForgetLinkKey *forget)
{
    forget->tag = AM_MessageGetU16(msg);
    forget->ieee = AM_MessageGetU64(msg);
    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutState(struct am_message *msg, const ZigbeeInfo *info)
{
    AM_MessagePutU8(msg, (unsigned char)info->state);
    AM_MessagePutU32(msg, info->stackStatus);
    AM_MessagePutU16(msg, info->networkAddress);
    AM_MessagePutU16(msg, info->panId);
    AM_MessagePutU64(msg, info->extendedPanId);
    AM_MessagePutU8(msg, info->channel);
    AM_MessagePutU64(msg, info->ieee);
    AM_MessagePutU16(msg, info->capacity);
    AM_MessagePutU8(msg, info->firmware.major);
    AM_MessagePutU8(msg, info->firmware.minor);
    AM_MessagePutU8(msg, info->firmware.patch);
}

DcStatus ZigbeeMsg_GetState(struct am_message *msg, ZigbeeInfo *info)
{
    uint8_t state;

    state = AM_MessageGetU8(msg);
    info->stackStatus = AM_MessageGetU32(msg);
    info->networkAddress = AM_MessageGetU16(msg);
    info->panId = AM_MessageGetU16(msg);
    info->extendedPanId = AM_MessageGetU64(msg);
    info->channel = AM_MessageGetU8(msg);
    info->ieee = AM_MessageGetU64(msg);
    info->capacity = AM_MessageGetU16(msg);
    info->firmware.major = AM_MessageGetU8(msg);
    info->firmware.minor = AM_MessageGetU8(msg);
    info->firmware.patch = AM_MessageGetU8(msg);

    if (state > ZIGBEE_STATE_SCANNING)
        return DC_ERR_INVALID;

    info->state = (ZigbeeState)state;
    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutApsDataConfirm(struct am_message *msg, const ZigbeeApsDataConfirm *confirm)
{
    AM_MessagePutU32(msg, confirm->tag);
    AM_MessagePutU8(msg, confirm->status);
    AM_MessagePutU8(msg, confirm->apsStatus);
    AM_MessagePutU8(msg, confirm->stackStatus);
    AM_MessagePutU8(msg, confirm->dstAddrMode);
    AM_MessagePutU16(msg, confirm->dstAddress);
    AM_MessagePutU8(msg, confirm->dstEndpoint);
    AM_MessagePutU8(msg, confirm->srcEndpoint);
}

DcStatus ZigbeeMsg_GetApsDataConfirm(struct am_message *msg, ZigbeeApsDataConfirm *confirm)
{
    confirm->tag = AM_MessageGetU32(msg);
    confirm->status = AM_MessageGetU8(msg);
    confirm->apsStatus = AM_MessageGetU8(msg);
    confirm->stackStatus = AM_MessageGetU8(msg);
    confirm->dstAddrMode = AM_MessageGetU8(msg);
    confirm->dstAddress = AM_MessageGetU16(msg);
    confirm->dstEndpoint = AM_MessageGetU8(msg);
    confirm->srcEndpoint = AM_MessageGetU8(msg);

    if (confirm->status > ZIGBEE_CONFIRM_INVALID)
        return DC_ERR_INVALID;

    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutApsDataIndication(struct am_message *msg, const ZigbeeApsDataIndication *indication)
{
    AM_MessagePutU8(msg, indication->dstAddrMode);
    AM_MessagePutU16(msg, indication->dstAddress);
    AM_MessagePutU8(msg, indication->dstEndpoint);
    AM_MessagePutU8(msg, indication->srcAddrMode);
    AM_MessagePutU16(msg, indication->srcAddress);
    AM_MessagePutU64(msg, indication->srcExtAddress);
    AM_MessagePutU8(msg, indication->srcEndpoint);
    AM_MessagePutU16(msg, indication->profileId);
    AM_MessagePutU16(msg, indication->clusterId);
    AM_MessagePutU8(msg, indication->linkQuality);
    AM_MessagePutU8(msg, indication->securityStatus);
    AM_MessagePutBlob(msg, indication->asduLength, (unsigned char *)indication->asdu);
}

DcStatus ZigbeeMsg_GetApsDataIndication(struct am_message *msg, ZigbeeApsDataIndication *indication)
{
    indication->dstAddrMode = AM_MessageGetU8(msg);
    indication->dstAddress = AM_MessageGetU16(msg);
    indication->dstEndpoint = AM_MessageGetU8(msg);
    indication->srcAddrMode = AM_MessageGetU8(msg);
    indication->srcAddress = AM_MessageGetU16(msg);
    indication->srcExtAddress = AM_MessageGetU64(msg);
    indication->srcEndpoint = AM_MessageGetU8(msg);
    indication->profileId = AM_MessageGetU16(msg);
    indication->clusterId = AM_MessageGetU16(msg);
    indication->linkQuality = AM_MessageGetU8(msg);
    indication->securityStatus = AM_MessageGetU8(msg);

    if (!zigbeeMsgGetAsdu(msg, indication->asdu, &indication->asduLength))
        return DC_ERR_INVALID;

    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutDeviceAnnce(struct am_message *msg, const ZigbeeDeviceAnnce *joined)
{
    AM_MessagePutU16(msg, joined->networkAddress);
    AM_MessagePutU64(msg, joined->ieee);
    AM_MessagePutU8(msg, joined->capability);
}

DcStatus ZigbeeMsg_GetDeviceAnnce(struct am_message *msg, ZigbeeDeviceAnnce *joined)
{
    joined->networkAddress = AM_MessageGetU16(msg);
    joined->ieee = AM_MessageGetU64(msg);
    joined->capability = AM_MessageGetU8(msg);
    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutLeft(struct am_message *msg, const ZigbeeLeft *left)
{
    AM_MessagePutU16(msg, left->networkAddress);
    AM_MessagePutU64(msg, left->ieee);
    AM_MessagePutU8(msg, left->rejoin);
    AM_MessagePutU8(msg, left->reported);
}

DcStatus ZigbeeMsg_GetLeft(struct am_message *msg, ZigbeeLeft *left)
{
    left->networkAddress = AM_MessageGetU16(msg);
    left->ieee = AM_MessageGetU64(msg);
    left->rejoin = AM_MessageGetU8(msg);
    left->reported = AM_MessageGetU8(msg);

    if (left->rejoin > 1 || left->reported > 1)
        return DC_ERR_INVALID;

    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutAddress(struct am_message *msg, const ZigbeeAddressChange *address)
{
    AM_MessagePutU8(msg, address->reason);
    AM_MessagePutU16(msg, address->networkAddress);
    AM_MessagePutU64(msg, address->ieee);
}

DcStatus ZigbeeMsg_GetAddress(struct am_message *msg, ZigbeeAddressChange *address)
{
    address->reason = AM_MessageGetU8(msg);
    address->networkAddress = AM_MessageGetU16(msg);
    address->ieee = AM_MessageGetU64(msg);

    if (address->reason < ZIGBEE_ADDRESS_LEARNED || address->reason > ZIGBEE_ADDRESS_CONFLICT)
        return DC_ERR_INVALID;

    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutPolled(struct am_message *msg, const ZigbeePolled *polled)
{
    AM_MessagePutU16(msg, polled->networkAddress);
    AM_MessagePutU64(msg, polled->ieee);
    AM_MessagePutU8(msg, polled->framePending);
}

DcStatus ZigbeeMsg_GetPolled(struct am_message *msg, ZigbeePolled *polled)
{
    polled->networkAddress = AM_MessageGetU16(msg);
    polled->ieee = AM_MessageGetU64(msg);
    polled->framePending = AM_MessageGetU8(msg);

    if (polled->framePending > 1)
        return DC_ERR_INVALID;

    return zigbeeMsgEnd(msg);
}

void ZigbeeMsg_PutPermitJoining(struct am_message *msg, const ZigbeePermitJoining *joining)
{
    AM_MessagePutU16(msg, joining->seconds);
}

DcStatus ZigbeeMsg_GetPermitJoining(struct am_message *msg, ZigbeePermitJoining *joining)
{
    uint16_t seconds = AM_MessageGetU16(msg);

    if (seconds > 0xFF)
        return DC_ERR_INVALID;

    joining->seconds = (uint8_t)seconds;
    return zigbeeMsgEnd(msg);
}
