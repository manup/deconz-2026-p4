/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/zdp/zdp_codec: the requests an interview sends, and the responses it reads,
   the bench plug's own among them; the binding's Bind and Mgmt_Bind, written here as
   the octets Figures 2-28, 2-34 and 2-90 give. */

#include "harness.h"
#include "zdp_codec.h"
#include "dc_mem.h"

/* The LEDVANCE PLUG EU EM T's Simple_Desc_rsp for endpoint 1, its descriptor as deCONZ v2 kept it. */
static const uint8_t s_plugSimple[] = {
    0x33, 0x00, 0x09, 0x64, 0x24,
    0x01, 0x04, 0x01, 0x0a, 0x01, 0x01, 0x0a, 0x00, 0x00, 0x03, 0x00, 0x04, 0x00, 0x05, 0x00, 0x06, 0x00,
    0x05, 0x0b, 0x04, 0x0b, 0x02, 0x07, 0x10, 0xfc, 0x07, 0xfc, 0x04, 0x19, 0x00, 0x00, 0x04, 0x01, 0x04,
    0x06, 0x04
};

static void testRequests(void)
{
    static const uint8_t nodeDesc[] = { 0x31, 0x09, 0x64 };
    static const uint8_t simple[] = { 0x33, 0x09, 0x64, 0xf2 };
    uint8_t out[8];

    CHECK(ZdpCodec_NodeDescReq(0x31, 0x6409, out, sizeof(out)) == 3 && Dc_memcmp(out, nodeDesc, 3) == 0,
          "a Node_Desc_req is the sequence and the address, low octet first");
    CHECK(ZdpCodec_ActiveEpReq(0x31, 0x6409, out, sizeof(out)) == 3 && Dc_memcmp(out, nodeDesc, 3) == 0,
          "an Active_EP_req the same");
    CHECK(ZdpCodec_SimpleDescReq(0x33, 0x6409, 0xf2, out, sizeof(out)) == 4 && Dc_memcmp(out, simple, 4) == 0,
          "a Simple_Desc_req adds the endpoint");
    CHECK(ZdpCodec_SimpleDescReq(0x33, 0x6409, 0xf2, out, 3) == 0, "and is not written into too little room");
}

static void testNodeDescAndEndpoints(void)
{
    static const uint8_t node[] = { 0x31, 0x00, 0x09, 0x64, 0x01, 0x40, 0x8e, 0x89, 0x11, 0x4a, 0x94, 0x01, 0x00,
                                    0x2a, 0x94, 0x01, 0x00 };
    static const uint8_t active[] = { 0x32, 0x00, 0x09, 0x64, 0x02, 0x01, 0xf2 };
    static const uint8_t activeCut[] = { 0x32, 0x00, 0x09, 0x64, 0x03, 0x01, 0xf2 };
    static const uint8_t failed[] = { 0x31, 0x84, 0x09, 0x64 };
    uint8_t desc[ZDP_CODEC_NODE_DESC_LEN];
    uint8_t endpoints[ZDP_CODEC_ENDPOINT_MAX];
    ZdpCodecHeader header;
    uint32_t count = 0;

    CHECK(ZdpCodec_ParseHeader(node, sizeof(node), &header) == DC_OK && header.sequence == 0x31 &&
          header.status == ZDP_STATUS_SUCCESS && header.networkAddress == 0x6409, "a response's header is read");
    CHECK(ZdpCodec_ParseNodeDescRsp(node, sizeof(node), desc) == DC_OK && ZdpCodec_ManufacturerCode(desc) == 0x1189,
          "a node descriptor names its manufacturer code");
    CHECK(ZdpCodec_LogicalType(desc) == ZDP_LOGICAL_TYPE_ROUTER && ZdpCodec_MacCapability(desc) == 0x8e,
          "and its logical type and MAC capability flags");
    CHECK(ZdpCodec_ParseNodeDescRsp(node, sizeof(node) - 1, desc) == DC_ERR_INVALID, "a cut one is refused");
    CHECK(ZdpCodec_ParseActiveEpRsp(active, sizeof(active), endpoints, &count) == DC_OK && count == 2 &&
          endpoints[0] == 0x01 && endpoints[1] == 0xf2, "the active endpoints are read in order");
    CHECK(ZdpCodec_ParseActiveEpRsp(activeCut, sizeof(activeCut), endpoints, &count) == DC_ERR_INVALID,
          "a count beyond the octets is refused");
    CHECK(ZdpCodec_ParseHeader(failed, sizeof(failed), &header) == DC_OK && header.status == 0x84,
          "a failed response still has its header, with its status");
    CHECK(ZdpCodec_ParseHeader(failed, 3, &header) == DC_ERR_INVALID, "a response shorter than a header is refused");
}

