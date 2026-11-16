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

#define MODEL_ZDP_HEADER_LEN 4          /* sequence, status, NWKAddrOfInterest */
#define MODEL_ZDP_SIMPLE_FIXED_LEN 6    /* endpoint, profile, device, version */

#define MODEL_ZDP_BIND_REQ_LEN 22       /* sequence and Figure 2-28 for an IEEE destination */
#define MODEL_ZDP_BIND_GROUP_REQ_LEN 15 /* and for a group: its address, no endpoint */
#define MODEL_ZDP_BIND_TABLE_HEADER_LEN 5   /* sequence, status, entries, start index, list count */
#define MODEL_ZDP_BIND_RECORD_FIXED_LEN 12  /* source IEEE and endpoint, cluster, destination mode */

static uint16_t modelZdpU16(const uint8_t *octets)
{
    return (uint16_t)(octets[0] | (octets[1] << 8));
}

static uint64_t modelZdpU64(const uint8_t *octets)
{
    uint64_t value = 0;
    int i;

    for (i = 7; i >= 0; i--)
        value = (value << 8) | octets[i];

    return value;
}

static void modelZdpPutU16(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)value;
    out[1] = (uint8_t)(value >> 8);
}

static void modelZdpPutU64(uint8_t *out, uint64_t value)
{
    uint32_t i;

    for (i = 0; i < 8; i++)
        out[i] = (uint8_t)(value >> (8 * i));
}

/* sequence, then a NWK address, then extra octets: the shape of all three requests */
static uint32_t modelZdpAddressReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap)
{
    if (cap < 3)
        return 0;

    out[0] = sequence;
    out[1] = (uint8_t)networkAddress;
    out[2] = (uint8_t)(networkAddress >> 8);
    return 3;
}

uint32_t ModelZdp_NodeDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap)
{
    return modelZdpAddressReq(sequence, networkAddress, out, cap);
}

uint32_t ModelZdp_ActiveEpReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap)
{
    return modelZdpAddressReq(sequence, networkAddress, out, cap);
}

uint32_t ModelZdp_SimpleDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t endpoint, uint8_t *out,
                                uint32_t cap)
{
    if (cap < 4 || modelZdpAddressReq(sequence, networkAddress, out, cap) == 0)
        return 0;

    out[3] = endpoint;
    return 4;
}

uint32_t ModelZdp_BindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                          uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap)
{
    if (cap < MODEL_ZDP_BIND_REQ_LEN)
        return 0;

    out[0] = sequence;
    modelZdpPutU64(out + 1, srcIeee);
    out[9] = srcEndpoint;
    out[10] = (uint8_t)clusterId;
    out[11] = (uint8_t)(clusterId >> 8);
    out[12] = MODEL_ZDP_BIND_IEEE;
    modelZdpPutU64(out + 13, dstIeee);
    out[21] = dstEndpoint;
    return MODEL_ZDP_BIND_REQ_LEN;
}

uint32_t ModelZdp_UnbindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                            uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap)
{
    return ModelZdp_BindReq(sequence, srcIeee, srcEndpoint, clusterId, dstIeee, dstEndpoint, out, cap);
}

uint32_t ModelZdp_BindGroupReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                               uint16_t group, uint8_t *out, uint32_t cap)
{
    if (cap < MODEL_ZDP_BIND_GROUP_REQ_LEN)
        return 0;

    out[0] = sequence;
    modelZdpPutU64(out + 1, srcIeee);
    out[9] = srcEndpoint;
    modelZdpPutU16(out + 10, clusterId);
    out[12] = MODEL_ZDP_BIND_GROUP;
    modelZdpPutU16(out + 13, group);
    return MODEL_ZDP_BIND_GROUP_REQ_LEN;
}

uint32_t ModelZdp_MgmtBindReq(uint8_t sequence, uint8_t startIndex, uint8_t *out, uint32_t cap)
{
    if (cap < 2)
        return 0;

    out[0] = sequence;
    out[1] = startIndex;
    return 2;
}

