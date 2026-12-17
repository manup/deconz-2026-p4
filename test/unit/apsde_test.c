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
   apart; the budget of requests out; the addressing of the three kinds of request. */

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
        Apsde_ZdpUnicast(&request, 0x1234, ZDP_MGMT_LQI_REQ);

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

    Apsde_ZdpUnicast(&request, 0x1234, ZDP_MGMT_LEAVE_REQ);
    CHECK(request.dstAddrMode == ZIGBEE_ADDR_MODE_NWK && request.dstAddress == 0x1234 && request.dstEndpoint == 0 &&
              request.srcEndpoint == 0 && request.profileId == ZDP_PROFILE &&
              request.clusterId == ZDP_MGMT_LEAVE_REQ && request.txOptions == ZIGBEE_TX_OPTION_ACK,
          "a ZDP request: to the node's ZDO, endpoint 0, APS acknowledged");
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

int main(void)
{
    testOwners();
    testBudget();
    testSequences();
    testAddressing();
    return Harness_Finish("unit.apsde");
}
