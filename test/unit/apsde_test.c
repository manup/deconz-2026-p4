/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/apsde: a request tagged with its owner and counted until its confirm, the confirm
   handed back to that owner with its own tag; the ZCL and ZDP sequence numbers counted
   apart; the budget of requests out; the addressing of the three kinds of request; an
   indication read once and handed to each receiver in turn. */

#include <stdint.h>
#include "harness.h"
#include "apsde.h"
#include "model.h"
#include "zcl_spec.h"
#include "zdp_spec.h"
#include "dc_mem.h"

static uint32_t s_sent;
static uint32_t s_lastTag;
static int s_isRefusing;

static DcStatus testDataRequest(void *context, const ZigbeeApsDataRequest *request)
{
    (void)context;

    if (s_isRefusing)
        return DC_ERR_NO_SPACE;

    s_sent++;
    s_lastTag = request->tag;
    return DC_OK;
}

static void testInit(Apsde *apsde)
{
    ApsdeSink sink = { .dataRequest = testDataRequest, .context = 0 };

    s_sent = 0;
    s_lastTag = 0;
    s_isRefusing = 0;
    Apsde_Init(apsde, &sink);
}

static void testOwners(void)
{
    static const ApsdeOwner owners[] = { APSDE_OWNER_NONE, APSDE_OWNER_DEVICE_MACHINE, APSDE_OWNER_DEVICE,
                                         APSDE_OWNER_MGMT_LQI };
    ZigbeeApsDataRequest request;
    ZigbeeApsDataConfirm confirm;
    Apsde apsde;
    uint32_t ownerTag = 0;
    uint32_t wrong = 0;
    uint32_t i;

    testInit(&apsde);

    for (i = 0; i < sizeof(owners) / sizeof(owners[0]); i++)
    {
        Apsde_ZdpUnicast(&request, 0x1234, ZDP_MGMT_LQI_REQ, 0);

        if (Apsde_DataRequest(&apsde, owners[i], 0x0abcdef0u + i, &request) != DC_OK)
            wrong++;

        Dc_memset(&confirm, 0, sizeof(confirm));
        confirm.tag = s_lastTag;

        if (Apsde_OnConfirm(&apsde, &confirm, &ownerTag) != owners[i] || ownerTag != 0x0abcdef0u + i)
            wrong++;
    }

    CHECK(wrong == 0 && s_sent == 4, "each confirm comes back to its owner, with the owner's own tag");
    CHECK(apsde.requestsOut == 0 && apsde.stats.requestsSent == 4 && apsde.stats.confirms == 4,
          "each counted out, and in again");
    Apsde_DataRequest(&apsde, APSDE_OWNER_DEVICE, 0xf0000001u, &request);
    Apsde_OnConfirm(&apsde, &confirm, &ownerTag);
    Dc_memset(&confirm, 0, sizeof(confirm));
    confirm.tag = s_lastTag;
    CHECK(Apsde_OnConfirm(&apsde, &confirm, &ownerTag) == APSDE_OWNER_DEVICE && ownerTag == 1,
          "an owner's tag is cut to its 28 bits, never into the owner's");
}

static void testBudget(void)
{
    ZigbeeApsDataRequest request;
    ZigbeeApsDataConfirm confirm;
    Apsde apsde;
    uint32_t ownerTag;
    uint32_t i;

    testInit(&apsde);
    Apsde_ZclGroupcast(&request, 0x0005, ZCL_CLUSTER_SCENES);

    for (i = 0; i < APSDE_REQUESTS_OUT_MAX; i++)
        (void)Apsde_DataRequest(&apsde, APSDE_OWNER_NONE, 0, &request);

    CHECK(Apsde_IsBusy(&apsde), "as many out as allowed: busy");
    Dc_memset(&confirm, 0, sizeof(confirm));
    Apsde_OnConfirm(&apsde, &confirm, &ownerTag);
    CHECK(!Apsde_IsBusy(&apsde), "a confirm frees one");
    Apsde_OnNetworkDown(&apsde);

    for (i = 0; i < 3; i++)
        Apsde_OnConfirm(&apsde, &confirm, &ownerTag);

    CHECK(apsde.requestsOut == 0, "the network down: none out, and a late confirm takes none below zero");
    s_isRefusing = 1;
    CHECK(Apsde_DataRequest(&apsde, APSDE_OWNER_NONE, 0, &request) == DC_ERR_NO_SPACE && apsde.requestsOut == 0 &&
              apsde.stats.requestsRefused == 1,
          "a request the network refuses is not counted out");
}

static void testSequences(void)
{
    Apsde apsde;
    uint8_t zcl;
    uint8_t zdp;

    testInit(&apsde);
    zcl = Apsde_NextZclSequence(&apsde);
    zdp = Apsde_NextZdpSequence(&apsde);
    CHECK(zcl == 1 && zdp == 1 && Apsde_NextZclSequence(&apsde) == 2 && Apsde_NextZdpSequence(&apsde) == 2,
          "the ZCL and the ZDP sequence numbers are counted apart, one each for every sender");
    apsde.zclSequence = 0xff;
    CHECK(Apsde_NextZclSequence(&apsde) == 0, "and wrap");
}

