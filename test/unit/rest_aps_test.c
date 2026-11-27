/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_aps: APS events kept within the rate and the room, the rest counted; a
   stale one dropped, staleness counted from when it was kept; each one's event in
   legacy's key order, its time since the start; a socket's command. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "rest_aps.h"

static RestAps s_events;
static char s_json[REST_APS_TEXT_MAX];

static const char *testEvent(const CoreAps *aps)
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
    CoreAps aps;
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
    CoreAps aps;

    Dc_memset(&aps, 0, sizeof(aps));
    aps.atMs = 13345;
    aps.src = 0x3b31;
    aps.clusterId = 0x0006;
    aps.profileId = 0x0104;
    aps.lqi = 200;
    CHECK(strcmp(testEvent(&aps), "{\"at\":12345,\"cluster\":\"0x0006\",\"dst\":\"0x0000\",\"e\":\"aps_ind\","
                                    "\"lqi\":200,\"profile\":\"0x0104\",\"src\":\"0x3b31\",\"t\":\"event\"}") == 0,
          "an indication: its LQI, its time since the start");

    aps.isRequest = 1;
    aps.src = 0x0000;
    aps.dst = 0x0001;
    aps.isGroup = 1;
    aps.isOk = 0;
    aps.clusterId = 0x0031;
    aps.profileId = 0x0000;
    CHECK(strcmp(testEvent(&aps), "{\"at\":12345,\"cluster\":\"0x0031\",\"dst\":\"0x0001\",\"e\":\"aps_req\","
                                    "\"group\":true,\"ok\":false,\"profile\":\"0x0000\",\"src\":\"0x0000\",\"t\":\"event\"}") == 0,
          "one sent to a group, not delivered");
}

static void testCommands(void)
{
    uint8_t kinds = 0xff;

    CHECK(RestAps_Command(DC_STR("{\"aps\": true}"), &kinds) && kinds == REST_KIND_APS, "{\"aps\": true}: the APS events");
    CHECK(RestAps_Command(DC_STR("{\"aps\":false}"), &kinds) && kinds == 0, "{\"aps\": false}: none");
    CHECK(!RestAps_Command(DC_STR("{\"aps\": 1}"), &kinds) && !RestAps_Command(DC_STR("{\"aps\": \"true\"}"), &kinds) &&
              !RestAps_Command(DC_STR("{\"other\": true}"), &kinds) && !RestAps_Command(DC_STR("aps"), &kinds) &&
              !RestAps_Command(DC_STR("{\"aps\": tru}"), &kinds) && !RestAps_Command(DC_STR(""), &kinds),
          "anything else: no command");
}

int main(void)
{
    testRate();
    testEvents();
    testCommands();
    return Harness_Finish("unit.rest_aps");
}
