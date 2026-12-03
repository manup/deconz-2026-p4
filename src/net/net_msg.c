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
#include "net_msg.h"

/* DC_OK when every field read cleanly and nothing is left over. */
static DcStatus netMsgEnd(const struct am_message *msg)
{
    if (msg->status != AM_MSG_STATUS_OK || msg->pos != msg->size)
        return DC_ERR_INVALID;

    return DC_OK;
}

/* The ASDU blob into asdu; 0 when it is longer than NET_ASDU_MAX. */
static int netMsgGetAsdu(struct am_message *msg, uint8_t *asdu, uint16_t *length)
{
    am_blob blob;

    blob = AM_MessageGetBlob(msg);

    if (blob.size > NET_ASDU_MAX)
        return 0;

    Dc_memcpy(asdu, blob.data, blob.size);
    *length = (uint16_t)blob.size;
    return 1;
}

static int netMsgValidAddrMode(uint8_t mode)
{
    return mode == NET_ADDR_MODE_GROUP || mode == NET_ADDR_MODE_NWK || mode == NET_ADDR_MODE_IEEE;
}

void NetMsg_PutDataRequest(struct am_message *msg, const NetDataRequest *request)
{
    AM_MessagePutU16(msg, request->tag);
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

DcStatus NetMsg_GetDataRequest(struct am_message *msg, NetDataRequest *request)
{
    request->tag = AM_MessageGetU16(msg);
    request->dstAddrMode = AM_MessageGetU8(msg);
    request->dstAddress = AM_MessageGetU16(msg);
    request->dstExtAddress = AM_MessageGetU64(msg);
    request->dstEndpoint = AM_MessageGetU8(msg);
    request->srcEndpoint = AM_MessageGetU8(msg);
    request->profileId = AM_MessageGetU16(msg);
    request->clusterId = AM_MessageGetU16(msg);
    request->txOptions = AM_MessageGetU8(msg);
    request->radius = AM_MessageGetU8(msg);

    if (!netMsgGetAsdu(msg, request->asdu, &request->asduLength))
        return DC_ERR_INVALID;

    if (!netMsgValidAddrMode(request->dstAddrMode))
        return DC_ERR_INVALID;

    return netMsgEnd(msg);
}

void NetMsg_PutPermitJoin(struct am_message *msg, const NetPermitJoin *permit)
{
    AM_MessagePutU16(msg, permit->tag);
    AM_MessagePutU8(msg, permit->seconds);
}

DcStatus NetMsg_GetPermitJoin(struct am_message *msg, NetPermitJoin *permit)
{
    permit->tag = AM_MessageGetU16(msg);
    permit->seconds = AM_MessageGetU8(msg);
    return netMsgEnd(msg);
}

void NetMsg_PutForget(struct am_message *msg, const NetForget *forget)
{
    AM_MessagePutU16(msg, forget->tag);
    AM_MessagePutU64(msg, forget->ieee);
}

DcStatus NetMsg_GetForget(struct am_message *msg, NetForget *forget)
{
    forget->tag = AM_MessageGetU16(msg);
    forget->ieee = AM_MessageGetU64(msg);
    return netMsgEnd(msg);
}

void NetMsg_PutState(struct am_message *msg, const NetInfo *info)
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

DcStatus NetMsg_GetState(struct am_message *msg, NetInfo *info)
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

    if (state > NET_STATE_SCANNING)
        return DC_ERR_INVALID;

    info->state = (NetState)state;
    return netMsgEnd(msg);
}

void NetMsg_PutDataConfirm(struct am_message *msg, const NetDataConfirm *confirm)
{
    AM_MessagePutU16(msg, confirm->tag);
    AM_MessagePutU8(msg, confirm->status);
    AM_MessagePutU8(msg, confirm->apsStatus);
    AM_MessagePutU8(msg, confirm->stackStatus);
    AM_MessagePutU8(msg, confirm->dstAddrMode);
    AM_MessagePutU16(msg, confirm->dstAddress);
    AM_MessagePutU8(msg, confirm->dstEndpoint);
    AM_MessagePutU8(msg, confirm->srcEndpoint);
}