static void testAddressing(void)
{
    ZigbeeApsDataRequest request;

    Apsde_ZdpUnicast(&request, 0x1234, ZDP_BIND_REQ, 1);
    CHECK(request.dstAddrMode == ZIGBEE_ADDR_MODE_NWK && request.dstAddress == 0x1234 && request.dstEndpoint == 0 &&
              request.srcEndpoint == 0 && request.profileId == ZDP_PROFILE && request.clusterId == ZDP_BIND_REQ &&
              request.txOptions == ZIGBEE_TX_OPTION_ACK,
          "a ZDP request: to the node's ZDO, endpoint 0, APS acknowledged when asked");
    Apsde_ZdpUnicast(&request, 0x1234, ZDP_MGMT_LEAVE_REQ, 0);
    CHECK(request.clusterId == ZDP_MGMT_LEAVE_REQ && request.txOptions == 0, "and not when not");
    Apsde_ZclUnicast(&request, 0x1234, 0x0b, ZCL_CLUSTER_ON_OFF, 0);
    CHECK(request.dstEndpoint == 0x0b && request.srcEndpoint == MODEL_ENDPOINT && request.profileId == ZCL_PROFILE_HA &&
              request.txOptions == 0,
          "a ZCL frame: from the coordinator's endpoint to the node's, acknowledged only when asked");
    Apsde_ZclUnicast(&request, 0x1234, 0x0b, ZCL_CLUSTER_ON_OFF, 1);
    CHECK(request.txOptions == ZIGBEE_TX_OPTION_ACK, "and acknowledged");
    Apsde_ZclGroupcast(&request, 0x0005, ZCL_CLUSTER_SCENES);
    CHECK(request.dstAddrMode == ZIGBEE_ADDR_MODE_GROUP && request.dstAddress == 0x0005 &&
              request.dstEndpoint == ZIGBEE_ENDPOINT_BROADCAST && request.txOptions == 0,
          "a groupcast: to the group, every endpoint of its members, not acknowledged");
}

static uint32_t s_order[APSDE_RECEIVERS_MAX + 1];
static uint32_t s_orderCount;
static ApsdeIndication s_seen;            /* the last indication a receiver was handed, copied */

static ZclCodecHandling testReceive(void *context, const ApsdeIndication *indication, ZclCodecHandling handling,
                                    uint32_t nowMs)
{
    uint32_t id = (uint32_t)(uintptr_t)context;

    (void)nowMs;
    s_seen = *indication;

    if (s_orderCount <= APSDE_RECEIVERS_MAX)
    {
        s_order[s_orderCount] = id * 10u + (uint32_t)handling;
        s_orderCount++;
    }

    if (id == 2)
        return ZCL_CODEC_PROCESSED;

    return handling;
}

static void testIndications(void)
{
    static const uint8_t report[] = { 0x18, 0x07, 0x0a, 0x00, 0x00, 0x10, 0x01 };
    static const uint8_t lqi[] = { 0x31, 0x00, 0x00 };
    ZigbeeApsDataIndication aps;
    ApsdeIndication read;
    ApsdeReceiver receiver;
    Apsde apsde;
    uint32_t i;

    testInit(&apsde);

    for (i = 1; i <= APSDE_RECEIVERS_MAX; i++)
    {
        receiver.onIndication = testReceive;
        receiver.context = (void *)(uintptr_t)i;
        (void)Apsde_AddReceiver(&apsde, &receiver);
    }

    CHECK(Apsde_AddReceiver(&apsde, &receiver) == DC_ERR_NO_SPACE, "no more receivers than there is room for");
    Dc_memset(&aps, 0, sizeof(aps));
    aps.profileId = ZCL_PROFILE_HA;
    aps.clusterId = ZCL_CLUSTER_ON_OFF;
    Dc_memcpy(aps.asdu, report, sizeof(report));
    aps.asduLength = sizeof(report);
    s_orderCount = 0;
    Apsde_OnIndication(&apsde, &aps, 1000);
    CHECK(s_orderCount == 4 && s_order[0] == 10 + ZCL_CODEC_NOT_PROCESSED && s_order[1] == 20 + ZCL_CODEC_NOT_PROCESSED &&
              s_order[2] == 30 + ZCL_CODEC_PROCESSED && s_order[3] == 40 + ZCL_CODEC_PROCESSED,
          "each receiver in the order added, told what the ones before made of the frame");
    CHECK(s_seen.aps == &aps && s_seen.isZcl && s_seen.zcl.sequence == 0x07 &&
              s_seen.zcl.command == ZCL_CMD_REPORT_ATTRIBUTES && s_seen.payload == aps.asdu + 3 &&
              s_seen.payloadLength == 4 && apsde.stats.indications == 1,
          "a ZCL frame's header read once, its payload after it");

    aps.profileId = ZDP_PROFILE;
    aps.clusterId = ZDP_MGMT_LQI_RSP;
    Dc_memcpy(aps.asdu, lqi, sizeof(lqi));
    aps.asduLength = sizeof(lqi);
    Apsde_ReadIndication(&aps, &read);
    CHECK(!read.isZcl && read.aps == &aps && read.payload == 0, "a ZDP frame has no ZCL header");
    aps.profileId = ZCL_PROFILE_HA;
    aps.asduLength = 2;
    Apsde_ReadIndication(&aps, &read);
    CHECK(!read.isZcl, "nor a ZCL frame cut short");
}

int main(void)
{
    testOwners();
    testBudget();
    testSequences();
    testAddressing();
    testIndications();
    return Harness_Finish("unit.apsde");
}
