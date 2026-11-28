/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef ZDP_CODEC_H
#define ZDP_CODEC_H

/* The device profile's requests p4 sends and the responses it reads (Zigbee R23.1 2.4.3
   and 2.4.4): an interview's Node_Desc, Active_EP and Simple_Desc; Bind, Unbind and
   Mgmt_Bind for the bindings; Mgmt_Lqi for the neighbour tables; Mgmt_Leave. Pure codecs
   over the caller's octets; a response is outside input, read as untrusted. */

#include <stdint.h>
#include "dc_status.h"

#define ZDP_CODEC_PROFILE 0x0000           /* the device profile's id (R23 2.4) */
#define ZDP_CODEC_RESPONSE 0x8000          /* set in a response's cluster */
#define ZDP_CODEC_NODE_DESC_REQ 0x0002
#define ZDP_CODEC_SIMPLE_DESC_REQ 0x0004
#define ZDP_CODEC_ACTIVE_EP_REQ 0x0005
#define ZDP_CODEC_NODE_DESC_RSP 0x8002
#define ZDP_CODEC_SIMPLE_DESC_RSP 0x8004
#define ZDP_CODEC_ACTIVE_EP_RSP 0x8005
#define ZDP_CODEC_BIND_REQ 0x0021
#define ZDP_CODEC_UNBIND_REQ 0x0022
#define ZDP_CODEC_MGMT_LQI_REQ 0x0031
#define ZDP_CODEC_MGMT_BIND_REQ 0x0033
#define ZDP_CODEC_MGMT_LEAVE_REQ 0x0034
#define ZDP_CODEC_BIND_RSP 0x8021
#define ZDP_CODEC_UNBIND_RSP 0x8022
#define ZDP_CODEC_MGMT_LQI_RSP 0x8031
#define ZDP_CODEC_MGMT_BIND_RSP 0x8033
#define ZDP_CODEC_SUCCESS 0x00
#define ZDP_CODEC_NOT_SUPPORTED 0x84    /* Table 2-139 */
#define ZDP_CODEC_NOT_PERMITTED 0x8b

#define ZDP_CODEC_NODE_DESC_LEN 13          /* Figure 2-34's fields */
#define ZDP_CODEC_ENDPOINT_MAX 8            /* a house size: real devices have one to four */
#define ZDP_CODEC_CLUSTER_MAX 32            /* in one list of a simple descriptor */
#define ZDP_CODEC_BIND_RECORD_MAX 8     /* in one Mgmt_Bind_rsp: a group record is 14 octets */
#define ZDP_CODEC_BIND_GROUP 0x01       /* a binding record's destination modes (Table 2-106) */
#define ZDP_CODEC_BIND_IEEE 0x03
#define ZDP_CODEC_LQI_RECORD_MAX 3      /* in one Mgmt_Lqi_rsp: a record is 22 octets */
#define ZDP_CODEC_LQI_RECORD_LEN 22     /* Table 2-127's NeighborTableList record */

typedef struct ZdpSimpleDesc
{
    uint8_t endpoint;
    uint16_t profileId;
    uint16_t deviceId;
    uint8_t deviceVersion;
    uint8_t inputCount;
    uint16_t inputClusters[ZDP_CODEC_CLUSTER_MAX];
    uint8_t outputCount;
    uint16_t outputClusters[ZDP_CODEC_CLUSTER_MAX];
} ZdpSimpleDesc;

/* The fields every response here starts with: its sequence number, status and the
   network address it is about. */
typedef struct ZdpCodecHeader
{
    uint8_t sequence;
    uint8_t status;
    uint16_t networkAddress;
} ZdpCodecHeader;

/* Table 2-106's BindingTableList record; dstGroup for a group, dstIeee and dstEndpoint else. */
typedef struct ZdpCodecBindRecord
{
    uint64_t srcIeee;
    uint8_t srcEndpoint;
    uint16_t clusterId;
    uint8_t dstMode;
    uint16_t dstGroup;
    uint64_t dstIeee;
    uint8_t dstEndpoint;
} ZdpCodecBindRecord;

/* A Mgmt_Bind_rsp (Figure 2-90): entries, start and count are 0 when the answer is too
   short for them, as legacy deCONZ reads it. */
typedef struct ZdpCodecBindTable
{
    uint8_t sequence;
    uint8_t status;
    uint8_t entries;                /* BindingTableEntries: the device's whole table */
    uint8_t startIndex;
    uint8_t count;                  /* BindingTableListCount: this page's */
    uint32_t recordCount;           /* the records read */
    int isMalformed;                /* a record cut short or of a mode not known, which ends the list */
    ZdpCodecBindRecord records[ZDP_CODEC_BIND_RECORD_MAX];
} ZdpCodecBindTable;

/* Table 2-127's NeighborTableList record (R23.1 2.4.4.3.2): a neighbour of the node that
   answered, its addresses, its kind and how the node hears it. */
typedef struct ZdpCodecLqiRecord
{
    uint64_t extendedPanId;
    uint64_t ieee;
    uint16_t networkAddress;
    uint8_t deviceType;             /* 0 coordinator, 1 router, 2 end device, 3 unknown */
    uint8_t rxOnWhenIdle;           /* 0 off, 1 on, 2 unknown */
    uint8_t relationship;           /* 0 parent, 1 child, 2 sibling, 3 none, 4 previous child */
    uint8_t permitJoining;          /* 0 not accepting, 1 accepting, 2 unknown */
    uint8_t depth;
    uint8_t lqi;
} ZdpCodecLqiRecord;