static void testSimpleDesc(void)
{
    uint8_t octets[sizeof(s_plugSimple)];
    uint8_t many[5 + 8 + 2 * 40];
    ZdpCodecSimpleDesc desc;
    uint32_t i;

    CHECK(ZdpCodec_ParseSimpleDescRsp(s_plugSimple, sizeof(s_plugSimple), &desc) == DC_OK,
          "the bench plug's simple descriptor is read");
    CHECK(desc.endpoint == 0x01 && desc.profileId == 0x0104 && desc.deviceId == 0x010a && desc.deviceVersion == 1,
          "its endpoint, profile, device and version");
    CHECK(desc.inputCount == 10 && desc.inputClusters[0] == 0x0000 && desc.inputClusters[7] == 0x0702 &&
          desc.inputClusters[9] == 0xfc07, "its ten input clusters");
    CHECK(desc.outputCount == 4 && desc.outputClusters[0] == 0x0019 && desc.outputClusters[3] == 0x0406,
          "its four output clusters");
    CHECK(ZdpCodec_HasInputCluster(&desc, 0x0000) && ZdpCodec_HasInputCluster(&desc, 0x0702) &&
          !ZdpCodec_HasInputCluster(&desc, 0x0019), "it serves its input clusters, not its output ones");

    Dc_memcpy(octets, s_plugSimple, sizeof(octets));
    octets[4] = 0x23;
    CHECK(ZdpCodec_ParseSimpleDescRsp(octets, sizeof(octets), &desc) == DC_ERR_INVALID,
          "a length that disagrees with its fields is refused");
    CHECK(ZdpCodec_ParseSimpleDescRsp(s_plugSimple, sizeof(s_plugSimple) - 1, &desc) == DC_ERR_INVALID,
          "and a descriptor cut short");

    Dc_memset(many, 0, sizeof(many));
    many[4] = 8 + 2 * 40;
    many[5] = 0x01;
    many[11] = 40;

    for (i = 0; i < 40; i++)
        many[12 + 2 * i] = (uint8_t)i;

    many[12 + 80] = 0;
    CHECK(ZdpCodec_ParseSimpleDescRsp(many, 5 + 7 + 80 + 1, &desc) == DC_ERR_NO_SPACE,
          "more clusters than the model keeps are refused, not cut");
}

static void testBindRequests(void)
{
    static const uint8_t bind[] = { 0x41, 0x01, 0x00, 0x00, 0xfe, 0xff, 0xb8, 0xd1, 0xf0, 0x01, 0x06, 0x00, 0x03,
                                    0x0c, 0x0b, 0x0a, 0xff, 0xff, 0x2e, 0x21, 0x00, 0x01 };
    static const uint8_t mgmt[] = { 0x42, 0x03 };
    uint8_t out[32];

    CHECK(ZdpCodec_BindReq(0x41, 0xF0D1B8FFFE000001u, 0x01, 0x0006, 0x00212EFFFF0A0B0Cu, 0x01, out, sizeof(out)) == 22 &&
              Dc_memcmp(out, bind, sizeof(bind)) == 0,
          "a Bind_req is the sequence, the source's address, endpoint and cluster, mode 3, the destination's "
          "address and endpoint, low octets first");
    CHECK(ZdpCodec_BindReq(0x41, 1, 1, 6, 2, 1, out, 21) == 0, "and is not written into too little room");
    CHECK(ZdpCodec_BindGroupReq(0x42, 0xF0D1B8FFFE000001u, 0x01, 0x0008, 0x4e20, out, sizeof(out)) == 15 &&
          out[0] == 0x42 && out[1] == 0x01 && out[8] == 0xf0 && out[9] == 0x01 && out[10] == 0x08 && out[11] == 0x00 &&
          out[12] == 0x01 && out[13] == 0x20 && out[14] == 0x4e,
          "a Bind_req to a group: mode 0x01, the group's address low octet first, no endpoint");
    CHECK(ZdpCodec_BindGroupReq(0x42, 1, 1, 6, 1, out, 14) == 0, "nor that one");
    CHECK(ZdpCodec_MgmtBindReq(0x42, 0x03, out, sizeof(out)) == 2 && Dc_memcmp(out, mgmt, sizeof(mgmt)) == 0,
          "a Mgmt_Bind_req is the sequence and the start index");
}

