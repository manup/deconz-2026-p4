/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "apsde.h"
#include "dc_mem.h"
#include "model.h"
#include "zcl_spec.h"
#include "zdp_spec.h"

#define APSDE_OWNER_SHIFT 28u

void Apsde_Init(Apsde *apsde, const ApsdeSink *sink)
{
    Dc_memset(apsde, 0, sizeof(*apsde));
    apsde->sink = *sink;
}

uint8_t Apsde_NextZclSequence(Apsde *apsde)
{
    apsde->zclSequence++;
    return apsde->zclSequence;
}

uint8_t Apsde_NextZdpSequence(Apsde *apsde)
{
    apsde->zdpSequence++;
    return apsde->zdpSequence;
}

void Apsde_ZdpUnicast(ZigbeeApsDataRequest *request, uint16_t networkAddress, uint16_t clusterId, int isAcked)
{
    Dc_memset(request, 0, sizeof(*request));
    request->dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request->dstAddress = networkAddress;
    request->profileId = ZDP_PROFILE;
    request->clusterId = clusterId;

    if (isAcked)
        request->txOptions = ZIGBEE_TX_OPTION_ACK;
}

void Apsde_ZclUnicast(ZigbeeApsDataRequest *request, uint16_t networkAddress, uint8_t endpoint, uint16_t clusterId,
                    int isAcked)
{
    Dc_memset(request, 0, sizeof(*request));
    request->dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request->dstAddress = networkAddress;
    request->dstEndpoint = endpoint;
    request->srcEndpoint = MODEL_ENDPOINT;
    request->profileId = ZCL_PROFILE_HA;
    request->clusterId = clusterId;

    if (isAcked)
        request->txOptions = ZIGBEE_TX_OPTION_ACK;
}

void Apsde_ZclGroupcast(ZigbeeApsDataRequest *request, uint16_t group, uint16_t clusterId)
{
    Dc_memset(request, 0, sizeof(*request));
    request->dstAddrMode = ZIGBEE_ADDR_MODE_GROUP;
    request->dstAddress = group;
    request->dstEndpoint = ZIGBEE_ENDPOINT_BROADCAST;
    request->srcEndpoint = MODEL_ENDPOINT;
    request->profileId = ZCL_PROFILE_HA;
    request->clusterId = clusterId;
}

DcStatus Apsde_DataRequest(Apsde *apsde, ApsdeOwner owner, uint32_t ownerTag, ZigbeeApsDataRequest *request)
{
    request->tag = (uint32_t)owner << APSDE_OWNER_SHIFT | (ownerTag & APSDE_OWNER_TAG_MASK);

    if (!apsde->sink.dataRequest || apsde->sink.dataRequest(apsde->sink.context, request) != DC_OK)
    {
        apsde->stats.requestsRefused++;
        return DC_ERR_NO_SPACE;
    }

    apsde->requestsOut++;
    apsde->stats.requestsSent++;
    return DC_OK;
}

ApsdeOwner Apsde_OnConfirm(Apsde *apsde, const ZigbeeApsDataConfirm *confirm, uint32_t *ownerTag)
{
    if (apsde->requestsOut > 0)
        apsde->requestsOut--;

    apsde->stats.confirms++;
    *ownerTag = confirm->tag & APSDE_OWNER_TAG_MASK;
    return (ApsdeOwner)(confirm->tag >> APSDE_OWNER_SHIFT);
}

void Apsde_OnNetworkDown(Apsde *apsde)
{
    apsde->requestsOut = 0;
}

int Apsde_IsBusy(const Apsde *apsde)
{
    return apsde->requestsOut >= APSDE_REQUESTS_OUT_MAX;
}

DcStatus Apsde_AddReceiver(Apsde *apsde, const ApsdeReceiver *receiver)
{
    if (apsde->receiverCount == APSDE_RECEIVERS_MAX)
        return DC_ERR_NO_SPACE;

    apsde->receivers[apsde->receiverCount] = *receiver;
    apsde->receiverCount++;
    return DC_OK;
}

void Apsde_ReadIndication(const ZigbeeApsDataIndication *aps, ApsdeIndication *out)
{
    Dc_memset(out, 0, sizeof(*out));
    out->aps = aps;

    if (aps->profileId == ZDP_PROFILE || ZclCodec_ParseHeader(aps->asdu, aps->asduLength, &out->zcl) != DC_OK)
        return;

    out->isZcl = 1;
    out->payload = aps->asdu + out->zcl.payloadOffset;
    out->payloadLength = aps->asduLength - out->zcl.payloadOffset;
}

void Apsde_OnIndication(Apsde *apsde, const ZigbeeApsDataIndication *aps, uint32_t nowMs)
{
    ApsdeIndication indication;
    ZclCodecHandling handling = ZCL_CODEC_NOT_PROCESSED;
    uint32_t i;

    apsde->stats.indications++;
    Apsde_ReadIndication(aps, &indication);

    for (i = 0; i < apsde->receiverCount; i++)
        handling = apsde->receivers[i].onIndication(apsde->receivers[i].context, &indication, handling, nowMs);
}
