/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_aps: an indication at once, a request by its confirm, matched by tag and
   destination, delivered or not; events kept within the rate and the room, the rest counted; a
   stale one dropped, staleness counted from when it was kept; each one's event in deCONZ v2's
   key order, its time since the start. */

#include "harness.h"
#include "dc_mem.h"
#include "rest_aps.h"

static RestAps s_events;
static char s_json[REST_APS_TEXT_MAX];

static const char *testEvent(const RestApsEvent *aps)
{
    JsonWrite out;
    DcStr text;

    JsonWrite_Init(&out, s_json, sizeof(s_json));
    RestAps_Event(aps, 1000, &out);

    if (JsonWrite_Finish(&out, &text) != DC_OK)
        return "";

    return s_json;
}

static void testRate(void)
{
    RestApsEvent aps;
    uint32_t kept = 0;
    uint32_t i;

    Dc_memset(&aps, 0, sizeof(aps));
    RestAps_Init(&s_events);

    for (i = 0; i < 30; i++)
    {
        aps.atMs = 1000 + i;
        kept += (uint32_t)RestAps_Add(&s_events, &aps, 1000 + i);

        if (s_events.count > 4)
            RestAps_Pop(&s_events);
    }

    CHECK(kept == REST_APS_PER_S && s_events.dropped == 30 - REST_APS_PER_S, "within a second: the rate, the rest counted");
    aps.atMs = 2001;
    CHECK(RestAps_Add(&s_events, &aps, 2001), "the next second: kept again");

    RestAps_Init(&s_events);

    for (i = 0; i < REST_APS_MAX + 1; i++)
        (void)RestAps_Add(&s_events, &aps, 5000 + i * 100);

    CHECK(s_events.count == REST_APS_MAX && s_events.dropped == 1, "no room: counted, never overrun");

    RestAps_Init(&s_events);
    aps.atMs = 5000;
    (void)RestAps_Add(&s_events, &aps, 5000);
    aps.atMs = 7500;
    (void)RestAps_Add(&s_events, &aps, 7500);
    CHECK(RestAps_Oldest(&s_events, 7600) && RestAps_Oldest(&s_events, 7600)->atMs == 7500 && s_events.dropped == 1,
          "a stale one dropped, the next the oldest");
    RestAps_Pop(&s_events);
    CHECK(!RestAps_Oldest(&s_events, 7600), "none left");

    /* a request is told once its confirm comes, a failed one after the retries */
    aps.atMs = 7600;
    aps.isRequest = 1;
    (void)RestAps_Add(&s_events, &aps, 10600);
    CHECK(RestAps_Oldest(&s_events, 10700) && RestAps_Oldest(&s_events, 10700)->atMs == 7600,
          "one sent 3 s before its confirm: stale by the time it was kept, not by when it was sent");
}

static void testEvents(void)
{
    RestApsEvent aps;

    Dc_memset(&aps, 0, sizeof(aps));
    aps.atMs = 13345;
    aps.src = 0x3b31;
    aps.clusterId = 0x0006;
    aps.profileId = 0x0104;
    aps.lqi = 200;
    CHECK(Dc_streq(testEvent(&aps), "{\"at\":12345,\"cluster\":\"0x0006\",\"dst\":\"0x0000\",\"e\":\"aps_ind\","
                                    "\"lqi\":200,\"profile\":\"0x0104\",\"src\":\"0x3b31\",\"t\":\"event\"}"),
          "an indication: its LQI, its time since the start");

    aps.isRequest = 1;
    aps.src = 0x0000;
    aps.dst = 0x0001;
    aps.isGroup = 1;
    aps.isDelivered = 0;
    aps.clusterId = 0x0031;
    aps.profileId = 0x0000;
    CHECK(Dc_streq(testEvent(&aps), "{\"at\":12345,\"cluster\":\"0x0031\",\"dst\":\"0x0001\",\"e\":\"aps_req\","
                                    "\"group\":true,\"ok\":false,\"profile\":\"0x0000\",\"src\":\"0x0000\",\"t\":\"event\"}"),
          "one sent to a group, not delivered");
}

