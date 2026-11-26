/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/core/core_frames: a frame received at once; one sent told by its confirm, delivered
   or not, matched by tag and destination; the oldest let go when full. */

#include "harness.h"
#include "dc_mem.h"
#include "core_frames.h"

static CoreFrames s_frames;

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
    CoreFrame frame;
    uint32_t i;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddress = 0x3b31;
    indication.dstAddrMode = NET_ADDR_MODE_NWK;
    indication.clusterId = 0x0006;
    indication.profileId = 0x0104;
    indication.linkQuality = 200;
    CoreFrames_Received(&indication, 1234, &frame);
    CHECK(!frame.isTx && frame.src == 0x3b31 && frame.dst == 0x0000 && frame.clusterId == 0x0006 && frame.lqi == 200 &&
              frame.atMs == 1234,
          "a frame received: its source, destination, cluster, LQI and time");

    CoreFrames_Init(&s_frames);
    testRequest(&request, 0x0205, 0xef51, 0x0008);
    CoreFrames_Sent(&s_frames, &request, 2000);
    testRequest(&request, 0x0205, 0xb70d, 0x0006);
    request.dstAddrMode = NET_ADDR_MODE_GROUP;
    request.dstAddress = 0x0001;
    CoreFrames_Sent(&s_frames, &request, 2010);

    Dc_memset(&confirm, 0, sizeof(confirm));
    confirm.tag = 0x0205;
    confirm.dstAddress = 0x0001;
    confirm.status = NET_CONFIRM_SUCCESS;
    CHECK(CoreFrames_Confirmed(&s_frames, &confirm, &frame) && frame.isTx && frame.isGroup && frame.isOk &&
              frame.dst == 0x0001 && frame.clusterId == 0x0006 && frame.atMs == 2010,
          "a group's frame confirmed: told by its tag and destination, delivered, at the time it was sent");
    confirm.dstAddress = 0xef51;
    confirm.status = NET_CONFIRM_FAILED;
    CHECK(CoreFrames_Confirmed(&s_frames, &confirm, &frame) && !frame.isOk && frame.clusterId == 0x0008,
          "the other, not delivered");
    CHECK(!CoreFrames_Confirmed(&s_frames, &confirm, &frame) && s_frames.count == 0, "a confirm of none awaited: none");

    for (i = 0; i <= CORE_FRAMES_PENDING_MAX; i++)
    {
        testRequest(&request, (uint16_t)i, 0x1000, 0x0006);
        CoreFrames_Sent(&s_frames, &request, i);
    }

    confirm.tag = 0;
    confirm.dstAddress = 0x1000;
    CHECK(s_frames.count == CORE_FRAMES_PENDING_MAX && s_frames.dropped == 1 &&
              !CoreFrames_Confirmed(&s_frames, &confirm, &frame),
          "full: the oldest let go, counted");
    return Harness_Finish("unit.core_frames");
}
