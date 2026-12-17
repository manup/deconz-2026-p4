/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "zdp_codec.h"
#include "dc_mem.h"
#include "u_bstream_ex.h"

#define ZDP_CODEC_HEADER_LEN 4          /* sequence, status, NWKAddrOfInterest */
#define ZDP_CODEC_SIMPLE_FIXED_LEN 6    /* endpoint, profile, device, version */

#define ZDP_CODEC_BIND_TABLE_HEADER_LEN 5   /* sequence, status, entries, start index, list count */
#define ZDP_CODEC_BIND_RECORD_FIXED_LEN 12  /* source IEEE and endpoint, cluster, destination mode */
#define ZDP_CODEC_MANUFACTURER_OFFSET 3     /* in a node descriptor (Figure 2-34) */

/* The length a request took, 0 when it did not fit. */
static uint32_t zdpCodecLength(U_BStream *bs)
{
    if (bs->status != U_BSTREAM_OK)
        return 0;

    return (uint32_t)U_bstream_pos(bs);
}

/* sequence, then a NWK address: the start of all three requests */
static void zdpCodecAddressReq(U_BStream *bs, uint8_t sequence, uint16_t networkAddress)
{
    U_bstream_put_u8(bs, sequence);
    U_bstream_put_u16_le(bs, networkAddress);
}

uint32_t ZdpCodec_NodeDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    zdpCodecAddressReq(&bs, sequence, networkAddress);
    return zdpCodecLength(&bs);
}

uint32_t ZdpCodec_ActiveEpReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap)
{
    return ZdpCodec_NodeDescReq(sequence, networkAddress, out, cap);
}

uint32_t ZdpCodec_SimpleDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t endpoint, uint8_t *out,
                                uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    zdpCodecAddressReq(&bs, sequence, networkAddress);
    U_bstream_put_u8(&bs, endpoint);
    return zdpCodecLength(&bs);
}

/* sequence, then Figure 2-28's source: the start of a Bind_req and an Unbind_req */
static void zdpCodecBindSource(U_BStream *bs, uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint,
                               uint16_t clusterId, uint8_t dstMode)
{
    U_bstream_put_u8(bs, sequence);
    U_bstream_put_u64_le(bs, srcIeee);
    U_bstream_put_u8(bs, srcEndpoint);
    U_bstream_put_u16_le(bs, clusterId);
    U_bstream_put_u8(bs, dstMode);
}

uint32_t ZdpCodec_BindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                          uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    zdpCodecBindSource(&bs, sequence, srcIeee, srcEndpoint, clusterId, ZDP_ADDR_MODE_IEEE);
    U_bstream_put_u64_le(&bs, dstIeee);
    U_bstream_put_u8(&bs, dstEndpoint);
    return zdpCodecLength(&bs);
}

uint32_t ZdpCodec_UnbindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                            uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap)
{
    return ZdpCodec_BindReq(sequence, srcIeee, srcEndpoint, clusterId, dstIeee, dstEndpoint, out, cap);
}

uint32_t ZdpCodec_BindGroupReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                               uint16_t group, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    zdpCodecBindSource(&bs, sequence, srcIeee, srcEndpoint, clusterId, ZDP_ADDR_MODE_GROUP);
    U_bstream_put_u16_le(&bs, group);
    return zdpCodecLength(&bs);
}

uint32_t ZdpCodec_MgmtBindReq(uint8_t sequence, uint8_t startIndex, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, sequence);
    U_bstream_put_u8(&bs, startIndex);
    return zdpCodecLength(&bs);
}

uint32_t ZdpCodec_MgmtLqiReq(uint8_t sequence, uint8_t startIndex, uint8_t *out, uint32_t cap)
{
    return ZdpCodec_MgmtBindReq(sequence, startIndex, out, cap);
}