DcStatus ModelZdp_ParseHeader(const uint8_t *asdu, uint32_t length, ModelZdpHeader *header)
{
    if (length < MODEL_ZDP_HEADER_LEN)
        return DC_ERR_INVALID;

    header->sequence = asdu[0];
    header->status = asdu[1];
    header->networkAddress = modelZdpU16(asdu + 2);
    return DC_OK;
}

DcStatus ModelZdp_ParseNodeDesc(const uint8_t *asdu, uint32_t length, uint8_t out[MODEL_NODE_DESC_LEN])
{
    if (length < MODEL_ZDP_HEADER_LEN + MODEL_NODE_DESC_LEN)
        return DC_ERR_INVALID;

    Dc_memcpy(out, asdu + MODEL_ZDP_HEADER_LEN, MODEL_NODE_DESC_LEN);
    return DC_OK;
}

/* Figure 2-58's body: ActiveEPCount, then the endpoints. */
DcStatus ModelZdp_ParseActiveEp(const uint8_t *asdu, uint32_t length, uint8_t out[MODEL_ENDPOINT_MAX],
                                uint32_t *count)
{
    uint32_t endpoints;

    if (length < MODEL_ZDP_HEADER_LEN + 1)
        return DC_ERR_INVALID;

    endpoints = asdu[MODEL_ZDP_HEADER_LEN];

    if (length < MODEL_ZDP_HEADER_LEN + 1 + endpoints)
        return DC_ERR_INVALID;

    if (endpoints > MODEL_ENDPOINT_MAX)
        return DC_ERR_NO_SPACE;

    Dc_memcpy(out, asdu + MODEL_ZDP_HEADER_LEN + 1, endpoints);
    *count = endpoints;
    return DC_OK;
}

/* A cluster list of a simple descriptor: its count, then the clusters; the offset past it, 0 when cut short. */
static uint32_t modelZdpClusters(const uint8_t *body, uint32_t end, uint32_t offset, uint8_t *count,
                                 uint16_t *clusters, DcStatus *status)
{
    uint32_t n;
    uint32_t i;

    if (offset >= end)
        return 0;

    n = body[offset];
    offset++;

    if (offset + 2 * n > end)
        return 0;

    if (n > MODEL_CLUSTER_MAX)
    {
        *status = DC_ERR_NO_SPACE;
        return 0;
    }

    for (i = 0; i < n; i++)
        clusters[i] = modelZdpU16(body + offset + 2 * i);

    *count = (uint8_t)n;
    return offset + 2 * n;
}

/* Figure 2-61's body: the length of the descriptor, then Table 2-40's fields. */
DcStatus ModelZdp_ParseSimpleDesc(const uint8_t *asdu, uint32_t length, ModelSimpleDesc *out)
{
    uint32_t end;

    if (length < MODEL_ZDP_HEADER_LEN + 1)
        return DC_ERR_INVALID;

    end = asdu[MODEL_ZDP_HEADER_LEN];

    if (length < MODEL_ZDP_HEADER_LEN + 1 + end)
        return DC_ERR_INVALID;

    return ModelZdp_ParseSimpleBody(asdu + MODEL_ZDP_HEADER_LEN + 1, end, out);
}

DcStatus ModelZdp_ParseSimpleBody(const uint8_t *body, uint32_t end, ModelSimpleDesc *out)
{
    ModelSimpleDesc desc;
    DcStatus status = DC_ERR_INVALID;
    uint32_t offset;

    if (end < MODEL_ZDP_SIMPLE_FIXED_LEN + 2)
        return DC_ERR_INVALID;

    Dc_memset(&desc, 0, sizeof(desc));
    desc.endpoint = body[0];
    desc.profileId = modelZdpU16(body + 1);
    desc.deviceId = modelZdpU16(body + 3);
    desc.deviceVersion = (uint8_t)(body[5] & 0x0f);
    offset = modelZdpClusters(body, end, MODEL_ZDP_SIMPLE_FIXED_LEN, &desc.inputCount, desc.inputClusters, &status);

    if (offset != 0)
        offset = modelZdpClusters(body, end, offset, &desc.outputCount, desc.outputClusters, &status);

    /* the descriptor's own length must be exactly its fields */
    if (offset == 0 || offset != end)
        return status;

    *out = desc;
    return DC_OK;
}