static void testBindResponses(void)
{
    /* two records of three: a unicast one to the coordinator's endpoint 1, a group one */
    static const uint8_t table[] = { 0x42, 0x00, 0x03, 0x00, 0x02,
                                     0x01, 0x00, 0x00, 0xfe, 0xff, 0xb8, 0xd1, 0xf0, 0x01, 0x06, 0x00, 0x03,
                                     0x0c, 0x0b, 0x0a, 0xff, 0xff, 0x2e, 0x21, 0x00, 0x01,
                                     0x01, 0x00, 0x00, 0xfe, 0xff, 0xb8, 0xd1, 0xf0, 0x01, 0x08, 0x00, 0x01,
                                     0x9a, 0x54 };
    static const uint8_t oddMode[] = { 0x42, 0x00, 0x01, 0x00, 0x01,
                                       0x01, 0x00, 0x00, 0xfe, 0xff, 0xb8, 0xd1, 0xf0, 0x01, 0x06, 0x00, 0x02,
                                       0x34, 0x12 };
    static const uint8_t refused[] = { 0x43, 0x84 };
    static const uint8_t bound[] = { 0x44, 0x00 };
    ZdpCodecMgmtBindRsp out;
    uint8_t sequence = 0;
    uint8_t status = 0xff;

    CHECK(ZdpCodec_ParseBindRsp(bound, sizeof(bound), &sequence, &status) == DC_OK && sequence == 0x44 &&
          status == ZDP_STATUS_SUCCESS, "a Bind_rsp is its sequence and status");
    CHECK(ZdpCodec_ParseBindRsp(bound, 1, &sequence, &status) == DC_ERR_INVALID, "and is no shorter");

    CHECK(ZdpCodec_ParseMgmtBindRsp(table, sizeof(table), &out) == DC_OK && out.sequence == 0x42 &&
          out.entries == 3 && out.startIndex == 0 && out.count == 2 && out.recordCount == 2 && !out.isMalformed,
          "a Mgmt_Bind_rsp page: the table holds three, this page two from index 0");
    CHECK(out.records[0].srcIeee == 0xF0D1B8FFFE000001u && out.records[0].srcEndpoint == 0x01 &&
          out.records[0].clusterId == 0x0006 && out.records[0].dstMode == ZDP_ADDR_MODE_IEEE &&
          out.records[0].dstIeee == 0x00212EFFFF0A0B0Cu && out.records[0].dstEndpoint == 0x01,
          "a unicast record: source, cluster, the destination's address and endpoint");
    CHECK(out.records[1].clusterId == 0x0008 && out.records[1].dstMode == ZDP_ADDR_MODE_GROUP &&
          out.records[1].dstGroup == 0x549a, "a group record: the group, and no endpoint");
    CHECK(ZdpCodec_ParseMgmtBindRsp(table, sizeof(table) - 1, &out) == DC_OK && out.recordCount == 1 && out.isMalformed,
          "a record cut short ends the list, the whole ones before it kept");
    CHECK(ZdpCodec_ParseMgmtBindRsp(oddMode, sizeof(oddMode), &out) == DC_OK && out.recordCount == 0 && out.isMalformed,
          "and so does one of a mode whose length is not known");
    CHECK(ZdpCodec_ParseMgmtBindRsp(refused, sizeof(refused), &out) == DC_OK && out.status == ZDP_STATUS_NOT_SUPPORTED &&
          out.entries == 0 && out.recordCount == 0, "a refusal is its status alone");
    CHECK(ZdpCodec_ParseMgmtBindRsp(table, 4, &out) == DC_OK && out.entries == 0 && out.count == 0,
          "a success too short for its counts reads as an empty table, as deCONZ v2 reads it");
    CHECK(ZdpCodec_ParseMgmtBindRsp(table, 1, &out) == DC_ERR_INVALID, "one without a status is refused");
}

/* Mgmt_Lqi (R23.1 2.4.3.3.2, 2.4.4.3.2): the request its StartIndex; a page of the
   neighbour table, each record's fields from its octets; one cut short, one of more records
   than a page holds, a refusal. */