uint32_t ZdpCodec_MgmtLeaveReq(uint8_t sequence, uint64_t ieee, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, sequence);
    U_bstream_put_u64_le(&bs, ieee);
    U_bstream_put_u8(&bs, 0x00);           /* remove children 0, rejoin 0 */
    return zdpCodecLength(&bs);
}

uint32_t ZdpCodec_MgmtPermitJoiningReq(uint8_t sequence, uint8_t permitDuration, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, sequence);
    U_bstream_put_u8(&bs, permitDuration);
    U_bstream_put_u8(&bs, ZDP_TC_SIGNIFICANCE);
    return zdpCodecLength(&bs);
}

DcStatus ZdpCodec_ParseHeader(const uint8_t *asdu, uint32_t length, ZdpCodecHeader *header)
{
    U_BStream bs;
    ZdpCodecHeader read;

    U_bstream_init_read(&bs, asdu, length);
    read.sequence = U_bstream_get_u8(&bs);
    read.status = U_bstream_get_u8(&bs);
    read.networkAddress = U_bstream_get_u16_le(&bs);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    *header = read;
    return DC_OK;
}

DcStatus ZdpCodec_ParseNodeDescRsp(const uint8_t *asdu, uint32_t length, uint8_t out[ZDP_CODEC_NODE_DESC_LEN])
{
    U_BStream bs;

    U_bstream_init_read(&bs, asdu, length);
    U_bstream_seek(&bs, ZDP_CODEC_HEADER_LEN);
    U_bstream_get_bytes(&bs, out, ZDP_CODEC_NODE_DESC_LEN);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    return DC_OK;
}

DcStatus ZdpCodec_ParseActiveEpRsp(const uint8_t *asdu, uint32_t length, uint8_t out[ZDP_CODEC_ENDPOINT_MAX],
                                uint32_t *count)
{
    U_BStream bs;
    uint32_t endpoints;

    U_bstream_init_read(&bs, asdu, length);
    U_bstream_seek(&bs, ZDP_CODEC_HEADER_LEN);
    endpoints = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK || !U_bstream_fits(&bs, endpoints))
        return DC_ERR_INVALID;

    if (endpoints > ZDP_CODEC_ENDPOINT_MAX)
        return DC_ERR_NO_SPACE;

    U_bstream_get_bytes(&bs, out, endpoints);
    *count = endpoints;
    return DC_OK;
}

/* A cluster list of a simple descriptor: its count, then the clusters; 0 when it is cut
   short, or longer than the list holds, which status then says. */
static int zdpCodecClusters(U_BStream *bs, uint8_t *count, uint16_t *clusters, DcStatus *status)
{
    uint32_t n;
    uint32_t i;

    n = U_bstream_get_u8(bs);

    if (bs->status != U_BSTREAM_OK || !U_bstream_fits(bs, 2 * n))
        return 0;

    if (n > ZDP_CODEC_CLUSTER_MAX)
    {
        *status = DC_ERR_NO_SPACE;
        return 0;
    }

    for (i = 0; i < n; i++)
        clusters[i] = U_bstream_get_u16_le(bs);

    *count = (uint8_t)n;
    return 1;
}

DcStatus ZdpCodec_ParseSimpleDescRsp(const uint8_t *asdu, uint32_t length, ZdpCodecSimpleDesc *out)
{
    U_BStream bs;
    uint32_t end;

    U_bstream_init_read(&bs, asdu, length);
    U_bstream_seek(&bs, ZDP_CODEC_HEADER_LEN);
    end = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK || !U_bstream_fits(&bs, end))
        return DC_ERR_INVALID;

    return ZdpCodec_ParseSimpleBody(asdu + U_bstream_pos(&bs), end, out);
}