DcStatus NetMsg_GetDataConfirm(struct am_message *msg, NetDataConfirm *confirm)
{
    confirm->tag = AM_MessageGetU16(msg);
    confirm->status = AM_MessageGetU8(msg);
    confirm->apsStatus = AM_MessageGetU8(msg);
    confirm->stackStatus = AM_MessageGetU8(msg);
    confirm->dstAddrMode = AM_MessageGetU8(msg);
    confirm->dstAddress = AM_MessageGetU16(msg);
    confirm->dstEndpoint = AM_MessageGetU8(msg);
    confirm->srcEndpoint = AM_MessageGetU8(msg);

    if (confirm->status > NET_CONFIRM_INVALID)
        return DC_ERR_INVALID;

    return netMsgEnd(msg);
}

void NetMsg_PutDataIndication(struct am_message *msg, const NetDataIndication *indication)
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

DcStatus NetMsg_GetDataIndication(struct am_message *msg, NetDataIndication *indication)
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

    if (!netMsgGetAsdu(msg, indication->asdu, &indication->asduLength))
        return DC_ERR_INVALID;

    return netMsgEnd(msg);
}

void NetMsg_PutJoined(struct am_message *msg, const NetJoined *joined)
{
    AM_MessagePutU16(msg, joined->networkAddress);
    AM_MessagePutU64(msg, joined->ieee);
    AM_MessagePutU8(msg, joined->capability);
}

DcStatus NetMsg_GetJoined(struct am_message *msg, NetJoined *joined)
{
    joined->networkAddress = AM_MessageGetU16(msg);
    joined->ieee = AM_MessageGetU64(msg);
    joined->capability = AM_MessageGetU8(msg);
    return netMsgEnd(msg);
}

void NetMsg_PutLeft(struct am_message *msg, const NetLeft *left)
{
    AM_MessagePutU16(msg, left->networkAddress);
    AM_MessagePutU64(msg, left->ieee);
    AM_MessagePutU8(msg, left->rejoin);
    AM_MessagePutU8(msg, left->reported);
}

DcStatus NetMsg_GetLeft(struct am_message *msg, NetLeft *left)
{
    left->networkAddress = AM_MessageGetU16(msg);
    left->ieee = AM_MessageGetU64(msg);
    left->rejoin = AM_MessageGetU8(msg);
    left->reported = AM_MessageGetU8(msg);

    if (left->rejoin > 1 || left->reported > 1)
        return DC_ERR_INVALID;

    return netMsgEnd(msg);
}

void NetMsg_PutAddress(struct am_message *msg, const NetAddressChange *address)
{
    AM_MessagePutU8(msg, address->reason);
    AM_MessagePutU16(msg, address->networkAddress);
    AM_MessagePutU64(msg, address->ieee);
}

DcStatus NetMsg_GetAddress(struct am_message *msg, NetAddressChange *address)
{
    address->reason = AM_MessageGetU8(msg);
    address->networkAddress = AM_MessageGetU16(msg);
    address->ieee = AM_MessageGetU64(msg);

    if (address->reason < NET_ADDRESS_LEARNED || address->reason > NET_ADDRESS_CONFLICT)
        return DC_ERR_INVALID;

    return netMsgEnd(msg);
}

void NetMsg_PutPolled(struct am_message *msg, const NetPolled *polled)
{
    AM_MessagePutU16(msg, polled->networkAddress);
    AM_MessagePutU64(msg, polled->ieee);
    AM_MessagePutU8(msg, polled->framePending);
}

DcStatus NetMsg_GetPolled(struct am_message *msg, NetPolled *polled)
{
    polled->networkAddress = AM_MessageGetU16(msg);
    polled->ieee = AM_MessageGetU64(msg);
    polled->framePending = AM_MessageGetU8(msg);

    if (polled->framePending > 1)
        return DC_ERR_INVALID;

    return netMsgEnd(msg);
}

void NetMsg_PutJoining(struct am_message *msg, const NetJoining *joining)
{
    AM_MessagePutU16(msg, joining->seconds);
}

DcStatus NetMsg_GetJoining(struct am_message *msg, NetJoining *joining)
{
    uint16_t seconds = AM_MessageGetU16(msg);

    if (seconds > 0xFF)
        return DC_ERR_INVALID;

    joining->seconds = (uint8_t)seconds;
    return netMsgEnd(msg);
}