/* A Mgmt_Lqi_rsp (Figure 2-91): entries, start and count are 0 when the answer is too
   short for them. */
typedef struct ZdpCodecLqiTable
{
    uint8_t sequence;
    uint8_t status;
    uint8_t entries;                /* NeighborTableEntries: the node's whole table */
    uint8_t startIndex;
    uint8_t count;                  /* NeighborTableListCount: this page's */
    uint32_t recordCount;           /* the records read */
    int isMalformed;                /* a record cut short, or more of them than a page holds */
    ZdpCodecLqiRecord records[ZDP_CODEC_LQI_RECORD_MAX];
} ZdpCodecLqiTable;

/* A request's payload into out; its length, 0 when cap is too small. */
uint32_t ZdpCodec_NodeDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap);
uint32_t ZdpCodec_ActiveEpReq(uint8_t sequence, uint16_t networkAddress, uint8_t *out, uint32_t cap);
uint32_t ZdpCodec_SimpleDescReq(uint8_t sequence, uint16_t networkAddress, uint8_t endpoint, uint8_t *out,
                                uint32_t cap);

/* Figure 2-28's Bind_req for a unicast binding: the source's IEEE address, endpoint and
   cluster, then the destination's IEEE address and endpoint. */
uint32_t ZdpCodec_BindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                          uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap);
/* Figure 2-29's Unbind_req: the same fields. */
uint32_t ZdpCodec_UnbindReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                            uint64_t dstIeee, uint8_t dstEndpoint, uint8_t *out, uint32_t cap);
/* Both of a group (Figure 2-28's DstAddrMode 0x01), as legacy binds a groupcast binding:
   the group's address, no endpoint; an Unbind_req has the same octets under its own cluster. */
uint32_t ZdpCodec_BindGroupReq(uint8_t sequence, uint64_t srcIeee, uint8_t srcEndpoint, uint16_t clusterId,
                               uint16_t group, uint8_t *out, uint32_t cap);
/* Figure 2-34's Mgmt_Bind_req: the index the table is read from. */
uint32_t ZdpCodec_MgmtBindReq(uint8_t sequence, uint8_t startIndex, uint8_t *out, uint32_t cap);
uint32_t ZdpCodec_MgmtLqiReq(uint8_t sequence, uint8_t startIndex, uint8_t *out, uint32_t cap);
/* Mgmt_Leave_req (R23 2.4.3.3.5): the device that is to leave, its IEEE address; no rejoin,
   its children not asked to leave. */
uint32_t ZdpCodec_MgmtLeaveReq(uint8_t sequence, uint64_t ieee, uint8_t *out, uint32_t cap);

/* DC_ERR_INVALID when a response is shorter than its header. */
DcStatus ZdpCodec_ParseHeader(const uint8_t *asdu, uint32_t length, ZdpCodecHeader *header);

/* The bodies of successful responses: DC_ERR_INVALID when one is cut short, or its
   lengths disagree with its octets; DC_ERR_NO_SPACE when it holds more than the
   limits above. Nothing is written to out unless DC_OK. */
DcStatus ZdpCodec_ParseNodeDesc(const uint8_t *asdu, uint32_t length, uint8_t out[ZDP_CODEC_NODE_DESC_LEN]);
DcStatus ZdpCodec_ParseActiveEp(const uint8_t *asdu, uint32_t length, uint8_t out[ZDP_CODEC_ENDPOINT_MAX],
                                uint32_t *count);
DcStatus ZdpCodec_ParseSimpleDesc(const uint8_t *asdu, uint32_t length, ZdpSimpleDesc *out);
/* Table 2-40's fields alone, end octets of them, as legacy keeps a simple descriptor in
   zll.db's device_descriptors; and written so, its length returned, 0 when cap is short. */
DcStatus ZdpCodec_ParseSimpleBody(const uint8_t *body, uint32_t end, ZdpSimpleDesc *out);
uint32_t ZdpCodec_PutSimpleBody(const ZdpSimpleDesc *desc, uint8_t *out, uint32_t cap);

/* A response of a sequence number and a status only, as Bind_rsp and Unbind_rsp are (Figure 2-79):
   DC_ERR_INVALID when it is shorter than those. */
DcStatus ZdpCodec_ParseStatus(const uint8_t *asdu, uint32_t length, uint8_t *sequence, uint8_t *status);
/* A Mgmt_Bind_rsp: DC_ERR_INVALID when it is shorter than its sequence number and
   status; the records only when the status is SUCCESS, those that fit and are whole. */
DcStatus ZdpCodec_ParseBindTable(const uint8_t *asdu, uint32_t length, ZdpCodecBindTable *out);
/* A Mgmt_Lqi_rsp's page: DC_ERR_INVALID when it has not even a sequence number and a status. */
DcStatus ZdpCodec_ParseLqiTable(const uint8_t *asdu, uint32_t length, ZdpCodecLqiTable *out);

/* The manufacturer code of a node descriptor (Figure 2-34). */
uint16_t ZdpCodec_ManufacturerCode(const uint8_t nodeDesc[ZDP_CODEC_NODE_DESC_LEN]);

#endif /* ZDP_CODEC_H */