DcStatus ZdpCodec_ParseSimpleBody(const uint8_t *body, uint32_t end, ZdpCodecSimpleDesc *out)
{
    U_BStream bs;
    ZdpCodecSimpleDesc desc;
    DcStatus status = DC_ERR_INVALID;

    if (end < ZDP_CODEC_SIMPLE_FIXED_LEN + 2)
        return DC_ERR_INVALID;

    Dc_memset(&desc, 0, sizeof(desc));
    U_bstream_init_read(&bs, body, end);
    desc.endpoint = U_bstream_get_u8(&bs);
    desc.profileId = U_bstream_get_u16_le(&bs);
    desc.deviceId = U_bstream_get_u16_le(&bs);
    desc.deviceVersion = (uint8_t)(U_bstream_get_u8(&bs) & 0x0f);

    if (!zdpCodecClusters(&bs, &desc.inputCount, desc.inputClusters, &status) ||
        !zdpCodecClusters(&bs, &desc.outputCount, desc.outputClusters, &status))
        return status;

    /* the descriptor's own length must be exactly its fields */
    if (U_bstream_remaining(&bs) != 0)
        return DC_ERR_INVALID;

    *out = desc;
    return DC_OK;
}

uint32_t ZdpCodec_PutSimpleBody(const ZdpCodecSimpleDesc *desc, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    if (desc->inputCount > ZDP_CODEC_CLUSTER_MAX || desc->outputCount > ZDP_CODEC_CLUSTER_MAX)
        return 0;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, desc->endpoint);
    U_bstream_put_u16_le(&bs, desc->profileId);
    U_bstream_put_u16_le(&bs, desc->deviceId);
    U_bstream_put_u8(&bs, (uint8_t)(desc->deviceVersion & 0x0f));
    U_bstream_put_u8(&bs, desc->inputCount);

    for (i = 0; i < desc->inputCount; i++)
        U_bstream_put_u16_le(&bs, desc->inputClusters[i]);

    U_bstream_put_u8(&bs, desc->outputCount);

    for (i = 0; i < desc->outputCount; i++)
        U_bstream_put_u16_le(&bs, desc->outputClusters[i]);

    return zdpCodecLength(&bs);
}

DcStatus ZdpCodec_ParseBindRsp(const uint8_t *asdu, uint32_t length, uint8_t *sequence, uint8_t *status)
{
    U_BStream bs;
    uint8_t readSequence;
    uint8_t readStatus;

    U_bstream_init_read(&bs, asdu, length);
    readSequence = U_bstream_get_u8(&bs);
    readStatus = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    *sequence = readSequence;
    *status = readStatus;
    return DC_OK;
}

/* One record of a binding table list; 0 when it is cut short or of a destination mode
   whose length is not known. */
static int zdpCodecBindRecord(U_BStream *bs, ZdpCodecBindingRecord *out)
{
    if (!U_bstream_fits(bs, ZDP_CODEC_BIND_RECORD_FIXED_LEN))
        return 0;

    Dc_memset(out, 0, sizeof(*out));
    out->srcIeee = U_bstream_get_u64_le(bs);
    out->srcEndpoint = U_bstream_get_u8(bs);
    out->clusterId = U_bstream_get_u16_le(bs);
    out->dstMode = U_bstream_get_u8(bs);

    if (out->dstMode == ZDP_ADDR_MODE_GROUP)
    {
        out->dstGroup = U_bstream_get_u16_le(bs);
        return bs->status == U_BSTREAM_OK;
    }

    if (out->dstMode != ZDP_ADDR_MODE_IEEE)
        return 0;

    out->dstIeee = U_bstream_get_u64_le(bs);
    out->dstEndpoint = U_bstream_get_u8(bs);
    return bs->status == U_BSTREAM_OK;
}

