/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "model_zdp.h"
#include "dc_mem.h"
#include "u_bstream.h"

#define MODEL_ZDP_HEADER_LEN 4          /* sequence, status, NWKAddrOfInterest */
#define MODEL_ZDP_SIMPLE_FIXED_LEN 6    /* endpoint, profile, device, version */

#define MODEL_ZDP_BIND_TABLE_HEADER_LEN 5   /* sequence, status, entries, start index, list count */
#define MODEL_ZDP_BIND_RECORD_FIXED_LEN 12  /* source IEEE and endpoint, cluster, destination mode */
#define MODEL_ZDP_MANUFACTURER_OFFSET 3     /* in a node descriptor (Figure 2-34) */

/* Octets only read: u_bstream takes no const pointer, and nothing writes through this one. */
static void modelZdpRead(U_BStream *bs, const uint8_t *octets, uint32_t length)
{
    U_bstream_init(bs, (void *)octets, (unsigned long)length);
}

/* The length a request took, 0 when it did not fit. */
static uint32_t modelZdpLength(U_BStream *bs)
{
    if (bs->status != U_BSTREAM_OK)
        return 0;

    return (uint32_t)U_bstream_pos(bs);
}

/* sequence, then a NWK address: the start of all three requests */
static void modelZdpAddressReq(U_BStream *bs, uint8_t sequence, uint16_t networkAddress)
{
    U_bstream_put_u8(bs, sequence);
    U_bstream_put_u16_le(bs, networkAddress);
}

uint32_t ModelZdp_NodeDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    modelZdpAddressReq(&bs, sequence, networkAddress);
    return modelZdpLength(&bs);
}

uint32_t ModelZdp_ActiveEpReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap)
{
    return ModelZdp_NodeDescReq(sequence, networkAddress, out, cap);
}

uint32_t ModelZdp_SimpleDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t endpoint, uint8_t *out,
                                uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    modelZdpAddressReq(&bs, sequence, networkAddress);
    U_bstream_put_u8(&bs, endpoint);
    return modelZdpLength(&bs);
}

/* sequence, then Figure 2-28's source: the start of a Bind_req and an Unbind_req */
static void modelZdpBindSource(U_BStream *bs, uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint,
                               uint16_t clusterId, uint8_t dstMode)
{
    U_bstream_put_u8(bs, sequence);
    U_bstream_put_u64_le(bs, srcIeee);
    U_bstream_put_u8(bs, srcEndpoint);
    U_bstream_put_u16_le(bs, clusterId);
    U_bstream_put_u8(bs, dstMode);
}

uint32_t ModelZdp_BindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                          uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    modelZdpBindSource(&bs, sequence, srcIeee, srcEndpoint, clusterId, MODEL_ZDP_BIND_IEEE);
    U_bstream_put_u64_le(&bs, dstIeee);
    U_bstream_put_u8(&bs, dstEndpoint);
    return modelZdpLength(&bs);
}

uint32_t ModelZdp_UnbindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                            uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap)
{
    return ModelZdp_BindReq(sequence, srcIeee, srcEndpoint, clusterId, dstIeee, dstEndpoint, out, cap);
}

uint32_t ModelZdp_BindGroupReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                               uint16_t group, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    modelZdpBindSource(&bs, sequence, srcIeee, srcEndpoint, clusterId, MODEL_ZDP_BIND_GROUP);
    U_bstream_put_u16_le(&bs, group);
    return modelZdpLength(&bs);
}

uint32_t ModelZdp_MgmtBindReq(uint8_t sequence, uint8_t startIndex, uint8_t *out, uint32_t cap)
{
    U_BStream bs;

    U_bstream_init(&bs, out, cap);
    U_bstream_put_u8(&bs, sequence);
    U_bstream_put_u8(&bs, startIndex);
    return modelZdpLength(&bs);
}

DcStatus ModelZdp_ParseHeader(const uint8_t *asdu, uint32_t length, ModelZdpHeader *header)
{
    U_BStream bs;
    ModelZdpHeader read;

    modelZdpRead(&bs, asdu, length);
    read.sequence = U_bstream_get_u8(&bs);
    read.status = U_bstream_get_u8(&bs);
    read.networkAddress = U_bstream_get_u16_le(&bs);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    *header = read;
    return DC_OK;
}

DcStatus ModelZdp_ParseNodeDesc(const uint8_t *asdu, uint32_t length, uint8_t out[MODEL_NODE_DESC_LEN])
{
    U_BStream bs;

    modelZdpRead(&bs, asdu, length);
    U_bstream_seek(&bs, MODEL_ZDP_HEADER_LEN);
    U_bstream_get_bytes(&bs, out, MODEL_NODE_DESC_LEN);

    if (bs.status != U_BSTREAM_OK)
        return DC_ERR_INVALID;

    return DC_OK;
}

/* Figure 2-58's body: ActiveEPCount, then the endpoints. */
DcStatus ModelZdp_ParseActiveEp(const uint8_t *asdu, uint32_t length, uint8_t out[MODEL_ENDPOINT_MAX],
                                uint32_t *count)
{
    U_BStream bs;
    uint32_t endpoints;

    modelZdpRead(&bs, asdu, length);
    U_bstream_seek(&bs, MODEL_ZDP_HEADER_LEN);
    endpoints = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK || !U_bstream_fits(&bs, endpoints))
        return DC_ERR_INVALID;

    if (endpoints > MODEL_ENDPOINT_MAX)
        return DC_ERR_NO_SPACE;

    U_bstream_get_bytes(&bs, out, endpoints);
    *count = endpoints;
    return DC_OK;
}

/* A cluster list of a simple descriptor: its count, then the clusters; 0 when it is cut
   short, or longer than the list holds, which status then says. */