uint32_t ModelZdp_PutSimpleBody(const ModelSimpleDesc *desc, uint8_t *out, uint32_t cap)
{
    uint32_t length = MODEL_ZDP_SIMPLE_FIXED_LEN + 2 + 2 * ((uint32_t)desc->inputCount + desc->outputCount);
    uint32_t offset;
    uint32_t i;

    if (cap < length || desc->inputCount > MODEL_CLUSTER_MAX || desc->outputCount > MODEL_CLUSTER_MAX)
        return 0;

    out[0] = desc->endpoint;
    modelZdpPutU16(out + 1, desc->profileId);
    modelZdpPutU16(out + 3, desc->deviceId);
    out[5] = (uint8_t)(desc->deviceVersion & 0x0f);
    out[6] = desc->inputCount;
    offset = 7;

    for (i = 0; i < desc->inputCount; i++)
    {
        modelZdpPutU16(out + offset, desc->inputClusters[i]);
        offset += 2;
    }

    out[offset] = desc->outputCount;
    offset++;

    for (i = 0; i < desc->outputCount; i++)
    {
        modelZdpPutU16(out + offset, desc->outputClusters[i]);
        offset += 2;
    }

    return offset;
}

DcStatus ModelZdp_ParseStatus(const uint8_t *asdu, uint32_t length, uint8_t *sequence, uint8_t *status)
{
    if (length < 2)
        return DC_ERR_INVALID;

    *sequence = asdu[0];
    *status = asdu[1];
    return DC_OK;
}

/* One record at offset of a binding table list; the offset past it, 0 when it is cut
   short or of a destination mode whose length is not known. */
static uint32_t modelZdpBindRecord(const uint8_t *asdu, uint32_t length, uint32_t offset, ModelZdpBindRecord *out)
{
    const uint8_t *record = asdu + offset;

    if (offset + MODEL_ZDP_BIND_RECORD_FIXED_LEN > length)
        return 0;

    Dc_memset(out, 0, sizeof(*out));
    out->srcIeee = modelZdpU64(record);
    out->srcEndpoint = record[8];
    out->clusterId = modelZdpU16(record + 9);
    out->dstMode = record[11];
    offset += MODEL_ZDP_BIND_RECORD_FIXED_LEN;

    if (out->dstMode == MODEL_ZDP_BIND_GROUP)
    {
        if (offset + 2 > length)
            return 0;

        out->dstGroup = modelZdpU16(asdu + offset);
        return offset + 2;
    }

    if (out->dstMode != MODEL_ZDP_BIND_IEEE || offset + 9 > length)
        return 0;

    out->dstIeee = modelZdpU64(asdu + offset);
    out->dstEndpoint = asdu[offset + 8];
    return offset + 9;
}

DcStatus ModelZdp_ParseBindTable(const uint8_t *asdu, uint32_t length, ModelZdpBindTable *out)
{
    uint32_t offset = MODEL_ZDP_BIND_TABLE_HEADER_LEN;
    uint32_t next;

    if (length < 2)
        return DC_ERR_INVALID;

    Dc_memset(out, 0, sizeof(*out));
    out->sequence = asdu[0];
    out->status = asdu[1];

    if (out->status != MODEL_ZDP_SUCCESS || length < MODEL_ZDP_BIND_TABLE_HEADER_LEN)
        return DC_OK;

    out->entries = asdu[2];
    out->startIndex = asdu[3];
    out->count = asdu[4];

    while (out->recordCount < out->count && out->recordCount < MODEL_ZDP_BIND_RECORD_MAX)
    {
        next = modelZdpBindRecord(asdu, length, offset, &out->records[out->recordCount]);

        if (next == 0)
        {
            out->isMalformed = 1;
            break;
        }

        offset = next;
        out->recordCount++;
    }

    return DC_OK;
}

uint16_t ModelZdp_ManufacturerCode(const uint8_t nodeDesc[MODEL_NODE_DESC_LEN])
{
    return modelZdpU16(nodeDesc + 3);
}