DcStatus ZdpCodec_ParseMgmtBindRsp(const uint8_t *asdu, uint32_t length, ZdpCodecMgmtBindRsp *out)
{
    U_BStream bs;

    if (length < 2)
        return DC_ERR_INVALID;

    Dc_memset(out, 0, sizeof(*out));
    U_bstream_init_read(&bs, asdu, length);
    out->sequence = U_bstream_get_u8(&bs);
    out->status = U_bstream_get_u8(&bs);

    if (out->status != ZDP_STATUS_SUCCESS || length < ZDP_CODEC_BIND_TABLE_HEADER_LEN)
        return DC_OK;

    out->entries = U_bstream_get_u8(&bs);
    out->startIndex = U_bstream_get_u8(&bs);
    out->count = U_bstream_get_u8(&bs);

    while (out->recordCount < out->count && out->recordCount < ZDP_CODEC_BINDING_RECORD_MAX)
    {
        if (!zdpCodecBindRecord(&bs, &out->records[out->recordCount]))
        {
            out->isMalformed = 1;
            break;
        }

        out->recordCount++;
    }

    return DC_OK;
}

DcStatus ZdpCodec_ParseMgmtLqiRsp(const uint8_t *asdu, uint32_t length, ZdpCodecMgmtLqiRsp *out)
{
    ZdpCodecNeighborRecord *record;
    uint8_t bits;
    U_BStream bs;

    if (length < 2)
        return DC_ERR_INVALID;

    Dc_memset(out, 0, sizeof(*out));
    U_bstream_init_read(&bs, asdu, length);
    out->sequence = U_bstream_get_u8(&bs);
    out->status = U_bstream_get_u8(&bs);

    if (out->status != ZDP_STATUS_SUCCESS || length < ZDP_CODEC_BIND_TABLE_HEADER_LEN)
        return DC_OK;

    out->entries = U_bstream_get_u8(&bs);
    out->startIndex = U_bstream_get_u8(&bs);
    out->count = U_bstream_get_u8(&bs);

    if (out->count > ZDP_CODEC_NEIGHBOR_RECORD_MAX)
        out->isMalformed = 1;

    while (out->recordCount < out->count && out->recordCount < ZDP_CODEC_NEIGHBOR_RECORD_MAX)
    {
        if (!U_bstream_fits(&bs, ZDP_CODEC_NEIGHBOR_RECORD_LEN))
        {
            out->isMalformed = 1;
            break;
        }

        record = &out->records[out->recordCount];
        record->extendedPanId = U_bstream_get_u64_le(&bs);
        record->ieee = U_bstream_get_u64_le(&bs);
        record->networkAddress = U_bstream_get_u16_le(&bs);
        bits = U_bstream_get_u8(&bs);
        record->deviceType = bits & 0x03;
        record->rxOnWhenIdle = (bits >> 2) & 0x03;
        record->relationship = (bits >> 4) & 0x07;
        record->permitJoining = U_bstream_get_u8(&bs) & 0x03;
        record->depth = U_bstream_get_u8(&bs);
        record->lqi = U_bstream_get_u8(&bs);
        out->recordCount++;
    }

    return DC_OK;
}

uint8_t ZdpCodec_LogicalType(const uint8_t nodeDesc[ZDP_CODEC_NODE_DESC_LEN])
{
    return nodeDesc[0] & 0x07u;
}

uint8_t ZdpCodec_MacCapability(const uint8_t nodeDesc[ZDP_CODEC_NODE_DESC_LEN])
{
    return nodeDesc[2];
}

int ZdpCodec_HasInputCluster(const ZdpCodecSimpleDesc *desc, uint16_t cluster)
{
    uint32_t i;

    for (i = 0; i < desc->inputCount; i++)
    {
        if (desc->inputClusters[i] == cluster)
            return 1;
    }

    return 0;
}

uint16_t ZdpCodec_ManufacturerCode(const uint8_t nodeDesc[ZDP_CODEC_NODE_DESC_LEN])
{
    U_BStream bs;

    U_bstream_init_read(&bs, nodeDesc, ZDP_CODEC_NODE_DESC_LEN);
    U_bstream_seek(&bs, ZDP_CODEC_MANUFACTURER_OFFSET);
    return U_bstream_get_u16_le(&bs);
}