static int modelZdpClusters(U_BStream *bs, uint8_t *count, uint16_t *clusters, DcStatus *status)
{
    uint32_t n;
    uint32_t i;

    n = U_bstream_get_u8(bs);

    if (bs->status != U_BSTREAM_OK || !U_bstream_fits(bs, 2 * n))
        return 0;

    if (n > MODEL_CLUSTER_MAX)
    {
        *status = DC_ERR_NO_SPACE;
        return 0;
    }

    for (i = 0; i < n; i++)
        clusters[i] = U_bstream_get_u16_le(bs);

    *count = (uint8_t)n;
    return 1;
}

/* Figure 2-61's body: the length of the descriptor, then Table 2-40's fields. */
DcStatus ModelZdp_ParseSimpleDesc(const uint8_t *asdu, uint32_t length, ModelSimpleDesc *out)
{
    U_BStream bs;
    uint32_t end;

    modelZdpRead(&bs, asdu, length);
    U_bstream_seek(&bs, MODEL_ZDP_HEADER_LEN);
    end = U_bstream_get_u8(&bs);

    if (bs.status != U_BSTREAM_OK || !U_bstream_fits(&bs, end))
        return DC_ERR_INVALID;

    return ModelZdp_ParseSimpleBody(asdu + U_bstream_pos(&bs), end, out);
}

DcStatus ModelZdp_ParseSimpleBody(const uint8_t *body, uint32_t end, ModelSimpleDesc *out)
{
    U_BStream bs;
    ModelSimpleDesc desc;
    DcStatus status = DC_ERR_INVALID;

    if (end < MODEL_ZDP_SIMPLE_FIXED_LEN + 2)
        return DC_ERR_INVALID;

    Dc_memset(&desc, 0, sizeof(desc));
    modelZdpRead(&bs, body, end);
    desc.endpoint = U_bstream_get_u8(&bs);
    desc.profileId = U_bstream_get_u16_le(&bs);
    desc.deviceId = U_bstream_get_u16_le(&bs);
    desc.deviceVersion = (uint8_t)(U_bstream_get_u8(&bs) & 0x0f);

    if (!modelZdpClusters(&bs, &desc.inputCount, desc.inputClusters, &status) ||
        !modelZdpClusters(&bs, &desc.outputCount, desc.outputClusters, &status))
        return status;

    /* the descriptor's own length must be exactly its fields */
    if (U_bstream_remaining(&bs) != 0)
        return DC_ERR_INVALID;

    *out = desc;
    return DC_OK;
}

uint32_t ModelZdp_PutSimpleBody(const ModelSimpleDesc *desc, uint8_t *out, uint32_t cap)
{
    U_BStream bs;
    uint32_t i;

    if (desc->inputCount > MODEL_CLUSTER_MAX || desc->outputCount > MODEL_CLUSTER_MAX)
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

    return modelZdpLength(&bs);
}

DcStatus ModelZdp_ParseStatus(const uint8_t *asdu, uint32_t length, uint8_t *sequence, uint8_t *status)
{
    U_BStream bs;
    uint8_t readSequence;
    uint8_t readStatus;

    modelZdpRead(&bs, asdu, length);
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
static int modelZdpBindRecord(U_BStream *bs, ModelZdpBindRecord *out)
{
    if (!U_bstream_fits(bs, MODEL_ZDP_BIND_RECORD_FIXED_LEN))
        return 0;

    Dc_memset(out, 0, sizeof(*out));
    out->srcIeee = U_bstream_get_u64_le(bs);
    out->srcEndpoint = U_bstream_get_u8(bs);
    out->clusterId = U_bstream_get_u16_le(bs);
    out->dstMode = U_bstream_get_u8(bs);

    if (out->dstMode == MODEL_ZDP_BIND_GROUP)
    {
        out->dstGroup = U_bstream_get_u16_le(bs);
        return bs->status == U_BSTREAM_OK;
    }

    if (out->dstMode != MODEL_ZDP_BIND_IEEE)
        return 0;

    out->dstIeee = U_bstream_get_u64_le(bs);
    out->dstEndpoint = U_bstream_get_u8(bs);
    return bs->status == U_BSTREAM_OK;
}

DcStatus ModelZdp_ParseBindTable(const uint8_t *asdu, uint32_t length, ModelZdpBindTable *out)
{
    U_BStream bs;

    if (length < 2)
        return DC_ERR_INVALID;

    Dc_memset(out, 0, sizeof(*out));
    modelZdpRead(&bs, asdu, length);
    out->sequence = U_bstream_get_u8(&bs);
    out->status = U_bstream_get_u8(&bs);

    if (out->status != MODEL_ZDP_SUCCESS || length < MODEL_ZDP_BIND_TABLE_HEADER_LEN)
        return DC_OK;

    out->entries = U_bstream_get_u8(&bs);
    out->startIndex = U_bstream_get_u8(&bs);
    out->count = U_bstream_get_u8(&bs);

    while (out->recordCount < out->count && out->recordCount < MODEL_ZDP_BIND_RECORD_MAX)
    {
        if (!modelZdpBindRecord(&bs, &out->records[out->recordCount]))
        {
            out->isMalformed = 1;
            break;
        }

        out->recordCount++;
    }

    return DC_OK;
}

uint16_t ModelZdp_ManufacturerCode(const uint8_t nodeDesc[MODEL_NODE_DESC_LEN])
{
    U_BStream bs;

    modelZdpRead(&bs, nodeDesc, MODEL_NODE_DESC_LEN);
    U_bstream_seek(&bs, MODEL_ZDP_MANUFACTURER_OFFSET);
    return U_bstream_get_u16_le(&bs);
}
