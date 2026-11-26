/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_frames: frames kept within the rate and the room, the rest counted; a
   stale one dropped, staleness counted from when it was kept; each frame's event in
   legacy's key order, its time since the start; a socket's command. */

#include <string.h>
#include "harness.h"
#include "dc_mem.h"
#include "rest_frames.h"

static RestFrames s_frames;
static char s_json[REST_FRAMES_TEXT_MAX];

static const char *testEvent(const CoreFrame *frame)
{
    JsonOut out;
    DcStr text;

    JsonOut_Init(&out, s_json, sizeof(s_json));
    RestFrames_Event(frame, 1000, &out);

    if (JsonOut_Finish(&out, &text) != DC_OK)
        return "";

    return s_json;
}

static void testRate(void)
{
    CoreFrame frame;
    uint32_t kept = 0;
    uint32_t i;

    Dc_memset(&frame, 0, sizeof(frame));
    RestFrames_Init(&s_frames);

    for (i = 0; i < 30; i++)
    {
        frame.atMs = 1000 + i;
        kept += (uint32_t)RestFrames_Add(&s_frames, &frame, 1000 + i);

        if (s_frames.count > 4)
            RestFrames_Pop(&s_frames);
    }

    CHECK(kept == REST_FRAMES_PER_S && s_frames.dropped == 30 - REST_FRAMES_PER_S, "within a second: the rate, the rest counted");
    frame.atMs = 2001;
    CHECK(RestFrames_Add(&s_frames, &frame, 2001), "the next second: kept again");

    RestFrames_Init(&s_frames);

    for (i = 0; i < REST_FRAMES_MAX + 1; i++)
        (void)RestFrames_Add(&s_frames, &frame, 5000 + i * 100);

    CHECK(s_frames.count == REST_FRAMES_MAX && s_frames.dropped == 1, "no room: counted, never overrun");

    RestFrames_Init(&s_frames);
    frame.atMs = 5000;
    (void)RestFrames_Add(&s_frames, &frame, 5000);
    frame.atMs = 7500;
    (void)RestFrames_Add(&s_frames, &frame, 7500);
    CHECK(RestFrames_Oldest(&s_frames, 7600) && RestFrames_Oldest(&s_frames, 7600)->atMs == 7500 && s_frames.dropped == 1,
          "a stale one dropped, the next the oldest");
    RestFrames_Pop(&s_frames);
    CHECK(!RestFrames_Oldest(&s_frames, 7600), "none left");

    /* a frame sent is told once its confirm comes, a failed one after the retries */
    frame.atMs = 7600;
    frame.isTx = 1;
    (void)RestFrames_Add(&s_frames, &frame, 10600);
    CHECK(RestFrames_Oldest(&s_frames, 10700) && RestFrames_Oldest(&s_frames, 10700)->atMs == 7600,
          "one sent 3 s before its confirm: stale by the time it was kept, not by when it was sent");
}

static void testEvents(void)
{
    CoreFrame frame;

    Dc_memset(&frame, 0, sizeof(frame));
    frame.atMs = 13345;
    frame.src = 0x3b31;
    frame.clusterId = 0x0006;
    frame.profileId = 0x0104;
    frame.lqi = 200;
    CHECK(strcmp(testEvent(&frame), "{\"at\":12345,\"cluster\":\"0x0006\",\"dir\":\"rx\",\"dst\":\"0x0000\",\"e\":\"frame\","
                                    "\"lqi\":200,\"profile\":\"0x0104\",\"src\":\"0x3b31\",\"t\":\"event\"}") == 0,
          "a frame received: its LQI, its time since the start");

    frame.isTx = 1;
    frame.src = 0x0000;
    frame.dst = 0x0001;
    frame.isGroup = 1;
    frame.isOk = 0;
    frame.clusterId = 0x0031;
    frame.profileId = 0x0000;
    CHECK(strcmp(testEvent(&frame), "{\"at\":12345,\"cluster\":\"0x0031\",\"dir\":\"tx\",\"dst\":\"0x0001\",\"e\":\"frame\","
                                    "\"group\":true,\"ok\":false,\"profile\":\"0x0000\",\"src\":\"0x0000\",\"t\":\"event\"}") == 0,
          "one sent to a group, not delivered");
}

static void testCommands(void)
{
    uint8_t kinds = 0xff;

    CHECK(RestFrames_Command(DC_STR("{\"aps\": true}"), &kinds) && kinds == REST_KIND_FRAMES, "{\"aps\": true}: the frames");
    CHECK(RestFrames_Command(DC_STR("{\"aps\":false}"), &kinds) && kinds == 0, "{\"aps\": false}: none");
    CHECK(!RestFrames_Command(DC_STR("{\"aps\": 1}"), &kinds) && !RestFrames_Command(DC_STR("{\"aps\": \"true\"}"), &kinds) &&
              !RestFrames_Command(DC_STR("{\"other\": true}"), &kinds) && !RestFrames_Command(DC_STR("aps"), &kinds) &&
              !RestFrames_Command(DC_STR("{\"aps\": tru}"), &kinds) && !RestFrames_Command(DC_STR(""), &kinds),
          "anything else: no command");
}

int main(void)
{
    testRate();
    testEvents();
    testCommands();
    return Harness_Finish("unit.rest_frames");
}