static void testRequest(ZigbeeApsDataRequest *request, uint16_t tag, uint16_t dst, uint16_t cluster)
{
    Dc_memset(request, 0, sizeof(*request));
    request->tag = tag;
    request->dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    request->dstAddress = dst;
    request->clusterId = cluster;
    request->profileId = 0x0104;
}

static void testSentAndReceived(void)
{
    ZigbeeApsDataIndication indication;
    ZigbeeApsDataRequest request;
    ZigbeeApsDataConfirm confirm;
    RestApsEvent aps;
    uint32_t i;

    Dc_memset(&indication, 0, sizeof(indication));
    indication.srcAddress = 0x3b31;
    indication.dstAddrMode = ZIGBEE_ADDR_MODE_NWK;
    indication.clusterId = 0x0006;
    indication.profileId = 0x0104;
    indication.linkQuality = 200;
    RestAps_Received(&indication, 1234, &aps);
    CHECK(!aps.isRequest && aps.src == 0x3b31 && aps.dst == 0x0000 && aps.clusterId == 0x0006 && aps.lqi == 200 &&
              aps.atMs == 1234,
          "an indication: its source, destination, cluster, LQI and time");

    RestAps_Init(&s_events);
    RestAps_Want(&s_events, 1);
    testRequest(&request, 0x0205, 0xef51, 0x0008);
    RestAps_Sent(&s_events, &request, 2000);
    testRequest(&request, 0x0205, 0xb70d, 0x0006);
    request.dstAddrMode = ZIGBEE_ADDR_MODE_GROUP;
    request.dstAddress = 0x0001;
    RestAps_Sent(&s_events, &request, 2010);

    Dc_memset(&confirm, 0, sizeof(confirm));
    confirm.tag = 0x0205;
    confirm.dstAddress = 0x0001;
    confirm.status = ZIGBEE_CONFIRM_SUCCESS;
    CHECK(RestAps_Confirmed(&s_events, &confirm, &aps) && aps.isRequest && aps.isGroup && aps.isDelivered &&
              aps.dst == 0x0001 && aps.clusterId == 0x0006 && aps.atMs == 2010,
          "a group's request confirmed: told by its tag and destination, delivered, at the time it was sent");
    confirm.dstAddress = 0xef51;
    confirm.status = ZIGBEE_CONFIRM_FAILED;
    CHECK(RestAps_Confirmed(&s_events, &confirm, &aps) && !aps.isDelivered && aps.clusterId == 0x0008,
          "the other, not delivered");
    CHECK(!RestAps_Confirmed(&s_events, &confirm, &aps) && s_events.awaitedCount == 0,
          "a confirm of none awaited: none");

    for (i = 0; i <= REST_APS_AWAITED_MAX; i++)
    {
        testRequest(&request, (uint16_t)i, 0x1000, 0x0006);
        RestAps_Sent(&s_events, &request, 3000 + i);
    }

    confirm.tag = 0;
    confirm.dstAddress = 0x1000;
    CHECK(s_events.awaitedCount == REST_APS_AWAITED_MAX && s_events.awaitedRefused == 1 &&
              RestAps_Confirmed(&s_events, &confirm, &aps),
          "full: the newest refused and counted, the oldest still awaited");
    testRequest(&request, 0x0300, 0x1000, 0x0006);
    RestAps_Sent(&s_events, &request, 3100 + REST_APS_CONFIRM_WITHIN_MS);
    CHECK(s_events.awaitedCount == 1 && s_events.awaited[0].tag == 0x0300,
          "one awaited longer than REST_APS_CONFIRM_WITHIN_MS let go as the next is sent");
    RestAps_Want(&s_events, 0);
    CHECK(!s_events.isWanted && s_events.awaitedCount == 0, "no longer wanted: what was awaited let go");
}

int main(void)
{
    testSentAndReceived();
    testRate();
    testEvents();
    return Harness_Finish("unit.rest_aps");
}