static void testLqi(void)
{
    static const uint8_t page[] = {
        0x17, 0x00, 0x05, 0x03, 0x02,
        0x37, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,          /* extended PAN id */
        0x80, 0x56, 0x26, 0xfe, 0xff, 0x57, 0x0b, 0x00,          /* 00:0b:57:ff:fe:26:56:80 */
        0x51, 0xef, 0x25, 0x02, 0x01, 0xc8,                      /* a router, rx on, a sibling; depth 1, LQI 200 */
        0x37, 0x42, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x66, 0xfd, 0x0f, 0x01, 0x00, 0x8d, 0x15, 0x00,          /* 00:15:8d:00:01:0f:fd:66 */
        0xe6, 0x9c, 0x12, 0x00, 0x02, 0x7f                       /* an end device, rx off, a child; depth 2, LQI 127 */
    };
    static const uint8_t tooMany[] = { 0x18, 0x00, 0x09, 0x00, 0x04 };
    static const uint8_t refused[] = { 0x19, 0x84 };
    uint8_t out[8];
    uint8_t leave[10];
    uint8_t permit[3];
    ZdpCodecMgmtLqiRsp table;

    CHECK(ZdpCodec_MgmtLqiReq(0x17, 3, out, sizeof(out)) == 2 && out[0] == 0x17 && out[1] == 3,
          "Mgmt_Lqi_req: its sequence number and StartIndex");
    CHECK(ZdpCodec_MgmtLeaveReq(0x18, 0x04CF8CDF3C7F1F80u, out, sizeof(out)) == 0 &&
              ZdpCodec_MgmtLeaveReq(0x18, 0x04CF8CDF3C7F1F80u, leave, sizeof(leave)) == 10 && leave[0] == 0x18 &&
              leave[1] == 0x80 && leave[8] == 0x04 && leave[9] == 0x00,
          "Mgmt_Leave_req: its sequence number, the device's IEEE address little-endian, no rejoin, children kept; "
          "none where it does not fit");
    CHECK(ZdpCodec_MgmtPermitJoiningReq(0x19, 65, out, 2) == 0 &&
              ZdpCodec_MgmtPermitJoiningReq(0x19, 65, permit, sizeof(permit)) == 3 && permit[0] == 0x19 &&
              permit[1] == 65 && permit[2] == 0x01,
          "Mgmt_Permit_Joining_req: its sequence number, the seconds, TC_Significance 1; none where it does not fit");
    CHECK(ZdpCodec_ParseMgmtLqiRsp(page, sizeof(page), &table) == DC_OK && table.sequence == 0x17 && table.entries == 5 &&
              table.startIndex == 3 && table.count == 2 && table.recordCount == 2 && !table.isMalformed,
          "a page: five in the table, two from the fourth");
    CHECK(table.records[0].ieee == 0x000B57FFFE265680u && table.records[0].networkAddress == 0xef51 &&
              table.records[0].deviceType == 1 && table.records[0].rxOnWhenIdle == 1 &&
              table.records[0].relationship == 2 && table.records[0].depth == 1 && table.records[0].lqi == 200 &&
              table.records[0].extendedPanId == 0x4237 && table.records[0].permitJoining == 2,
          "a router heard at LQI 200, a sibling");
    CHECK(table.records[1].ieee == 0x00158D00010FFD66u && table.records[1].deviceType == 2 &&
              table.records[1].rxOnWhenIdle == 0 && table.records[1].relationship == 1 && table.records[1].lqi == 127,
          "an end device, its child");
    CHECK(ZdpCodec_ParseMgmtLqiRsp(page, sizeof(page) - 1, &table) == DC_OK && table.recordCount == 1 && table.isMalformed,
          "a record cut short ends the list, malformed");
    CHECK(ZdpCodec_ParseMgmtLqiRsp(tooMany, sizeof(tooMany), &table) == DC_OK && table.isMalformed && table.recordCount == 0,
          "more records than a page holds: malformed");
    CHECK(ZdpCodec_ParseMgmtLqiRsp(refused, sizeof(refused), &table) == DC_OK && table.status == ZDP_STATUS_NOT_SUPPORTED &&
              table.count == 0,
          "a refusal: its status, no records");
    CHECK(ZdpCodec_ParseMgmtLqiRsp(page, 1, &table) == DC_ERR_INVALID, "one without a status is refused");
}

int main(void)
{
    testRequests();
    testLqi();
    testBindRequests();
    testBindResponses();
    testNodeDescAndEndpoints();
    testSimpleDesc();
    return Harness_Finish("unit.zdp_codec");
}
