/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_aps: an indication at once; a request told by its confirm, delivered
   or not, matched by tag and destination; the oldest let go when full. */

#include "harness.h"
#include "dc_mem.h"
#include "core_aps.h"

static CoreApsRequests s_requests;

static void testRequest(NetDataRequest *request, uint16_t tag, uint16_t dst, uint16_t cluster)
{
    Dc_memset(request, 0, sizeof(*request));
    request->tag = tag;
    request->dstAddrMode = NET_ADDR_MODE_NWK;
    request->dstAddress = dst;
    request->clusterId = cluster;
    request->profileId = 0x0104;
}

int main(void)
{
    NetDataIndication indication;
    NetDataRequest request;
    NetDataConfirm confirm;
    CoreAps aps;
    uint32_t i;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddress = 0x3b31;
    indication.dstAddrMode = NET_ADDR_MODE_NWK;
    indication.clusterId = 0x0006;
    indication.profileId = 0x0104;
    indication.linkQuality = 200;
    CoreAps_Indication(&indication, 1234, &aps);
    CHECK(!aps.isRequest && aps.src == 0x3b31 && aps.dst == 0x0000 && aps.clusterId == 0x0006 && aps.lqi == 200 &&
              aps.atMs == 1234,
          "an indication: its source, destination, cluster, LQI and time");

    CoreAps_Init(&s_requests);
    testRequest(&request, 0x0205, 0xef51, 0x0008);
    CoreAps_Request(&s_requests, &request, 2000);
    testRequest(&request, 0x0205, 0xb70d, 0x0006);
    request.dstAddrMode = NET_ADDR_MODE_GROUP;
    request.dstAddress = 0x0001;
    CoreAps_Request(&s_requests, &request, 2010);

    Dc_memset(&confirm, 0, sizeof(confirm));
    confirm.tag = 0x0205;
    confirm.dstAddress = 0x0001;
    confirm.status = NET_CONFIRM_SUCCESS;
    CHECK(CoreAps_Confirm(&s_requests, &confirm, &aps) && aps.isRequest && aps.isGroup && aps.isOk &&
              aps.dst == 0x0001 && aps.clusterId == 0x0006 && aps.atMs == 2010,
          "a group's request confirmed: told by its tag and destination, delivered, at the time it was sent");
    confirm.dstAddress = 0xef51;
    confirm.status = NET_CONFIRM_FAILED;
    CHECK(CoreAps_Confirm(&s_requests, &confirm, &aps) && !aps.isOk && aps.clusterId == 0x0008,
          "the other, not delivered");
    CHECK(!CoreAps_Confirm(&s_requests, &confirm, &aps) && s_requests.count == 0, "a confirm of none awaited: none");

    for (i = 0; i <= CORE_APS_PENDING_MAX; i++)
    {
        testRequest(&request, (uint16_t)i, 0x1000, 0x0006);
        CoreAps_Request(&s_requests, &request, i);
    }

    confirm.tag = 0;
    confirm.dstAddress = 0x1000;
    CHECK(s_requests.count == CORE_APS_PENDING_MAX && s_requests.dropped == 1 &&
              !CoreAps_Confirm(&s_requests, &confirm, &aps),
          "full: the oldest let go, counted");
    return Harness_Finish("unit.core_aps");
}
